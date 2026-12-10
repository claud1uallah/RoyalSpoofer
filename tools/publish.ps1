param(
    [Parameter(Mandatory = $true)][string]$Version,
    [string]$Message = ""
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
if ($Version -notmatch '^\d+(\.\d+){1,3}$') { throw "Version must look like 1.2.3" }

$main = Join-Path $root "src\main.cpp"
$text = Get-Content $main -Raw
$text = $text -replace '#define ROYAL_VERSION "[^"]+"', "#define ROYAL_VERSION `"$Version`""
Set-Content -LiteralPath $main -Value $text -NoNewline

Push-Location $root
try {
    cmd /c build.bat
    if ($LASTEXITCODE -ne 0) { throw "Build failed" }
    $exe = Join-Path $root "build\RoyalSpoofer.exe"
    if (!(Test-Path $exe)) { throw "Missing $exe" }

    Set-Content -LiteralPath (Join-Path $root "version.txt") -Value $Version -NoNewline
    Copy-Item -LiteralPath $exe -Destination (Join-Path $root "RoyalSpoofer.exe") -Force

    git add -A
    git commit -m ($(if ($Message) { $Message } else { "release v$Version" }))
    git push origin main
    Write-Host "Published v$Version" -ForegroundColor Green
} finally {
    Pop-Location
}
