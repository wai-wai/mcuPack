# A40: clone batch-2 + PY32 partition flash driver probes.
param([string]$Toolchain = 'gcc')
$ErrorActionPreference = 'Stop'
$repo = 'E:\work\mcuPlugin'
$script = Join-Path $repo 'tests\data\multi_target_dialects\gen_build.ps1'
$dir = Join-Path $repo '.workbuddy'
$cases = @(
    @{ dev = '-AT32F403CCT6'; layout = 'dualboot128'; pack = 'ArteryTek.AT32F403_DFP.2.1.6.pack';     elfs = 'boot_a,boot_b,at32f403cct6,app_b'; led = 'E5' },
    @{ dev = 'APM32F103RC';   layout = 'dualboot128'; pack = 'Geehy.APM32F1xx_DFP.1.2.0.pack';       elfs = 'boot_a,boot_b,apm32f103rc,app_b';  led = 'E5' },
    @{ dev = 'GD32F303CB';    layout = 'dualboot128'; pack = 'GigaDevice.GD32F30x_DFP.2.2.1.pack';  elfs = 'boot_a,boot_b,gd32f303cb,app_b';   led = 'E5' },
    @{ dev = 'PY32F030x8';    layout = 'dualboot64';  pack = 'Puya.PY32F0xx_DFP.1.2.8.pack';        elfs = 'boot_a,boot_b,py32f030x8,app_b';   led = 'A5' },
    @{ dev = 'PY32F003x8';    layout = 'dualboot64';  pack = 'Puya.PY32F0xx_DFP.1.2.8.pack';        elfs = 'boot_a,boot_b,py32f003x8,app_b';   led = 'A5' },
    @{ dev = 'PY32F040Cx8';   layout = 'dualboot64';  pack = 'Puya.PY32F0xx_DFP.1.2.8.pack';        elfs = 'boot_a,boot_b,py32f040cx8,app_b';  led = 'A5' }
)
$ok = 0; $fail = 0
foreach ($c in $cases) {
    $log = Join-Path $dir ('a40_probe_' + $c.dev.TrimStart('-') + '-' + $Toolchain + '.log')
    Write-Host ('[probe] ' + $c.dev + ' / ' + $Toolchain + ' / ' + $c.layout)
    $genSb = [ScriptBlock]::Create([IO.File]::ReadAllText($script, [Text.Encoding]::UTF8))
    & $genSb -ScriptDir (Join-Path $repo 'tests\data\multi_target_dialects') `
        -Toolchain $Toolchain -Layout $c.layout -Device $c.dev `
        -Pack (Join-Path $repo ('tools\' + $c.pack)) -ElfStems $c.elfs -Led $c.led *>&1 |
        Out-File $log -Encoding utf8
    if ($LASTEXITCODE -eq 0) { $ok++; Write-Host ('  OK   ' + $c.dev) -ForegroundColor Green }
    else { $fail++; Write-Host ('  FAIL ' + $c.dev + ' -> ' + $log) -ForegroundColor Red }
}
Write-Host ('A40_' + $Toolchain.ToUpper() + '_OK=' + $ok + ' FAIL=' + $fail)
if ($fail -gt 0) { exit 1 }
