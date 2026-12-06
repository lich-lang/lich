# Construye los instaladores de Lich en dist\:
#   LichSetup-<versión>.exe          universal (elige x64 / ARM64 al instalar; detecta la máquina)
#   LichSetup-<versión>-x64.exe      edición x64
#   LichSetup-<versión>-arm64.exe    edición ARM64 (Windows on ARM)
#   Lich-<versión>-portable.zip      sin instalar: descomprimir y usar bin\lich.exe
# Uso:  powershell -ExecutionPolicy Bypass -File installer\build.ps1
# Requiere sólo .NET Framework 4.x (incluido en Windows 10/11, también en ARM64).
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$verText = (Get-Content "$root\VERSION" -Raw).Trim()
if ($verText -match '^(\d+\.\d+\.\d+)\s+([A-Za-z-]+)\.(\d+)$') { $slug = "$($Matches[1])-$($Matches[2].ToLower())$(if ($Matches[3] -ne '0') { '.' + $Matches[3] })" } else { $slug = $verText }
$csc = "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
if (-not (Test-Path $csc)) { $csc = "$env:WINDIR\Microsoft.NET\Framework\v4.0.30319\csc.exe" }
$work = Join-Path $env:TEMP "lich-installer-build"
$stage = Join-Path $work "payload"
Write-Host "  Lich $verText — construyendo instaladores" -ForegroundColor Gray

if (Test-Path $work) { Remove-Item -Recurse -Force $work }
New-Item -ItemType Directory -Force "$stage\bin" | Out-Null

# 1. documentación web (un solo HTML que funciona sin conexión)
Push-Location $root; python "$root\compiler\lich.py" run -q tools\build_docs.lich | Out-Null; Pop-Location

# 2. lanzador lich.exe, escrito en Lich (installer\launcher\main.lich): x64 y, si hay Zig, ARM64 nativo.
#    Si no se puede compilar, se usa el lanzador de respaldo en C# (Launcher.cs).
$lich = "$root\compiler\lich.py"
# estas dos órdenes pueden fallar sin que sea un error (el lanzador ARM64 necesita Zig): PowerShell no debe parar
$ErrorActionPreference = "Continue"
python $lich build "$root\installer\launcher\main.lich" --release --target windows-x64 -o "$stage\bin\lich.exe" 2>&1 | Out-Null
if ($LASTEXITCODE -ne 0) {
    Write-Host "  ! lanzador en Lich no disponible: uso el de respaldo (C#)" -ForegroundColor Yellow
    & $csc /nologo /target:exe /optimize+ /platform:anycpu "/out:$stage\bin\lich.exe" "/win32icon:$root\assets\lich.ico" "$PSScriptRoot\Launcher.cs"
    if ($LASTEXITCODE -ne 0) { throw "falló la compilación del lanzador" }
}
python $lich build "$root\installer\launcher\main.lich" --release --target windows-arm64 -o "$stage\bin\lich-arm64.exe" 2>&1 | Out-Null
if ($LASTEXITCODE -ne 0) { Remove-Item "$stage\bin\lich-arm64.exe" -ErrorAction SilentlyContinue; Write-Host "  · sin lanzador ARM64 nativo (hace falta Zig): se usa el x64" -ForegroundColor Gray }
$ErrorActionPreference = "Stop"

# 3. contenido instalado: sólo lo que hace falta para usar Lich
#    compiler, runtime, std, examples · docs\site (la documentación ya generada, sin los .md)
#    editors: la extensión .vsix y el paquete de idioma para Scrakk · assets: sólo los iconos
#    (sin fuentes de herramientas, node_modules, arte original ni .md sueltos)
$copiar = @{ "compiler" = @(); "runtime" = @(); "std" = @(); "examples" = @(); "docs\site" = @(); "editors\scrakk" = @() }
foreach ($d in $copiar.Keys) {
    robocopy "$root\$d" "$stage\$d" /E /NFL /NDL /NJH /NJS /NP /XD build .git dist __pycache__ node_modules /XF *.exe *.o *.vsix *.pyc tareas.txt | Out-Null
}
New-Item -ItemType Directory -Force "$stage\assets", "$stage\editors" | Out-Null
Copy-Item "$root\assets\lich.ico", "$root\assets\logo.png" "$stage\assets"
# extensión de VS Code empaquetada (.vsix): la instala el instalador con `code --install-extension`
python $lich run -q "$root\tools\build_vsix.lich" -- "$stage\editors" | Out-Null
foreach ($f in "LICENSE", "NOTICE", "VERSION") { Copy-Item "$root\$f" $stage }
$n = (Get-ChildItem $stage -Recurse -File).Count
$mb = [math]::Round(((Get-ChildItem $stage -Recurse -File | Measure-Object Length -Sum).Sum) / 1MB, 1)
Write-Host "  · contenido: $n archivos, $mb MB" -ForegroundColor Gray

# 4. empaquetar
Add-Type -AssemblyName System.IO.Compression.FileSystem
$zip = Join-Path $work "payload.zip"
[System.IO.Compression.ZipFile]::CreateFromDirectory($stage, $zip, [System.IO.Compression.CompressionLevel]::Optimal, $false)
New-Item -ItemType Directory -Force "$root\dist" | Out-Null
Get-ChildItem "$root\dist" -Filter "Lich*" -ErrorAction SilentlyContinue | Remove-Item -Force
$vsix = python $lich run -q "$root\tools\build_vsix.lich" -- "$root\dist"
Write-Host ("  ✓ {0} (extensión de VS Code)" -f (Split-Path $vsix -Leaf)) -ForegroundColor Green

# 5. instaladores (universal + una edición por arquitectura)
$common = @("/nologo", "/target:winexe", "/optimize+", "/platform:anycpu", "/win32icon:$root\assets\lich.ico",
    "/win32manifest:$PSScriptRoot\app.manifest", "/resource:$zip,payload.zip", "/resource:$root\assets\brand\lich-mono-256.png,logo.png",
    "/resource:$root\assets\lich.ico,lich.ico", "/resource:$root\LICENSE,LICENSE", "/resource:$root\VERSION,VERSION",
    "/r:System.IO.Compression.dll", "/r:System.IO.Compression.FileSystem.dll", "/r:Microsoft.CSharp.dll", "/r:System.Core.dll",
    "/r:System.Windows.Forms.dll", "/r:System.Drawing.dll")
$editions = @(@("", ""), @("-x64", "/define:PRESET_X64"), @("-arm64", "/define:PRESET_ARM64"))
foreach ($e in $editions) {
    $out = "$root\dist\LichSetup-$slug$($e[0]).exe"
    $args = $common + @("/out:$out") + $(if ($e[1]) { @($e[1]) } else { @() }) + @("$PSScriptRoot\Setup.cs")
    & $csc @args
    if ($LASTEXITCODE -ne 0) { throw "falló la compilación del instalador $($e[0])" }
    Write-Host ("  ✓ {0} ({1} KB)" -f (Split-Path $out -Leaf), [math]::Round((Get-Item $out).Length / 1KB)) -ForegroundColor Green
}

# 6. versión portátil
$portable = "$root\dist\Lich-$slug-portable.zip"
[System.IO.Compression.ZipFile]::CreateFromDirectory($stage, $portable, [System.IO.Compression.CompressionLevel]::Optimal, $true)
Write-Host ("  ✓ {0} ({1} KB)" -f (Split-Path $portable -Leaf), [math]::Round((Get-Item $portable).Length / 1KB)) -ForegroundColor Green