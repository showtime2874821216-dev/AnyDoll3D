param(
    [string]$Gcc = 'C:\dev\w64devkit\bin\gcc.exe',
    [string]$AngleDir = $env:ROBIN_ANGLE_DIR
)
$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot
$repo = Split-Path -Parent (Split-Path -Parent $here)
if (-not $AngleDir) {
    $cand = 'C:\Program Files\Epic Games\Launcher\Engine\Binaries\ThirdParty\CEF3\Win64'
    if (Test-Path (Join-Path $cand 'libEGL.dll')) { $AngleDir = $cand }
}
if (-not $AngleDir -or -not (Test-Path (Join-Path $AngleDir 'libEGL.dll'))) { throw 'Set -AngleDir or ROBIN_ANGLE_DIR to a folder containing libEGL.dll + libGLESv2.dll (e.g. ANGLE D3D11 / Epic CEF3 Win64).' }
if (-not (Test-Path $Gcc)) { throw "gcc not found: $Gcc (install w64devkit or pass -Gcc)" }
$bin = Join-Path $here 'bin'; New-Item -ItemType Directory -Force -Path $bin | Out-Null
$src = @(
  'body.c','geom.c','live_app.c','motion.c','motion_ik.c','motion_layers.c','motion_spring.c',
  'pupil.c','skirt_touch.c','draw_gl.c'
) | ForEach-Object { Join-Path $repo ('engine\robin_core\' + $_) }
$common = @('-std=gnu11','-O2','-D__ANDROID__',
  "-I$repo\engine\robin_core", "-I$repo\engine\universal", "-I$repo\engine\bridge",
  "-I$here\include") + $src + @("-L$AngleDir",'-lEGL','-lGLESv2','-lm')
foreach ($t in @('views','state','details','shoes')) {
  $exe = Join-Path $bin ($t + '.exe')
  $cs = Join-Path $here ($t + '.c')
  & $Gcc @common $cs -o $exe
  if ($LASTEXITCODE -ne 0) { throw "build failed: $t" }
  Write-Output "built $exe"
}
$vcommon = @('-std=gnu11','-O2','-D__ANDROID__','-mwindows',
  "-I$repo\engine\robin_core", "-I$repo\engine\universal", "-I$repo\engine\bridge",
  "-I$here\include") + $src + @("-L$AngleDir",'-lEGL','-lGLESv2','-lgdi32','-luser32','-lshell32','-lm')
$vexp = Join-Path $bin 'viewer.exe'
& $Gcc @vcommon (Join-Path $here 'viewer.c') -o $vexp
if ($LASTEXITCODE -ne 0) { throw 'build failed: viewer' }
Write-Output "built $vexp"
Write-Output "now put $AngleDir first on PATH before running bin\*.exe"