# A41: clone batch-3 (HK32/N32) + CW32 partition flash driver probes.
param([string]$Toolchain = 'gcc')
$ErrorActionPreference = 'Stop'
$repo = 'E:\work\mcuPlugin'
$script = Join-Path $repo 'tests\data\multi_target_dialects\gen_build.ps1'
$dir = Join-Path $repo '.workbuddy'
$cases = @(
    @{ dev = 'HK32F103RCT6'; layout = 'dualboot128';  pack = 'HKMicroChip.HK32F103xxxxA_DFP.1.0.1.pack'; elfs = 'boot_a,boot_b,hk32f103rct6,app_b'; led = 'E5' },
    @{ dev = 'N32G430C8L7';  layout = 'dualboot64';    pack = 'NSING.N32G430_DFP.1.1.1.pack';            elfs = 'boot_a,boot_b,n32g430c8l7,app_b';  led = 'A5' },
    @{ dev = 'CW32F030C8';   layout = 'dualboot0_64';  pack = 'WHXY.CW32F030_DFP.1.0.5.pack';            elfs = 'boot_a,boot_b,cw32f030c8,app_b';   led = 'A5' }
)
$ok = 0; $fail = 0
foreach ($c in $cases) {
    $log = Join-Path $dir ('a41_probe_' + $c.dev + '-' + $Toolchain + '.log')
    Write-Host ('[probe] ' + $c.dev + ' / ' + $Toolchain + ' / ' + $c.layout)
    $genSb = [ScriptBlock]::Create([IO.File]::ReadAllText($script, [Text.Encoding]::UTF8))
    & $genSb -ScriptDir (Join-Path $repo 'tests\data\multi_target_dialects') `
        -Toolchain $Toolchain -Layout $c.layout -Device $c.dev `
        -Pack (Join-Path $repo ('tools\' + $c.pack)) -ElfStems $c.elfs -Led $c.led *>&1 |
        Out-File $log -Encoding utf8
    if ($LASTEXITCODE -eq 0) { $ok++; Write-Host ('  OK   ' + $c.dev) -ForegroundColor Green }
    else { $fail++; Write-Host ('  FAIL ' + $c.dev + ' -> ' + $log) -ForegroundColor Red }
}
Write-Host ('A41_' + $Toolchain.ToUpper() + '_OK=' + $ok + ' FAIL=' + $fail)
if ($fail -gt 0) { exit 1 }
