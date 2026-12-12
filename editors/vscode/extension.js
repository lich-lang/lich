// Extensión oficial de Lich para Visual Studio Code.
// JavaScript puro (sin dependencias ni compilación): se puede copiar tal cual.
//
//  * Encuentra `lich` sola: ajuste lich.path → entorno virtual .lich-env → PATH →
//    instalación por defecto → copia de desarrollo (compiler/lich.py).
//  * Errores en vivo (lich check --json) con el mensaje, la pista y el código E0xxx.
//  * Autocompletado: palabras clave, librería estándar (módulo.función), símbolos del
//    archivo, miembros de clases tras "self.", fragmentos.
//  * Información al pasar el ratón, ir a la definición, esquema del archivo.
//  * Barra de estado con la versión/entorno y selector de versión.
//  * Comandos: ejecutar, compilar, comprobar, probar, formatear, crear entorno, docs.
//  * Empresa: tareas con detección de errores, CodeLens, explorador de pruebas,
//    depuración con gdb, arreglos rápidos, símbolos del proyecto, referencias,
//    renombrar en todo el proyecto y ayuda de firmas.
"use strict";
const vscode = require("vscode");
const cp = require("child_process");
const fs = require("fs");
const path = require("path");
const os = require("os");

const LANG = "lich";
let diagnostics, status, output;
let stdCache = null;          // { modules, keywords, builtins }
let envCache = null;          // salida de `lich ide env`
let lichCache = null;          // { cmd, args, how }

// ------------------------------------------------------------------ localizar lich
function exists(p) { try { return fs.existsSync(p); } catch (e) { return false; } }

function onPath(name) {
    const exts = process.platform === "win32" ? [".exe", ".cmd", ".bat", ""] : [""];
    for (const dir of (process.env.PATH || "").split(path.delimiter)) {
        for (const e of exts) {
            const p = path.join(dir, name + e);
            if (exists(p) && !/WindowsApps/i.test(p)) return p;
        }
    }
    return null;
}

function workspaceRoot() {
    const f = vscode.workspace.workspaceFolders;
    return f && f.length ? f[0].uri.fsPath : null;
}

function findLich() {
    if (lichCache) return lichCache;
    const cfg = vscode.workspace.getConfiguration("lich");
    const custom = cfg.get("path");
    const root = workspaceRoot();
    const tries = [];
    if (custom) tries.push({ cmd: custom, args: [], how: "ajuste lich.path" });
    if (root) {
        const envJson = path.join(root, ".lich-env", "env.json");
        if (exists(envJson)) {
            try {
                const info = JSON.parse(fs.readFileSync(envJson, "utf8"));
                const p = path.join(info.lich || "", process.platform === "win32" ? "lich.exe" : "lich");
                if (info.lich) tries.push({ cmd: p, args: [], how: "entorno virtual .lich-env" });
            } catch (e) { /* ignorar */ }
        }
        const dev = path.join(root, "compiler", "lich.py");
        if (exists(dev)) tries.push({ cmd: onPath("python") || onPath("python3") || "python", args: [dev], how: "copia de desarrollo" });
    }
    const p = onPath("lich");
    if (p) tries.push({ cmd: p, args: [], how: "PATH" });
    if (process.platform === "win32") {
        const def = path.join(process.env.LOCALAPPDATA || "", "Programs", "Lich", "bin", "lich.exe");
        tries.push({ cmd: def, args: [], how: "instalación por defecto" });
    } else {
        tries.push({ cmd: path.join(os.homedir(), ".lich", "bin", "lich"), args: [], how: "~/.lich/bin" });
    }
    for (const t of tries) {
        if (path.isAbsolute(t.cmd) ? exists(t.cmd) : true) { lichCache = t; return t; }
    }
    return null;
}

function envFor(doc) {
    const env = Object.assign({}, process.env, { PYTHONIOENCODING: "utf-8", NO_COLOR: "1" });
    const root = workspaceRoot();
    if (root && exists(path.join(root, ".lich-env"))) env.LICH_ENV = path.join(root, ".lich-env");
    return env;
}

function runLich(args, cwd, input) {
    return new Promise((resolve) => {
        const lich = findLich();
        if (!lich) { resolve({ code: -1, out: "", err: "no se encontró lich" }); return; }
        const child = cp.spawn(lich.cmd, lich.args.concat(args), { cwd: cwd || workspaceRoot() || os.homedir(), env: envFor() });
        let out = "", err = "";
        child.stdout.on("data", (d) => { out += d.toString("utf8"); });
        child.stderr.on("data", (d) => { err += d.toString("utf8"); });
        child.on("error", (e) => resolve({ code: -1, out, err: String(e) }));
        child.on("close", (code) => resolve({ code, out, err }));
        if (input !== undefined) { child.stdin.write(input); child.stdin.end(); }
    });
}

async function lichJson(args, cwd) {
    const r = await runLich(args, cwd);
    try { return JSON.parse(r.out.replace(/^﻿/, "")); } catch (e) { return null; }
}

// ------------------------------------------------------------------ símbolos (en JS, tolerante a errores)
const DECL = /^(\s*)(?:pub\s+|private\s+|priv\s+)?(?:extern\s+)?(?:(?:inline|noinline|hot|cold|unchecked|export)\s+)*(fn|struct|class|enum|interface|const|let|var|tweak|type)\s+([A-Za-z_À-￿][\wÀ-￿]*)(.*)$/;
const FIELD = /^(\s+)(?:pub\s+|private\s+|priv\s+)?([A-Za-z_][\w, ]*?)\s*:\s*([^=#\/]+?)\s*(?:=.*)?$/;

function docAbove(lines, i) {
    const out = [];
    for (let j = i - 1; j >= 0 && lines[j].trim().startsWith("##"); j--) out.unshift(lines[j].trim().slice(2).trim());
    return out.join("\n");
}

function parseSymbols(text) {
    const lines = text.split(/\r?\n/);
    const out = [];
    let owner = null, ownerIndent = -1;
    lines.forEach((line, i) => {
        const t = line.trim();
        if (!t || t.startsWith("#") || t.startsWith("//")) return;
        const ind = line.length - line.trimStart().length;
        if (owner && ind <= ownerIndent) owner = null;
        const m = DECL.exec(line);
        if (m) {
            const kind = m[2], name = m[3];
            if (ind > 0 && !owner) return;               // variables locales de funciones: no son símbolos del archivo
            if (owner && kind !== "fn") return;
            const sig = (kind + " " + name + m[4]).split("=>")[0].trim();
            const sym = { name, kind, line: i, col: ind, signature: sig, doc: docAbove(lines, i), members: [], container: owner ? owner.name : null };
            if (owner && kind === "fn") { sym.kind = "method"; owner.members.push(sym); }
            else out.push(sym);
            if (["struct", "class", "interface", "enum"].includes(kind) && ind === 0) { owner = sym; ownerIndent = ind; }
            return;
        }
        if (owner) {
            const mi = /^\s+(?:private\s+)?(init|deinit)\s*\((.*)$/.exec(line);
            if (mi) { owner.members.push({ name: mi[1], kind: "constructor", line: i, col: ind, signature: mi[1] + "(" + mi[2].split("=>")[0].trim(), doc: docAbove(lines, i) }); return; }
            if (owner.kind === "enum") {
                for (const v of t.split(",")) { const n = v.split("=")[0].trim(); if (/^[A-Za-z_]\w*$/.test(n)) owner.members.push({ name: n, kind: "enumMember", line: i, col: ind, signature: owner.name + "." + n, doc: "" }); }
                return;
            }
            const mf = FIELD.exec(line);
            if (mf && ind > ownerIndent) {
                for (const f of mf[2].split(",")) {
                    const n = f.trim();
                    if (/^[A-Za-z_]\w*$/.test(n)) owner.members.push({ name: n, kind: "field", line: i, col: ind, signature: n + ": " + mf[3].trim(), doc: docAbove(lines, i) });
                }
            }
        }
    });
    return out;
}

const KIND_ICON = {
    fn: vscode.CompletionItemKind.Function, method: vscode.CompletionItemKind.Method, struct: vscode.CompletionItemKind.Struct,
    class: vscode.CompletionItemKind.Class, interface: vscode.CompletionItemKind.Interface, enum: vscode.CompletionItemKind.Enum,
    const: vscode.CompletionItemKind.Constant, constant: vscode.CompletionItemKind.Constant, let: vscode.CompletionItemKind.Variable,
    var: vscode.CompletionItemKind.Variable, variable: vscode.CompletionItemKind.Variable, field: vscode.CompletionItemKind.Field,
    constructor: vscode.CompletionItemKind.Constructor, enumMember: vscode.CompletionItemKind.EnumMember, type: vscode.CompletionItemKind.TypeParameter,
    function: vscode.CompletionItemKind.Function, tweak: vscode.CompletionItemKind.Constant,
};
const SYM_KIND = {
    fn: vscode.SymbolKind.Function, method: vscode.SymbolKind.Method, struct: vscode.SymbolKind.Struct, class: vscode.SymbolKind.Class,
    interface: vscode.SymbolKind.Interface, enum: vscode.SymbolKind.Enum, const: vscode.SymbolKind.Constant, let: vscode.SymbolKind.Variable,
    var: vscode.SymbolKind.Variable, field: vscode.SymbolKind.Field, constructor: vscode.SymbolKind.Constructor,
    enumMember: vscode.SymbolKind.EnumMember, type: vscode.SymbolKind.TypeParameter, tweak: vscode.SymbolKind.Constant,
};

const KEYWORD_DOCS = {
    fn: "Declara una función:  fn nombre(x: int) -> int", class: "Declara una clase (objetos con herencia):  class Perro is Animal",
    interface: "Contrato de métodos que una clase promete tener:  class Circulo is Forma", struct: "Agrupa datos por valor (se copian al asignar)",
    is: "Herencia (class A is B) o comprobación de tipo (obj is Perro)", init: "Constructor de la clase: se llama al crear Clase(...)",
    deinit: "Se llama al liberar el objeto con free(obj)", super: "Llama a la versión del método de la clase padre", self: "El objeto actual dentro de un método",
    private: "Sólo los métodos de la propia clase pueden usarlo", then: "Encadena funciones:  datos then limpiar then guardar  ==  guardar(limpiar(datos))",
    every: "Repite un bloque cada cierto tiempo:  every 2s => ...", after: "Ejecuta un bloque una vez pasado un tiempo", repeat: "Repite un bloque N veces",
    swap: "Intercambia dos valores:  swap a, b", auto: "Variable que se libera sola al salir del bloque", tweak: "Constante que puedes cambiar con el programa en marcha",
    let: "Variable inmutable", var: "Variable que se puede cambiar", match: "Elige entre varios casos", defer: "Ejecuta algo al salir del bloque",
};

// ------------------------------------------------------------------ librería estándar
async function loadStd() {
    if (stdCache) return stdCache;
    const data = await lichJson(["ide", "std"]);
    stdCache = data || { modules: {}, keywords: [], builtins: {} };
    return stdCache;
}
async function loadEnv() {
    if (envCache) return envCache;
    envCache = await lichJson(["ide", "env"]);
    return envCache;
}

function moduleAliases(text) {
    // use vulkan as vk   ·   use math   ·   from math use sqrt
    const map = {};
    for (const m of text.matchAll(/^\s*use\s+([\w.]+)(?:\s+as\s+(\w+))?/gm)) {
        const mod = m[1].split(".").pop();
        map[m[2] || mod] = mod;
    }
    return map;
}

// ------------------------------------------------------------------ diagnósticos
async function check(doc) {
    if (!doc || doc.languageId !== LANG || doc.uri.scheme !== "file") return;
    if (!vscode.workspace.getConfiguration("lich").get("checkOnSave", true)) return;
    const res = await lichJson(["check", "--json", doc.fileName], path.dirname(doc.fileName));
    if (!res) return;
    const byFile = new Map();
    for (const d of res) {
        const file = d.file || doc.fileName;
        const line = Math.max(0, (d.line || 1) - 1);
        const col = Math.max(0, (d.col || 1) - 1);
        let end = col + 1;
        try {
            const text = file === doc.fileName ? doc.lineAt(line).text : "";
            const m = /^[\w.]+/.exec(text.slice(col));
            if (m) end = col + m[0].length;
        } catch (e) { /* línea fuera de rango */ }
        let msg = d.message.charAt(0).toUpperCase() + d.message.slice(1);
        if (d.hint) msg += "\n💡 " + d.hint;
        const diag = new vscode.Diagnostic(new vscode.Range(line, col, line, end), msg,
            d.severity === "warning" ? vscode.DiagnosticSeverity.Warning : vscode.DiagnosticSeverity.Error);
        diag.source = "lich";
        if (d.code) diag.code = { value: d.code, target: vscode.Uri.parse(`command:lich.explain?${encodeURIComponent(JSON.stringify([d.code]))}`) };
        if (!byFile.has(file)) byFile.set(file, []);
        byFile.get(file).push(diag);
    }
    diagnostics.set(doc.uri, byFile.get(doc.fileName) || []);
    for (const [file, list] of byFile) if (file !== doc.fileName) diagnostics.set(vscode.Uri.file(file), list);
}

// ------------------------------------------------------------------ barra de estado
async function updateStatus() {
    const lich = findLich();
    if (!lich) {
        status.text = "$(warning) Lich: no encontrado";
        status.tooltip = "No se encontró la orden lich. Instala Lich o indica su ruta en el ajuste lich.path";
        status.command = "lich.setup";
        status.show();
        return;
    }
    envCache = null;
    const env = await loadEnv();
    if (!env) { status.text = "$(circle-filled) Lich"; status.show(); return; }
    status.text = `$(circle-filled) Lich ${env.version}${env.env ? " · entorno" : ""}`;
    status.tooltip = `Versión elegida por: ${env.source}\nCarpeta: ${env.root}\n${env.env ? "Entorno virtual: " + env.env + "\n" : ""}Encontrado vía: ${lich.how}\n\nClic para cambiar de versión`;
    status.command = "lich.selectVersion";
    status.show();
}

// ------------------------------------------------------------------ comandos
function terminal() {
    let t = vscode.window.terminals.find((x) => x.name === "Lich");
    if (!t) t = vscode.window.createTerminal({ name: "Lich", env: envFor() });
    t.show(true);
    return t;
}
function quote(s) { return /\s/.test(s) ? `"${s}"` : s; }
function lichCommandLine(args) {
    const lich = findLich();
    if (!lich) { vscode.window.showErrorMessage("No se encontró Lich. Instálalo o configura lich.path."); return null; }
    const amp = process.platform === "win32" && (vscode.env.shell || "").toLowerCase().includes("powershell") ? "& " : "";
    return amp + [lich.cmd].concat(lich.args).map(quote).join(" ") + " " + args.map(quote).join(" ");
}
async function runInTerminal(sub, extra) {
    const ed = vscode.window.activeTextEditor;
    if (ed && ed.document.isDirty) await ed.document.save();
    const target = ed && ed.document.languageId === LANG ? [ed.document.fileName] : [];
    const line = lichCommandLine([sub].concat(target, extra || []));
    if (line) terminal().sendText(line);
}

async function selectVersion() {
    const data = await lichJson(["versions", "--json"]);
    if (!data) { vscode.window.showErrorMessage("No se pudieron leer las versiones de Lich"); return; }
    const items = data.installed.map((v) => ({ label: v, description: v === data.active ? "en uso" : "" }));
    const pick = await vscode.window.showQuickPick(items, { placeHolder: "Versión de Lich para esta carpeta (crea .lich-version)" });
    if (!pick) return;
    await runLich(["use", pick.label], workspaceRoot());
    lichCache = null; stdCache = null;
    updateStatus();
    vscode.window.showInformationMessage(`Esta carpeta usará Lich ${pick.label}`);
}

async function createEnv() {
    const root = workspaceRoot();
    if (!root) { vscode.window.showWarningMessage("Abre primero una carpeta"); return; }
    const r = await runLich(["env", "create"], root);
    if (r.code === 0) { lichCache = null; updateStatus(); vscode.window.showInformationMessage("Entorno virtual creado en .lich-env (VS Code ya lo usa)"); }
    else vscode.window.showErrorMessage("No se pudo crear el entorno: " + (r.err || r.out));
}

async function explain(code) {
    if (!code) code = await vscode.window.showInputBox({ prompt: "Código de error (por ejemplo E0201)" });
    if (!code) return;
    const r = await runLich(["--no-color", "explain", code]);
    output.clear(); output.appendLine(r.out || r.err); output.show(true);
}

async function formatDocument(doc) {
    const tmp = path.join(os.tmpdir(), "lich-fmt-" + process.pid + ".lich");
    fs.writeFileSync(tmp, doc.getText(), "utf8");
    const r = await runLich(["fmt", tmp]);
    if (r.code !== 0) return [];
    const text = fs.readFileSync(tmp, "utf8");
    try { fs.unlinkSync(tmp); } catch (e) { /* */ }
    if (text === doc.getText()) return [];
    const all = new vscode.Range(doc.positionAt(0), doc.positionAt(doc.getText().length));
    return [vscode.TextEdit.replace(all, text)];
}

// ================================================================== funciones de equipo / empresa
// Tareas, CodeLens, explorador de pruebas, depuración con gdb, arreglos rápidos,
// símbolos del proyecto, referencias, renombrar y ayuda de firmas.

// ------------------------------------------------------------------ archivos .lich del proyecto
async function workspaceFiles() {
    const uris = await vscode.workspace.findFiles("**/*.lich", "{**/build/**,**/dist/**,**/.lich-env/**,**/node_modules/**}", 5000);
    return uris;
}

async function readDoc(uri) {
    const open = vscode.workspace.textDocuments.find((d) => d.uri.toString() === uri.toString());
    if (open) return open.getText();
    try { return Buffer.from(await vscode.workspace.fs.readFile(uri)).toString("utf8"); } catch (e) { return ""; }
}

// Quita textos y comentarios (sustituyéndolos por espacios) para buscar nombres sin falsos positivos.
function codeOnly(line) {
    let out = "", inStr = false, raw = false;
    for (let i = 0; i < line.length; i++) {
        const c = line[i];
        if (!inStr && (c === "#" || (c === "/" && line[i + 1] === "/"))) { out += " ".repeat(line.length - i); break; }
        if (!inStr && c === '"') { inStr = true; raw = i > 0 && line[i - 1] === "r"; out += " "; continue; }
        if (inStr) {
            if (c === "\\" && !raw) { out += "  "; i++; continue; }
            if (c === '"') inStr = false;
            out += " "; continue;
        }
        out += c;
    }
    return out;
}

function wordRanges(text, name) {
    const res = [];
    const re = new RegExp("(?<![\\w$.])" + name.replace(/[.*+?^${}()|[\]\\]/g, "\\// ------------------------------------------------------------------ activación") + "(?!\\w)", "g");
    const reMember = new RegExp("(?<=\\.)" + name.replace(/[.*+?^${}()|[\]\\]/g, "\\// ------------------------------------------------------------------ activación") + "(?!\\w)", "g");
    text.split(/\r?\n/).forEach((line, i) => {
        const code = codeOnly(line);
        for (const r of [re, reMember]) {
            r.lastIndex = 0;
            let m;
            while ((m = r.exec(code))) res.push(new vscode.Range(i, m.index, i, m.index + name.length));
        }
    });
    return res;
}

// ------------------------------------------------------------------ tareas (Ctrl+Shift+B, Terminal → Ejecutar tarea)
function makeTask(cmd, args, label, group, folder) {
    const lich = findLich();
    const exec = new vscode.ProcessExecution(lich ? lich.cmd : "lich", (lich ? lich.args : []).concat([cmd], args), {
        cwd: folder ? folder.uri.fsPath : workspaceRoot() || undefined,
        env: { LICH_ERROR_FORMAT: "short", NO_COLOR: "1" },
    });
    const t = new vscode.Task({ type: "lich", command: cmd, args }, folder || vscode.TaskScope.Workspace, label, "lich", exec, ["$lich", "$lich-aviso"]);
    if (group) t.group = group;
    return t;
}

const taskProvider = {
    provideTasks() {
        const f = (vscode.workspace.workspaceFolders || [])[0];
        return [
            makeTask("build", [], "compilar (debug)", vscode.TaskGroup.Build, f),
            makeTask("build", ["--release"], "compilar (release)", vscode.TaskGroup.Build, f),
            makeTask("run", [], "ejecutar", undefined, f),
            makeTask("test", [], "pruebas", vscode.TaskGroup.Test, f),
            makeTask("check", [], "comprobar errores", undefined, f),
            makeTask("fmt", [], "formatear el proyecto", undefined, f),
            makeTask("bench", [], "medir rendimiento (bench)", undefined, f),
        ];
    },
    resolveTask(task) {
        const d = task.definition;
        if (!d.command) return undefined;
        return makeTask(d.command, d.args || [], task.name, task.group, task.scope);
    },
};

// ------------------------------------------------------------------ CodeLens: ▶ Ejecutar  🐞 Depurar  ⚗ Probar
const TEST_RE = /^(\s*)test\s+"((?:[^"\\]|\\.)*)"/;
const BENCH_RE = /^\s*bench\s+"((?:[^"\\]|\\.)*)"/;
const codeLensProvider = {
    provideCodeLenses(doc) {
        const lenses = [];
        for (let i = 0; i < doc.lineCount; i++) {
            const t = doc.lineAt(i).text;
            const r = new vscode.Range(i, 0, i, t.length);
            if (/^(?:pub\s+)?fn\s+main\s*\(/.test(t)) {
                lenses.push(new vscode.CodeLens(r, { title: "▶ Ejecutar", command: "lich.run" }));
                lenses.push(new vscode.CodeLens(r, { title: "🐞 Depurar", command: "lich.debug" }));
            }
            const m = TEST_RE.exec(t);
            if (m) lenses.push(new vscode.CodeLens(r, { title: "⚗ Ejecutar prueba", command: "lich.runTest", arguments: [doc.uri, m[2]] }));
            const b = BENCH_RE.exec(t);
            if (b) lenses.push(new vscode.CodeLens(r, { title: "⏱ Medir", command: "lich.bench" }));
        }
        return lenses;
    },
};

// ------------------------------------------------------------------ explorador de pruebas (Testing)
let testController;

function parseTests(text) {
    const out = [];
    text.split(/\r?\n/).forEach((line, i) => { const m = TEST_RE.exec(line); if (m) out.push({ name: m[2], line: i }); });
    return out;
}

function refreshFileTests(uri, text) {
    if (!testController) return;
    const tests = parseTests(text);
    const id = uri.toString();
    if (!tests.length) { testController.items.delete(id); return; }
    let file = testController.items.get(id);
    if (!file) {
        file = testController.createTestItem(id, vscode.workspace.asRelativePath(uri), uri);
        testController.items.add(file);
    }
    file.children.replace(tests.map((t) => {
        const it = testController.createTestItem(id + "::" + t.name, t.name, uri);
        it.range = new vscode.Range(t.line, 0, t.line, 0);
        return it;
    }));
}

async function discoverTests() {
    for (const uri of await workspaceFiles()) refreshFileTests(uri, await readDoc(uri));
}

async function runTests(request, token) {
    const run = testController.createTestRun(request);
    const queue = [];
    const add = (item) => { if (item.children.size) item.children.forEach(add); else queue.push(item); };
    if (request.include) request.include.forEach(add); else testController.items.forEach(add);
    // agrupar por archivo: una compilación por archivo
    const byFile = new Map();
    for (const it of queue) {
        if (request.exclude && request.exclude.includes(it)) continue;
        const key = it.uri.fsPath;
        if (!byFile.has(key)) byFile.set(key, []);
        byFile.get(key).push(it);
        run.started(it);
    }
    for (const [file, items] of byFile) {
        if (token.isCancellationRequested) break;
        const filter = items.length === 1 ? ["--filter", items[0].label] : [];
        const t0 = Date.now();
        const r = await runLich(["test", file].concat(filter), path.dirname(file));
        const out = (r.out + "\n" + r.err).replace(/\x1b\[[0-9;]*m/g, "");
        run.appendOutput(out.replace(/\r?\n/g, "\r\n"));
        const ms = Date.now() - t0;
        for (const it of items) {
            const esc = it.label.replace(/[.*+?^${}()|[\]\\]/g, "\\// ------------------------------------------------------------------ activación");
            if (new RegExp("\\[ok\\]\\s+" + esc + "\\s*$", "m").test(out) || new RegExp("✓ " + esc + "\\s*$", "m").test(out)) run.passed(it, ms);
            else if (new RegExp("\\[FALLO\\]\\s+" + esc + "\\s*$", "m").test(out) || new RegExp("✗ " + esc + "\\s*$", "m").test(out)) {
                const msg = new vscode.TestMessage(out.split(/\r?\n/).filter((l) => /panic|assert|falló|error/i.test(l)).slice(0, 8).join("\n") || "la prueba falló");
                msg.location = new vscode.Location(it.uri, it.range);
                run.failed(it, msg, ms);
            } else {
                run.errored(it, new vscode.TestMessage(r.code === 0 ? "no se encontró el resultado de la prueba" : "no compiló:\n" + out.slice(0, 2000)));
            }
        }
    }
    run.end();
}

// ------------------------------------------------------------------ depuración (gdb + extensión C/C++)
function findGdb() {
    const cfg = vscode.workspace.getConfiguration("lich").get("debugger.path");
    if (cfg) return cfg;
    const p = onPath("gdb");
    if (p) return p;
    for (const c of ["C:\\msys64\\ucrt64\\bin\\gdb.exe", "C:\\msys64\\mingw64\\bin\\gdb.exe", "/usr/bin/gdb", "/usr/local/bin/gdb"]) if (exists(c)) return c;
    return null;
}

const debugProvider = {
    provideDebugConfigurations() {
        return [{ type: "lich", request: "launch", name: "Lich: depurar", program: "${file}", args: [], cwd: "${workspaceFolder}" }];
    },
    async resolveDebugConfiguration(folder, config) {
        if (!config.type && !config.request) {
            const ed = vscode.window.activeTextEditor;
            if (!ed || ed.document.languageId !== LANG) return undefined;
            config = { type: "lich", request: "launch", name: "Lich: depurar", program: ed.document.fileName, args: [] };
        }
        if (!vscode.extensions.getExtension("ms-vscode.cpptools")) {
            const pick = await vscode.window.showErrorMessage("Para depurar Lich paso a paso hace falta la extensión C/C++ de Microsoft (usa gdb por debajo).", "Instalarla");
            if (pick) vscode.commands.executeCommand("workbench.extensions.installExtension", "ms-vscode.cpptools");
            return undefined;
        }
        const gdb = findGdb();
        if (!gdb) { vscode.window.showErrorMessage("No se encontró gdb. Instálalo (en Windows: pacman -S mingw-w64-ucrt-x86_64-gdb en MSYS2) o indica su ruta en lich.debugger.path."); return undefined; }
        let program = config.program || "${file}";
        if (program === "${file}") program = vscode.window.activeTextEditor ? vscode.window.activeTextEditor.document.fileName : "";
        const ed = vscode.window.activeTextEditor;
        if (ed && ed.document.isDirty) await ed.document.save();
        const exe = path.join(os.tmpdir(), "lich-debug", path.basename(program, ".lich") + (process.platform === "win32" ? ".exe" : ""));
        fs.mkdirSync(path.dirname(exe), { recursive: true });
        const r = await vscode.window.withProgress({ location: vscode.ProgressLocation.Window, title: "Lich: compilando con símbolos de depuración…" },
            () => runLich(["build", "--debug", program, "-o", exe], path.dirname(program)));
        if (r.code !== 0) {
            output.clear(); output.appendLine(r.err || r.out); output.show(true);
            vscode.window.showErrorMessage("No se pudo compilar para depurar: revisa los errores en la salida «Lich».");
            return undefined;
        }
        // las directivas #line del C generado apuntan al .lich: los puntos de parada van en tu código
        return {
            type: "cppdbg", request: "launch", name: config.name || "Lich: depurar", program: exe, args: config.args || [],
            cwd: config.cwd || path.dirname(program), MIMode: "gdb", miDebuggerPath: gdb, stopAtEntry: !!config.stopAtEntry,
            externalConsole: false, setupCommands: [{ text: "-enable-pretty-printing", ignoreFailures: true }],
        };
    },
};

// ------------------------------------------------------------------ arreglos rápidos
const codeActionProvider = {
    provideCodeActions(doc, range, ctx) {
        const acts = [];
        for (const d of ctx.diagnostics) {
            if (d.source !== "lich") continue;
            const m = /¿quisiste decir '([^']+)'\?/.exec(d.message);
            if (m) {
                const a = new vscode.CodeAction(`Cambiar por '${m[1]}'`, vscode.CodeActionKind.QuickFix);
                a.edit = new vscode.WorkspaceEdit();
                a.edit.replace(doc.uri, d.range, m[1]);
                a.diagnostics = [d];
                a.isPreferred = true;
                acts.push(a);
            }
            const code = d.code && (d.code.value || d.code);
            if (code) {
                const e = new vscode.CodeAction(`Explicar ${code}`, vscode.CodeActionKind.QuickFix);
                e.command = { command: "lich.explain", title: "Explicar", arguments: [code] };
                e.diagnostics = [d];
                acts.push(e);
            }
        }
        return acts;
    },
};

// ------------------------------------------------------------------ símbolos de todo el proyecto (Ctrl+T)
const workspaceSymbolProvider = {
    async provideWorkspaceSymbols(query) {
        const q = (query || "").toLowerCase();
        const res = [];
        for (const uri of await workspaceFiles()) {
            const syms = parseSymbols(await readDoc(uri));
            const push = (s, container) => {
                if (!q || s.name.toLowerCase().includes(q))
                    res.push(new vscode.SymbolInformation(s.name, SYM_KIND[s.kind] || vscode.SymbolKind.Variable, container || "", new vscode.Location(uri, new vscode.Position(s.line, s.col))));
            };
            for (const s of syms) { push(s); for (const m of s.members || []) push(m, s.name); }
            if (res.length > 2000) break;
        }
        return res;
    },
};

// ------------------------------------------------------------------ referencias (Mayús+F12) y renombrar (F2)
const referenceProvider = {
    async provideReferences(doc, pos) {
        const r = doc.getWordRangeAtPosition(pos);
        if (!r) return [];
        const name = doc.getText(r);
        const out = [];
        for (const uri of await workspaceFiles()) for (const rr of wordRanges(await readDoc(uri), name)) out.push(new vscode.Location(uri, rr));
        return out;
    },
};

// Líneas [desde, hasta] de la función (fn/init/deinit/prop/op/test/bench) que contiene la línea dada.
function localScope(doc, line) {
    const head = /^(\s*)(?:pub\s+|private\s+|priv\s+)?(?:(?:inline|noinline|hot|cold|unchecked|export)\s+)*(fn|init|deinit|prop|op|test|bench)\b/;
    let start = 0, indent = 0;
    for (let i = line; i >= 0; i--) {
        const m = head.exec(doc.lineAt(i).text);
        if (m) { start = i; indent = m[1].length; break; }
    }
    let end = doc.lineCount - 1;
    for (let i = start + 1; i < doc.lineCount; i++) {
        const t = doc.lineAt(i).text;
        if (!t.trim()) continue;
        if (t.length - t.trimStart().length <= indent) { end = i - 1; break; }
    }
    return [start, end];
}

const RESERVED = new Set(["fn", "let", "var", "const", "struct", "enum", "if", "elif", "else", "while", "for", "in", "loop", "break", "continue", "return", "match", "use", "from", "as", "and", "or", "not", "true", "false", "nil", "defer", "new", "sizeof"]);
const renameProvider = {
    prepareRename(doc, pos) {
        const r = doc.getWordRangeAtPosition(pos);
        if (!r) throw new Error("coloca el cursor sobre un nombre");
        const w = doc.getText(r);
        if (RESERVED.has(w)) throw new Error(`'${w}' es una palabra reservada de Lich`);
        if (codeOnly(doc.lineAt(pos.line).text).slice(r.start.character, r.end.character).trim() !== w) throw new Error("no se puede renombrar dentro de textos o comentarios");
        return r;
    },
    async provideRenameEdits(doc, pos, newName) {
        if (!/^[A-Za-z_\u00C0-\uFFFF][\w\u00C0-\uFFFF]*$/.test(newName) || RESERVED.has(newName)) throw new Error(`'${newName}' no es un nombre válido`);
        const r = doc.getWordRangeAtPosition(pos);
        const name = doc.getText(r);
        const edit = new vscode.WorkspaceEdit();
        // ¿es un nombre global (función, clase, campo, método, constante)? -> todo el proyecto
        const files = await workspaceFiles();
        if (!files.some((u) => u.toString() === doc.uri.toString())) files.push(doc.uri);
        let global = false;
        const textOf = async (uri) => uri.toString() === doc.uri.toString() ? doc.getText() : readDoc(uri);
        for (const uri of files) {
            for (const sym of parseSymbols(await textOf(uri))) {
                if (sym.name === name || (sym.members || []).some((m) => m.name === name)) { global = true; break; }
            }
            if (global) break;
        }
        if (global) {
            for (const uri of files) for (const rr of wordRanges(await textOf(uri), name)) edit.replace(uri, rr, newName);
            return edit;
        }
        // nombre local (variable o parámetro): sólo dentro de la función que contiene el cursor
        const [a, b] = localScope(doc, pos.line);
        for (const rr of wordRanges(doc.getText(), name)) if (rr.start.line >= a && rr.start.line <= b) edit.replace(doc.uri, rr, newName);
        return edit;
    },
};

// ------------------------------------------------------------------ ayuda de firmas al escribir "("
const signatureProvider = {
    async provideSignatureHelp(doc, pos) {
        const before = codeOnly(doc.lineAt(pos.line).text.slice(0, pos.character));
        let depth = 0, i = before.length - 1, commas = 0;
        for (; i >= 0; i--) {
            const c = before[i];
            if (c === ")" || c === "]") depth++;
            else if (c === "(" || c === "[") { if (depth === 0) break; depth--; }
            else if (c === "," && depth === 0) commas++;
        }
        if (i < 0 || before[i] !== "(") return null;
        const m = /([A-Za-z_][\w]*)(?:\.([A-Za-z_][\w]*))?\s*$/.exec(before.slice(0, i));
        if (!m) return null;
        let sig = null, doc_ = "";
        const std = await loadStd();
        if (m[2]) {
            const mod = moduleAliases(doc.getText())[m[1]];
            const s = mod && std.modules[mod] && std.modules[mod].symbols.find((x) => x.name === m[2]);
            if (s) { sig = s.signature; doc_ = s.doc || ""; }
        }
        const name = m[2] || m[1];
        if (!sig) {
            for (const s of parseSymbols(doc.getText())) {
                for (const c of [s].concat(s.members || [])) if (c.name === name && /\(/.test(c.signature)) { sig = c.signature; doc_ = c.doc || ""; }
                if (s.name === name && s.kind === "class") {
                    const init = (s.members || []).find((x) => x.kind === "constructor" && x.name === "init");
                    if (init) { sig = name + init.signature.slice(4); doc_ = s.doc || ""; }
                }
            }
        }
        if (!sig && std.builtins && std.builtins[name]) sig = name + "(…)  — " + std.builtins[name];
        if (!sig) return null;
        const info = new vscode.SignatureInformation(sig, new vscode.MarkdownString(doc_));
        const inner = (/\(([^)]*)\)/.exec(sig) || [, ""])[1];
        info.parameters = inner ? inner.split(",").map((p) => new vscode.ParameterInformation(p.trim())) : [];
        const help = new vscode.SignatureHelp();
        help.signatures = [info];
        help.activeSignature = 0;
        help.activeParameter = Math.min(commas, Math.max(0, info.parameters.length - 1));
        return help;
    },
};

function activatePro(context) {
    const sub = (x) => context.subscriptions.push(x);
    sub(vscode.tasks.registerTaskProvider("lich", taskProvider));
    sub(vscode.languages.registerCodeLensProvider(LANG, codeLensProvider));
    sub(vscode.languages.registerCodeActionsProvider(LANG, codeActionProvider, { providedCodeActionKinds: [vscode.CodeActionKind.QuickFix] }));
    sub(vscode.languages.registerWorkspaceSymbolProvider(workspaceSymbolProvider));
    sub(vscode.languages.registerReferenceProvider(LANG, referenceProvider));
    sub(vscode.languages.registerRenameProvider(LANG, renameProvider));
    sub(vscode.languages.registerSignatureHelpProvider(LANG, signatureProvider, "(", ","));
    sub(vscode.debug.registerDebugConfigurationProvider("lich", debugProvider));
    sub(vscode.debug.registerDebugConfigurationProvider("lich", debugProvider, vscode.DebugConfigurationProviderTriggerKind.Dynamic));

    testController = vscode.tests.createTestController("lichTests", "Pruebas de Lich");
    sub(testController);
    testController.createRunProfile("Ejecutar", vscode.TestRunProfileKind.Run, runTests, true);
    testController.refreshHandler = () => discoverTests();
    discoverTests();
    sub(vscode.workspace.onDidChangeTextDocument((e) => { if (e.document.languageId === LANG) refreshFileTests(e.document.uri, e.document.getText()); }));
    sub(vscode.workspace.onDidOpenTextDocument((d) => { if (d.languageId === LANG) refreshFileTests(d.uri, d.getText()); }));
    const watcher = vscode.workspace.createFileSystemWatcher("**/*.lich");
    sub(watcher);
    watcher.onDidCreate(async (u) => refreshFileTests(u, await readDoc(u)));
    watcher.onDidChange(async (u) => refreshFileTests(u, await readDoc(u)));
    watcher.onDidDelete((u) => testController.items.delete(u.toString()));

    const reg = (id, fn) => sub(vscode.commands.registerCommand(id, fn));
    reg("lich.debug", () => vscode.debug.startDebugging(undefined, { type: "lich", request: "launch", name: "Lich: depurar", program: "${file}" }));
    reg("lich.bench", () => runInTerminal("bench"));
    reg("lich.runTest", async (uri, name) => {
        const doc = await vscode.workspace.openTextDocument(uri);
        if (doc.isDirty) await doc.save();
        const l = lichCommandLine(["test", uri.fsPath, "--filter", name]);
        if (l) terminal().sendText(l);
    });
}

// ------------------------------------------------------------------ activación
function activate(context) {
    diagnostics = vscode.languages.createDiagnosticCollection("lich");
    output = vscode.window.createOutputChannel("Lich");
    status = vscode.window.createStatusBarItem(vscode.StatusBarAlignment.Left, 50);
    context.subscriptions.push(diagnostics, output, status);

    const reg = (id, fn) => context.subscriptions.push(vscode.commands.registerCommand(id, fn));
    reg("lich.run", () => runInTerminal("run"));
    reg("lich.build", () => runInTerminal("build", ["--release"]));
    reg("lich.check", () => runInTerminal("check"));
    reg("lich.test", () => runInTerminal("test"));
    reg("lich.selectVersion", selectVersion);
    reg("lich.createEnv", createEnv);
    reg("lich.explain", explain);
    reg("lich.docs", () => { const l = lichCommandLine(["docs"]); if (l) terminal().sendText(l); });
    reg("lich.newProject", async () => {
        const name = await vscode.window.showInputBox({ prompt: "Nombre del proyecto" });
        if (!name) return;
        const tpl = await vscode.window.showQuickPick(["app", "game", "platformer", "topdown", "web", "desktop", "engine", "lib"], { placeHolder: "Plantilla" });
        const l = lichCommandLine(["new", name, "-t", tpl || "app"]);
        if (l) terminal().sendText(l);
    });
    reg("lich.setup", () => vscode.env.openExternal(vscode.Uri.parse("https://github.com/lich-lang/lich#instalación")));
    reg("lich.restart", () => { lichCache = null; stdCache = null; envCache = null; updateStatus(); });

    context.subscriptions.push(
        vscode.workspace.onDidSaveTextDocument(check),
        vscode.workspace.onDidOpenTextDocument(check),
        vscode.workspace.onDidCloseTextDocument((d) => diagnostics.delete(d.uri)),
        vscode.workspace.onDidChangeConfiguration((e) => { if (e.affectsConfiguration("lich")) { lichCache = null; updateStatus(); } }),
    );

    // autocompletado
    context.subscriptions.push(vscode.languages.registerCompletionItemProvider(LANG, {
        async provideCompletionItems(doc, pos) {
            const before = doc.lineAt(pos.line).text.slice(0, pos.character);
            const std = await loadStd();
            const items = [];
            const useMatch = /^\s*(use|from)\s+[\w]*$/.exec(before);
            if (useMatch) {
                for (const [name, mod] of Object.entries(std.modules)) {
                    const it = new vscode.CompletionItem(name, vscode.CompletionItemKind.Module);
                    it.documentation = new vscode.MarkdownString(mod.doc || "");
                    items.push(it);
                }
                return items;
            }
            const dot = /([A-Za-z_][\w]*)\.\w*$/.exec(before);
            const syms = parseSymbols(doc.getText());
            if (dot) {
                const aliases = moduleAliases(doc.getText());
                const modName = aliases[dot[1]];
                if (modName && std.modules[modName]) {
                    for (const s of std.modules[modName].symbols) {
                        const it = new vscode.CompletionItem(s.name, KIND_ICON[s.kind] || vscode.CompletionItemKind.Function);
                        it.detail = s.signature;
                        if (s.doc) it.documentation = new vscode.MarkdownString(s.doc);
                        items.push(it);
                    }
                    return items;
                }
                // miembros de clases/structs del archivo (self. y objetos)
                const seen = new Set();
                for (const s of syms) {
                    for (const m of s.members || []) {
                        if (seen.has(m.name) || m.kind === "constructor") continue;
                        seen.add(m.name);
                        const it = new vscode.CompletionItem(m.name, KIND_ICON[m.kind]);
                        it.detail = `${s.name}.${m.signature}`;
                        if (m.doc) it.documentation = new vscode.MarkdownString(m.doc);
                        items.push(it);
                    }
                }
                for (const extra of ["len", "push", "pop", "clear", "contains", "index_of", "join", "sort", "map", "filter", "to_str", "to_int", "to_float", "upper", "lower", "trim", "split", "replace", "starts_with", "ends_with", "has", "get", "keys", "values", "remove"]) {
                    if (!seen.has(extra)) items.push(new vscode.CompletionItem(extra, vscode.CompletionItemKind.Method));
                }
                return items;
            }
            for (const k of std.keywords || []) {
                const it = new vscode.CompletionItem(k, vscode.CompletionItemKind.Keyword);
                if (KEYWORD_DOCS[k]) it.documentation = KEYWORD_DOCS[k];
                items.push(it);
            }
            for (const [b, d] of Object.entries(std.builtins || {})) {
                const it = new vscode.CompletionItem(b, vscode.CompletionItemKind.Function);
                it.detail = d;
                items.push(it);
            }
            for (const s of syms) {
                const it = new vscode.CompletionItem(s.name, KIND_ICON[s.kind] || vscode.CompletionItemKind.Text);
                it.detail = s.signature;
                if (s.doc) it.documentation = new vscode.MarkdownString(s.doc);
                items.push(it);
            }
            for (const t of ["int", "float", "str", "bool", "i32", "i64", "f32", "f64", "u8", "u32", "List", "Map", "Array"]) {
                items.push(new vscode.CompletionItem(t, vscode.CompletionItemKind.TypeParameter));
            }
            for (const name of Object.keys(moduleAliases(doc.getText()))) items.push(new vscode.CompletionItem(name, vscode.CompletionItemKind.Module));
            return items;
        },
    }, "."));

    // información al pasar el ratón
    context.subscriptions.push(vscode.languages.registerHoverProvider(LANG, {
        async provideHover(doc, pos) {
            const range = doc.getWordRangeAtPosition(pos, /[A-Za-z_][\w]*(\.[A-Za-z_][\w]*)?/);
            if (!range) return null;
            const word = doc.getText(range);
            const std = await loadStd();
            const md = new vscode.MarkdownString();
            if (word.includes(".")) {
                const [a, b] = word.split(".");
                const mod = moduleAliases(doc.getText())[a];
                if (mod && std.modules[mod]) {
                    const s = std.modules[mod].symbols.find((x) => x.name === b);
                    if (s) { md.appendCodeblock(s.signature, LANG); if (s.doc) md.appendMarkdown(s.doc); return new vscode.Hover(md, range); }
                }
            }
            const name = word.split(".").pop();
            if (KEYWORD_DOCS[name]) { md.appendMarkdown(`**${name}** — ${KEYWORD_DOCS[name]}`); return new vscode.Hover(md); }
            if (std.builtins && std.builtins[name]) { md.appendMarkdown(std.builtins[name]); return new vscode.Hover(md); }
            for (const s of parseSymbols(doc.getText())) {
                const cands = [s].concat(s.members || []);
                for (const c of cands) {
                    if (c.name === name) { md.appendCodeblock(c.signature, LANG); if (c.doc) md.appendMarkdown(c.doc); return new vscode.Hover(md); }
                }
            }
            if (std.modules[name]) { md.appendMarkdown(`**módulo ${name}** — ${std.modules[name].doc.split("\n")[0]}`); return new vscode.Hover(md); }
            return null;
        },
    }));

    // ir a la definición
    context.subscriptions.push(vscode.languages.registerDefinitionProvider(LANG, {
        async provideDefinition(doc, pos) {
            const range = doc.getWordRangeAtPosition(pos);
            if (!range) return null;
            const name = doc.getText(range);
            const lineText = doc.lineAt(pos.line).text;
            const qual = new RegExp("([A-Za-z_]\\w*)\\." + name + "\\b").exec(lineText);
            if (qual) {
                const mod = moduleAliases(doc.getText())[qual[1]];
                const env = await loadEnv();
                const std = await loadStd();
                if (mod && env && std.modules[mod]) {
                    const s = std.modules[mod].symbols.find((x) => x.name === name);
                    const file = path.join(env.root, "std", mod + ".lich");
                    if (s && exists(file)) return new vscode.Location(vscode.Uri.file(file), new vscode.Position(s.line - 1, 0));
                }
            }
            for (const s of parseSymbols(doc.getText())) {
                if (s.name === name) return new vscode.Location(doc.uri, new vscode.Position(s.line, s.col));
                for (const m of s.members || []) if (m.name === name) return new vscode.Location(doc.uri, new vscode.Position(m.line, m.col));
            }
            return null;
        },
    }));

    // esquema del archivo (Outline)
    context.subscriptions.push(vscode.languages.registerDocumentSymbolProvider(LANG, {
        provideDocumentSymbols(doc) {
            const mk = (s) => {
                const r = new vscode.Range(s.line, 0, s.line, doc.lineAt(s.line).text.length);
                const d = new vscode.DocumentSymbol(s.name, s.signature, SYM_KIND[s.kind] || vscode.SymbolKind.Variable, r, r);
                d.children = (s.members || []).map(mk);
                return d;
            };
            return parseSymbols(doc.getText()).map(mk);
        },
    }));

    // formateo (lich fmt)
    context.subscriptions.push(vscode.languages.registerDocumentFormattingEditProvider(LANG, { provideDocumentFormattingEdits: formatDocument }));

    activatePro(context);
    updateStatus();
    vscode.workspace.textDocuments.forEach(check);
}

function deactivate() { }

module.exports = { activate, deactivate, _test: { parseSymbols, moduleAliases, findLich, lichJson, codeOnly, wordRanges, parseTests, localScope } };
