<#
Runs Gurumin unattended with a test script and puts everything back afterwards.

  powershell -ExecutionPolicy Bypass -File tools\autotest.ps1 -GameDir <game folder> -Script tests\autotest\title.txt

The mod (built d3d9.dll) plays the script through the game's own pad input
(see src\autotest_script.hpp for the commands), so the game needs no keyboard
focus and the screen may be locked. Shots and the log land in -Out.

Before the run, d3d9.dll, GuruminModern.ini, GuruminModern.log and GuruminModern-files.log in the game
folder and config.ini and system.sav in %APPDATA%\FALCOM\GURUMIN are copied to
<Out>\backup; afterwards they are restored and their hashes checked.
-Ini "Key=Value" sets GuruminModern.ini keys for the run, -Extra copies a
folder's contents into the game folder for the run (removed afterwards).
#>
param(
  [Parameter(Mandatory = $true)][string]$GameDir,
  [Parameter(Mandatory = $true)][string]$Script,
  [string]$Out = "",
  [string]$Dll = "",
  [string[]]$Ini = @(),
  [string]$Extra = "",
  [int]$Timeout = 300
)
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
if (-not $Dll) { $Dll = Join-Path $repo 'dist\d3d9.dll' }
if (-not $Out) { $Out = Join-Path $repo ('build\autotest\' + [IO.Path]::GetFileNameWithoutExtension($Script) + '-' + (Get-Date -Format 'yyyyMMdd-HHmmss')) }
$GameDir = (Resolve-Path $GameDir).Path
$Script = (Resolve-Path $Script).Path
$Dll = (Resolve-Path $Dll).Path
$save = Join-Path $env:APPDATA 'FALCOM\GURUMIN'
if (Get-Process -Name gurumin, game -ErrorAction SilentlyContinue) { throw 'Gurumin is already running; close it first.' }

New-Item -ItemType Directory -Force -Path $Out | Out-Null
$Out = (Resolve-Path $Out).Path
$backup = Join-Path $Out 'backup'
New-Item -ItemType Directory -Force -Path $backup | Out-Null
$kept = @(
  @{ Path = Join-Path $GameDir 'd3d9.dll' },
  @{ Path = Join-Path $GameDir 'GuruminModern.ini' },
  @{ Path = Join-Path $GameDir 'GuruminModern.log' },
  @{ Path = Join-Path $GameDir 'GuruminModern-files.log' },
  @{ Path = Join-Path $save 'config.ini' },
  @{ Path = Join-Path $save 'system.sav' }
)
foreach ($k in $kept) {
  $k.Copy = Join-Path $backup ([IO.Path]::GetFileName($k.Path))
  $k.Existed = Test-Path $k.Path
  if ($k.Existed) {
    Copy-Item $k.Path $k.Copy -Force
    $k.Hash = (Get-FileHash $k.Path).Hash
  }
}
$added = New-Object System.Collections.Generic.List[string]

function Set-IniKey([string]$path, [string]$key, [string]$value) {
  $lines = @()
  if (Test-Path $path) { $lines = [IO.File]::ReadAllLines($path) }
  $found = $false
  for ($i = 0; $i -lt $lines.Count; $i++) {
    if ($lines[$i] -match ('^\s*' + [regex]::Escape($key) + '\s*=')) { $lines[$i] = "$key=$value"; $found = $true }
  }
  if (-not $found) {
    if ($lines.Count -eq 0) { $lines = @('[GuruminModern]') }
    $lines += "$key=$value"
  }
  [IO.File]::WriteAllLines($path, $lines)
}

$process = $null
try {
  Copy-Item $Dll (Join-Path $GameDir 'd3d9.dll') -Force
  foreach ($pair in $Ini) {
    $key, $value = $pair -split '=', 2
    Set-IniKey (Join-Path $GameDir 'GuruminModern.ini') $key.Trim() $value
  }
  $appid = Join-Path $GameDir 'steam_appid.txt'
  if (-not (Test-Path $appid)) { Set-Content -Path $appid -Value '322290' -Encoding ascii; $added.Add($appid) }
  if ($Extra) {
    $root = (Resolve-Path $Extra).Path
    foreach ($item in Get-ChildItem -Path $root -Recurse) {
      $target = Join-Path $GameDir $item.FullName.Substring($root.Length).TrimStart('\')
      if (Test-Path $target) { continue }
      if ($item.PSIsContainer) { New-Item -ItemType Directory -Path $target | Out-Null }
      else { Copy-Item $item.FullName $target }
      $added.Add($target)
    }
  }
  $scriptCopy = Join-Path $Out ([IO.Path]::GetFileName($Script))
  Copy-Item $Script $scriptCopy -Force
  $env:GURUMIN_AUTOTEST = $scriptCopy

  Add-Type @"
using System;using System.Runtime.InteropServices;using System.Text;
public static class AutotestWindows{
 public delegate bool Visit(IntPtr h,IntPtr l);
 [DllImport("user32.dll")] public static extern bool EnumChildWindows(IntPtr h,Visit f,IntPtr l);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern int GetWindowText(IntPtr h,StringBuilder s,int n);
 [DllImport("user32.dll")] public static extern IntPtr PostMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
}
"@
  $process = Start-Process -FilePath (Join-Path $GameDir 'gurumin.exe') -WorkingDirectory $GameDir -PassThru
  $script:startButton = [IntPtr]::Zero
  for ($i = 0; $i -lt 60 -and $script:startButton -eq [IntPtr]::Zero; $i++) {
    Start-Sleep -Milliseconds 500
    $process.Refresh()
    if ($process.MainWindowHandle -eq 0) { continue }
    [AutotestWindows]::EnumChildWindows($process.MainWindowHandle, {
        param($h, $l)
        $text = New-Object Text.StringBuilder 64
        [void][AutotestWindows]::GetWindowText($h, $text, 64)
        if ($text.ToString() -eq 'Start Game') { $script:startButton = $h }
        $true
      }, [IntPtr]::Zero) | Out-Null
  }
  if ($script:startButton -eq [IntPtr]::Zero) { throw 'The launcher''s Start Game button was not found.' }
  [AutotestWindows]::PostMessage($script:startButton, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
  if (-not $process.WaitForExit($Timeout * 1000)) {
    $process.Refresh()
    Write-Warning ("Timed out after $Timeout s; closing the game (window " +
      $(if ($process.Responding) { 'still responding' } else { 'not responding: the game froze' }) + ').')
    Stop-Process -Id $process.Id -Force
    $process.WaitForExit(10000) | Out-Null
  }
} finally {
  Remove-Item Env:GURUMIN_AUTOTEST -ErrorAction SilentlyContinue
  if ($process -and -not $process.HasExited) { Stop-Process -Id $process.Id -Force; $process.WaitForExit(10000) | Out-Null }
  Start-Sleep -Milliseconds 500
  $log = Join-Path $GameDir 'GuruminModern.log'
  if (Test-Path $log) { Copy-Item $log (Join-Path $Out 'GuruminModern.log') -Force }
  $filesLog = Join-Path $GameDir 'GuruminModern-files.log'
  if (Test-Path $filesLog) { Copy-Item $filesLog (Join-Path $Out 'GuruminModern-files.log') -Force }
  for ($i = $added.Count - 1; $i -ge 0; $i--) { Remove-Item -LiteralPath $added[$i] -Recurse -Force -ErrorAction SilentlyContinue }
  $restored = $true
  foreach ($k in $kept) {
    if ($k.Existed) {
      Copy-Item $k.Copy $k.Path -Force
      if ((Get-FileHash $k.Path).Hash -ne $k.Hash) { $restored = $false; Write-Warning "Not restored: $($k.Path)" }
    } elseif (Test-Path $k.Path) {
      Remove-Item $k.Path -Force
    }
  }
  Write-Output ("Restored: " + $(if ($restored) { 'yes, hashes match' } else { 'NO' }))
}
$runLog = Join-Path $Out 'GuruminModern.log'
if (Test-Path $runLog) { Select-String -Path $runLog -Pattern '^(Autotest|Fault|Textures|Mod files):' | ForEach-Object { $_.Line } }
Get-ChildItem -Path $Out -Filter *.png | ForEach-Object { "Shot: $($_.FullName)" }
Write-Output "Output: $Out"
