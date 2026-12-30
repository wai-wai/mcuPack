# A42: GD32F10x/F1x0/E23x + APM32E1 clones + AIR001 F0-style partition flash probes.
param([string]$Toolchain = 'gcc')
$ErrorActionPreference = 'Stop'
$repo = 'E:\work\mcuPlugin'
$script = Join-Path $repo 'tests\data\multi_target_dialects\gen_build.ps1'
$dir = Join-Path $repo '.workbuddy'
$cases = @(
    @{ dev = 'GD32F103ZG';  layout = 'bootapp';   pack = 'GigaDevice.GD32F10x_DFP.2.0.3.pack';  elfs = 'boot,gd32f103zg';  led = 'A5' },
    @{ dev = 'GD32F130C8';  layout = 'ota64';     pack = 'GigaDevice.GD32F1x0_DFP.3.7.0.pack';  elfs = 'boot,gd32f130c8,app_b'; led = 'A5' },
    @{ dev = 'GD32E230C8T6';layout = 'bootapp32'; pack = 'GigaDevice.GD32E23x_DFP.2.6.0.pack';  elfs = 'boot,gd32e230c8';  led = 'C13' },
    @{ dev = 'APM32E103VE'; layout = 'dualboot';  pack = 'Geehy.APM32E1xx_DFP.1.0.4.pack';      elfs = 'boot_a,boot_b,apm32e103ve,app_b'; led = 'E5' },
    @{ dev = 'AIR001Dev';   layout = 'ota32';     pack = 'Keil.AIR001_DFP.1.1.0.pack';          elfs = 'boot,air001dev,app_b'; led = 'B0' }
)
$ok = 0; $fail = 0
foreach ($c in $cases) {
    $log = Join-Path $dir ('a42_probe_' + $c.dev + '-' + $Toolchain + '.log')
    Write-Host ('[probe] ' + $c.dev + ' / ' + $Toolchain + ' / ' + $c.layout)
    $genSb = [ScriptBlock]::Create([IO.File]::ReadAllText($script, [Text.Encoding]::UTF8))
    & $genSb -ScriptDir (Join-Path $repo 'tests\data\multi_target_dialects') `
        -Toolchain $Toolchain -Layout $c.layout -Device $c.dev `
        -Pack (Join-Path $repo ('tools\' + $c.pack)) -ElfStems $c.elfs -Led $c.led *>&1 |
        Out-File $log -Encoding utf8
    if ($LASTEXITCODE -eq 0) { $ok++; Write-Host ('  OK   ' + $c.dev) -ForegroundColor Green }
    else { $fail++; Write-Host ('  FAIL ' + $c.dev + ' -> ' + $log) -ForegroundColor Red }
}
Write-Host ('A42_' + $Toolchain.ToUpper() + '_OK=' + $ok + ' FAIL=' + $fail)
if ($fail -gt 0) { exit 1 }
