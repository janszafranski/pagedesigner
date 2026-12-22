# Start a built pagedesigner.exe headless and make it photograph its window
# (JAN-977). Fails unless the process exits 0 and leaves a non-empty PNG.
# Run with QT_QPA_PLATFORM=offscreen in the environment.
param(
    [Parameter(Mandatory)] [string] $Exe,
    [Parameter(Mandatory)] [string] $Png,
    [int] $TimeoutSeconds = 300
)
$ErrorActionPreference = 'Stop'
$out = Join-Path (Get-Location) $Png
Remove-Item $out -ErrorAction SilentlyContinue

# The exe is a GUI-subsystem binary, so PowerShell would not wait for it on its
# own; Start-Process -PassThru and WaitForExit do, and capture its stderr.
$err = Join-Path $env:RUNNER_TEMP "smoke-$([IO.Path]::GetFileNameWithoutExtension($Png)).err"
$p = Start-Process -FilePath $Exe -ArgumentList "--screenshot", "window:$out" `
        -RedirectStandardError $err -NoNewWindow -PassThru
$null = $p.Handle  # without this, ExitCode reads back as $null
if (-not $p.WaitForExit($TimeoutSeconds * 1000)) {
    $p.Kill()
    throw "$Exe did not exit within $TimeoutSeconds s"
}
if (Test-Path $err) { Get-Content $err }
if ($p.ExitCode -ne 0) { throw "$Exe --screenshot exited $($p.ExitCode)" }
if (-not (Test-Path $out) -or (Get-Item $out).Length -eq 0) {
    throw "$Exe exited 0 but wrote no PNG at $out"
}
"smoke-start ok: $out, $((Get-Item $out).Length) bytes"
