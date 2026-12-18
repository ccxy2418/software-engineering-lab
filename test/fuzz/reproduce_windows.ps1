$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$outDir = Join-Path $PSScriptRoot 'build_win'
New-Item -ItemType Directory -Force $outDir | Out-Null

$gpp = (Get-Command g++ -ErrorAction Stop).Source
$sqliteObj = Join-Path $root 'backend\build\sqlite3.o'
if (-not (Test-Path $sqliteObj)) {
    throw "Please run backend/build.ps1 first so sqlite3.o exists."
}

$common = @(
    '-std=c++17', '-O1', '-g', '-DNOMINMAX', '-DWIN32_LEAN_AND_MEAN', '-D_WIN32_WINNT=0x0A00',
    "-I$root\backend\src", "-I$root\backend\vendor", "-I$root\backend\vendor\sqlite-amalgamation-3490100",
    "$PSScriptRoot\fuzz_route_and_quote.cpp",
    "$root\backend\src\validator.cpp",
    "$root\backend\src\db.cpp",
    "$root\backend\src\crypto.cpp",
    $sqliteObj,
    '-lbcrypt', '-pthread'
)

Write-Host '[1/3] Compiling Pre-Fix baseline fuzz harness (fuzz_prefix.exe)...'
& $gpp @($common + @('-DFUZZ_PREFIX_BASELINE', '-o', "$outDir\fuzz_prefix.exe"))
if ($LASTEXITCODE -ne 0) { throw 'Failed to compile fuzz_prefix.exe' }

Write-Host '[2/3] Compiling Fixed fuzz harness (fuzz_fixed.exe)...'
& $gpp @($common + @('-o', "$outDir\fuzz_fixed.exe"))
if ($LASTEXITCODE -ne 0) { throw 'Failed to compile fuzz_fixed.exe' }

Write-Host '[3/3] Replaying AFL++ crash samples on Windows...'
$crashes = Get-ChildItem (Join-Path $PSScriptRoot 'crashes') -File -ErrorAction SilentlyContinue |
           Where-Object { $_.Name -like 'id*' }
if (-not $crashes) {
    throw 'No AFL++ crash files found under test/fuzz/crashes/'
}

foreach ($c in $crashes) {
    Write-Host "=== Sample: $($c.Name) ($($c.Length) bytes) ==="
    $rawText = [System.IO.File]::ReadAllText($c.FullName)
    Write-Host "Input preview: $($rawText.Substring(0, [Math]::Min(80, $rawText.Length)) -replace '\r|\n','\n')"

    $p1 = Start-Process -FilePath "$outDir\fuzz_prefix.exe" -RedirectStandardInput $c.FullName `
          -RedirectStandardError "$outDir\err_prefix.txt" -NoNewWindow -Wait -PassThru
    $err1 = (Get-Content "$outDir\err_prefix.txt" -Raw)
    Write-Host "  [Pre-fix] ExitCode=$($p1.ExitCode) | Stderr: $($err1.Trim())"

    $p2 = Start-Process -FilePath "$outDir\fuzz_fixed.exe" -RedirectStandardInput $c.FullName `
          -RedirectStandardError "$outDir\err_fixed.txt" -NoNewWindow -Wait -PassThru
    $err2 = (Get-Content "$outDir\err_fixed.txt" -Raw)
    Write-Host "  [Fixed]   ExitCode=$($p2.ExitCode) | Stderr: $($err2.Trim())"
}
