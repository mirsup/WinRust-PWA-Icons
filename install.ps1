# Run from the extracted release ZIP, as the user who runs WinRust.
[CmdletBinding()]
param([switch]$NoStart, [switch]$CompanionOnly)
$ErrorActionPreference = 'Stop'
$app = 'PwaIcons'
$modName = 'pwa-icons.txt'
$target = Join-Path $env:LOCALAPPDATA "WinRust\$app"
$mods = Join-Path $env:APPDATA 'WinRust\mods'
$exe = Join-Path $target "$app.exe"
$mod = Join-Path $mods $modName
$source = Join-Path $PSScriptRoot "$app.exe"
$sourceMod = Join-Path $PSScriptRoot "mod\$modName"
if (!(Test-Path -LiteralPath $source -PathType Leaf)) { throw 'Extract the release ZIP first. The source archive does not contain a built EXE.' }
if (!$CompanionOnly -and !(Test-Path -LiteralPath $sourceMod -PathType Leaf)) { throw 'Missing WinRust mod file.' }

# Never overwrite a different build or a locally edited mod.
$files = @(@{ Source = $source; Destination = $exe })
if (!$CompanionOnly) { $files += @{ Source = $sourceMod; Destination = $mod } }
foreach ($file in $files) {
    if (Test-Path -LiteralPath $file.Destination) {
        if ((Get-FileHash -LiteralPath $file.Source).Hash -ne (Get-FileHash -LiteralPath $file.Destination).Hash) {
            throw "An existing file differs. Uninstall the old version or back it up first: $($file.Destination)"
        }
    }
}
$created = @()
try {
    foreach ($file in $files) {
        if (!(Test-Path -LiteralPath $file.Destination)) {
            $null = [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($file.Destination))
            [IO.File]::Copy($file.Source, $file.Destination, $false)
            $created += $file.Destination
        }
    }
    if (!$NoStart) {
        $running = Get-Process -Name $app -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $exe -and $_.SessionId -eq (Get-Process -Id $PID).SessionId }
        if (!$running) {
            $process = Start-Process -FilePath $exe -WorkingDirectory $target -PassThru
            if ($process.WaitForExit(800)) { throw "The helper exited during startup (code $($process.ExitCode)). Check the README for conflicts." }
        }
    }
} catch {
    foreach ($path in $created) { Remove-Item -LiteralPath $path -ErrorAction SilentlyContinue }
    throw
}
Write-Host "Installed: $exe"
if (!$CompanionOnly) { Write-Host "WinRust startup mod: $mod" }
