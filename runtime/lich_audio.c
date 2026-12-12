/* ==========================================================================
 *  lich_audio.c — mezclador de audio: varios sonidos simultáneos con volumen,
 *  paneo, tono y bucle. Archivos WAV PCM (8/16 bits, mono/estéreo, cualquier
 *  frecuencia). Salida: waveOut (Windows), 44100 Hz estéreo 16 bits.
 * ========================================================================== */
#include "lich_rt.h"
#include <stdio.h>

#if defined(_WIN32) && !defined(LICH_USE_RAYLIB)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
/* Decodificador de OGG Vorbis de dominio público (Sean Barrett), ver NOTICE. Sólo en
 * Windows: con raylib se usa el suyo (que también es stb_vorbis). */
#define STB_VORBIS_NO_PUSHDATA_API
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-value"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#endif
#include "stb_vorbis.c"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif


#define RATE 44100
#define NBUF 4
#define FRAMES 1024
#define MAXV 64
#define NGROUPS 16

/* Un sonido en memoria (WAV u OGG descodificado entero): muestras float intercaladas. */
typedef struct { float* data; int64_t frames; int channels; int rate; } sound_t;

/* Música en streaming: se descodifica poco a poco mientras suena (OGG o WAV). */
typedef struct {
    int kind;                     /* 1 WAV, 2 OGG */
    FILE* f; int64_t data_off, data_frames; int bits, fmt;   /* WAV */
    stb_vorbis* vb;               /* OGG */
    int channels, rate;
    int64_t cursor;               /* siguiente fotograma de audio a leer */
    int64_t loop_start;           /* adonde vuelve el bucle (en fotogramas) */
    int loop, ended;
    float chunk[4096 * 2]; int chunk_n, chunk_pos;
    char path[1024];
} stream_t;

/* Una voz: algo que está sonando. Lee de un sonido o de un stream y mezcla con
 * interpolación lineal (suena limpio aunque cambie el tono). */
typedef struct {
    int snd, strm; double pos, step; float vol, pan; int loop, active; int64_t id;
    int group;
    float fade_target, fade_rate; int fade_stop;     /* fundido: volumen objetivo y cambio por muestra */
    int positional; float px, py;                    /* sonido en el mundo */
    float a[2], b[2]; double frac; int primed;       /* stream: fotogramas para interpolar */
    int64_t played;                                  /* muestras de salida (para saber el tiempo) */
} voice_t;

static sound_t sounds[1024]; static int nsounds = 1;
static stream_t* streams[64]; static int nstreams = 1;
static voice_t voices[MAXV]; static int64_t next_voice = 1;
static float master = 1.0f, group_vol[NGROUPS] = {1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1};
static float lis_x, lis_y, pos_ref = 120, pos_max = 900;
static HWAVEOUT wo; static WAVEHDR hdr[NBUF]; static short bufs[NBUF][FRAMES * 2];
static CRITICAL_SECTION lock; static HANDLE ev, th; static volatile int running;

/* ---- streams ------------------------------------------------------------------- */
static void stream_seek(stream_t* s, int64_t frame) {
    s->cursor = frame; s->chunk_n = s->chunk_pos = 0; s->ended = 0;
    if (s->kind == 2) stb_vorbis_seek(s->vb, (unsigned int)frame);
    else fseek(s->f, (long)(s->data_off + frame * s->channels * (s->bits / 8)), SEEK_SET);
}
static int stream_fill(stream_t* s) {
    int n = 0;
    if (s->kind == 2) n = stb_vorbis_get_samples_float_interleaved(s->vb, s->channels, s->chunk, 4096 * s->channels);
    else {
        int64_t left = s->data_frames - s->cursor; if (left <= 0) n = 0;
        else {
            int want = left < 4096 ? (int)left : 4096, bps = s->bits / 8;
            unsigned char raw[4096 * 2 * 4]; size_t got = fread(raw, (size_t)(bps * s->channels), (size_t)want, s->f); n = (int)got;
            for (int i = 0; i < n * s->channels; i++) {
                const unsigned char* q = raw + i * bps;
                if (s->fmt == 3 && s->bits == 32) { float f; memcpy(&f, q, 4); s->chunk[i] = f; }
                else if (s->bits == 8) s->chunk[i] = (q[0] - 128) / 128.0f;
                else if (s->bits == 16) s->chunk[i] = (short)(q[0] | q[1] << 8) / 32768.0f;
                else if (s->bits == 24) s->chunk[i] = ((int32_t)((uint32_t)q[0] << 8 | (uint32_t)q[1] << 16 | (uint32_t)q[2] << 24) >> 8) / 8388608.0f;
                else s->chunk[i] = 0;
            }
        }
    }
    s->chunk_n = n; s->chunk_pos = 0; s->cursor += n;
    return n;
}
/* Siguiente fotograma de un stream (con bucle). Devuelve 0 si se acabó. */
static int stream_next(stream_t* s, float* l, float* r) {
    if (s->ended) { *l = *r = 0; return 0; }
    if (s->chunk_pos >= s->chunk_n) {
        if (stream_fill(s) == 0) {
            if (!s->loop) { s->ended = 1; *l = *r = 0; return 0; }
            stream_seek(s, s->loop_start);
            if (stream_fill(s) == 0) { s->ended = 1; *l = *r = 0; return 0; }
        }
    }
    float* q = s->chunk + s->chunk_pos * s->channels; s->chunk_pos++;
    *l = q[0]; *r = s->channels > 1 ? q[1] : q[0];
    return 1;
}

static void voice_gains(voice_t* vc, float* lg, float* rg) {
    float pan = vc->pan, att = 1;
    if (vc->positional) {
        float dx = vc->px - lis_x, dy = vc->py - lis_y, d = sqrtf(dx * dx + dy * dy);
        att = d <= pos_ref ? 1 : (d >= pos_max ? 0 : 1 - (d - pos_ref) / (pos_max - pos_ref));
        att *= att;
        pan = dx / (pos_max * 0.5f); if (pan < -1) pan = -1; if (pan > 1) pan = 1;
    }
    float v = vc->vol * att * group_vol[vc->group];
    /* paneo de potencia constante: en el centro no pierde volumen ni suena el doble */
    float a = (pan + 1) * 0.7853981633974483f;
    *lg = v * cosf(a) * 1.41421356f; *rg = v * sinf(a) * 1.41421356f;
}

static void mix(short* out) {
    static float acc[FRAMES * 2];
    memset(acc, 0, sizeof acc);
    EnterCriticalSection(&lock);
    for (int v = 0; v < MAXV; v++) {
        voice_t* vc = &voices[v]; if (!vc->active) continue;
        float lg, rg; voice_gains(vc, &lg, &rg);
        for (int i = 0; i < FRAMES; i++) {
            float l, r;
            if (vc->strm) {
                stream_t* s = streams[vc->strm];
                if (!vc->primed) { stream_next(s, &vc->a[0], &vc->a[1]); stream_next(s, &vc->b[0], &vc->b[1]); vc->frac = 0; vc->primed = 1; }
                l = vc->a[0] + (vc->b[0] - vc->a[0]) * (float)vc->frac; r = vc->a[1] + (vc->b[1] - vc->a[1]) * (float)vc->frac;
                vc->frac += vc->step;
                while (vc->frac >= 1) { vc->frac -= 1; vc->a[0] = vc->b[0]; vc->a[1] = vc->b[1];
                    if (!stream_next(s, &vc->b[0], &vc->b[1]) && s->ended) { vc->active = 0; break; } }
                if (!vc->active) break;
            } else {
                sound_t* s = &sounds[vc->snd];
                int64_t p = (int64_t)vc->pos;
                if (p >= s->frames) { if (vc->loop) { vc->pos -= (double)s->frames; p = (int64_t)vc->pos; } else { vc->active = 0; break; } }
                int64_t p2 = p + 1 < s->frames ? p + 1 : (vc->loop ? 0 : p);
                float f = (float)(vc->pos - (double)p);
                if (s->channels == 2) { l = s->data[p * 2] + (s->data[p2 * 2] - s->data[p * 2]) * f; r = s->data[p * 2 + 1] + (s->data[p2 * 2 + 1] - s->data[p * 2 + 1]) * f; }
                else { l = s->data[p] + (s->data[p2] - s->data[p]) * f; r = l; }
                vc->pos += vc->step;
            }
            acc[i * 2] += l * lg; acc[i * 2 + 1] += r * rg;
            if (vc->fade_rate != 0) {             /* fundido, muestra a muestra */
                vc->vol += vc->fade_rate;
                if ((vc->fade_rate > 0 && vc->vol >= vc->fade_target) || (vc->fade_rate < 0 && vc->vol <= vc->fade_target)) {
                    vc->vol = vc->fade_target; vc->fade_rate = 0;
                    if (vc->fade_stop) { vc->active = 0; break; }
                }
                voice_gains(vc, &lg, &rg);
            }
        }
        vc->played += FRAMES;
    }
    float m = master;
    LeaveCriticalSection(&lock);
    /* limitador suave: muchas voces juntas no "rompen" (sin recortes bruscos) */
    for (int i = 0; i < FRAMES * 2; i++) { float x = acc[i] * m; if (x > 1 || x < -1) x = tanhf(x); out[i] = (short)(x * 32767); }
}

static DWORD WINAPI audio_thread(LPVOID p) {
    (void)p;
    while (running) {
        WaitForSingleObject(ev, 50);
        for (int b = 0; b < NBUF; b++) if (hdr[b].dwFlags & WHDR_DONE) {
            mix(bufs[b]); hdr[b].dwFlags &= ~WHDR_DONE; waveOutWrite(wo, &hdr[b], sizeof(WAVEHDR));
        }
    }
    return 0;
}

static int audio_init(void) {
    if (running) return 1;
    WAVEFORMATEX f = {0}; f.wFormatTag = WAVE_FORMAT_PCM; f.nChannels = 2; f.nSamplesPerSec = RATE; f.wBitsPerSample = 16;
    f.nBlockAlign = 4; f.nAvgBytesPerSec = RATE * 4;
    ev = CreateEventA(NULL, FALSE, FALSE, NULL);
    /* el "mapeador" de Windows a veces falla (p. ej. con cambiadores de voz instalados):
     * entonces se prueba cada salida de audio en orden */
    if (waveOutOpen(&wo, WAVE_MAPPER, &f, (DWORD_PTR)ev, 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) {
        UINT n = waveOutGetNumDevs(), d; int ok = 0;
        for (int pase = 0; pase < 2 && !ok; pase++)            /* primero, salidas reales (no "Dummy"/virtuales) */
            for (d = 0; d < n && !ok; d++) {
                WAVEOUTCAPSW c; memset(&c, 0, sizeof c); waveOutGetDevCapsW(d, &c, sizeof c);
                int virt = wcsstr(c.szPname, L"Dummy") || wcsstr(c.szPname, L"Virtual") || wcsstr(c.szPname, L"Voicemod");
                if (pase == 0 && virt) continue;
                ok = waveOutOpen(&wo, d, &f, (DWORD_PTR)ev, 0, CALLBACK_EVENT) == MMSYSERR_NOERROR;
            }
        if (!ok) return 0;
    }
    InitializeCriticalSection(&lock);
    for (int b = 0; b < NBUF; b++) {
        memset(&hdr[b], 0, sizeof hdr[b]); hdr[b].lpData = (LPSTR)bufs[b]; hdr[b].dwBufferLength = sizeof bufs[b];
        waveOutPrepareHeader(wo, &hdr[b], sizeof(WAVEHDR)); mix(bufs[b]); waveOutWrite(wo, &hdr[b], sizeof(WAVEHDR));
    }
    running = 1; th = CreateThread(NULL, 0, audio_thread, NULL, 0, NULL);
    SetThreadPriority(th, THREAD_PRIORITY_TIME_CRITICAL);
    return 1;
}

static uint32_t rd32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint16_t rd16(const uint8_t* p) { return (uint16_t)(p[0] | p[1] << 8); }

/* Lee un WAV o un OGG entero a muestras float. Devuelve 1 si va bien. */
static int decode_file(lich_str path, sound_t* out) {
    lich_str d = lich_fs_read(path);
    const uint8_t* p = (const uint8_t*)d.ptr;
    if (d.len >= 4 && !memcmp(p, "OggS", 4)) {
        int ch = 0, rate = 0; short* pcm = NULL;
        int frames = stb_vorbis_decode_memory(p, (int)d.len, &ch, &rate, &pcm);
        if (frames <= 0 || !pcm) return 0;
        float* f = (float*)malloc((size_t)frames * ch * sizeof(float));
        for (int64_t i = 0; i < (int64_t)frames * ch; i++) f[i] = pcm[i] / 32768.0f;
        free(pcm);
        *out = (sound_t){ f, frames, ch > 2 ? 2 : ch, rate };
        if (ch > 2) { /* más de 2 canales: quedarse con los dos primeros */
            float* g = (float*)malloc((size_t)frames * 2 * sizeof(float));
            for (int64_t i = 0; i < frames; i++) { g[i * 2] = f[i * ch]; g[i * 2 + 1] = f[i * ch + 1]; }
            free(f); out->data = g;
        }
        return 1;
    }
    if (d.len < 44 || memcmp(p, "RIFF", 4) || memcmp(p + 8, "WAVE", 4)) return 0;
    int ch = 0, rate = 0, bits = 0, fmt = 0; const uint8_t* data = NULL; uint32_t dlen = 0;
    for (int64_t pos = 12; pos + 8 <= d.len;) {
        uint32_t sz = rd32(p + pos + 4);
        if (!memcmp(p + pos, "fmt ", 4)) { fmt = rd16(p + pos + 8); ch = rd16(p + pos + 10); rate = (int)rd32(p + pos + 12); bits = rd16(p + pos + 22); }
        else if (!memcmp(p + pos, "data", 4)) { data = p + pos + 8; dlen = sz; if (pos + 8 + dlen > d.len) dlen = (uint32_t)(d.len - pos - 8); }
        pos += 8 + sz + (sz & 1);
    }
    if (!data || (fmt != 1 && fmt != 3) || ch < 1 || ch > 2 || bits < 8) return 0;
    int bps = bits / 8; int64_t frames = dlen / (bps * ch);
    float* o = (float*)malloc((size_t)frames * ch * sizeof(float));
    for (int64_t i = 0; i < frames * ch; i++) {
        const uint8_t* s = data + i * bps;
        if (fmt == 3 && bits == 32) { float f; memcpy(&f, s, 4); o[i] = f; }
        else if (bits == 8) o[i] = (s[0] - 128) / 128.0f;
        else if (bits == 16) o[i] = (short)rd16(s) / 32768.0f;
        else if (bits == 24) o[i] = ((int32_t)((uint32_t)s[0] << 8 | (uint32_t)s[1] << 16 | (uint32_t)s[2] << 24) >> 8) / 8388608.0f;
        else o[i] = 0;
    }
    *out = (sound_t){ o, frames, ch, rate };
    return 1;
}

/* Carga un WAV u OGG entero en memoria. Devuelve un id > 0, o 0 si falla. */
int64_t lich_audio_load(lich_str path) {
    if (!audio_init() || nsounds >= 1024) return 0;
    sound_t s; if (!decode_file(path, &s)) return 0;
    EnterCriticalSection(&lock);
    sounds[nsounds] = s; int64_t id = nsounds++;
    LeaveCriticalSection(&lock);
    return id;
}
/* Recarga en caliente: cambia los datos de un sonido ya cargado (las voces que lo usan se paran). */
bool lich_audio_replace(int64_t id, lich_str path) {
    if (id <= 0 || id >= nsounds || !running) return false;
    sound_t s; if (!decode_file(path, &s)) return false;
    EnterCriticalSection(&lock);
    for (int v = 0; v < MAXV; v++) if (voices[v].active && !voices[v].strm && voices[v].snd == id) voices[v].active = 0;
    free(sounds[id].data); sounds[id] = s;
    LeaveCriticalSection(&lock);
    return true;
}

static int new_voice_slot(void) {
    int slot = -1;
    for (int v = 0; v < MAXV; v++) if (!voices[v].active) { slot = v; break; }
    if (slot < 0) {                                       /* sin hueco: se sustituye la voz más vieja que no sea música */
        int64_t oldest = INT64_MAX;
        for (int v = 0; v < MAXV; v++) if (!voices[v].strm && voices[v].id < oldest) { oldest = voices[v].id; slot = v; }
        if (slot < 0) slot = 0;
    }
    return slot;
}

/* Reproduce un sonido con todo: grupo, posición en el mundo y fundido de entrada. */
int64_t lich_audio_play2(int64_t snd, double vol, double pan, double pitch, bool loop, int64_t group, bool positional, double x, double y, double fade_in) {
    if (snd <= 0 || snd >= nsounds || !running) return 0;
    EnterCriticalSection(&lock);
    int slot = new_voice_slot();
    voice_t* vc = &voices[slot]; memset(vc, 0, sizeof *vc);
    vc->snd = (int)snd; vc->step = (double)sounds[snd].rate / RATE * (pitch > 0 ? pitch : 1);
    vc->pan = (float)pan; vc->loop = loop; vc->active = 1; vc->id = next_voice++;
    vc->group = group >= 0 && group < NGROUPS ? (int)group : 0;
    vc->positional = positional; vc->px = (float)x; vc->py = (float)y;
    if (fade_in > 0) { vc->vol = 0; vc->fade_target = (float)vol; vc->fade_rate = (float)(vol / (fade_in * RATE)); }
    else vc->vol = (float)vol;
    int64_t id = vc->id;
    LeaveCriticalSection(&lock);
    return id;
}
int64_t lich_audio_play(int64_t snd, double vol, double pan, double pitch, bool loop) {
    return lich_audio_play2(snd, vol, pan, pitch, loop, 0, false, 0, 0, 0);
}

/* Abre una música en streaming (OGG o WAV). loop_start: segundo al que vuelve el bucle. */
int64_t lich_audio_stream_open(lich_str path, bool loop, double loop_start) {
    if (!audio_init() || nstreams >= 64) return 0;
    stream_t* s = (stream_t*)calloc(1, sizeof(stream_t));
    snprintf(s->path, sizeof s->path, "%s", lich_str_cstr(path));
    FILE* f = fopen(s->path, "rb"); if (!f) { free(s); return 0; }
    unsigned char sig[4] = {0}; size_t got = fread(sig, 1, 4, f);
    if (got == 4 && !memcmp(sig, "OggS", 4)) {
        fclose(f);
        int err = 0; s->vb = stb_vorbis_open_filename(s->path, &err, NULL);
        if (!s->vb) { free(s); return 0; }
        stb_vorbis_info in = stb_vorbis_get_info(s->vb);
        s->kind = 2; s->channels = in.channels > 2 ? 2 : in.channels; s->rate = (int)in.sample_rate;
        if (in.channels > 2) { stb_vorbis_close(s->vb); free(s); return 0; }
    } else {
        /* WAV: buscar el bloque de datos */
        unsigned char hd[12]; fseek(f, 0, SEEK_SET);
        if (fread(hd, 1, 12, f) != 12 || memcmp(hd, "RIFF", 4) || memcmp(hd + 8, "WAVE", 4)) { fclose(f); free(s); return 0; }
        int ch = 0, bits = 0, fmt = 0, rate = 0; long data_off = 0; uint32_t dlen = 0;
        for (;;) {
            unsigned char c[8]; if (fread(c, 1, 8, f) != 8) break;
            uint32_t sz = rd32(c + 4);
            if (!memcmp(c, "fmt ", 4)) { unsigned char b[16]; if (fread(b, 1, 16, f) != 16) break; fmt = rd16(b); ch = rd16(b + 2); rate = (int)rd32(b + 4); bits = rd16(b + 14); fseek(f, (long)(sz - 16 + (sz & 1)), SEEK_CUR); }
            else if (!memcmp(c, "data", 4)) { data_off = ftell(f); dlen = sz; break; }
            else fseek(f, (long)(sz + (sz & 1)), SEEK_CUR);
        }
        if (!data_off || (fmt != 1 && fmt != 3) || ch < 1 || ch > 2 || bits < 8) { fclose(f); free(s); return 0; }
        s->kind = 1; s->f = f; s->data_off = data_off; s->bits = bits; s->fmt = fmt; s->channels = ch; s->rate = rate;
        s->data_frames = dlen / (uint32_t)(ch * (bits / 8));
    }
    s->loop = loop; s->loop_start = (int64_t)(loop_start * s->rate);
    stream_seek(s, 0);
    EnterCriticalSection(&lock);
    streams[nstreams] = s; int64_t id = nstreams++;
    LeaveCriticalSection(&lock);
    return id;
}
/* Empieza a sonar un stream desde el principio (si ya sonaba, se reinicia). */
int64_t lich_audio_stream_play(int64_t sid, double vol, int64_t group, double fade_in) {
    if (sid <= 0 || sid >= nstreams || !running) return 0;
    EnterCriticalSection(&lock);
    for (int v = 0; v < MAXV; v++) if (voices[v].active && voices[v].strm == sid) voices[v].active = 0;
    stream_t* s = streams[sid]; stream_seek(s, 0);
    int slot = new_voice_slot(); voice_t* vc = &voices[slot]; memset(vc, 0, sizeof *vc);
    vc->strm = (int)sid; vc->step = (double)s->rate / RATE; vc->active = 1; vc->id = next_voice++;
    vc->group = group >= 0 && group < NGROUPS ? (int)group : 0;
    if (fade_in > 0) { vc->vol = 0; vc->fade_target = (float)vol; vc->fade_rate = (float)(vol / (fade_in * RATE)); }
    else vc->vol = (float)vol;
    int64_t id = vc->id;
    LeaveCriticalSection(&lock);
    return id;
}
double lich_audio_stream_length(int64_t sid) {
    if (sid <= 0 || sid >= nstreams) return 0;
    stream_t* s = streams[sid];
    return s->kind == 2 ? stb_vorbis_stream_length_in_seconds(s->vb) : (double)s->data_frames / s->rate;
}

static voice_t* find_voice(int64_t id) { for (int v = 0; v < MAXV; v++) if (voices[v].active && voices[v].id == id) return &voices[v]; return NULL; }
void lich_audio_stop(int64_t voice) { if (!running) return; EnterCriticalSection(&lock); voice_t* v = find_voice(voice); if (v) v->active = 0; LeaveCriticalSection(&lock); }
void lich_audio_stop_all(void) { if (!running) return; EnterCriticalSection(&lock); for (int v = 0; v < MAXV; v++) voices[v].active = 0; LeaveCriticalSection(&lock); }
void lich_audio_set_volume(int64_t voice, double vol) { if (!running) return; EnterCriticalSection(&lock); voice_t* v = find_voice(voice); if (v) { v->vol = (float)vol; v->fade_rate = 0; } LeaveCriticalSection(&lock); }
bool lich_audio_playing(int64_t voice) { if (!running) return false; EnterCriticalSection(&lock); bool r = find_voice(voice) != NULL; LeaveCriticalSection(&lock); return r; }
void lich_audio_master(double vol) { master = (float)vol; }
double lich_audio_length(int64_t snd) { return snd > 0 && snd < nsounds ? (double)sounds[snd].frames / sounds[snd].rate : 0; }
/* Fundido de una voz hasta `target` en `secs`; stop: se para al llegar. */
void lich_audio_fade(int64_t voice, double target, double secs, bool stop) {
    if (!running) return; EnterCriticalSection(&lock);
    voice_t* v = find_voice(voice);
    if (v) {
        if (secs <= 0) { v->vol = (float)target; v->fade_rate = 0; if (stop) v->active = 0; }
        else { v->fade_target = (float)target; v->fade_rate = (float)((target - v->vol) / (secs * RATE)); v->fade_stop = stop;
               if (v->fade_rate == 0) { v->fade_rate = target >= v->vol ? 1e-9f : -1e-9f; } }
    }
    LeaveCriticalSection(&lock);
}
void lich_audio_set_pitch(int64_t voice, double pitch) {
    if (!running) return; EnterCriticalSection(&lock);
    voice_t* v = find_voice(voice);
    if (v) { double rate = v->strm ? streams[v->strm]->rate : sounds[v->snd].rate; v->step = rate / RATE * (pitch > 0 ? pitch : 1); }
    LeaveCriticalSection(&lock);
}
void lich_audio_set_pos(int64_t voice, double x, double y) {
    if (!running) return; EnterCriticalSection(&lock);
    voice_t* v = find_voice(voice); if (v) { v->positional = 1; v->px = (float)x; v->py = (float)y; }
    LeaveCriticalSection(&lock);
}
void lich_audio_group_volume(int64_t g, double v) { if (g >= 0 && g < NGROUPS) group_vol[g] = (float)(v < 0 ? 0 : v); }
double lich_audio_get_group_volume(int64_t g) { return g >= 0 && g < NGROUPS ? group_vol[g] : 0; }
void lich_audio_listener(double x, double y) { lis_x = (float)x; lis_y = (float)y; }
void lich_audio_falloff(double ref, double maxd) { pos_ref = (float)(ref > 0 ? ref : 1); pos_max = (float)(maxd > ref ? maxd : ref + 1); }
/* Segundos que lleva sonando una voz. */
double lich_audio_voice_time(int64_t voice) {
    if (!running) return 0; EnterCriticalSection(&lock);
    voice_t* v = find_voice(voice); double t = v ? (double)v->played / RATE : 0;
    LeaveCriticalSection(&lock); return t;
}
void lich_audio_update(void) {}

/* Genera un sonido sintético (efectos rápidos sin archivos): onda 0 seno, 1 cuadrada, 2 sierra, 3 ruido */
int64_t lich_audio_tone(double freq, double seconds, int64_t wave, double decay) {
    if (!audio_init() || nsounds >= 1024) return 0;
    int64_t frames = (int64_t)(seconds * RATE); float* out = (float*)malloc((size_t)frames * sizeof(float));
    uint32_t seed = 12345; double ph = 0;
    for (int64_t i = 0; i < frames; i++) {
        double t = (double)i / RATE, env = decay > 0 ? exp(-t * decay) : 1.0, x;
        ph += freq / RATE; ph -= floor(ph);
        switch (wave) { case 1: x = ph < 0.5 ? 0.5 : -0.5; break; case 2: x = ph * 2 - 1; break;
            case 3: seed = seed * 1664525u + 1013904223u; x = ((seed >> 9) / 4194304.0) - 1; break;
            default: x = sin(ph * 6.283185307179586); }
        if (i < 64) env *= i / 64.0;
        out[i] = (float)(x * env * 0.6);
    }
    EnterCriticalSection(&lock);
    sounds[nsounds] = (sound_t){ out, frames, 1, RATE };
    int64_t id = nsounds++;
    LeaveCriticalSection(&lock);
    return id;
}
#else /* Linux, macOS, Android, Web: mezclador de raylib */
#include <raylib.h>
static Sound snds_[512]; static int nsnd_ = 1; static float master_ = 1;
static void ensure_audio(void) { if (!IsAudioDeviceReady()) InitAudioDevice(); }
int64_t lich_audio_load(lich_str p) { ensure_audio(); if (nsnd_ >= 512) return 0; Sound s = LoadSound(lich_str_cstr(p)); if (!s.frameCount) return 0; snds_[nsnd_] = s; return nsnd_++; }
int64_t lich_audio_play(int64_t s, double v, double pan, double pitch, bool loop) {
    if (s <= 0 || s >= nsnd_) return 0; (void)loop;
    SetSoundVolume(snds_[s], (float)(v * master_)); SetSoundPitch(snds_[s], (float)(pitch > 0 ? pitch : 1)); SetSoundPan(snds_[s], (float)(0.5 - pan / 2));
    PlaySound(snds_[s]); return s;
}
void lich_audio_stop(int64_t v) { if (v > 0 && v < nsnd_) StopSound(snds_[v]); }
void lich_audio_stop_all(void) { for (int i = 1; i < nsnd_; i++) StopSound(snds_[i]); }
void lich_audio_set_volume(int64_t v, double x) { if (v > 0 && v < nsnd_) SetSoundVolume(snds_[v], (float)(x * master_)); }
bool lich_audio_playing(int64_t v) { return v > 0 && v < nsnd_ && IsSoundPlaying(snds_[v]); }
void lich_audio_master(double v) { master_ = (float)v; SetMasterVolume((float)v); }
double lich_audio_length(int64_t s) { return s > 0 && s < nsnd_ ? (double)snds_[s].frameCount / snds_[s].stream.sampleRate : 0; }
int64_t lich_audio_tone(double freq, double seconds, int64_t wave, double decay) {
    ensure_audio(); if (nsnd_ >= 512) return 0;
    int rate = 44100; unsigned int frames = (unsigned int)(seconds * rate);
    short* data = (short*)malloc(frames * sizeof(short)); double ph = 0; unsigned int seed = 12345;
    for (unsigned int i = 0; i < frames; i++) {
        double t = (double)i / rate, env = decay > 0 ? exp(-t * decay) : 1, x;
        ph += freq / rate; ph -= floor(ph);
        switch (wave) { case 1: x = ph < 0.5 ? 0.5 : -0.5; break; case 2: x = ph * 2 - 1; break;
            case 3: seed = seed * 1664525u + 1013904223u; x = ((seed >> 9) / 4194304.0) - 1; break; default: x = sin(ph * 6.283185307179586); }
        if (i < 64) env *= i / 64.0;
        data[i] = (short)(x * env * 0.6 * 32767);
    }
    Wave w = { frames, (unsigned int)rate, 16, 1, data };
    snds_[nsnd_] = LoadSoundFromWave(w); free(data); return nsnd_++;
}

/* ---- lo nuevo de la Fase 6 con raylib: grupos, fundidos, streaming (Music), posición ---- */
#define NGROUPS_RL 16
static float gvol_[NGROUPS_RL] = {1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1};
static int sgroup_[512]; static float svol_[512], sfade_t_[512], sfade_r_[512]; static int sfade_stop_[512];
static Music mus_[64]; static int nmus_ = 1, mloop_[64], mgroup_[64], mplaying_[64];
static float mvol_[64], mfade_t_[64], mfade_r_[64], mloop_start_[64]; static int mfade_stop_[64];
static float lis_x_, lis_y_, ref_ = 120, max_ = 900;
#define MUS_BASE 100000
static float att_(double x, double y, float* pan) {
    float dx = (float)x - lis_x_, dy = (float)y - lis_y_, d = sqrtf(dx * dx + dy * dy);
    float a = d <= ref_ ? 1 : (d >= max_ ? 0 : 1 - (d - ref_) / (max_ - ref_));
    *pan = dx / (max_ * 0.5f); if (*pan < -1) *pan = -1; if (*pan > 1) *pan = 1;
    return a * a;
}
int64_t lich_audio_play2(int64_t snd, double vol, double pan, double pitch, bool loop, int64_t group, bool positional, double x, double y, double fade_in) {
    if (snd <= 0 || snd >= nsnd_) return 0; (void)loop;
    float p = (float)pan, a = 1;
    if (positional) a = att_(x, y, &p);
    sgroup_[snd] = group >= 0 && group < NGROUPS_RL ? (int)group : 0;
    svol_[snd] = (float)vol * a;
    float v0 = fade_in > 0 ? 0 : svol_[snd];
    if (fade_in > 0) { sfade_t_[snd] = svol_[snd]; sfade_r_[snd] = (float)(svol_[snd] / fade_in); sfade_stop_[snd] = 0; svol_[snd] = 0; }
    SetSoundVolume(snds_[snd], v0 * gvol_[sgroup_[snd]] * master_); SetSoundPitch(snds_[snd], (float)(pitch > 0 ? pitch : 1));
    SetSoundPan(snds_[snd], 0.5f - p / 2); PlaySound(snds_[snd]); return snd;
}
bool lich_audio_replace(int64_t id, lich_str path) {
    if (id <= 0 || id >= nsnd_) return false;
    Sound s = LoadSound(lich_str_cstr(path)); if (!s.frameCount) return false;
    StopSound(snds_[id]); UnloadSound(snds_[id]); snds_[id] = s; return true;
}
int64_t lich_audio_stream_open(lich_str path, bool loop, double loop_start) {
    ensure_audio(); if (nmus_ >= 64) return 0;
    Music m = LoadMusicStream(lich_str_cstr(path)); if (!m.frameCount) return 0;
    m.looping = false; mus_[nmus_] = m; mloop_[nmus_] = loop; mloop_start_[nmus_] = (float)loop_start; return nmus_++;
}
int64_t lich_audio_stream_play(int64_t sid, double vol, int64_t group, double fade_in) {
    if (sid <= 0 || sid >= nmus_) return 0;
    mgroup_[sid] = group >= 0 && group < NGROUPS_RL ? (int)group : 0;
    if (fade_in > 0) { mvol_[sid] = 0; mfade_t_[sid] = (float)vol; mfade_r_[sid] = (float)(vol / fade_in); mfade_stop_[sid] = 0; }
    else { mvol_[sid] = (float)vol; mfade_r_[sid] = 0; }
    SeekMusicStream(mus_[sid], 0); PlayMusicStream(mus_[sid]); mplaying_[sid] = 1;
    SetMusicVolume(mus_[sid], mvol_[sid] * gvol_[mgroup_[sid]] * master_);
    return MUS_BASE + sid;
}
double lich_audio_stream_length(int64_t sid) { return sid > 0 && sid < nmus_ ? GetMusicTimeLength(mus_[sid]) : 0; }
void lich_audio_fade(int64_t voice, double target, double secs, bool stop) {
    if (voice >= MUS_BASE) { int k = (int)(voice - MUS_BASE); if (k <= 0 || k >= nmus_) return;
        if (secs <= 0) { mvol_[k] = (float)target; mfade_r_[k] = 0; if (stop) { StopMusicStream(mus_[k]); mplaying_[k] = 0; } }
        else { mfade_t_[k] = (float)target; mfade_r_[k] = (float)((target - mvol_[k]) / secs); mfade_stop_[k] = stop; if (mfade_r_[k] == 0) mfade_r_[k] = 1e-6f; }
        return; }
    if (voice <= 0 || voice >= nsnd_) return;
    if (secs <= 0) { svol_[voice] = (float)target; sfade_r_[voice] = 0; if (stop) StopSound(snds_[voice]); }
    else { sfade_t_[voice] = (float)target; sfade_r_[voice] = (float)((target - svol_[voice]) / secs); sfade_stop_[voice] = stop; if (sfade_r_[voice] == 0) sfade_r_[voice] = 1e-6f; }
}
void lich_audio_set_pitch(int64_t voice, double pitch) {
    if (voice >= MUS_BASE) { int k = (int)(voice - MUS_BASE); if (k > 0 && k < nmus_) SetMusicPitch(mus_[k], (float)pitch); return; }
    if (voice > 0 && voice < nsnd_) SetSoundPitch(snds_[voice], (float)pitch);
}
void lich_audio_set_pos(int64_t voice, double x, double y) {
    if (voice <= 0 || voice >= nsnd_) return; float p; float a = att_(x, y, &p);
    SetSoundPan(snds_[voice], 0.5f - p / 2); SetSoundVolume(snds_[voice], svol_[voice] * a * gvol_[sgroup_[voice]] * master_);
}
void lich_audio_group_volume(int64_t g, double v) { if (g >= 0 && g < NGROUPS_RL) gvol_[g] = (float)(v < 0 ? 0 : v); }
double lich_audio_get_group_volume(int64_t g) { return g >= 0 && g < NGROUPS_RL ? gvol_[g] : 0; }
void lich_audio_listener(double x, double y) { lis_x_ = (float)x; lis_y_ = (float)y; }
void lich_audio_falloff(double ref, double maxd) { ref_ = (float)(ref > 0 ? ref : 1); max_ = (float)(maxd > ref ? maxd : ref + 1); }
double lich_audio_voice_time(int64_t voice) {
    if (voice >= MUS_BASE) { int k = (int)(voice - MUS_BASE); return k > 0 && k < nmus_ ? GetMusicTimePlayed(mus_[k]) : 0; }
    return 0;
}
/* Cada fotograma (lo llama el bucle de game): alimenta la música y hace los fundidos. */
void lich_audio_update(void) {
    float dt = GetFrameTime();
    for (int k = 1; k < nmus_; k++) {
        if (!mplaying_[k]) continue;
        UpdateMusicStream(mus_[k]);
        if (mfade_r_[k] != 0) {
            mvol_[k] += mfade_r_[k] * dt;
            if ((mfade_r_[k] > 0 && mvol_[k] >= mfade_t_[k]) || (mfade_r_[k] < 0 && mvol_[k] <= mfade_t_[k])) {
                mvol_[k] = mfade_t_[k]; mfade_r_[k] = 0; if (mfade_stop_[k]) { StopMusicStream(mus_[k]); mplaying_[k] = 0; continue; } }
        }
        SetMusicVolume(mus_[k], mvol_[k] * gvol_[mgroup_[k]] * master_);
        if (!IsMusicStreamPlaying(mus_[k])) {
            if (mloop_[k]) { SeekMusicStream(mus_[k], mloop_start_[k]); PlayMusicStream(mus_[k]); }
            else mplaying_[k] = 0;
        }
    }
    for (int k = 1; k < nsnd_; k++) if (sfade_r_[k] != 0) {
        svol_[k] += sfade_r_[k] * dt;
        if ((sfade_r_[k] > 0 && svol_[k] >= sfade_t_[k]) || (sfade_r_[k] < 0 && svol_[k] <= sfade_t_[k])) {
            svol_[k] = sfade_t_[k]; sfade_r_[k] = 0; if (sfade_stop_[k]) StopSound(snds_[k]); }
        SetSoundVolume(snds_[k], svol_[k] * gvol_[sgroup_[k]] * master_);
    }
}
#endif