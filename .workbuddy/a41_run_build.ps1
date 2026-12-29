# A41 build runner (build + smoke, no -Test).
$ErrorActionPreference = 'Continue'
. 'E:\work\mcuPlugin\build.ps1' *>&1 |
    Out-File 'E:\work\mcuPlugin\.workbuddy\a41_build1.log' -Encoding utf8
Write-Output ('BUILD_EXIT=' + $LASTEXITCODE)
