# Regenerate the optional store entry with -Write, otherwise check it byte for byte.
[CmdletBinding()]
param([switch]$Write)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$path = Join-Path $root 'store\pwa-icons.txt'
$lines = Get-Content -LiteralPath (Join-Path $root 'store\bootstrap.ps1') -Encoding UTF8
$code = ($lines | ForEach-Object { $_.Trim() } | Where-Object { $_ -and !$_.StartsWith('#') }) -join ' '
if ($code -match '["%\r\n]' -or $code.Length -gt 7500) { throw 'Unexpected quoting, environment expansion or command length' }
$null = [scriptblock]::Create($code)
$entry = 'startup PwaIcons = "%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoLogo -NoProfile -NonInteractive -Command "' + $code + '"'
$text = @(
    '# PWA Icons for WinRust. Optional online installer; use instead of the offline mod.'
    '# First run: asks before downloading PwaIcons.exe v1.0.0 from GitHub. Checks SHA-256 on every launch.'
    '# Review: https://github.com/mirsup/WinRust-PWA-Icons/blob/main/store/bootstrap.ps1'
    $entry
) -join "`n"
$text += "`n"
if ($Write) {
    [IO.File]::WriteAllText($path, $text, [Text.UTF8Encoding]::new($false))
} elseif ([IO.File]::ReadAllText($path) -cne $text) { throw 'The store entry is stale. Review the bootstrap and regenerate with -Write.' }
