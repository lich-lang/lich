/* ==========================================================================
 *  lich_gl.c — OpenGL directo para std/gfx (motores propios).
 *  Las figuras 2D de `game` se acumulan en un lote (ver lich_canvas.c) y se
 *  envían a la GPU más tarde. Por eso, antes de cada orden de OpenGL que
 *  dibuja o cambia el estado, hay que vaciar ese lote: si no, lo que dibujaste
 *  con game.rect() saldría encima de lo que dibujes aquí, en otro orden.
 *  Estas funciones hacen exactamente eso y luego llaman a OpenGL.
 *  Sólo se compila si el programa usa `gfx`.
 * ========================================================================== */
#include "lich_rt.h"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <GL/gl.h>
#else
/* prototipos propios: así no hacen falta las cabeceras de desarrollo de OpenGL */
void glBegin(unsigned int); void glEnable(unsigned int); void glDisable(unsigned int); void glClear(unsigned int);
void glMatrixMode(unsigned int); void glLoadIdentity(void); void glLoadMatrixf(const float*); void glMultMatrixf(const float*);
void glPushMatrix(void); void glPopMatrix(void); void glTranslatef(float, float, float); void glRotatef(float, float, float, float);
void glScalef(float, float, float); void glLineWidth(float); void glPointSize(float); void glViewport(int, int, int, int);
#endif

void lich_cv_flush(void);
void lich_cv_nocull(void);
/* Si el motor cambia las matrices por su cuenta, el recorte de game ya no sabe qué se ve:
 * se apaga hasta el siguiente fotograma. */
static void flush_nocull(void) { lich_cv_flush(); lich_cv_nocull(); }

void lich_gl_begin(uint32_t m) { lich_cv_flush(); glBegin(m); }
void lich_gl_enable(uint32_t c) { lich_cv_flush(); glEnable(c); }
void lich_gl_disable(uint32_t c) { lich_cv_flush(); glDisable(c); }
void lich_gl_clear(uint32_t m) { lich_cv_flush(); glClear(m); }
void lich_gl_matrix_mode(uint32_t m) { flush_nocull(); glMatrixMode(m); }
void lich_gl_load_identity(void) { flush_nocull(); glLoadIdentity(); }
void lich_gl_load_matrixf(float* m) { flush_nocull(); glLoadMatrixf(m); }
void lich_gl_mult_matrixf(float* m) { flush_nocull(); glMultMatrixf(m); }
void lich_gl_push_matrix(void) { flush_nocull(); glPushMatrix(); }
void lich_gl_pop_matrix(void) { flush_nocull(); glPopMatrix(); }
void lich_gl_translatef(float x, float y, float z) { flush_nocull(); glTranslatef(x, y, z); }
void lich_gl_rotatef(float a, float x, float y, float z) { flush_nocull(); glRotatef(a, x, y, z); }
void lich_gl_scalef(float x, float y, float z) { flush_nocull(); glScalef(x, y, z); }
void lich_gl_line_width(float w) { lich_cv_flush(); glLineWidth(w); }
void lich_gl_point_size(float s) { lich_cv_flush(); glPointSize(s); }
void lich_gl_viewport(int32_t x, int32_t y, int32_t w, int32_t h) { flush_nocull(); glViewport(x, y, w, h); }
