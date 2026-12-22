[CmdletBinding()]
param(
    [string]$BuildDir = "build"
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$qtRoot = if ($env:SMARTPET_QT_ROOT) { $env:SMARTPET_QT_ROOT } else { "D:\Qt\5.15.2\mingw81_64" }
$mingwBin = if ($env:SMARTPET_MINGW_BIN) { $env:SMARTPET_MINGW_BIN } else { "D:\Qt\Tools\mingw810_64\bin" }
$env:Path = "$(Join-Path $qtRoot 'bin');$mingwBin;$env:Path"

$resolvedBuild = if ([System.IO.Path]::IsPathRooted($BuildDir)) { $BuildDir } else { Join-Path $root $BuildDir }
if (-not (Test-Path -LiteralPath (Join-Path $resolvedBuild "CMakeCache.txt"))) {
    Write-Host "未找到已有构建，先执行完整构建与测试..."
    & (Join-Path $PSScriptRoot "build.ps1") -RunTests
    exit $LASTEXITCODE
}

$ctest = $null
$cmakeCache = Get-Content -LiteralPath (Join-Path $resolvedBuild "CMakeCache.txt") -ErrorAction SilentlyContinue
$cmakeLine = $cmakeCache | Where-Object { $_ -match '^CMAKE_COMMAND:INTERNAL=' } | Select-Object -First 1
if ($cmakeLine) {
    $cmakeExe = ($cmakeLine -replace '^CMAKE_COMMAND:INTERNAL=', '')
    $candidate = Join-Path (Split-Path -Parent $cmakeExe) "ctest.exe"
    if (Test-Path -LiteralPath $candidate) { $ctest = $candidate }
}
if (-not $ctest) {
    $cmd = Get-Command ctest.exe -ErrorAction SilentlyContinue
    if ($cmd) { $ctest = $cmd.Source }
}
if (-not $ctest) {
    $candidate = "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\ctest.exe"
    if (Test-Path -LiteralPath $candidate) { $ctest = $candidate }
}
if (-not $ctest) { throw "未找到 ctest.exe，请先运行 scripts\build.ps1 或把 CMake 加入 PATH。" }

& $ctest --test-dir $resolvedBuild --output-on-failure
exit $LASTEXITCODE
