$ErrorActionPreference = "Stop"
$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$htmlFile = Join-Path $scriptDir "UniLang_CS424_Report.html"
$pdfFile  = Join-Path $scriptDir "UniLang_CS424_Report.pdf"

if (-not (Test-Path $htmlFile)) {
    throw "HTML report not found at $htmlFile. Run 'python report/generate_report.py' first."
}

$chrome = @(
    "C:\Program Files\Google\Chrome\Application\chrome.exe",
    "C:\Program Files (x86)\Google\Chrome\Application\chrome.exe",
    "C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe",
    "C:\Program Files\Microsoft\Edge\Application\msedge.exe"
) | Where-Object { Test-Path $_ } | Select-Object -First 1

if (-not $chrome) {
    throw "Could not find Chrome or Edge to render PDF."
}

$udir = Join-Path $env:TEMP "unilang-pdf-render"
$uri = ([System.Uri]$htmlFile).AbsoluteUri

$p = Start-Process -FilePath $chrome `
    -ArgumentList "--headless=new","--disable-gpu","--user-data-dir=`"$udir`"","--no-pdf-header-footer","--print-to-pdf=`"$pdfFile`"","$uri" `
    -Wait -PassThru -NoNewWindow

if ($p.ExitCode -ne 0 -or -not (Test-Path $pdfFile)) {
    throw "PDF generation failed (exit code $($p.ExitCode))."
}

$info = Get-Item $pdfFile
Write-Host "PDF built successfully: $($info.FullName) ($($info.Length) bytes)"
