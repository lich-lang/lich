"""Envoltorios para usar una biblioteca de Lich (lich build --lib) desde otros lenguajes.

Genera, junto a la .dll/.so y su .h:
    <nombre>.py    Python (ctypes, sin dependencias)
    <Nombre>.cs    C# / .NET (P/Invoke)
    <nombre>.hpp   C++ (funciones con std::string)

Tipos admitidos en las funciones @export: enteros, decimales, bool y str.
Las funciones con otros tipos (listas, structs) se omiten con un aviso en el archivo.
"""
import os

from . import ltypes as T

PY = {"i8": "c_int8", "i16": "c_int16", "i32": "c_int32", "i64": "c_int64", "u8": "c_uint8", "u16": "c_uint16",
      "u32": "c_uint32", "u64": "c_uint64", "f32": "c_float", "f64": "c_double", "bool": "c_bool"}
CS = {"i8": "sbyte", "i16": "short", "i32": "int", "i64": "long", "u8": "byte", "u16": "ushort", "u32": "uint",
      "u64": "ulong", "f32": "float", "f64": "double", "bool": "bool"}
CPP = {"i8": "int8_t", "i16": "int16_t", "i32": "int32_t", "i64": "int64_t", "u8": "uint8_t", "u16": "uint16_t",
       "u32": "uint32_t", "u64": "uint64_t", "f32": "float", "f64": "double", "bool": "bool"}


def _supported(t):
    return T.is_void(t) or T.is_str(t) or (t.kind == "prim" and t.name in PY)


def _fns(comp):
    ok, skipped = [], []
    for fi, _ in comp.exports:
        types = [t for _, t in fi.params] + [fi.ret]
        (ok if all(_supported(t) for t in types) else skipped).append(fi)
    return ok, skipped


def python(comp, name, libfile):
    ok, skipped = _fns(comp)
    L = [f'"""{name} — envoltorio de Python generado por Lich (lich build --lib).',
         "",
         f"    import {name}",
         f"    print({name}.{ok[0].name}(...))" if ok else "",
         '"""',
         "import ctypes",
         "import os",
         "",
         "",
         "class _Str(ctypes.Structure):",
         "    _fields_ = [('ptr', ctypes.c_char_p), ('len', ctypes.c_int64), ('own', ctypes.c_int64)]",
         "",
         "",
         "def _s(v):",
         "    b = str(v).encode('utf-8')",
         "    return _Str(b, len(b), 0)",
         "",
         "",
         "def _r(s):",
         "    return ctypes.string_at(s.ptr, s.len).decode('utf-8') if s.ptr else ''",
         "",
         "",
         f"_lib = ctypes.CDLL(os.path.join(os.path.dirname(os.path.abspath(__file__)), {libfile!r}))",
         ""]
    for fi in skipped:
        L.append(f"# omitida: {fi.name} (usa tipos que este envoltorio aún no convierte)")
    for fi in ok:
        args = ", ".join(n for n, _ in fi.params)
        at = ", ".join("_Str" if T.is_str(t) else f"ctypes.{PY[t.name]}" for _, t in fi.params)
        rt = "None" if T.is_void(fi.ret) else ("_Str" if T.is_str(fi.ret) else f"ctypes.{PY[fi.ret.name]}")
        conv = ", ".join(f"_s({n})" if T.is_str(t) else n for n, t in fi.params)
        L += ["", f"_lib.{fi.cname}.argtypes = [{at}]", f"_lib.{fi.cname}.restype = {rt}", "", "",
              f"def {fi.name}({args}):"]
        doc = getattr(fi.node, "doc", None)
        if doc:
            L.append(f'    """{doc}"""')
        call = f"_lib.{fi.cname}({conv})"
        L.append(f"    return _r({call})" if T.is_str(fi.ret) else f"    return {call}")
    return "\n".join(L) + "\n"


def csharp(comp, name, libfile):
    ok, skipped = _fns(comp)
    cls = "".join(p.capitalize() for p in name.replace("-", "_").split("_")) or "Lich"
    L = [f"// {cls}.cs — envoltorio de C# generado por Lich (lich build --lib).",
         f"// Copia {libfile} junto a tu ejecutable y usa: {cls}.{ok[0].name}(...)" if ok else "",
         "using System;", "using System.Runtime.InteropServices;", "using System.Text;", "",
         f"public static class {cls}", "{",
         "    [StructLayout(LayoutKind.Sequential)]",
         "    struct LichStr { public IntPtr ptr; public long len; public long own; }",
         "    static LichStr S(string v) { var b = Encoding.UTF8.GetBytes(v + \"\\0\"); var h = Marshal.AllocHGlobal(b.Length);"
         " Marshal.Copy(b, 0, h, b.Length); return new LichStr { ptr = h, len = b.Length - 1, own = 0 }; }",
         "    static string R(LichStr s) { if (s.ptr == IntPtr.Zero) return \"\"; var b = new byte[s.len];"
         " Marshal.Copy(s.ptr, b, 0, (int)s.len); return Encoding.UTF8.GetString(b); }",
         f"    const string Lib = \"{libfile}\";"]
    for fi in skipped:
        L.append(f"    // omitida: {fi.name} (tipos no admitidos todavía)")
    for fi in ok:
        def ct(t):
            if T.is_void(t):
                return "void"
            if T.is_str(t):
                return "LichStr"
            return CS[t.name]
        raw = ", ".join(("[MarshalAs(UnmanagedType.U1)] " if t == T.BOOL else "") + f"{ct(t)} {n}" for n, t in fi.params)
        ret_attr = "[return: MarshalAs(UnmanagedType.U1)] " if fi.ret == T.BOOL else ""
        L.append(f"    [DllImport(Lib, CallingConvention = CallingConvention.Cdecl, EntryPoint = \"{fi.cname}\")]")
        L.append(f"    {ret_attr}static extern {ct(fi.ret)} _{fi.name}({raw});")
        pub_ps = ", ".join(f"{'string' if T.is_str(t) else ct(t)} {n}" for n, t in fi.params)
        conv = ", ".join(f"S({n})" if T.is_str(t) else n for n, t in fi.params)
        pub_ret = "string" if T.is_str(fi.ret) else ct(fi.ret)
        body = f"R(_{fi.name}({conv}))" if T.is_str(fi.ret) else f"_{fi.name}({conv})"
        L.append(f"    public static {pub_ret} {fi.name}({pub_ps}) {{ {'' if T.is_void(fi.ret) else 'return '}{body}; }}")
    L.append("}")
    return "\n".join(L) + "\n"


def cpp(comp, name):
    ok, skipped = _fns(comp)
    L = [f"// {name}.hpp — envoltorio de C++ generado por Lich. Enlaza con la biblioteca e incluye este archivo.",
         "#pragma once", "#include <string>", "#include <cstdint>", f'#include "{name}.h"', "", f"namespace {name.replace('-', '_')} {{",
         "inline lich_str lich_s(const std::string& s) { return lich_str{ s.c_str(), (int64_t)s.size(), 0 }; }",
         "inline std::string lich_r(lich_str s) { return s.ptr ? std::string(s.ptr, (size_t)s.len) : std::string(); }"]
    for fi in skipped:
        L.append(f"// omitida: {fi.name}")
    for fi in ok:
        def ct(t):
            return "void" if T.is_void(t) else ("std::string" if T.is_str(t) else CPP[t.name])
        ps = ", ".join(f"{'const std::string&' if T.is_str(t) else ct(t)} {n}" for n, t in fi.params)
        conv = ", ".join(f"lich_s({n})" if T.is_str(t) else n for n, t in fi.params)
        call = f"::{fi.cname}({conv})"
        body = f"lich_r({call})" if T.is_str(fi.ret) else call
        L.append(f"inline {ct(fi.ret)} {fi.name}({ps}) {{ {'' if T.is_void(fi.ret) else 'return '}{body}; }}")
    L.append("}")
    return "\n".join(L) + "\n"


def write_bindings(comp, name, libfile, out_dir):
    if not comp.exports:
        return []
    cls = "".join(p.capitalize() for p in name.replace("-", "_").split("_")) or "Lich"
    files = [(os.path.join(out_dir, name + ".py"), python(comp, name, libfile)),
             (os.path.join(out_dir, cls + ".cs"), csharp(comp, name, libfile)),
             (os.path.join(out_dir, name + ".hpp"), cpp(comp, name))]
    for p, text in files:
        with open(p, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
    return [p for p, _ in files]
