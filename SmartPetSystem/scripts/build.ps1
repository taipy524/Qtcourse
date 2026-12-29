[CmdletBinding()]
param(
    [ValidateSet("Release", "Debug")]
    [string]$Config = "Release",
    [switch]$Clean,
    [switch]$RunTests
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$qtRoot = if ($env:SMARTPET_QT_ROOT) { $env:SMARTPET_QT_ROOT } else { "D:\Qt\5.15.2\mingw81_64" }
$mingwBin = if ($env:SMARTPET_MINGW_BIN) { $env:SMARTPET_MINGW_BIN } else { "D:\Qt\Tools\mingw810_64\bin" }

if (-not (Test-Path -LiteralPath (Join-Path $qtRoot "bin\qmake.exe"))) {
    throw "未找到 Qt 5.15.2：$qtRoot。请安装 Qt 5.15.2 MinGW 64-bit，或设置 SMARTPET_QT_ROOT。"
}
if (-not (Test-Path -LiteralPath (Join-Path $mingwBin "g++.exe"))) {
    throw "未找到 MinGW 8.1.0：$mingwBin。请安装 Qt Tools MinGW 8.1.0，或设置 SMARTPET_MINGW_BIN。"
}

$env:Path = "$(Join-Path $qtRoot 'bin');$mingwBin;$env:Path"

$cmakeCandidates = @(
    "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe",
    "C:\Program Files\Microsoft Visual Studio\2022\Professional\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe",
    "C:\Program Files\Microsoft Visual Studio\2022\Enterprise\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe",
    "C:\Program Files\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
)
$cmake = $cmakeCandidates | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
if (-not $cmake) {
    $cmd = Get-Command cmake.exe -ErrorAction SilentlyContinue
    if ($cmd) { $cmake = $cmd.Source }
}
if (-not $cmake) {
    throw "未找到 CMake。请安装 CMake 3.16+ 并加入 PATH，或安装 Visual Studio 2022 的 CMake 组件。"
}
$ctest = Join-Path (Split-Path -Parent $cmake) "ctest.exe"

$buildDir = Join-Path $root $(if ($Config -eq "Debug") { "build-debug" } else { "build" })
if ($Clean -and (Test-Path -LiteralPath $buildDir)) {
    Write-Host "清理构建目录：$buildDir"
    Remove-Item -LiteralPath $buildDir -Recurse -Force
}

$qtPrefix = $qtRoot -replace "\\", "/"
Write-Host "Qt:    $qtRoot"
Write-Host "MinGW: $mingwBin"
Write-Host "CMake: $cmake"
Write-Host "Build: $buildDir ($Config)"

& $cmake -S $root -B $buildDir -G "MinGW Makefiles" "-DCMAKE_BUILD_TYPE=$Config" "-DCMAKE_PREFIX_PATH=$qtPrefix"
if ($LASTEXITCODE -ne 0) { throw "CMake 配置失败（退出码 $LASTEXITCODE）" }

& $cmake --build $buildDir --parallel 4
if ($LASTEXITCODE -ne 0) { throw "编译失败（退出码 $LASTEXITCODE）" }

Write-Host ""
Write-Host "构建完成："
Write-Host "  $(Join-Path $buildDir 'qt_client\smartpet_client.exe')"
Write-Host "  $(Join-Path $buildDir 'device_simulator\smartpet_simulator.exe')"
Write-Host "  $(Join-Path $buildDir 'device_simulator\smartpet_feeding_simulator.exe')"

if ($RunTests) {
    & $ctest --test-dir $buildDir --output-on-failure
    if ($LASTEXITCODE -ne 0) { throw "测试失败（退出码 $LASTEXITCODE）" }
}
