# A42 v21 full gate retry (fresh child process, clean env).
$ErrorActionPreference = 'Continue'
$repo = 'E:\work\mcuPlugin'
$log21 = Join-Path $repo '.workbuddy\a42_v21_full.log'
$env:MCUPACK_BUILD = Join-Path $repo 'build-v21'
$env:MCUPACK_SRC = $repo
$env:MCUPACK_QTC_ROOT = 'D:\Qt\qtcreator-21.0.0'
$env:MCUPACK_QT_ROOT = 'D:\Qt\6.12.0\msvc2022_64'
$env:MCUPACK_TEST_TIMEOUT = '2400'
$p = Start-Process -FilePath 'powershell.exe' -ArgumentList @('-ExecutionPolicy','Bypass','-NoProfile','-Command',
    ". '$repo\build.ps1' -Test -NoSim *>&1 | Out-File '$log21' -Encoding utf8; exit `$LASTEXITCODE") -Wait -PassThru
Write-Output ("V21_EXIT=" + $p.ExitCode)
