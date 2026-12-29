[CmdletBinding()]
param(
    [string]$ListenHost = "192.168.43.4",
    [int]$Port = 45678,
    [string]$DataDir = "",
    [int]$Page = -1,
    [int]$Tab = 0,
    [int]$HeartbeatTimeout = 6000,
    [int]$ControlTimeout = 3000,
    [int]$FeedingTimeout = 5000,
    [switch]$NoListen,
    [switch]$NoScheduler
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$qtRoot = if ($env:SMARTPET_QT_ROOT) { $env:SMARTPET_QT_ROOT } else { "D:\Qt\5.15.2\mingw81_64" }
$mingwBin = if ($env:SMARTPET_MINGW_BIN) { $env:SMARTPET_MINGW_BIN } else { "D:\Qt\Tools\mingw810_64\bin" }
$env:Path = "$(Join-Path $qtRoot 'bin');$mingwBin;$env:Path"

$exe = Join-Path $root "build\qt_client\smartpet_client.exe"
if (-not (Test-Path -LiteralPath $exe)) {
    throw "未找到 $exe，请先运行 scripts\build.ps1。"
}

$argsList = @(
    "--host", "$ListenHost",
    "--port", "$Port",
    "--heartbeat-timeout", "$HeartbeatTimeout",
    "--control-timeout", "$ControlTimeout",
    "--feeding-timeout", "$FeedingTimeout"
)
if ($DataDir) { $argsList += @("--data-dir", $DataDir) }
if ($Page -ge 0 -and $Page -le 5) { $argsList += @("--page", "$Page", "--tab", "$Tab") }
if ($NoListen) { $argsList += "--no-listen" }
if ($NoScheduler) { $argsList += "--no-scheduler" }

& $exe @argsList
