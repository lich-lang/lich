// Banco de pruebas de rendimiento: la versión en JavaScript (Node.js), mismo algoritmo que bench.lich.
const { performance } = require("perf_hooks");

function fib(n) { return n < 2 ? n : fib(n - 1) + fib(n - 2); }

function criba(n) {
    const es = new Uint8Array(n + 1).fill(1);
    let c = 0;
    for (let i = 2; i <= n; i++) if (es[i]) { c++; for (let j = i * i; j <= n; j += i) es[j] = 0; }
    return c;
}

function floats(n) { let s = 0; for (let i = 0; i < n; i++) s += i * 0.5; return s; }

function textos(n) { const p = []; for (let i = 0; i < n; i++) p.push(String(i)); return p.join(",").length; }

function mapa(n) {
    const m = new Map();
    for (let i = 0; i < n; i++) m.set((i * 7) % 1000003, i);
    let s = 0;
    for (let i = 0; i < n; i++) s += m.get((i * 7) % 1000003) || 0;
    return s;
}

function ordenar(n) {
    // sólo importan los 31 bits bajos: Math.imul da los 32 bits bajos del producto (igual que en C)
    const xs = new Float64Array(n);
    let x = 42;
    for (let i = 0; i < n; i++) { x = (Math.imul(x, 1103515245) + 12345) & 0x7FFFFFFF; xs[i] = x; }
    xs.sort();
    return xs[n >> 1];
}

for (const [nombre, fn, arg] of [["fib", fib, 32], ["criba", criba, 5000000], ["floats", floats, 20000000],
                                  ["textos", textos, 300000], ["mapa", mapa, 500000], ["ordenar", ordenar, 1000000]]) {
    const t = performance.now();
    const r = fn(arg);
    console.log(`${nombre}=${(performance.now() - t).toFixed(3)};${typeof r === "number" && !Number.isInteger(r) ? r.toFixed(0) : r}`);
}
