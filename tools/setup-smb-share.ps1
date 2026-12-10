# Creates and SMB-shares the folder the iPhone will edit directly.
# Run from an elevated (admin) PowerShell prompt.
param(
    [string]$Path      = "C:\NppSync",
    [string]$ShareName = "NppSync"
)

New-Item -ItemType Directory -Force $Path | Out-Null

if (-not (Get-SmbShare -Name $ShareName -ErrorAction SilentlyContinue)) {
    New-SmbShare -Name $ShareName -Path $Path -FullAccess $env:USERNAME | Out-Null
    Write-Host "Shared $Path as \\$env:COMPUTERNAME\$ShareName"
} else {
    Write-Host "Share '$ShareName' already exists"
}

Write-Host ""
Write-Host "iPhone: Files app -> ... -> Connect to Server -> smb://$env:COMPUTERNAME"
Write-Host "        (or your Tailscale IP for off-LAN access)"
Write-Host "Then set:  remote_dir=$Path   in NppIphoneSync.ini"
