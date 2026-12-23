# Sync firmware/SmartPet into the BearPi SDK app directory over SSH/SCP.
# Source of truth is this repository. Exclude local secret config files.
[CmdletBinding()]
param(
    [string]$Source = (Join-Path (Split-Path -Parent $PSScriptRoot) 'firmware\SmartPet'),
    [string]$SshKey = (Join-Path $env:TEMP 'opencode\bearpi_vm_ed25519'),
    [string]$SshUser = 'bearpi',
    [string]$SshHost = '192.168.88.132',
    [string]$RemoteDir = '/home/bearpi/bearpi-hm_nano_2/device/board/bearpi/bearpi_hm_nano_2/app/SmartPet'
)

$ErrorActionPreference = 'Stop'
$ssh = 'C:\Windows\System32\OpenSSH\ssh.exe'
$scp = 'C:\Windows\System32\OpenSSH\scp.exe'

if (-not (Test-Path -LiteralPath $Source)) {
    throw "Source not found: $Source"
}
if (-not (Test-Path -LiteralPath $SshKey)) {
    throw "SSH key not found: $SshKey"
}

& $ssh -i $SshKey -o BatchMode=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=NUL -o LogLevel=ERROR "$SshUser@$SshHost" "mkdir -p $RemoteDir"
if ($LASTEXITCODE -ne 0) {
    throw "Failed to create remote directory $RemoteDir"
}

$exclude = @('smartpet_config.h')
$count = 0
Get-ChildItem -LiteralPath $Source -Recurse -File | ForEach-Object {
    if ($exclude -contains $_.Name) {
        return
    }
    $relative = $_.FullName.Substring($Source.Length + 1) -replace '\\', '/'
    $remotePath = "$RemoteDir/$relative"
    $remoteParent = $remotePath.Substring(0, $remotePath.LastIndexOf('/'))
    & $ssh -i $SshKey -o BatchMode=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=NUL -o LogLevel=ERROR "$SshUser@$SshHost" "mkdir -p $remoteParent"
    if ($LASTEXITCODE -ne 0) {
        throw "Failed to create remote directory $remoteParent"
    }
    & $scp -i $SshKey -o BatchMode=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=NUL -o LogLevel=ERROR $_.FullName "$SshUser@$SshHost`:$remotePath"
    if ($LASTEXITCODE -ne 0) {
        throw "Failed to copy $relative"
    }
    $count++
}
Write-Output "Synced $count files to ${SshUser}@${SshHost}:$RemoteDir"
Write-Output "Excluded local config: $($exclude -join ', ')"
