[CmdletBinding()]
param(
    [string]$HostName = "192.168.43.4",
    [int]$Port = 45678,
    [string]$DataDir = "",
    [string]$DeviceId = "sim-feeder-001",
    [string]$ConfigFile = "",
    [switch]$AutoConnect,
    [switch]$NoAutoConnect,
    [switch]$NoPersist
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$qtRoot = if ($env:SMARTPET_QT_ROOT) { $env:SMARTPET_QT_ROOT } else { "D:\Qt\5.15.2\mingw81_64" }
$mingwBin = if ($env:SMARTPET_MINGW_BIN) { $env:SMARTPET_MINGW_BIN } else { "D:\Qt\Tools\mingw810_64\bin" }
$env:Path = "$(Join-Path $qtRoot 'bin');$mingwBin;$env:Path"

$exe = Join-Path $root "build\device_simulator\smartpet_feeding_simulator.exe"
if (-not (Test-Path -LiteralPath $exe)) {
    throw "未找到 $exe，请先运行 scripts\build.ps1。"
}

$argsList = @("--host", $HostName, "--port", "$Port")
if ($DeviceId) { $argsList += @("--device-id", $DeviceId) }
if ($ConfigFile) { $argsList += @("--config", $ConfigFile) }
if ($DataDir) { $argsList += @("--data-dir", $DataDir) }
if ($AutoConnect) { $argsList += "--auto-connect" }
if ($NoAutoConnect) { $argsList += "--no-auto-connect" }
if ($NoPersist) { $argsList += "--no-persist" }

& $exe @argsList
