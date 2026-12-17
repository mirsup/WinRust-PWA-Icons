# Exercise the exact store command in Windows PowerShell, replacing the two
# dialogs and process launch. By default the network is mocked as well.
[CmdletBinding()]
param([switch]$LiveDownload)
$ErrorActionPreference = 'Stop'
& (Join-Path $PSScriptRoot 'store-mod.ps1')
$root = Split-Path -Parent $PSScriptRoot
$entry = @(Get-Content -LiteralPath (Join-Path $root 'store\pwa-icons.txt') | Where-Object { $_ -and !$_.StartsWith('#') })
if ($entry.Count -ne 1 -or $entry[0] -notmatch '^startup PwaIcons = "([^"\r\n]+)" (.+)$') { throw 'Unexpected mod format' }
$ps = [Environment]::ExpandEnvironmentVariables($Matches[1])
$parameters = $Matches[2]
if ($ps -ne "$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe") { throw 'Wrong PowerShell path' }
$hash = '455883ac204ac9081ebad19b3eec5e04aabe05d6e944efe3c693cec8c4624431'
if (!$parameters.Contains($hash) -or !$parameters.Contains('https://github.com/mirsup/WinRust-PWA-Icons/releases/download/v1.0.0/PwaIcons.exe')) { throw 'Wrong pin' }
$box = Join-Path ([IO.Path]::GetTempPath()) ('WinRust Store test ' + [guid]::NewGuid())
$dir = Join-Path $box 'WinRust\PwaIcons'
$exe = Join-Path $dir 'PwaIcons.exe'
$null = [IO.Directory]::CreateDirectory($box)
$payload = Join-Path $box 'fixture.bin'
[IO.File]::WriteAllText($payload, 'harmless test file')
if (!$LiveDownload) {
    $fixtureHash = (Get-FileHash -LiteralPath $payload -Algorithm SHA256).Hash
    $parameters = $parameters.Replace($hash, $fixtureHash)
}
# Match exactly, so no UI, network call or helper process slips into offline CI.
function ReplaceOnce($text, $pattern, $replacement) {
    $rx = [regex]$pattern
    if ($rx.Matches($text).Count -ne 1) { throw "Unexpected command: $pattern" }
    return $rx.Replace($text, [System.Text.RegularExpressions.MatchEvaluator]{param($m) $replacement})
}
$parameters = ReplaceOnce $parameters 'function ConfirmDownload \{ [^{}]+ \};' 'function ConfirmDownload { Write-Output $true };'
$parameters = ReplaceOnce $parameters 'function ReportError\(\$reason\) \{ [^{}]+ \};' 'function ReportError($reason) { Write-Host $reason };'
$parameters = ReplaceOnce $parameters 'Start-Process -FilePath \$exe -WorkingDirectory \$dir;' 'Write-Host LAUNCH;'
if (!$LiveDownload) {
    $parameters = ReplaceOnce $parameters 'Invoke-WebRequest [^;]+;' 'Write-Host FETCH; [IO.File]::Copy((Join-Path $env:LOCALAPPDATA ''fixture.bin''),$tmp);'
}
function Check($name, $command, $expectedExit, $wantLaunch, $wantFetch) {
    $pi = [Diagnostics.ProcessStartInfo]::new($ps, $command)
    $pi.UseShellExecute = $false
    $pi.EnvironmentVariables['LOCALAPPDATA'] = $box
    $pi.WorkingDirectory = $box
    $pi.RedirectStandardOutput = $true
    $pi.RedirectStandardError = $true
    $p = [Diagnostics.Process]::Start($pi)
    $stdout = $p.StandardOutput.ReadToEndAsync()
    $stderr = $p.StandardError.ReadToEndAsync()
    if (!$p.WaitForExit(65000)) { $p.Kill(); throw "$name timed out" }
    $output = $stdout.Result
    if ($p.ExitCode -ne $expectedExit -or (($output -match 'LAUNCH') -ne $wantLaunch) -or
        (($output -match 'FETCH') -ne $wantFetch) -or $stderr.Result -or ($expectedExit -and $output -notmatch 'SHA-256')) {
        throw "Failed $name ($($p.ExitCode)): $output $($stderr.Result)"
    }
    if (Test-Path -LiteralPath $dir) {
        if (@(Get-ChildItem -LiteralPath $dir -Force | Where-Object { $_.Name -ne 'PwaIcons.exe' }).Count) { throw "Stray temporary file: $name" }
    }
    Write-Host "PASS $name"
}
try {
    $decline = $parameters.Replace('Write-Output $true', 'Write-Output $false')
    Check 'decline before download' $decline 0 $false $false
    if (Test-Path -LiteralPath $exe) { throw 'Declining installed an EXE' }
    if (!$LiveDownload) {
        Check 'bad download' ($parameters.Replace($fixtureHash, ('0' * 64))) 1 $false $true
        if (Test-Path -LiteralPath $exe) { throw 'Failed verification published the file' }
    }
    Check 'verified download' $parameters 0 $true (!$LiveDownload)
    if ($LiveDownload -and (Get-FileHash -LiteralPath $exe).Hash -ne $hash) { throw 'Unexpected download' }
    $offline = $parameters.Replace('Invoke-WebRequest ', 'throw ''Network requested''; Invoke-WebRequest ')
    Check 'verified cache, offline' $offline 0 $true $false
    [IO.File]::WriteAllText($exe, 'modified')
    Check 'bad cache, no overwrite' $offline 1 $false $false
    if ([IO.File]::ReadAllText($exe) -cne 'modified') { throw 'Changed EXE overwritten' }
} finally { Remove-Item -LiteralPath $box -Recurse -Force }
