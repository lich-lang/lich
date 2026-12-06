// Banco de pruebas de rendimiento: la versión en C# (mismo algoritmo que bench.lich).
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Text;

static class Bench
{
    static long Fib(long n) { return n < 2 ? n : Fib(n - 1) + Fib(n - 2); }

    static long Criba(long n)
    {
        var es = new bool[n + 1];
        for (long i = 0; i <= n; i++) es[i] = true;
        long c = 0;
        for (long i = 2; i <= n; i++) if (es[i]) { c++; for (long j = i * i; j <= n; j += i) es[j] = false; }
        return c;
    }

    static double Floats(long n) { double s = 0; for (long i = 0; i < n; i++) s += i * 0.5; return s; }

    static long Textos(long n) { var p = new List<string>(); for (long i = 0; i < n; i++) p.Add(i.ToString()); return string.Join(",", p).Length; }

    static long Mapa(long n)
    {
        var m = new Dictionary<long, long>();
        for (long i = 0; i < n; i++) m[(i * 7) % 1000003] = i;
        long s = 0;
        for (long i = 0; i < n; i++) { long v; if (m.TryGetValue((i * 7) % 1000003, out v)) s += v; }
        return s;
    }

    static long Ordenar(int n)
    {
        var xs = new long[n]; long x = 42;
        for (int i = 0; i < n; i++) { x = (x * 1103515245 + 12345) & 0x7FFFFFFF; xs[i] = x; }
        Array.Sort(xs);
        return xs[n / 2];
    }

    static void Medir(string nombre, Func<string> f)
    {
        var sw = Stopwatch.StartNew();
        string r = f();
        Console.WriteLine(nombre + "=" + sw.Elapsed.TotalMilliseconds.ToString("F3", System.Globalization.CultureInfo.InvariantCulture) + ";" + r);
    }

    static void Main()
    {
        Medir("fib", () => Fib(32).ToString());
        Medir("criba", () => Criba(5000000).ToString());
        Medir("floats", () => Floats(20000000).ToString("F0", System.Globalization.CultureInfo.InvariantCulture));
        Medir("textos", () => Textos(300000).ToString());
        Medir("mapa", () => Mapa(500000).ToString());
        Medir("ordenar", () => Ordenar(1000000).ToString());
    }
}
