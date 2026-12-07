# 一键编译并运行实验四的全部自动化测试
# 用法：powershell -ExecutionPolicy Bypass -File .\tests\run_all.ps1 [-SkipBuild]
param(
    [switch]$SkipBuild
)

$ErrorActionPreference = "Stop"

$root = Resolve-Path (Join-Path $PSScriptRoot "..")
$qtBin = "D:\Qt\5.15.2\mingw81_64\bin"
$mingwBin = "D:\Qt\Tools\mingw810_64\bin"

if (-not (Test-Path (Join-Path $qtBin "qmake.exe"))) {
    throw "未找到 Qt：$qtBin"
}
$env:Path = "$qtBin;$mingwBin;" + $env:Path

$buildDir = Join-Path $root "build"
$resultsDir = Join-Path $PSScriptRoot "results"
New-Item -ItemType Directory -Force -Path $buildDir | Out-Null
New-Item -ItemType Directory -Force -Path $resultsDir | Out-Null

if (-not $SkipBuild) {
    Push-Location $buildDir
    try {
        qmake (Join-Path $root "Lab_4.pro") -spec win32-g++ "CONFIG+=release"
        if ($LASTEXITCODE -ne 0) { throw "qmake 失败" }
        mingw32-make -j4
        if ($LASTEXITCODE -ne 0) { throw "编译失败" }
    } finally {
        Pop-Location
    }
}

$tests = @(
    @{ Name = "protocol_tests"; Exe = Join-Path $buildDir "tests\protocol_tests\protocol_tests.exe" },
    @{ Name = "server_tests";   Exe = Join-Path $buildDir "tests\server_tests\server_tests.exe" },
    @{ Name = "client_tests";   Exe = Join-Path $buildDir "tests\client_tests\client_tests.exe" }
)

$failed = 0
foreach ($test in $tests) {
    if (-not (Test-Path $test.Exe)) {
        Write-Host "[缺失] $($test.Name)：$($test.Exe)" -ForegroundColor Red
        $failed++
        continue
    }

    $outFile = Join-Path $resultsDir ("{0}.txt" -f $test.Name)
    Write-Host "==== 运行 $($test.Name) ====" -ForegroundColor Cyan
    & $test.Exe -o "$outFile,txt" -o "-,txt"
    if ($LASTEXITCODE -ne 0) {
        Write-Host "[失败] $($test.Name)（exit=$LASTEXITCODE）" -ForegroundColor Red
        $failed++
    } else {
        Write-Host "[通过] $($test.Name)" -ForegroundColor Green
    }
}

if ($failed -gt 0) {
    Write-Host "测试失败：$failed 个" -ForegroundColor Red
    exit 1
}

Write-Host "全部测试通过，结果见 $resultsDir" -ForegroundColor Green
exit 0
