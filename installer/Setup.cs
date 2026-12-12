// LichSetup.exe — instalador de Lich para Windows (x64 y ARM64), por usuario, sin administrador.
//
//   LichSetup.exe                               asistente
//   LichSetup.exe /S [/arch=auto|x64|arm64] [/type=full|minimal] [/dir=RUTA] [/noprepare] [/nopath] [/nodefault] [/novscode]
//                                                [/noshortcuts] [/noassoc] [/noregister]   (instalación aislada, p. ej. pruebas)
//                                                instalación silenciosa
//   LichSetup.exe /uninstall /version=X [/root=RUTA] [/S]   desinstala una versión (las demás se conservan)
//   LichSetup.exe /shot <carpeta>               capturas de cada página (pruebas)
//
// Compilado con /define:PRESET_X64 o /define:PRESET_ARM64 se convierte en la edición
// de esa arquitectura (la elección viene hecha).
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Text;
using System.IO;
using System.IO.Compression;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Threading;
using System.Windows.Forms;
using Microsoft.Win32;

[assembly: AssemblyTitle("Instalador de Lich")]
[assembly: AssemblyProduct("Lich")]
[assembly: AssemblyCompany("Lich")]
[assembly: AssemblyVersion("0.2.0.0")]

static class Theme
{
    public static Color Bg = Color.FromArgb(14, 14, 16);
    public static Color Side = Color.FromArgb(19, 19, 22);
    public static Color Panel = Color.FromArgb(24, 24, 28);
    public static Color Field = Color.FromArgb(31, 31, 36);
    public static Color Border = Color.FromArgb(46, 46, 54);
    public static Color Text = Color.FromArgb(230, 230, 234);
    public static Color Muted = Color.FromArgb(140, 140, 150);
    public static Color Faint = Color.FromArgb(92, 92, 102);
    public static Color Silver = Color.FromArgb(200, 202, 208);
    public static Color Accent = Color.FromArgb(92, 66, 206);
    public static Color AccentHi = Color.FromArgb(114, 88, 228);
    public static Color Good = Color.FromArgb(111, 175, 139);
    public static Color Warn = Color.FromArgb(201, 162, 39);
    public static Color Bad = Color.FromArgb(180, 67, 79);
    public static Font Title = new Font("Georgia", 21f);
    public static Font Sub = new Font("Georgia", 12f, FontStyle.Italic);
    public static Font Body = new Font("Segoe UI", 10.5f);
    public static Font Small = new Font("Segoe UI", 9f);
    public static Font Bold = new Font("Segoe UI Semibold", 10.5f);
    public static Font Caps = new Font("Segoe UI Semibold", 8.25f);

    public static GraphicsPath Round(RectangleF r, float rad)
    {
        var p = new GraphicsPath(); float d = rad * 2;
        if (d > r.Height) d = r.Height; if (d > r.Width) d = r.Width;
        p.AddArc(r.X, r.Y, d, d, 180, 90); p.AddArc(r.Right - d, r.Y, d, d, 270, 90);
        p.AddArc(r.Right - d, r.Bottom - d, d, d, 0, 90); p.AddArc(r.X, r.Bottom - d, d, d, 90, 90);
        p.CloseFigure(); return p;
    }
}

// ---------------------------------------------------------------- controles
class FlatButton : Control
{
    public bool Primary; bool hover, down;
    public FlatButton(string text, bool primary)
    {
        Text = text; Primary = primary; Size = new Size(132, 38); Cursor = Cursors.Hand; Font = Theme.Bold;
        SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.UserPaint | ControlStyles.SupportsTransparentBackColor, true);
        BackColor = Color.Transparent;
    }
    protected override void OnMouseEnter(EventArgs e) { hover = true; Invalidate(); base.OnMouseEnter(e); }
    protected override void OnMouseLeave(EventArgs e) { hover = false; down = false; Invalidate(); base.OnMouseLeave(e); }
    protected override void OnMouseDown(MouseEventArgs e) { down = true; Invalidate(); base.OnMouseDown(e); }
    protected override void OnMouseUp(MouseEventArgs e) { down = false; Invalidate(); base.OnMouseUp(e); }
    protected override void OnEnabledChanged(EventArgs e) { Invalidate(); base.OnEnabledChanged(e); }
    protected override void OnPaint(PaintEventArgs e)
    {
        var g = e.Graphics; g.SmoothingMode = SmoothingMode.AntiAlias;
        var r = new RectangleF(0.5f, 0.5f, Width - 1.5f, Height - 1.5f);
        using (var path = Theme.Round(r, 5))
        {
            if (Primary)
            {
                Color f = !Enabled ? Theme.Field : (down ? Color.FromArgb(72, 50, 170) : (hover ? Theme.AccentHi : Theme.Accent));
                using (var b = new SolidBrush(f)) g.FillPath(b, path);
            }
            else
            {
                using (var b = new SolidBrush(hover ? Theme.Field : Theme.Bg)) g.FillPath(b, path);
                using (var pen = new Pen(hover ? Theme.Faint : Theme.Border)) g.DrawPath(pen, path);
            }
        }
        TextRenderer.DrawText(g, Text, Font, new Rectangle(0, 0, Width, Height), Enabled ? (Primary ? Color.White : Theme.Text) : Theme.Faint,
            TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter);
    }
}

class Check : Control
{
    public bool Checked; public string Desc; public bool Radio;
    public event EventHandler Changed;
    public Check(string text, string desc, bool on, bool radio = false)
    {
        Text = text; Desc = desc ?? ""; Checked = on; Radio = radio; Cursor = Cursors.Hand;
        Size = new Size(560, Desc.Length > 0 ? 44 : 26);
        SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.UserPaint | ControlStyles.SupportsTransparentBackColor, true);
        BackColor = Color.Transparent;
    }
    protected override void OnClick(EventArgs e)
    {
        if (Radio) { if (Checked) return; Checked = true; } else Checked = !Checked;
        Invalidate(); if (Changed != null) Changed(this, e); base.OnClick(e);
    }
    protected override void OnPaint(PaintEventArgs e)
    {
        var g = e.Graphics; g.SmoothingMode = SmoothingMode.AntiAlias;
        var box = new RectangleF(1, 3, 17, 17);
        if (Radio)
        {
            using (var pen = new Pen(Checked ? Theme.Silver : Theme.Faint, 1.4f)) g.DrawEllipse(pen, box);
            if (Checked) using (var b = new SolidBrush(Theme.Accent)) g.FillEllipse(b, 5, 7, 9, 9);
        }
        else
        {
            using (var path = Theme.Round(box, 3))
            {
                using (var b = new SolidBrush(Checked ? Theme.Accent : Theme.Field)) g.FillPath(b, path);
                using (var pen = new Pen(Checked ? Theme.AccentHi : Theme.Faint)) g.DrawPath(pen, path);
            }
            if (Checked) using (var pen = new Pen(Color.White, 2f)) g.DrawLines(pen, new[] { new PointF(5, 11.5f), new PointF(8.5f, 15), new PointF(14.5f, 7.5f) });
        }
        TextRenderer.DrawText(g, Text, Theme.Bold, new Point(28, 2), Theme.Text);
        if (Desc.Length > 0) TextRenderer.DrawText(g, Desc, Theme.Small, new Point(28, 23), Theme.Muted);
    }
}

class Line : Control
{
    public float Value;
    public Line() { Size = new Size(560, 4); SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.UserPaint, true); }
    protected override void OnPaint(PaintEventArgs e)
    {
        e.Graphics.Clear(Theme.Field);
        using (var b = new SolidBrush(Theme.Accent)) e.Graphics.FillRectangle(b, 0, 0, Width * Math.Min(1, Value), Height);
    }
}

// ---------------------------------------------------------------- sistema
static class Sys
{
    [DllImport("kernel32.dll")] static extern bool IsWow64Process2(IntPtr p, out ushort proc, out ushort native);
    [DllImport("kernel32.dll")] static extern IntPtr GetCurrentProcess();
    public static string HostArch()
    {
        try { ushort a, n; if (IsWow64Process2(GetCurrentProcess(), out a, out n)) return n == 0xAA64 ? "arm64" : "x64"; } catch { }
        var e = Environment.GetEnvironmentVariable("PROCESSOR_ARCHITEW6432") ?? Environment.GetEnvironmentVariable("PROCESSOR_ARCHITECTURE") ?? "";
        return e.ToUpper() == "ARM64" ? "arm64" : "x64";
    }
    public static string OnPath(string exe)
    {
        foreach (var d in (Environment.GetEnvironmentVariable("PATH") ?? "").Split(';'))
            try
            {
                var p = Path.Combine(d.Trim(), exe);
                // los alias de la Microsoft Store sólo valen para winget (python.exe de ahí abre la tienda)
                if (File.Exists(p) && (exe == "winget.exe" || p.IndexOf("WindowsApps", StringComparison.OrdinalIgnoreCase) < 0)) return p;
            }
            catch { }
        if (exe == "winget.exe")
        {
            var w = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), @"Microsoft\WindowsApps\winget.exe");
            if (File.Exists(w)) return w;
        }
        return null;
    }
    public static string Run(string exe, string args)
    {
        try
        {
            var psi = new ProcessStartInfo(exe, args) { UseShellExecute = false, RedirectStandardOutput = true, RedirectStandardError = true, CreateNoWindow = true };
            using (var p = Process.Start(psi)) { string o = p.StandardOutput.ReadToEnd() + p.StandardError.ReadToEnd(); p.WaitForExit(8000); return o.Trim().Split('\n')[0].Trim(); }
        }
        catch { return null; }
    }
    public static string Python()
    {
        foreach (var cand in new[] { "py.exe|-3 --version", "python.exe|--version" })
        {
            var parts = cand.Split('|'); var p = OnPath(parts[0]);
            if (p != null) { var v = Run(p, parts[1]); if (v != null && v.StartsWith("Python 3")) return v; }
        }
        return null;
    }
    public static string Compiler(string arch, out string extraPath)
    {
        extraPath = null;
        if (OnPath("zig.exe") != null) return "Zig (x64 y ARM64)";
        if (arch == "arm64" && OnPath("aarch64-w64-mingw32-clang.exe") != null) return "LLVM-MinGW (ARM64)";
        foreach (var n in new[] { "gcc.exe", "clang.exe", "tcc.exe" })
        {
            var p = OnPath(n);
            if (p != null) { var m = Run(p, "-dumpmachine") ?? ""; return Path.GetFileNameWithoutExtension(n) + (m.StartsWith("aarch64") ? " (ARM64)" : " (x64)"); }
        }
        foreach (var dir in new[] { @"C:\msys64\ucrt64\bin", @"C:\msys64\clangarm64\bin", @"C:\msys64\mingw64\bin", @"C:\Program Files\LLVM\bin" })
            if (File.Exists(Path.Combine(dir, "gcc.exe")) || File.Exists(Path.Combine(dir, "clang.exe"))) { extraPath = dir; return null; }
        return null;
    }
}

// ---------------------------------------------------------------- instalación
// Disposición (varias versiones conviven sin chocar):
//   <Dir>\bin\lich.exe                               lanzador común (elige la versión)
//   <Dir>\versions\<versión>\                          cada versión completa
class Installer
{
    public string Dir, Version, Arch = "x64", Type = "full", ExtraPath;
    public bool AddPath = true, VsCode = true, Shortcuts = true, Assoc = true, Prepare = true, MakeDefault = true, Register = true, GetZig, GetPython;
    public Action<float, string> Report = delegate { };
    const string UninstPrefix = @"Software\Microsoft\Windows\CurrentVersion\Uninstall\Lich";
    static readonly string[] Parts = { "compiler", "runtime", "std", "docs", "examples", "editors", "assets", "tools", "bin" };

    public string Slug { get { return SlugOf(Version); } }
    public string VersionDir { get { return Path.Combine(Dir, "versions", Slug); } }

    public static string SlugOf(string v)
    {
        var m = System.Text.RegularExpressions.Regex.Match((v ?? "").Trim(), @"^(\d+\.\d+\.\d+)\s+([A-Za-z-]+)\.(\d+)$");
        if (!m.Success) return (v ?? "").Trim().Replace(' ', '-').ToLower();
        return m.Groups[1].Value + "-" + m.Groups[2].Value.ToLower() + (m.Groups[3].Value != "0" ? "." + m.Groups[3].Value : "");
    }

    [DllImport("user32.dll", CharSet = CharSet.Auto)]
    static extern IntPtr SendMessageTimeout(IntPtr h, uint msg, UIntPtr w, string l, uint flags, uint timeout, out UIntPtr res);
    public static void BroadcastEnv() { UIntPtr r; SendMessageTimeout((IntPtr)0xffff, 0x1A, UIntPtr.Zero, "Environment", 2, 3000, out r); }
    public static string UserPath() { using (var k = Registry.CurrentUser.OpenSubKey("Environment")) return (k.GetValue("Path", "", RegistryValueOptions.DoNotExpandEnvironmentNames) as string) ?? ""; }
    public static void SetUserPath(string v) { using (var k = Registry.CurrentUser.CreateSubKey("Environment")) k.SetValue("Path", v, RegistryValueKind.ExpandString); }
    static bool PathHas(string path, string dir) { foreach (var p in path.Split(';')) if (string.Equals(p.Trim().TrimEnd('\\'), dir.TrimEnd('\\'), StringComparison.OrdinalIgnoreCase)) return true; return false; }
    static string PathAdd(string path, string dir) { if (PathHas(path, dir)) return path; return path.Length == 0 || path.EndsWith(";") ? path + dir : path + ";" + dir; }
    static string PathRemove(string path, string dir)
    {
        var keep = new List<string>();
        foreach (var p in path.Split(';')) if (p.Trim().Length > 0 && !string.Equals(p.Trim().TrimEnd('\\'), dir.TrimEnd('\\'), StringComparison.OrdinalIgnoreCase)) keep.Add(p);
        return string.Join(";", keep.ToArray());
    }
    static void Shortcut(string lnk, string target, string args, string icon, string desc)
    {
        System.Type t = System.Type.GetTypeFromProgID("WScript.Shell"); dynamic sh = Activator.CreateInstance(t);
        dynamic s = sh.CreateShortcut(lnk); s.TargetPath = target; s.Arguments = args; s.Description = desc;
        if (icon != null) s.IconLocation = icon; s.WorkingDirectory = Environment.GetFolderPath(Environment.SpecialFolder.UserProfile); s.Save();
    }
    static string StartMenu() { return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Programs), "Lich"); }
    static string VsExt() { return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), ".vscode", "extensions"); }
    static string LichHome() { return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), ".lich"); }
    public static string DefaultDir() { return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "Programs", "Lich"); }

    static void WriteConfig(string key, string value)
    {
        var dir = LichHome(); Directory.CreateDirectory(dir);
        var path = Path.Combine(dir, "config.toml");
        var lines = new List<string>();
        if (File.Exists(path)) foreach (var l in File.ReadAllLines(path)) if (!l.TrimStart().StartsWith(key + " ") && !l.TrimStart().StartsWith(key + "=")) lines.Add(l);
        if (lines.Count == 0) lines.Add("# Configuración global de Lich (lich config)");
        if (value != null) lines.Add(key + " = \"" + value + "\"");
        File.WriteAllLines(path, lines.ToArray());
    }
    static string ReadConfig(string key)
    {
        var path = Path.Combine(LichHome(), "config.toml");
        if (!File.Exists(path)) return null;
        foreach (var l in File.ReadAllLines(path))
        {
            var m = System.Text.RegularExpressions.Regex.Match(l, "^\\s*" + key + "\\s*=\\s*\"?([^\"#]+)\"?");
            if (m.Success) return m.Groups[1].Value.Trim();
        }
        return null;
    }

    /// Versiones ya instaladas en esta carpeta (incluida una 0.1 con la disposición antigua).
    public static List<string> Installed(string dir)
    {
        var list = new List<string>();
        var vd = Path.Combine(dir, "versions");
        if (Directory.Exists(vd)) foreach (var d in Directory.GetDirectories(vd)) if (File.Exists(Path.Combine(d, "VERSION"))) list.Add(Path.GetFileName(d));
        if (File.Exists(Path.Combine(dir, "compiler", "lich.py")) && File.Exists(Path.Combine(dir, "VERSION")))
            list.Add(SlugOf(File.ReadAllText(Path.Combine(dir, "VERSION"))) + " (formato antiguo)");
        return list;
    }

    /// Lich 0.1 se instalaba directamente en <Dir>: lo movemos a <Dir>\versions\<versión> para que siga funcionando.
    void MigrateOldLayout()
    {
        if (!File.Exists(Path.Combine(Dir, "compiler", "lich.py")) || !File.Exists(Path.Combine(Dir, "VERSION"))) return;
        string old = SlugOf(File.ReadAllText(Path.Combine(Dir, "VERSION")));
        string dest = Path.Combine(Dir, "versions", old);
        Report(0.03f, "Conservando Lich " + old + " en versions\\" + old);
        Directory.CreateDirectory(dest);
        foreach (var sub in Parts)
        {
            var p = Path.Combine(Dir, sub);
            if (sub == "bin") continue;
            if (Directory.Exists(p)) try { if (Directory.Exists(Path.Combine(dest, sub))) Directory.Delete(Path.Combine(dest, sub), true); Directory.Move(p, Path.Combine(dest, sub)); } catch { }
        }
        foreach (var f in Directory.GetFiles(Dir))
        {
            var n = Path.GetFileName(f);
            if (n.Equals("uninstall.exe", StringComparison.OrdinalIgnoreCase)) { try { File.Delete(f); } catch { } continue; }
            try { File.Copy(f, Path.Combine(dest, n), true); File.Delete(f); } catch { }
        }
        if (Register) try { Registry.CurrentUser.DeleteSubKeyTree(UninstPrefix, false); } catch { }
        if (Register) RegisterUninstall(old, File.ReadAllText(Path.Combine(dest, "VERSION")).Trim(), dest);
    }

    void RegisterUninstall(string slug, string display, string vdir)
    {
        string un = Path.Combine(vdir, "uninstall.exe");
        try { File.Copy(Assembly.GetExecutingAssembly().Location, un, true); } catch { }
        using (var k = Registry.CurrentUser.CreateSubKey(UninstPrefix + "-" + slug))
        {
            k.SetValue("DisplayName", "Lich " + display + " (" + Arch + ")"); k.SetValue("DisplayVersion", display); k.SetValue("Publisher", "Lich");
            k.SetValue("DisplayIcon", Path.Combine(Dir, "bin", "lich.ico")); k.SetValue("InstallLocation", vdir);
            k.SetValue("UninstallString", "\"" + un + "\" /uninstall /version=" + slug + " \"/root=" + Dir + "\"");
            k.SetValue("NoModify", 1); k.SetValue("NoRepair", 1); k.SetValue("EstimatedSize", (int)(DirSize(vdir) / 1024));
        }
    }

    public void Install()
    {
        Report(0.02f, "Preparando " + Dir);
        Directory.CreateDirectory(Dir);
        MigrateOldLayout();
        string vdir = VersionDir;
        if (Directory.Exists(vdir)) { Report(0.04f, "Reinstalando Lich " + Version); try { Directory.Delete(vdir, true); } catch { } }
        Directory.CreateDirectory(vdir);
        bool minimal = Type == "minimal";
        string bin = Path.Combine(Dir, "bin");
        Directory.CreateDirectory(bin);
        using (var s = Assembly.GetExecutingAssembly().GetManifestResourceStream("payload.zip"))
        using (var zip = new ZipArchive(s, ZipArchiveMode.Read))
        {
            int n = zip.Entries.Count, i = 0;
            foreach (var e in zip.Entries)
            {
                i++;
                string name = e.FullName.Replace('/', '\\');
                string top = name.Split('\\')[0];
                if (minimal && (top == "examples" || top == "tools")) continue;
                string dest = Path.Combine(vdir, name);
                if (name.EndsWith("\\")) { Directory.CreateDirectory(dest); continue; }
                Directory.CreateDirectory(Path.GetDirectoryName(dest));
                e.ExtractToFile(dest, true);
                if (i % 10 == 0 || i == n) Report(0.05f + 0.55f * i / n, "Copiando " + name);
            }
        }
        // lanzadores comunes: el más nuevo sirve para todas las versiones
        Report(0.62f, "Instalando el lanzador lich");
        // versiones antiguas instalaban un editor propio: ya no forma parte de Lich
        try { var oldIde = Path.Combine(bin, "LichStudio.exe"); if (File.Exists(oldIde)) File.Delete(oldIde); } catch { }
        foreach (var f in new[] { "lich.exe" })
        {
            string src = Path.Combine(vdir, "bin", f), dst = Path.Combine(bin, f);
            // el lanzador está escrito en Lich: en ARM64 se usa su compilación nativa si existe
            if (f == "lich.exe" && Arch == "arm64" && File.Exists(Path.Combine(vdir, "bin", "lich-arm64.exe"))) src = Path.Combine(vdir, "bin", "lich-arm64.exe");
            if (!File.Exists(src)) continue;
            bool newer = !File.Exists(dst) || new Version(FileVersionInfo.GetVersionInfo(src).FileVersion ?? "0.0") >= new Version(FileVersionInfo.GetVersionInfo(dst).FileVersion ?? "0.0");
            if (newer) try { File.Copy(src, dst, true); } catch { }
        }
        try { File.Copy(Path.Combine(vdir, "assets", "lich.ico"), Path.Combine(bin, "lich.ico"), true); } catch { }
        if (AddPath)
        {
            Report(0.66f, "Añadiendo lich al PATH");
            string up = PathAdd(UserPath(), bin);
            if (!string.IsNullOrEmpty(ExtraPath)) up = PathAdd(up, ExtraPath);
            SetUserPath(up); BroadcastEnv();
            Environment.SetEnvironmentVariable("PATH", Environment.GetEnvironmentVariable("PATH") + ";" + bin + (ExtraPath != null ? ";" + ExtraPath : ""));
        }
        Report(0.7f, "Configurando la arquitectura " + Arch.ToUpper());
        if (Register) WriteConfig("target", "windows-" + Arch);
        if (MakeDefault) WriteConfig("default_version", Slug);
        if (VsCode) InstallVsCode(vdir);
        string icon = Path.Combine(bin, "lich.ico");
        if (Shortcuts)
        {
            Report(0.78f, "Creando accesos directos");
            try
            {
                Directory.CreateDirectory(StartMenu());
                foreach (var old in Directory.GetFiles(StartMenu(), "*.lnk")) try { File.Delete(old); } catch { }
                Shortcut(Path.Combine(StartMenu(), "Lich - Terminal.lnk"), "powershell.exe", "-NoExit -Command \"lich\"", icon, "Terminal con Lich");
                Shortcut(Path.Combine(StartMenu(), "Lich - Documentación.lnk"), Path.Combine(vdir, "docs", "site", "index.html"), "", icon, "Documentación de Lich (sin conexión)");
                foreach (var v in Installed(Dir))
                {
                    if (v.Contains(" ")) continue;
                    var un = Path.Combine(Dir, "versions", v, "uninstall.exe");
                    if (File.Exists(un) || v == Slug) Shortcut(Path.Combine(StartMenu(), "Desinstalar Lich " + v + ".lnk"), un, "/uninstall /version=" + v + " \"/root=" + Dir + "\"", icon, "Desinstalar Lich " + v);
                }
            }
            catch { }
        }
        if (Assoc)
        {
            Report(0.82f, "Asociando archivos .lich");
            using (var k = Registry.CurrentUser.CreateSubKey(@"Software\Classes\.lich")) k.SetValue("", "Lich.Source");
            using (var k = Registry.CurrentUser.CreateSubKey(@"Software\Classes\Lich.Source"))
            {
                k.SetValue("", "Código fuente de Lich");
                using (var i2 = k.CreateSubKey("DefaultIcon")) i2.SetValue("", icon);
                using (var c = k.CreateSubKey(@"shell\run")) { c.SetValue("", "Ejecutar con Lich"); using (var c2 = c.CreateSubKey("command")) c2.SetValue("", "cmd.exe /k \"\"" + Path.Combine(bin, "lich.exe") + "\" run \"%1\"\""); }
                using (var c = k.CreateSubKey(@"shell\open\command")) c.SetValue("", "notepad.exe \"%1\"");   // tu editor preferido puede reclamar .lich (VS Code, Scrakk…)
            }
        }
        Report(0.85f, "Registrando en Aplicaciones");
        if (Register) RegisterUninstall(Slug, Version, vdir);
        else try { File.Copy(Assembly.GetExecutingAssembly().Location, Path.Combine(vdir, "uninstall.exe"), true); } catch { }
        if (Register) try { var cache = Path.Combine(LichHome(), "cache"); if (Directory.Exists(cache)) Directory.Delete(cache, true); } catch { }
        if (GetPython) Winget("Python.Python.3.12", "Python");
        if (GetZig) Winget("zig.zig", "Zig");
        if (Prepare)
        {
            Report(0.9f, "Precompilando el compilador y el runtime (la primera compilación será instantánea)…");
            if (Sys.Python() != null)
            {
                try
                {
                    var psi = new ProcessStartInfo(Path.Combine(bin, "lich.exe"), "prepare") { UseShellExecute = false, CreateNoWindow = true };
                    psi.EnvironmentVariables["LICH_VERSION"] = Slug;
                    using (var p = Process.Start(psi)) p.WaitForExit(180000);
                }
                catch { }
            }
        }
        Report(1f, "Instalación completada.");
    }

    public static string CodeCli()
    {
        var c = Sys.OnPath("code.cmd");
        if (c != null) return c;
        foreach (var root in new[] { Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData) + @"\Programs\Microsoft VS Code",
                                     Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles) + @"\Microsoft VS Code" })
        {
            var p = Path.Combine(root, "bin", "code.cmd");
            if (File.Exists(p)) return p;
        }
        return null;
    }

    void InstallVsCode(string vdir)
    {
        Report(0.74f, "Instalando la extensión de VS Code");
        string vsix = null;
        try { foreach (var f in Directory.GetFiles(Path.Combine(vdir, "editors"), "*.vsix")) vsix = f; } catch { }
        string code = CodeCli();
        // quita la extensión antigua (0.1), que sólo coloreaba y usaba otro identificador
        try { if (Directory.Exists(VsExt())) foreach (var old in Directory.GetDirectories(VsExt(), "lich-lang.lich-lang*")) Directory.Delete(old, true); } catch { }
        if (code != null && vsix != null)
        {
            try
            {
                var psi = new ProcessStartInfo("cmd.exe", "/c \"\"" + code + "\" --uninstall-extension lich-lang.lich-lang & \"" + code + "\" --install-extension \"" + vsix + "\" --force\"")
                { UseShellExecute = false, CreateNoWindow = true };
                using (var p = Process.Start(psi)) p.WaitForExit(120000);
                return;
            }
            catch { }
        }
        // sin la orden `code`: copiamos la extensión a la carpeta de extensiones
        try { CopyDir(Path.Combine(vdir, "editors", "vscode"), Path.Combine(VsExt(), "lich-lang.lich-" + Slug)); } catch { }
    }

    void Winget(string id, string what)
    {
        if (Sys.OnPath("winget.exe") == null) return;
        Report(0.87f, "Instalando " + what + " con winget (confirma en la ventana que se abre)…");
        try { using (var p = Process.Start("cmd.exe", "/c winget install -e --id " + id + " & pause")) p.WaitForExit(); } catch { }
    }

    /// Desinstala UNA versión. Si era la última, quita también lanzadores, PATH y accesos.
    public static void Uninstall(string slug, string root, Action<float, string> report)
    {
        if (string.IsNullOrEmpty(root)) root = DefaultDir();
        if (string.IsNullOrEmpty(slug))
        {
            var exeDir = Path.GetDirectoryName(Assembly.GetExecutingAssembly().Location);
            if (Path.GetFileName(Path.GetDirectoryName(exeDir) ?? "").Equals("versions", StringComparison.OrdinalIgnoreCase)) slug = Path.GetFileName(exeDir);
        }
        report(0.1f, "Desinstalando Lich " + slug);
        string vdir = slug != null ? Path.Combine(root, "versions", slug) : null;
        try { Registry.CurrentUser.DeleteSubKeyTree(UninstPrefix + "-" + slug, false); } catch { }
        if (vdir != null && Directory.Exists(vdir))
        {
            report(0.4f, "Borrando " + vdir);
            foreach (var sub in Directory.GetDirectories(vdir)) try { Directory.Delete(sub, true); } catch { }
            foreach (var f in Directory.GetFiles(vdir)) if (!f.EndsWith("uninstall.exe", StringComparison.OrdinalIgnoreCase)) try { File.Delete(f); } catch { }
        }
        try { var lnk = Path.Combine(StartMenu(), "Desinstalar Lich " + slug + ".lnk"); if (File.Exists(lnk)) File.Delete(lnk); } catch { }
        if (ReadConfig("default_version") == slug) WriteConfig("default_version", null);
        var left = new List<string>();
        foreach (var v in Installed(root)) if (v != slug && !v.Contains(" ")) left.Add(v);
        if (left.Count == 0)
        {
            report(0.6f, "Era la última versión: quitando lanzadores, PATH y accesos");
            SetUserPath(PathRemove(UserPath(), Path.Combine(root, "bin"))); BroadcastEnv();
            try { if (Directory.Exists(StartMenu())) Directory.Delete(StartMenu(), true); } catch { }
            try { Registry.CurrentUser.DeleteSubKeyTree(@"Software\Classes\Lich.Source", false); Registry.CurrentUser.DeleteSubKeyTree(@"Software\Classes\.lich", false); } catch { }
            try
            {
                var code = CodeCli();
                if (code != null) using (var p = Process.Start(new ProcessStartInfo("cmd.exe", "/c \"\"" + code + "\" --uninstall-extension lich-lang.lich\"") { CreateNoWindow = true, UseShellExecute = false })) p.WaitForExit(60000);
                if (Directory.Exists(VsExt())) foreach (var d in Directory.GetDirectories(VsExt(), "lich-lang.lich*")) Directory.Delete(d, true);
            }
            catch { }
            try { var b = Path.Combine(root, "bin"); if (Directory.Exists(b)) Directory.Delete(b, true); } catch { }
        }
        else report(0.8f, "Siguen instaladas: " + string.Join(", ", left.ToArray()));
        if (vdir != null)
            Process.Start(new ProcessStartInfo("cmd.exe", "/c timeout /t 2 /nobreak >nul & rmdir /s /q \"" + vdir + "\"" +
                (left.Count == 0 ? " & rmdir /s /q \"" + Path.Combine(root, "versions") + "\" & rmdir \"" + root + "\"" : "")) { CreateNoWindow = true, UseShellExecute = false });
        report(1f, "Lich " + slug + " se ha desinstalado. Tus proyectos no se han tocado.");
    }

    static void CopyDir(string src, string dst)
    {
        Directory.CreateDirectory(dst);
        foreach (var f in Directory.GetFiles(src)) File.Copy(f, Path.Combine(dst, Path.GetFileName(f)), true);
        foreach (var d in Directory.GetDirectories(src)) CopyDir(d, Path.Combine(dst, Path.GetFileName(d)));
    }
    static long DirSize(string d) { long s = 0; try { foreach (var f in Directory.GetFiles(d, "*", SearchOption.AllDirectories)) s += new FileInfo(f).Length; } catch { } return s; }
}

// ---------------------------------------------------------------- ventana
class SetupForm : Form
{
    readonly string[] steps = { "Bienvenida", "Licencia", "Instalación", "Opciones", "Progreso", "Listo" };
    int step; bool uninstallMode; string version, hostArch, preset;
    Panel content; FlatButton next, back; Image logo; Point drag;
    Installer inst = new Installer();
    TextBox dirBox; Check tPath, tVs, tShort, tAssoc, tPrep, tMsys, tZig, tPy, tAccept, tDocs, tDefault;
    public string unSlug, unRoot; List<string> already = new List<string>();
    Check rFull, rMin, rAuto, rX64, rArm;
    Line bar; Label status; string pyV, ccName, ccOff; bool detected;

    public SetupForm(bool uninstall)
    {
        uninstallMode = uninstall;
        version = Read("VERSION").Trim();
        hostArch = Sys.HostArch();
#if PRESET_ARM64
        preset = "arm64";
#elif PRESET_X64
        preset = "x64";
#endif
        inst.Version = version; inst.Arch = preset ?? hostArch;
        inst.Dir = Installer.DefaultDir(); try { already = Installer.Installed(inst.Dir); } catch { }
        Text = uninstall ? "Desinstalar Lich" : "Instalar Lich " + version;
        FormBorderStyle = FormBorderStyle.None; StartPosition = FormStartPosition.CenterScreen;
        ClientSize = new Size(880, 580); BackColor = Theme.Bg; DoubleBuffered = true; Font = Theme.Body;
        try { Icon = new Icon(Assembly.GetExecutingAssembly().GetManifestResourceStream("lich.ico")); } catch { }
        try { logo = Image.FromStream(Assembly.GetExecutingAssembly().GetManifestResourceStream("logo.png")); } catch { }
        content = new Panel { Location = new Point(276, 62), Size = new Size(580, 430), BackColor = Theme.Bg };
        Controls.Add(content);
        next = new FlatButton("Siguiente", true) { Location = new Point(724, 518) };
        back = new FlatButton("Atrás", false) { Location = new Point(582, 518) };
        next.Click += delegate { Next(); }; back.Click += delegate { if (step > 0 && step < 4) { step--; Show(step); } };
        Controls.Add(next); Controls.Add(back);
        MouseDown += (s, e) => { drag = e.Location; };
        MouseMove += (s, e) => { if (e.Button == MouseButtons.Left && e.Y < 44) Location = new Point(Location.X + e.X - drag.X, Location.Y + e.Y - drag.Y); };
        MouseClick += (s, e) => { if (e.Y < 40 && e.X > Width - 44) Close(); else if (e.Y < 40 && e.X > Width - 84 && e.X <= Width - 44) WindowState = FormWindowState.Minimized; };
        new Thread(() => { pyV = Sys.Python(); ccName = Sys.Compiler(inst.Arch, out ccOff); detected = true; try { BeginInvoke((Action)(() => { if (step == 3) Show(3); })); } catch { } }) { IsBackground = true }.Start();
        if (!uninstall) Show(0);
    }

    static string Read(string name)
    {
        try { using (var s = Assembly.GetExecutingAssembly().GetManifestResourceStream(name)) using (var r = new StreamReader(s)) return r.ReadToEnd(); } catch { return ""; }
    }

    protected override void OnPaint(PaintEventArgs e)
    {
        var g = e.Graphics; g.SmoothingMode = SmoothingMode.AntiAlias; g.TextRenderingHint = TextRenderingHint.ClearTypeGridFit;
        using (var b = new SolidBrush(Theme.Side)) g.FillRectangle(b, 0, 0, 252, Height);
        using (var p = new Pen(Theme.Border)) { g.DrawLine(p, 252, 0, 252, Height); g.DrawLine(p, 252, 498, Width, 498); }
        if (logo != null) g.DrawImage(logo, 30, 36, 44, 44);
        TextRenderer.DrawText(g, "Lich", new Font("Georgia", 20f), new Point(82, 36), Theme.Text);
        TextRenderer.DrawText(g, version + (preset != null ? "  ·  " + preset.ToUpper() : ""), Theme.Small, new Point(85, 76), Theme.Muted);
        if (!uninstallMode)
        {
            TextRenderer.DrawText(g, "PASOS", Theme.Caps, new Point(32, 128), Theme.Faint);
            for (int i = 0; i < steps.Length; i++)
            {
                int y = 152 + i * 38; bool cur = i == step, done = i < step;
                if (cur) using (var b = new SolidBrush(Theme.Accent)) g.FillRectangle(b, 0, y - 2, 3, 26);
                if (cur) using (var b = new SolidBrush(Theme.Panel)) g.FillRectangle(b, 3, y - 2, 249, 26);
                TextRenderer.DrawText(g, done ? "✓" : "0" + (i + 1), Theme.Caps, new Point(32, y + 3), done ? Theme.Good : (cur ? Theme.Silver : Theme.Faint));
                TextRenderer.DrawText(g, steps[i], cur ? Theme.Bold : Theme.Body, new Point(62, y), cur ? Theme.Text : (done ? Theme.Muted : Theme.Faint));
            }
        }
        TextRenderer.DrawText(g, "Hermoso como Python,", Theme.Sub, new Point(30, Height - 78), Theme.Faint);
        TextRenderer.DrawText(g, "rápido como C.", Theme.Sub, new Point(30, Height - 56), Theme.Faint);
        TextRenderer.DrawText(g, "—", Theme.Body, new Rectangle(Width - 84, 8, 40, 26), Theme.Muted, TextFormatFlags.HorizontalCenter);
        TextRenderer.DrawText(g, "✕", Theme.Body, new Rectangle(Width - 44, 8, 40, 26), Theme.Muted, TextFormatFlags.HorizontalCenter);
        using (var p = new Pen(Theme.Border)) g.DrawRectangle(p, 0, 0, Width - 1, Height - 1);
    }

    Label L(string text, Font f, Color c, int x, int y, int w = 560, int h = 0)
    {
        var l = new Label { Text = text, Font = f, ForeColor = c, Location = new Point(x, y), BackColor = Color.Transparent, AutoSize = h == 0, MaximumSize = new Size(w, 0) };
        if (h > 0) { l.AutoSize = false; l.Size = new Size(w, h); }
        content.Controls.Add(l); return l;
    }
    void Header(string title, string sub) { L(title, Theme.Title, Theme.Text, 0, 0); if (sub != null) L(sub, Theme.Body, Theme.Muted, 0, 46, 560); }
    void Section(string text, int y) { L(text.ToUpper(), Theme.Caps, Theme.Faint, 0, y); content.Controls.Add(new Panel { Location = new Point(0, y + 18), Size = new Size(560, 1), BackColor = Theme.Border }); }

    void Group(params Check[] radios)
    {
        foreach (var r in radios)
        {
            var me = r;
            r.Changed += delegate { foreach (var o in radios) if (o != me) { o.Checked = false; o.Invalidate(); } };
            content.Controls.Add(r);
        }
    }

    void Show(int s)
    {
        step = s; content.Controls.Clear(); back.Visible = s > 0 && s < 4; next.Enabled = true; next.Text = "Siguiente";
        if (s == 0)
        {
            Header("Bienvenido a Lich", "Un lenguaje de programación de sintaxis limpia que compila a código nativo tan rápido como C. "
                 + "Este asistente instalará Lich " + version + " sólo para tu usuario, sin permisos de administrador.");
            if (already.Count > 0) L("Ya tienes " + string.Join(", ", already.ToArray()) + ": convivirá con la nueva (lich use <versión>).", Theme.Small, Theme.Warn, 0, 122, 560);
            Section("Incluye", 150);
            string[] f = { "Compilador, librería y frameworks (juegos, apps, Vulkan)",
                           "Gramática tree-sitter para editores (Scrakk, Neovim, Helix, Zed)",
                           "Extensión de VS Code: errores en vivo, autocompletado",
                           "Documentación sin conexión con guía paso a paso y ejemplos",
                           "x64 y ARM64 · varias versiones sin conflictos" };
            for (int i = 0; i < f.Length; i++) { L("—", Theme.Body, Theme.AccentHi, 4, 180 + i * 32); L(f[i], Theme.Body, Theme.Text, 26, 180 + i * 32, 534); }
            L("Esta máquina: Windows " + hostArch.ToUpper(), Theme.Small, Theme.Muted, 0, 352);
        }
        else if (s == 1)
        {
            Header("Licencia", null);
            var box = new TextBox { Multiline = true, ReadOnly = true, ScrollBars = ScrollBars.Vertical, Text = Read("LICENSE").Replace("\n", "\r\n"),
                Location = new Point(0, 52), Size = new Size(560, 290), BackColor = Theme.Panel, ForeColor = Theme.Text, BorderStyle = BorderStyle.None, Font = new Font("Consolas", 9.5f) };
            content.Controls.Add(box);
            tAccept = new Check("Acepto los términos de la licencia MIT", "", false) { Location = new Point(0, 358) };
            tAccept.Changed += delegate { next.Enabled = tAccept.Checked; };
            content.Controls.Add(tAccept); next.Enabled = false;
        }
        else if (s == 2)
        {
            Header("Tipo de instalación", null);
            Section("Contenido", 52);
            rFull = new Check("Completa (recomendada)", "Compilador, librería, documentación, ejemplos y herramientas · ~3 MB", inst.Type == "full", true) { Location = new Point(0, 80) };
            rMin = new Check("Mínima", "Sólo compilador, librería estándar y runtime: lo justo para compilar · más rápida", inst.Type == "minimal", true) { Location = new Point(0, 128) };
            Group(rFull, rMin);
            Section("Arquitectura de los programas que crearás", 188);
            if (preset != null)
            {
                L("Edición " + preset.ToUpper() + " de Lich: los ejecutables se generan para Windows " + preset.ToUpper() + ".", Theme.Body, Theme.Text, 0, 216, 560);
                L("Siempre podrás compilar para otras plataformas con  lich build --target <plataforma>.", Theme.Small, Theme.Muted, 0, 246, 560);
            }
            else
            {
                rAuto = new Check("Automática — " + hostArch.ToUpper() + " (detectada)", "La arquitectura real de este equipo", inst.Arch == hostArch, true) { Location = new Point(0, 216) };
                rX64 = new Check("x64", "PC con procesador Intel o AMD", false, true) { Location = new Point(0, 264) };
                rArm = new Check("ARM64", "Windows on ARM: Snapdragon, Surface Pro X, Copilot+ PC", false, true) { Location = new Point(0, 312) };
                Group(rAuto, rX64, rArm);
                L("Siempre podrás compilar para otras plataformas con  lich build --target <plataforma>.", Theme.Small, Theme.Muted, 0, 368, 560);
            }
        }
        else if (s == 3)
        {
            ReadType();
            Header("Opciones", null);
            L("Carpeta de instalación", Theme.Small, Theme.Muted, 0, 48);
            dirBox = new TextBox { Text = inst.Dir, Location = new Point(0, 68), Size = new Size(452, 26), BackColor = Theme.Field, ForeColor = Theme.Text, BorderStyle = BorderStyle.FixedSingle };
            content.Controls.Add(dirBox);
            var browse = new FlatButton("Examinar…", false) { Location = new Point(460, 64), Size = new Size(100, 32) };
            browse.Click += delegate { using (var d = new FolderBrowserDialog { SelectedPath = dirBox.Text }) if (d.ShowDialog() == DialogResult.OK) dirBox.Text = Path.Combine(d.SelectedPath, "Lich"); };
            content.Controls.Add(browse);
            tPath = new Check("Añadir 'lich' al PATH", "", inst.AddPath) { Location = new Point(0, 110) };
            tVs = new Check("Extensión de VS Code", "", inst.VsCode && Installer.CodeCli() != null) { Location = new Point(290, 110), Size = new Size(270, 26) };
            tShort = new Check("Accesos en el menú Inicio", "", inst.Shortcuts) { Location = new Point(0, 140) };
            tAssoc = new Check("Asociar archivos .lich", "", inst.Assoc) { Location = new Point(290, 140), Size = new Size(270, 26) };
            tDefault = new Check("Usar " + Installer.SlugOf(version) + " por defecto", "", inst.MakeDefault) { Location = new Point(0, 170), Size = new Size(280, 26) };
            tPrep = new Check("Compilar al instante", "", inst.Prepare) { Location = new Point(290, 170), Size = new Size(270, 26) };
            content.Controls.AddRange(new Control[] { tPath, tVs, tShort, tAssoc, tDefault, tPrep });
            Section("Requisitos", 232);
            int y = 260;
            if (!detected) L("Comprobando…", Theme.Small, Theme.Muted, 0, y);
            else
            {
                Req(y, "Python 3", pyV, ref tPy, "Instalar Python con winget al terminar");
                bool armNeedsZig = inst.Arch == "arm64" && (ccName == null || !(ccName.Contains("ARM64") || ccName.StartsWith("Zig")));
                string ccText = ccName ?? (ccOff != null ? "encontrado en " + ccOff : null);
                if (armNeedsZig && ccName != null) ccText += " · emulado en ARM64";
                Req(y + 54, "Compilador de C", ccText, ref tZig,
                    armNeedsZig ? "Instalar Zig con winget para programas ARM64 nativos" : "Instalar Zig con winget al terminar", armNeedsZig);
                if (ccName == null && ccOff != null) { tMsys = new Check("Añadir " + ccOff + " al PATH", "", true) { Location = new Point(0, y + 108) }; content.Controls.Add(tMsys); }
            }
            next.Text = "Instalar";
        }
        else if (s == 4)
        {
            Header("Instalando", null);
            bar = new Line { Location = new Point(0, 74), Size = new Size(560, 4) }; content.Controls.Add(bar);
            status = L("", Theme.Small, Theme.Muted, 0, 92, 560, 44);
            next.Enabled = false; back.Visible = false;
            inst.Dir = dirBox != null ? dirBox.Text : inst.Dir;
            if (tPath != null) { inst.AddPath = tPath.Checked; inst.VsCode = tVs.Checked; inst.Shortcuts = tShort.Checked; inst.Assoc = tAssoc.Checked; inst.Prepare = tPrep.Checked; inst.MakeDefault = tDefault.Checked; }
            if (tMsys != null && tMsys.Checked) inst.ExtraPath = ccOff;
            inst.GetPython = tPy != null && tPy.Checked; inst.GetZig = tZig != null && tZig.Checked;
            inst.Report = (v, msg) => { try { BeginInvoke((Action)(() => { bar.Value = v; bar.Invalidate(); status.Text = msg; })); } catch { } };
            new Thread(() =>
            {
                string err = null;
                try { inst.Install(); } catch (Exception ex) { err = ex.Message; }
                BeginInvoke((Action)(() => { if (err != null) { status.ForeColor = Theme.Bad; status.Text = "Error: " + err; next.Enabled = true; next.Text = "Cerrar"; step = 5; } else Show(5); }));
            }) { IsBackground = true }.Start();
        }
        else if (s == 5)
        {
            Header("Lich está listo", "Abre una terminal nueva y prueba:");
            var code = new TextBox { Multiline = true, ReadOnly = true, BorderStyle = BorderStyle.None, BackColor = Theme.Panel, ForeColor = Theme.Silver, Font = new Font("Consolas", 10.5f),
                Text = "lich doctor            # comprueba la instalación\r\nlich versions          # versiones instaladas\r\nlich docs              # documentación sin conexión\r\nlich new juego -t game\r\ncd juego ; lich run",
                Location = new Point(0, 84), Size = new Size(560, 104) };
            content.Controls.Add(code);
            tDocs = new Check("Abrir la documentación (sin conexión)", "", true) { Location = new Point(0, 202) };
            content.Controls.Add(tDocs);
            L("Edición " + inst.Arch.ToUpper() + " · instalado en " + inst.VersionDir, Theme.Small, Theme.Muted, 0, 304, 560);
            next.Text = "Finalizar";
        }
        Invalidate();
    }

    void ReadType()
    {
        if (rFull != null) inst.Type = rMin.Checked ? "minimal" : "full";
        if (preset == null && rAuto != null) inst.Arch = rArm.Checked ? "arm64" : (rX64.Checked ? "x64" : hostArch);
    }

    void Req(int y, string what, string found, ref Check fix, string fixText, bool forceFix = false)
    {
        bool ok = found != null && !forceFix;
        L("●", Theme.Body, ok ? Theme.Good : Theme.Warn, 0, y);
        L(what + ":  " + (found ?? "no encontrado"), Theme.Body, Theme.Text, 22, y, 540);
        if (!ok && Sys.OnPath("winget.exe") != null) { fix = new Check(fixText, "", found == null) { Location = new Point(22, y + 24), Size = new Size(538, 26) }; content.Controls.Add(fix); }
        else fix = null;
    }

    void Next()
    {
        if (uninstallMode)
        {
            if (next.Text == "Cerrar") { Close(); return; }
            next.Enabled = false;
            new Thread(() =>
            {
                Installer.Uninstall(unSlug, unRoot, (v, msg) => { try { BeginInvoke((Action)(() => { bar.Value = v; bar.Invalidate(); status.Text = msg; })); } catch { } });
                BeginInvoke((Action)(() => { next.Text = "Cerrar"; next.Enabled = true; }));
            }) { IsBackground = true }.Start();
            return;
        }
        if (step == 5)
        {
            try
            {
                if (tDocs != null && tDocs.Checked) Process.Start(Path.Combine(inst.VersionDir, "docs", "site", "index.html"));
            }
            catch { }
            Close(); return;
        }
        if (step == 2) ReadType();
        Show(step + 1);
    }

    public void ShowUninstallPage() { ShowUninstall(); }
    void ShowUninstall()
    {
        content.Controls.Clear(); back.Visible = false;
        Header("Desinstalar Lich " + (unSlug ?? ""), "Se borrará esta versión. Si es la última instalada, también la orden 'lich' del PATH, los accesos directos y la extensión de VS Code. Las demás versiones y tus proyectos no se tocan.");
        bar = new Line { Location = new Point(0, 150), Size = new Size(560, 4) }; content.Controls.Add(bar);
        status = L("", Theme.Small, Theme.Muted, 0, 168, 560, 40);
        next.Text = "Desinstalar";
    }

    public void Shots(string dir)
    {
        Directory.CreateDirectory(dir);
        detected = true; pyV = pyV ?? "Python 3.14.3"; if (ccName == null && ccOff == null) ccName = "gcc (x64)";
        for (int i = 0; i < 6; i++)
        {
            if (i == 4) { step = 4; content.Controls.Clear(); Header("Instalando", null); bar = new Line { Location = new Point(0, 74), Size = new Size(560, 4), Value = 0.58f }; content.Controls.Add(bar); L("Copiando std\\game.lich", Theme.Small, Theme.Muted, 0, 92); back.Visible = false; next.Enabled = false; Invalidate(); }
            else Show(i);
            using (var bmp = new Bitmap(Width, Height)) { DrawToBitmap(bmp, new Rectangle(0, 0, Width, Height)); bmp.Save(Path.Combine(dir, "pagina" + i + ".png")); }
        }
    }
}

static class Program
{
    static string Arg(string[] args, string name)
    {
        foreach (var a in args) if (a.StartsWith("/" + name + "=", StringComparison.OrdinalIgnoreCase)) return a.Substring(name.Length + 2);
        return null;
    }

    [STAThread]
    static int Main(string[] args)
    {
        Application.EnableVisualStyles();
        Application.SetCompatibleTextRenderingDefault(false);
        bool uninstall = Array.Exists(args, a => a.Equals("/uninstall", StringComparison.OrdinalIgnoreCase));
        int si = Array.FindIndex(args, a => a.Equals("/shot", StringComparison.OrdinalIgnoreCase));
        if (si >= 0 && si + 1 < args.Length) { var f = new SetupForm(false); f.Show(); Application.DoEvents(); f.Shots(args[si + 1]); return 0; }
        if (uninstall && Array.Exists(args, a => a.Equals("/S", StringComparison.Ordinal))) { Installer.Uninstall(Arg(args, "version"), Arg(args, "root"), (v, m) => Console.WriteLine(m)); return 0; }
        if (Array.Exists(args, a => a.Equals("/S", StringComparison.Ordinal)))
        {
            var ins = new Installer();
            using (var s = Assembly.GetExecutingAssembly().GetManifestResourceStream("VERSION")) using (var r = new StreamReader(s)) ins.Version = r.ReadToEnd().Trim();
            string arch = Arg(args, "arch") ?? "auto";
#if PRESET_ARM64
            arch = "arm64";
#elif PRESET_X64
            arch = "x64";
#endif
            ins.Arch = arch == "auto" ? Sys.HostArch() : arch.ToLower();
            ins.Type = (Arg(args, "type") ?? "full").ToLower();
            ins.Dir = Arg(args, "dir") ?? Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "Programs", "Lich");
            ins.Prepare = !Array.Exists(args, a => a.Equals("/noprepare", StringComparison.OrdinalIgnoreCase));
            ins.AddPath = !Array.Exists(args, a => a.Equals("/nopath", StringComparison.OrdinalIgnoreCase));
            ins.MakeDefault = !Array.Exists(args, a => a.Equals("/nodefault", StringComparison.OrdinalIgnoreCase));
            ins.VsCode = !Array.Exists(args, a => a.Equals("/novscode", StringComparison.OrdinalIgnoreCase));
            ins.Shortcuts = !Array.Exists(args, a => a.Equals("/noshortcuts", StringComparison.OrdinalIgnoreCase));
            ins.Assoc = !Array.Exists(args, a => a.Equals("/noassoc", StringComparison.OrdinalIgnoreCase));
            ins.Register = !Array.Exists(args, a => a.Equals("/noregister", StringComparison.OrdinalIgnoreCase));
            ins.Report = (v, m) => Console.WriteLine((int)(v * 100) + "% " + m);
            ins.Install(); return 0;
        }
        var form = new SetupForm(uninstall);
        if (uninstall) { form.unSlug = Arg(args, "version"); form.unRoot = Arg(args, "root"); form.ShowUninstallPage(); }
        Application.Run(form);
        return 0;
    }
}
