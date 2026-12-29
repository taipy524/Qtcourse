# Build and run host unit tests for GPS firmware protocol builders (UTC cold-start).
[CmdletBinding()]
param(
    [string]$SdkRoot = 'Z:\home\bearpi\bearpi-hm_nano_2'
)

$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $PSScriptRoot
$gcc = 'D:\QT\Tools\mingw810_64\bin\gcc.exe'
$mingwBin = Split-Path -Parent $gcc
$env:Path = "$mingwBin;$env:Path"
$buildDir = Join-Path $root 'build\gps_step6'
$exe = Join-Path $buildDir 'test_gps_protocol.exe'
$log = Join-Path $buildDir 'gps_protocol_test.log'
$includeDir = Join-Path $root 'firmware\SmartPetGps\include'
$sourceProtocol = Join-Path $root 'firmware\SmartPetGps\network\gps_protocol.c'
$sourceTest = Join-Path $root 'firmware\SmartPetGps\tests\test_gps_protocol.c'
$cjsonDir = Join-Path $SdkRoot 'third_party\cJSON'
$cjsonSource = Join-Path $cjsonDir 'cJSON.c'
$cjsonObject = Join-Path $buildDir 'cjson_gps_protocol_test.o'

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

& $gcc -std=c99 -O2 -w -DCJSON_NESTING_LIMIT=128 "-I$cjsonDir" -c $cjsonSource -o $cjsonObject
if ($LASTEXITCODE -ne 0) {
    Write-Output 'cJSON host compile failed'
    exit $LASTEXITCODE
}

& $gcc -std=c99 -O2 -Wall -Wextra -Werror `
    "-I$includeDir" "-I$cjsonDir" `
    $sourceProtocol $sourceTest $cjsonObject -o $exe
if ($LASTEXITCODE -ne 0) {
    Write-Output 'GPS protocol host test compile failed'
    exit $LASTEXITCODE
}

$output = & $exe 2>&1
$exitCode = $LASTEXITCODE
$output | ForEach-Object { Write-Output $_ }
$output | Set-Content -LiteralPath $log -Encoding UTF8
Write-Output "log: $log"
exit $exitCode
