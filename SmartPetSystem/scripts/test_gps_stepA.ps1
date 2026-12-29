param()

$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $PSScriptRoot
$gcc = 'D:\Qt\Tools\mingw810_64\bin\gcc.exe'
$mingwBin = Split-Path -Parent $gcc
# cc1.exe needs MinGW DLLs found via PATH; scope this change to the test process.
$env:PATH = "$mingwBin;$env:PATH"
$buildDir = Join-Path $root 'build\gps_stepA'
$exe = Join-Path $buildDir 'test_gps_stepA.exe'
$log = Join-Path $buildDir 'gps_stepA_test.log'
$base = Join-Path $root 'firmware\SmartPetGps'
$includeDir = Join-Path $base 'include'
$driversDir = Join-Path $base 'drivers'
$fakeSdkDir = Join-Path $base 'tests\fake_sdk'

$sources = @(
    (Join-Path $driversDir 'gps_uart.c'),
    (Join-Path $driversDir 'gps_nmea.c'),
    (Join-Path $driversDir 'gps_fix_state.c'),
    (Join-Path $fakeSdkDir 'fake_uart.c'),
    (Join-Path $base 'tests\test_gps_stepA.c')
)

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
    "-I$driversDir",
    "-I$fakeSdkDir"
) + $sources + @('-o', $exe)

$compileOutput = & $gcc @compileArgs 2>&1
$compileExit = $LASTEXITCODE
$logLines = @(
    'GPS STEP A HOST TEST',
    "gcc=$gcc",
    "compile_exit=$compileExit",
    'sources:'
) + @($sources | ForEach-Object { "  $_" })
if ($compileOutput) {
    $logLines += @('--- compile output ---')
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
