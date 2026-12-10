# Build a self-contained pyocd.exe (PyInstaller onefile) for the dist package.
#
# Output: tools\sdk\pyocd\pyocd.exe  (~25-35 MB)
# The dist installer drops it into <IDE>\lib\qtcreator\plugins\McuPack\bin\
# and registers that dir on the user PATH, so every backend resolution site
# (wizard P5, tool catalog, probe detector, F5 launch, mcupack_debug CLI)
# finds it via the bare-name PATH fallback. No plugin code changes needed.
#
# Requires: Python 3.10+ on the dev machine (uses the venv in tools\pyocd-venv).
# Usage: powershell -ExecutionPolicy Bypass -File tools\setup\build-pyocd.ps1
[CmdletBinding()]
param(
    [string]$Python,     # python.exe to bootstrap the venv (default: auto-detect)
    [string]$SrcDir,
    [string]$PipIndex = 'https://pypi.tuna.tsinghua.edu.cn/simple'  # CN mirror; '' = pypi.org
)
$ErrorActionPreference = 'Stop'
if (-not $SrcDir) { $SrcDir = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path }

if (-not $Python) {
    foreach ($cand in @(
        (Join-Path $env:LOCALAPPDATA 'Programs\Python\Python310\python.exe'),
        (Join-Path $env:LOCALAPPDATA 'Programs\Python\Python311\python.exe'),
        (Join-Path $env:LOCALAPPDATA 'Programs\Python\Python312\python.exe'),
        'py')) {
        $cmd = if ($cand -eq 'py') { 'py' } else { $cand }
        if ($cmd -eq 'py') {
            if (Get-Command py -ErrorAction SilentlyContinue) { $Python = 'py'; break }
        } elseif (Test-Path -LiteralPath $cand) { $Python = $cand; break }
    }
}
if (-not $Python) { throw 'No Python found (need 3.10+ on PATH or -Python <exe>)' }

$venvDir = Join-Path $SrcDir 'tools\pyocd-venv'
$venvPython = Join-Path $venvDir 'Scripts\python.exe'
if (-not (Test-Path -LiteralPath $venvPython)) {
    Write-Host '[pyocd] creating venv: ' $venvDir
    & $Python -m venv $venvDir
    if ($LASTEXITCODE -ne 0) { throw "venv creation failed (exit $LASTEXITCODE)" }
}

Write-Host '[pyocd] installing pyocd + pyinstaller ...'
$idxArgs = @()
if ($PipIndex) { $idxArgs += @('-i', $PipIndex) }
& $venvPython -m pip install --upgrade pip --quiet --timeout 120 --retries 8 @idxArgs
if ($LASTEXITCODE -ne 0) {
    Write-Host '[pyocd] mirror failed, retrying with official pypi ...'
    & $venvPython -m pip install --upgrade pip --quiet --timeout 120 --retries 8
    if ($LASTEXITCODE -ne 0) { throw 'pip upgrade failed' }
}
& $venvPython -m pip install pyocd pyinstaller --quiet --timeout 120 --retries 8 @idxArgs
if ($LASTEXITCODE -ne 0) {
    Write-Host '[pyocd] mirror failed, retrying with official pypi ...'
    & $venvPython -m pip install pyocd pyinstaller --quiet --timeout 120 --retries 8
    if ($LASTEXITCODE -ne 0) { throw 'pip install pyocd/pyinstaller failed' }
}

# Entry script mirroring pyocd's console_scripts entry point.
$entry = Join-Path $venvDir 'pyocd_entry.py'
@'
import sys
from pyocd.__main__ import main
sys.exit(main())
'@ | Set-Content -LiteralPath $entry -Encoding ASCII

# Verify the entry point exists in the installed pyocd (fail fast with a clear error).
& $venvPython -c "from pyocd.__main__ import main" 2>$null
if ($LASTEXITCODE -ne 0) { throw 'pyocd.__main__:main not found (pyocd entry point changed?)' }

Write-Host '[pyocd] running PyInstaller onefile (2-5 min) ...'
$distDir = Join-Path $venvDir 'dist'
# --collect-data: pyocd ships data files that MUST go into the bundle
# (sequences.lark grammar etc. - missing them breaks import pyocd at runtime).
# Runtime hook: dependent DLLs of ctypes-loaded libs (cmsis_pack_manager.dll
# needs python310.dll) are searched from the exe dir + PATH; in onefile mode
# the extracted deps live in _MEIPASS, so prepend it to PATH.
$rthook = Join-Path $venvDir 'pyi_rth_dllpath.py'
@'
import os
import sys

if hasattr(sys, "_MEIPASS"):
    os.environ["PATH"] = sys._MEIPASS + os.pathsep + os.environ.get("PATH", "")
'@ | Set-Content -LiteralPath $rthook -Encoding ASCII
$pyiArgs = @(
    '-m', 'PyInstaller', '--onefile', '--clean', '--noconfirm',
    '--collect-data', 'pyocd',
    # cmsis_pack_manager: the Rust extension ships as a data-layout DLL inside
    # the package (cmsis_pack_manager/cmsis_pack_manager/cmsis_pack_manager.dll,
    # loaded via cffi dlopen by package-relative path). Without this it is not
    # bundled at all and the frozen exe dies with error 0x7e at import time.
    '--collect-data', 'cmsis_pack_manager',
    '--runtime-hook', $rthook,
    '--distpath', $distDir,
    '--workpath', (Join-Path $venvDir 'build'),
    '--specpath', $venvDir,
    '--name', 'pyocd',
    $entry
)
& $venvPython @pyiArgs
if ($LASTEXITCODE -ne 0) { throw "PyInstaller failed (exit $LASTEXITCODE)" }

$outDir = Join-Path $SrcDir 'tools\sdk\pyocd'
New-Item -ItemType Directory -Force -Path $outDir | Out-Null
$built = Join-Path $distDir 'pyocd.exe'
if (-not (Test-Path -LiteralPath $built)) { throw "PyInstaller produced no pyocd.exe at $built" }
Copy-Item -LiteralPath $built -Destination (Join-Path $outDir 'pyocd.exe') -Force

$exe = Get-Item -LiteralPath (Join-Path $outDir 'pyocd.exe')
Write-Host ('[pyocd] OK  ' + $exe.FullName + '  ' + [math]::Round($exe.Length / 1MB, 1) + ' MB') -ForegroundColor Green

# Smoke test: bare --version must exit 0 (onefile extraction takes a few seconds).
Write-Host '[pyocd] smoke test: pyocd --version ...'
& $exe.FullName --version
if ($LASTEXITCODE -ne 0) { throw "pyocd.exe smoke test failed (exit $LASTEXITCODE)" }
