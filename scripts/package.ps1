$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$exe = 'PwaIcons.exe'
$archive = 'WinRust-PWA-Icons-windows-x64.zip'
$dist = Join-Path $root 'dist'
$stage = Join-Path ([IO.Path]::GetTempPath()) ('wr-pack-' + [guid]::NewGuid())
$null = [IO.Directory]::CreateDirectory($dist)
$null = [IO.Directory]::CreateDirectory((Join-Path $stage 'mod'))
try {
    Copy-Item -LiteralPath (Join-Path $root "build\$exe") -Destination $stage
    Copy-Item -LiteralPath (Join-Path $root "mod\pwa-icons.txt") -Destination (Join-Path $stage 'mod')
    foreach ($file in 'install.ps1','uninstall.ps1','LICENSE','README.md','README.ru.md','CHANGELOG.md') {
        Copy-Item -LiteralPath (Join-Path $root $file) -Destination $stage
    }
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $dest = Join-Path $dist $archive
    if (Test-Path -LiteralPath $dest) { Remove-Item -LiteralPath $dest }
    [IO.Compression.ZipFile]::CreateFromDirectory($stage, $dest)
    Copy-Item -LiteralPath (Join-Path $stage $exe) -Destination $dist -Force
    $checks = foreach ($name in $archive,$exe) {
        (Get-FileHash -LiteralPath (Join-Path $dist $name) -Algorithm SHA256).Hash.ToLowerInvariant() + '  ' + $name
    }
    [IO.File]::WriteAllText((Join-Path $dist 'SHA256SUMS.txt'), ($checks -join "`n") + "`n", [Text.Encoding]::ASCII)
} finally { Remove-Item -LiteralPath $stage -Recurse -Force }
