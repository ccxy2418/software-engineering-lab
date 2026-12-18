$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$backend = Join-Path $root 'backend'
Push-Location $backend
try {
    $covOut = Join-Path $PSScriptRoot 'gcov_raw.txt'
    $units = @('validator', 'crypto', 'db', 'order_ops', 'service')
    $lines = @()
    foreach ($u in $units) {
        $gcda = Get-ChildItem 'build/cov' -Filter "*$u*.gcda" -ErrorAction SilentlyContinue | Select-Object -First 1
        if (-not $gcda) {
            $lines += "=== $u.cpp : NO .gcda FOUND ==="
            continue
        }
        $lines += "=== $u.cpp ==="
        $res = & gcov -b -c -o 'build/cov' $gcda.FullName 2>&1
        $lines += $res
    }
    $lines | Set-Content -Encoding UTF8 $covOut
    # Move generated .gcov files into test/unit/gcov_files/
    $gcovDir = Join-Path $PSScriptRoot 'gcov_files'
    New-Item -ItemType Directory -Force $gcovDir | Out-Null
    Get-ChildItem $backend -Filter '*.gcov' | ForEach-Object {
        if ($_.Name -match '^(validator|crypto|db|order_ops|service)\.cpp\.gcov$') {
            Move-Item -Force $_.FullName (Join-Path $gcovDir $_.Name)
        } else {
            Remove-Item -Force $_.FullName
        }
    }
    Write-Host "Saved raw gcov output to $covOut"
} finally { Pop-Location }
