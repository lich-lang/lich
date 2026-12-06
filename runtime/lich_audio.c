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

#define RATE 44100
#define NBUF 4
#define FRAMES 1024
#define MAXV 48

typedef struct { float* data; int64_t frames; int channels; int rate; } sound_t;
typedef struct { int snd; double pos, step; float vol, pan; int loop, active; int64_t id; } voice_t;

static sound_t sounds[512]; static int nsounds = 1;
static voice_t voices[MAXV]; static int64_t next_voice = 1;
static float master = 1.0f;
static HWAVEOUT wo; static WAVEHDR hdr[NBUF]; static short bufs[NBUF][FRAMES * 2];
static CRITICAL_SECTION lock; static HANDLE ev, th; static volatile int running;

static void mix(short* out) {
    float acc[FRAMES * 2]; memset(acc, 0, sizeof acc);
    EnterCriticalSection(&lock);
    for (int v = 0; v < MAXV; v++) {
        voice_t* vc = &voices[v]; if (!vc->active) continue;
        sound_t* s = &sounds[vc->snd];
        float lg = vc->vol * (vc->pan <= 0 ? 1 : 1 - vc->pan), rg = vc->vol * (vc->pan >= 0 ? 1 : 1 + vc->pan);
        for (int i = 0; i < FRAMES; i++) {
            int64_t p = (int64_t)vc->pos;
            if (p >= s->frames) { if (vc->loop) { vc->pos = 0; p = 0; } else { vc->active = 0; break; } }
            float l, r;
            if (s->channels == 2) { l = s->data[p * 2]; r = s->data[p * 2 + 1]; } else l = r = s->data[p];
            acc[i * 2] += l * lg; acc[i * 2 + 1] += r * rg;
            vc->pos += vc->step;
        }
    }
    float m = master;
    LeaveCriticalSection(&lock);
    for (int i = 0; i < FRAMES * 2; i++) { float x = acc[i] * m; if (x > 1) x = 1; if (x < -1) x = -1; out[i] = (short)(x * 32767); }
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
    if (waveOutOpen(&wo, WAVE_MAPPER, &f, (DWORD_PTR)ev, 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) return 0;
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

/* Carga un WAV PCM. Devuelve un id > 0, o 0 si falla. */
int64_t lich_audio_load(lich_str path) {
    if (!audio_init() || nsounds >= 512) return 0;
    lich_str d = lich_fs_read(path);
    const uint8_t* p = (const uint8_t*)d.ptr;
    if (d.len < 44 || memcmp(p, "RIFF", 4) || memcmp(p + 8, "WAVE", 4)) return 0;
    int ch = 0, rate = 0, bits = 0, fmt = 0; const uint8_t* data = NULL; uint32_t dlen = 0;
    for (int64_t pos = 12; pos + 8 <= d.len;) {
        uint32_t sz = rd32(p + pos + 4);
        if (!memcmp(p + pos, "fmt ", 4)) { fmt = rd16(p + pos + 8); ch = rd16(p + pos + 10); rate = (int)rd32(p + pos + 12); bits = rd16(p + pos + 22); }
        else if (!memcmp(p + pos, "data", 4)) { data = p + pos + 8; dlen = sz; if (pos + 8 + dlen > d.len) dlen = (uint32_t)(d.len - pos - 8); }
        pos += 8 + sz + (sz & 1);
    }
    if (!data || (fmt != 1 && fmt != 3) || ch < 1 || ch > 2) return 0;
    int bps = bits / 8; int64_t frames = dlen / (bps * ch);
    float* out = (float*)malloc((size_t)frames * ch * sizeof(float));
    for (int64_t i = 0; i < frames * ch; i++) {
        const uint8_t* s = data + i * bps;
        if (fmt == 3 && bits == 32) { float f; memcpy(&f, s, 4); out[i] = f; }
        else if (bits == 8) out[i] = (s[0] - 128) / 128.0f;
        else if (bits == 16) out[i] = (short)rd16(s) / 32768.0f;
        else if (bits == 24) out[i] = ((int32_t)((uint32_t)s[0] << 8 | (uint32_t)s[1] << 16 | (uint32_t)s[2] << 24) >> 8) / 8388608.0f;
        else out[i] = 0;
    }
    EnterCriticalSection(&lock);
    sounds[nsounds] = (sound_t){ out, frames, ch, rate };
    int64_t id = nsounds++;
    LeaveCriticalSection(&lock);
    return id;
}

/* Reproduce un sonido. Devuelve el id de la voz (para pararla o cambiarla). */
int64_t lich_audio_play(int64_t snd, double vol, double pan, double pitch, bool loop) {
    if (snd <= 0 || snd >= nsounds || !running) return 0;
    EnterCriticalSection(&lock);
    int slot = -1;
    for (int v = 0; v < MAXV; v++) if (!voices[v].active) { slot = v; break; }
    if (slot < 0) slot = 0;
    voices[slot] = (voice_t){ (int)snd, 0, (double)sounds[snd].rate / RATE * (pitch > 0 ? pitch : 1), (float)vol, (float)pan, loop, 1, next_voice++ };
    int64_t id = voices[slot].id;
    LeaveCriticalSection(&lock);
    return id;
}
static voice_t* find_voice(int64_t id) { for (int v = 0; v < MAXV; v++) if (voices[v].active && voices[v].id == id) return &voices[v]; return NULL; }
void lich_audio_stop(int64_t voice) { if (!running) return; EnterCriticalSection(&lock); voice_t* v = find_voice(voice); if (v) v->active = 0; LeaveCriticalSection(&lock); }
void lich_audio_stop_all(void) { if (!running) return; EnterCriticalSection(&lock); for (int v = 0; v < MAXV; v++) voices[v].active = 0; LeaveCriticalSection(&lock); }
void lich_audio_set_volume(int64_t voice, double vol) { if (!running) return; EnterCriticalSection(&lock); voice_t* v = find_voice(voice); if (v) v->vol = (float)vol; LeaveCriticalSection(&lock); }
bool lich_audio_playing(int64_t voice) { if (!running) return false; EnterCriticalSection(&lock); bool r = find_voice(voice) != NULL; LeaveCriticalSection(&lock); return r; }
void lich_audio_master(double vol) { master = (float)vol; }
double lich_audio_length(int64_t snd) { return snd > 0 && snd < nsounds ? (double)sounds[snd].frames / sounds[snd].rate : 0; }

/* Genera un sonido sintético (efectos rápidos sin archivos): onda 0 seno, 1 cuadrada, 2 sierra, 3 ruido */
int64_t lich_audio_tone(double freq, double seconds, int64_t wave, double decay) {
    if (!audio_init() || nsounds >= 512) return 0;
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
#endif