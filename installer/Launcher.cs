// lich.exe — lanzador nativo de la orden `lich`.
//
// Varias versiones de Lich pueden estar instaladas a la vez sin chocar:
//     <instalación>\bin\lich.exe              (este programa, en el PATH)
//     <instalación>\versions\0.1.0-alpha\    (cada versión completa y separada)
//     <instalación>\versions\0.2.0-beta\
//
// Versión elegida (de más a menos prioritaria):
//     1. variable LICH_VERSION (la pone un entorno virtual activado)
//     2. archivo .lich-version más cercano (lich use 0.2)
//     3. versión global de ~/.lich/config.toml (lich use 0.2 --global)
//     4. la más reciente instalada
// En una copia suelta (bin\ junto a compiler\) se usa esa copia directamente.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Text;
using System.Text.RegularExpressions;

[assembly: System.Reflection.AssemblyTitle("Lich")]
[assembly: System.Reflection.AssemblyProduct("Lich")]
[assembly: System.Reflection.AssemblyDescription("Lich: lanzador y gestor de versiones")]
[assembly: System.Reflection.AssemblyVersion("0.2.0.0")]

static class Launcher
{
    static string Quote(string a)
    {
        if (a.Length > 0 && a.IndexOfAny(new[] { ' ', '\t', '"' }) < 0) return a;
        var sb = new StringBuilder("\"");
        int bs = 0;
        foreach (char ch in a)
        {
            if (ch == '\\') { bs++; continue; }
            if (ch == '"') { sb.Append('\\', bs * 2 + 1); sb.Append('"'); bs = 0; continue; }
            sb.Append('\\', bs); bs = 0; sb.Append(ch);
        }
        sb.Append('\\', bs * 2);
        sb.Append('"');
        return sb.ToString();
    }

    static string FindOnPath(string exe)
    {
        foreach (var dir in (Environment.GetEnvironmentVariable("PATH") ?? "").Split(';'))
        {
            try
            {
                var p = Path.Combine(dir.Trim(), exe);
                // ignora el alias de la Microsoft Store (WindowsApps), que sólo abre la tienda
                if (File.Exists(p) && p.IndexOf("WindowsApps", StringComparison.OrdinalIgnoreCase) < 0) return p;
            }
            catch { }
        }
        return null;
    }

    // ---------------------------------------------------------------- versiones
    static readonly string[] Channels = { "canary", "pre-alpha", "alpha", "beta", "rc", "stable", "lts", "eol" };

    static long[] Key(string slug)
    {
        var nums = new List<long>();
        foreach (Match m in Regex.Matches(slug, @"\d+")) nums.Add(long.Parse(m.Value));
        while (nums.Count < 4) nums.Add(0);
        int ch = 5;
        for (int i = 0; i < Channels.Length; i++) if (slug.Contains("-" + Channels[i])) ch = i;
        return new long[] { nums[0], nums[1], nums[2], ch, nums.Count > 3 ? nums[3] : 0 };
    }

    static int Compare(string a, string b)
    {
        var ka = Key(a); var kb = Key(b);
        for (int i = 0; i < ka.Length; i++) if (ka[i] != kb[i]) return ka[i].CompareTo(kb[i]);
        return string.CompareOrdinal(a, b);
    }

    static List<string> Installed(string versionsDir)
    {
        var list = new List<string>();
        if (Directory.Exists(versionsDir))
            foreach (var d in Directory.GetDirectories(versionsDir))
                if (File.Exists(Path.Combine(d, "compiler", "lich.py"))) list.Add(Path.GetFileName(d));
        list.Sort((x, y) => -Compare(x, y));   // más nueva primero
        return list;
    }

    static string Match(string req, List<string> versions)
    {
        if (string.IsNullOrEmpty(req)) return versions.Count > 0 ? versions[0] : null;
        req = req.Trim().ToLower().Replace(' ', '-');
        foreach (var v in versions) if (v == req) return v;
        foreach (var v in versions) if (v.StartsWith(req) || (Regex.IsMatch(req, "^[a-z-]+$") && v.Contains("-" + req))) return v;
        return null;
    }

    static string FindUp(string name)
    {
        try
        {
            var d = new DirectoryInfo(Directory.GetCurrentDirectory());
            while (d != null)
            {
                var p = Path.Combine(d.FullName, name);
                if (File.Exists(p)) return p;
                d = d.Parent;
            }
        }
        catch { }
        return null;
    }

    static string GlobalDefault()
    {
        try
        {
            var cfg = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), ".lich", "config.toml");
            if (!File.Exists(cfg)) return null;
            foreach (var l in File.ReadAllLines(cfg))
            {
                var m = Regex.Match(l, "^\\s*default_version\\s*=\\s*\"?([^\"#]+)\"?");
                if (m.Success) return m.Groups[1].Value.Trim();
            }
        }
        catch { }
        return null;
    }

    static string ResolveRoot(string exeDir, out string why)
    {
        why = "";
        string parent = Path.GetDirectoryName(exeDir);
        if (File.Exists(Path.Combine(parent, "compiler", "lich.py"))) { why = "copia suelta"; return parent; }
        string versionsDir = Path.Combine(parent, "versions");
        var versions = Installed(versionsDir);
        if (versions.Count == 0)
        {
            Console.Error.WriteLine("lich: no hay ninguna versión instalada en " + versionsDir);
            Console.Error.WriteLine("       vuelve a ejecutar el instalador de Lich.");
            return null;
        }
        string req = Environment.GetEnvironmentVariable("LICH_VERSION");
        if (!string.IsNullOrEmpty(req)) why = "LICH_VERSION";
        else
        {
            string pin = FindUp(".lich-version");
            if (pin != null) { try { req = File.ReadAllText(pin).Trim(); why = pin; } catch { } }
            if (string.IsNullOrEmpty(req)) { req = GlobalDefault(); if (req != null) why = "global"; }
        }
        string chosen = Match(req, versions);
        if (chosen == null)
        {
            Console.Error.WriteLine("lich: la versión '" + req + "' (pedida por " + why + ") no está instalada.");
            Console.Error.WriteLine("       Instaladas: " + string.Join(", ", versions.ToArray()));
            Console.Error.WriteLine("       Instálala con su instalador o cambia de versión con:  lich use <versión>");
            return null;
        }
        return Path.Combine(versionsDir, chosen);
    }

    static int Main(string[] args)
    {
        string exeDir = Path.GetDirectoryName(System.Reflection.Assembly.GetExecutingAssembly().Location);
        string why;
        string root = ResolveRoot(exeDir, out why);
        if (root == null) return 1;
        string script = Path.Combine(root, "compiler", "lich.py");
        if (!File.Exists(script))
        {
            Console.Error.WriteLine("lich: no se encontró " + script + " (¿instalación dañada?)");
            return 1;
        }
        // 1) LICH_PYTHON  2) python incluido (en la versión o en la instalación)  3) py -3  4) python del PATH
        string py = Environment.GetEnvironmentVariable("LICH_PYTHON");
        string pre = "";
        if (string.IsNullOrEmpty(py) || !File.Exists(py))
        {
            py = null;
            foreach (var cand in new[] { Path.Combine(root, "python", "python.exe"), Path.Combine(Path.GetDirectoryName(exeDir), "python", "python.exe") })
                if (File.Exists(cand)) { py = cand; break; }
            if (py == null)
            {
                py = FindOnPath("py.exe");
                if (py != null) pre = "-3 ";
                else py = FindOnPath("python.exe") ?? FindOnPath("python3.exe");
            }
        }
        if (py == null)
        {
            Console.Error.WriteLine("lich: Lich necesita Python 3.10 o superior.");
            Console.Error.WriteLine("      Instálalo con:  winget install Python.Python.3.12");
            Console.Error.WriteLine("      o desde https://www.python.org/downloads/ (marca \"Add to PATH\").");
            return 1;
        }
        var sb = new StringBuilder(pre + "-X utf8 " + Quote(script));
        foreach (var a in args) sb.Append(' ').Append(Quote(a));
        var psi = new ProcessStartInfo(py, sb.ToString()) { UseShellExecute = false };
        psi.EnvironmentVariables["PYTHONIOENCODING"] = "utf-8";
        psi.EnvironmentVariables["LICH_LAUNCHER"] = System.Reflection.Assembly.GetExecutingAssembly().Location;
        Console.CancelKeyPress += (s, e) => { e.Cancel = true; };   // Ctrl+C lo gestiona el proceso hijo
        try
        {
            using (var p = Process.Start(psi)) { p.WaitForExit(); return p.ExitCode; }
        }
        catch (Exception ex)
        {
            Console.Error.WriteLine("lich: no se pudo ejecutar Python (" + py + "): " + ex.Message);
            return 1;
        }
    }
}
