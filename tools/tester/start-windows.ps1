# Serves the app folder on localhost only (a free port) and opens it in an Edge app window.
# Close this window, or press Ctrl+C, to stop. Not yet tried on Windows.
param([string]$Dir = (Join-Path $PSScriptRoot 'app'))
if (-not (Test-Path (Join-Path $Dir 'index.html'))) { $Dir = $PSScriptRoot }
if (-not (Test-Path (Join-Path $Dir 'index.html'))) { Write-Host "index.html not found in $Dir"; exit 2 }
$Dir = (Resolve-Path $Dir).Path
$mime = @{ '.html'='text/html; charset=utf-8'; '.js'='text/javascript; charset=utf-8'; '.css'='text/css; charset=utf-8';
           '.json'='application/json'; '.png'='image/png'; '.svg'='image/svg+xml'; '.wasm'='application/wasm'; '.md'='text/plain; charset=utf-8' }
$listener = $null
foreach ($try in 1..20) {
  $port = Get-Random -Minimum 20000 -Maximum 60000
  $l = New-Object System.Net.HttpListener
  $l.Prefixes.Add("http://localhost:$port/")
  try { $l.Start(); $listener = $l; break } catch { $l.Close() }
}
if (-not $listener) { Write-Host 'Could not open a port.'; exit 1 }
$url = "http://localhost:$port/"
Write-Host "OpenPMR is at $url (leave this window open; Ctrl+C stops it)"
$edge = @("${env:ProgramFiles(x86)}\Microsoft\Edge\Application\msedge.exe", "$env:ProgramFiles\Microsoft\Edge\Application\msedge.exe") |
        Where-Object { $_ -and (Test-Path $_) } | Select-Object -First 1
# A profile folder of its own that stays between launches: it holds the radio's USB permissions and the backups
# kept in the browser.
$prof = Join-Path $env:LOCALAPPDATA 'OpenPMR\browser'
New-Item -ItemType Directory -Force -Path $prof | Out-Null
if ($edge) { Start-Process $edge "--app=$url --user-data-dir=`"$prof`" --no-first-run" } else { Write-Host "Edge not found. Open $url in Edge or Chrome." }
try {
  while ($listener.IsListening) {
    $ctx = $listener.GetContext()
    $rel = [Uri]::UnescapeDataString($ctx.Request.Url.AbsolutePath).TrimStart('/')
    if ($rel -eq '') { $rel = 'index.html' }
    $path = [System.IO.Path]::GetFullPath((Join-Path $Dir $rel))
    if ($path.StartsWith($Dir) -and (Test-Path $path -PathType Leaf)) {
      $ext = [System.IO.Path]::GetExtension($path).ToLower()
      $ctx.Response.ContentType = if ($mime.ContainsKey($ext)) { $mime[$ext] } else { 'application/octet-stream' }
      $bytes = [System.IO.File]::ReadAllBytes($path)
      $ctx.Response.ContentLength64 = $bytes.Length
      $ctx.Response.OutputStream.Write($bytes, 0, $bytes.Length)
    } else { $ctx.Response.StatusCode = 404 }
    $ctx.Response.Close()
  }
} finally { $listener.Stop() }
