/* lich_python.c — Python incrustado en programas Lich (módulo std/python.lich).
 * Carga el intérprete de Python que haya en el equipo al ejecutar (no al compilar):
 * LICH_PYTHON_DLL, o python3*.dll / libpython3.*.dll / libpython3.*.so del PATH. */
#include "lich_rt.h"
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
  #define WIN32_LEAN_AND_MEAN
  #include <windows.h>
  #define LOADLIB(n) ((void*)LoadLibraryA(n))
  #define SYM(l, n) ((void*)GetProcAddress((HMODULE)(l), n))
#else
  #include <dlfcn.h>
  #define LOADLIB(n) dlopen(n, RTLD_NOW | RTLD_GLOBAL)
  #define SYM(l, n) dlsym(l, n)
#endif

typedef void PyObject;
static void (*p_init)(int);
static int (*p_simple)(const char*);
static PyObject* (*p_add_module)(const char*);
static PyObject* (*p_get_dict)(PyObject*);
static PyObject* (*p_run_string)(const char*, int, PyObject*, PyObject*);
static PyObject* (*p_str)(PyObject*);
static const char* (*p_utf8)(PyObject*);
static void (*p_decref)(PyObject*);
static PyObject* (*p_err_occurred)(void);
static void (*p_err_fetch)(PyObject**, PyObject**, PyObject**);
static void (*p_err_clear)(void);
static const char* (*p_version)(void);

static void* g_py; static int g_state = -1; static char g_err[1024];
static PyObject* g_globals;

static int py_load(void) {
    if (g_state >= 0) return g_state;
    g_state = 0;
    const char* env = getenv("LICH_PYTHON_DLL");
    if (env && *env) g_py = LOADLIB(env);
    char name[64];
    for (int minor = 15; !g_py && minor >= 8; minor--) {
#ifdef _WIN32
        snprintf(name, sizeof name, "python3%d.dll", minor); g_py = LOADLIB(name);
        if (!g_py) { snprintf(name, sizeof name, "libpython3.%d.dll", minor); g_py = LOADLIB(name); }
#elif defined(__APPLE__)
        snprintf(name, sizeof name, "libpython3.%d.dylib", minor); g_py = LOADLIB(name);
#else
        snprintf(name, sizeof name, "libpython3.%d.so.1.0", minor); g_py = LOADLIB(name);
        if (!g_py) { snprintf(name, sizeof name, "libpython3.%d.so", minor); g_py = LOADLIB(name); }
#endif
    }
    if (!g_py) {
        snprintf(g_err, sizeof g_err, "no se encontró Python en este equipo (instálalo y añádelo al PATH, o indica la DLL con LICH_PYTHON_DLL)");
        return 0;
    }
    p_init = SYM(g_py, "Py_InitializeEx"); p_simple = SYM(g_py, "PyRun_SimpleString");
    p_add_module = SYM(g_py, "PyImport_AddModule"); p_get_dict = SYM(g_py, "PyModule_GetDict");
    p_run_string = SYM(g_py, "PyRun_String"); p_str = SYM(g_py, "PyObject_Str");
    p_utf8 = SYM(g_py, "PyUnicode_AsUTF8"); p_decref = SYM(g_py, "Py_DecRef");
    p_err_occurred = SYM(g_py, "PyErr_Occurred"); p_err_fetch = SYM(g_py, "PyErr_Fetch");
    p_err_clear = SYM(g_py, "PyErr_Clear"); p_version = SYM(g_py, "Py_GetVersion");
    if (!p_init || !p_simple || !p_run_string || !p_str || !p_utf8 || !p_decref) {
        snprintf(g_err, sizeof g_err, "la biblioteca de Python encontrada no es compatible");
        return 0;
    }
    p_init(0);
    g_globals = p_get_dict(p_add_module("__main__"));
    g_state = 1;
    return 1;
}

static void py_capture_error(void) {
    if (!p_err_occurred || !p_err_occurred()) return;
    PyObject *t = NULL, *v = NULL, *tb = NULL;
    p_err_fetch(&t, &v, &tb);
    const char* msg = "error de Python";
    PyObject* s = v ? p_str(v) : (t ? p_str(t) : NULL);
    if (s) msg = p_utf8(s);
    snprintf(g_err, sizeof g_err, "%s", msg ? msg : "error de Python");
    if (s) p_decref(s);
    if (t) p_decref(t); if (v) p_decref(v); if (tb) p_decref(tb);
}

bool lich_py_available(void) { return py_load() == 1; }
lich_str lich_py_error(void) { return lich_str_from_cstr(g_err); }
lich_str lich_py_version(void) { return py_load() && p_version ? lich_str_from_cstr(p_version()) : LICH_S(""); }

/* ejecuta sentencias (Py_file_input = 257) */
bool lich_py_run(lich_str code) {
    if (!py_load()) return false;
    g_err[0] = 0;
    PyObject* r = p_run_string(lich_str_cstr(code), 257, g_globals, g_globals);
    if (!r) { py_capture_error(); return false; }
    p_decref(r);
    return true;
}

/* evalúa una expresión (Py_eval_input = 258) y devuelve str(resultado) */
lich_str lich_py_eval(lich_str expr) {
    if (!py_load()) return LICH_S("");
    g_err[0] = 0;
    PyObject* r = p_run_string(lich_str_cstr(expr), 258, g_globals, g_globals);
    if (!r) { py_capture_error(); return LICH_S(""); }
    PyObject* s = p_str(r);
    lich_str out = lich_str_from_cstr(s ? p_utf8(s) : "");
    if (s) p_decref(s);
    p_decref(r);
    return out;
}
