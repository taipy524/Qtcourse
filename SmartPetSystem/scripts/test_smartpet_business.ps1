param()

$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $PSScriptRoot
$gcc = 'D:\QT\Tools\mingw810_64\bin\gcc.exe'
$mingwBin = Split-Path -Parent $gcc
# cc1.exe needs MinGW DLLs found via PATH; scope this change to the test process.
$env:PATH = "$mingwBin;$env:PATH"
$buildDir = Join-Path $root 'build'
$exe = Join-Path $buildDir 'test_business_logic.exe'
$log = Join-Path $buildDir 'smartpet_business_test.log'
$includeDir = Join-Path $root 'firmware\SmartPet\include'
$sourceBusiness = Join-Path $root 'firmware\SmartPet\business\business_logic.c'
$sourceTest = Join-Path $root 'firmware\SmartPet\tests\test_business_logic.c'

if (-not (Test-Path -LiteralPath $gcc)) {
    Write-Output "gcc not found: $gcc"
    exit 2
}

New-Item -ItemType Directory -Force -Path $buildDir | Out-Null
if (Test-Path -LiteralPath $exe) {
    Remove-Item -LiteralPath $exe -Force
}

$compileArgs = @(
    '-std=c99', '-Wall', '-Wextra', '-Werror',
    "-I$includeDir",
    $sourceBusiness,
    $sourceTest,
    '-o', $exe
)

$compileOutput = & $gcc @compileArgs 2>&1
$compileExit = $LASTEXITCODE
$logLines = @(
    'SMART PET BUSINESS LOGIC HOST TEST',
    "gcc=$gcc",
    "compile_exit=$compileExit"
)
if ($compileOutput) {
    $logLines += @($compileOutput | ForEach-Object { $_.ToString() })
}

if ($compileExit -ne 0) {
    $logLines | Set-Content -LiteralPath $log -Encoding UTF8
    $logLines | ForEach-Object { Write-Output $_ }
    Write-Output "test log: $log"
    exit $compileExit
}

$runOutput = & $exe 2>&1
$runExit = $LASTEXITCODE
$logLines += @('--- test output ---')
if ($runOutput) {
    $logLines += @($runOutput | ForEach-Object { $_.ToString() })
}
$logLines += @("run_exit=$runExit")
$logLines | Set-Content -LiteralPath $log -Encoding UTF8

if ($runOutput) {
    $runOutput | ForEach-Object { Write-Output $_ }
}
Write-Output "compile_exit=$compileExit run_exit=$runExit"
Write-Output "test log: $log"
exit $runExit
