# Build and run host unit tests for the SmartPet stage 2 section 5 protocol layer.
[CmdletBinding()]
param(
    [string]$SdkRoot = 'Z:\home\bearpi\bearpi-hm_nano_2'
)

$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $PSScriptRoot
$gcc = 'D:\QT\Tools\mingw810_64\bin\gcc.exe'
$mingwBin = Split-Path -Parent $gcc
# cc1.exe needs MinGW DLLs found via PATH; scope this change to the test process.
$env:PATH = "$mingwBin;$env:PATH"
$buildDir = Join-Path $root 'build'
$exe = Join-Path $buildDir 'test_smartpet_protocol.exe'
$log = Join-Path $buildDir 'smartpet_protocol_test.log'
$includeDir = Join-Path $root 'firmware\SmartPet\include'
$sourceProtocol = Join-Path $root 'firmware\SmartPet\network\smartpet_protocol.c'
$sourceBusiness = Join-Path $root 'firmware\SmartPet\business\business_logic.c'
$sourceTest = Join-Path $root 'firmware\SmartPet\tests\test_smartpet_protocol.c'
$cjsonDir = Join-Path $SdkRoot 'third_party\cJSON'
$cjsonSource = Join-Path $cjsonDir 'cJSON.c'
$cjsonObject = Join-Path $buildDir 'cjson_host_test.o'

if (-not (Test-Path -LiteralPath $gcc)) {
    Write-Output "gcc not found: $gcc"
    exit 2
}
if (-not (Test-Path -LiteralPath $cjsonSource)) {
    Write-Output "cJSON source not found: $cjsonSource"
    exit 2
}

New-Item -ItemType Directory -Force -Path $buildDir | Out-Null
foreach ($artifact in @($exe, $cjsonObject)) {
    if (Test-Path -LiteralPath $artifact) {
        Remove-Item -LiteralPath $artifact -Force
    }
}

# Compile third-party cJSON as-is (suppress its legacy warnings).
& $gcc -std=c99 -O2 -w -DCJSON_NESTING_LIMIT=128 "-I$cjsonDir" -c $cjsonSource -o $cjsonObject
if ($LASTEXITCODE -ne 0) {
    Write-Output 'cJSON host compile failed'
    exit $LASTEXITCODE
}

$compileArgs = @(
    '-std=c99', '-O2', '-Wall', '-Wextra', '-Werror',
    "-I$includeDir", "-I$cjsonDir",
    $sourceProtocol,
    $sourceBusiness,
    $sourceTest,
    $cjsonObject,
    '-o', $exe
)
& $gcc @compileArgs
if ($LASTEXITCODE -ne 0) {
    Write-Output 'protocol host test compile failed'
    exit $LASTEXITCODE
}

$output = & $exe 2>&1
$exitCode = $LASTEXITCODE
$output | ForEach-Object { Write-Output $_ }
$output | Set-Content -LiteralPath $log -Encoding UTF8
Write-Output "log: $log"
exit $exitCode
