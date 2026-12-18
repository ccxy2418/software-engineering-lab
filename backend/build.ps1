param(
    [switch]$Test,
    [switch]$Coverage
)
$ErrorActionPreference = 'Stop'
$build = Join-Path $PSScriptRoot 'build'
New-Item -ItemType Directory -Force $build | Out-Null
$cpp = (Get-Command g++ -ErrorAction Stop).Source
$cc = Join-Path (Split-Path $cpp) 'gcc.exe'
function Invoke-Compiler([string]$Compiler, [string[]]$Arguments) {
    & $Compiler @Arguments
    if ($LASTEXITCODE -ne 0) { throw "Compiler failed with exit code $LASTEXITCODE" }
}
Push-Location $PSScriptRoot
try {
    $opt = if ($Coverage) { '-O0' } else { '-O1' }
    $covFlags = if ($Coverage) { @('--coverage', '-fprofile-dir=build/cov', '-g') } else { @() }
    $flags = @('-std=c++17', $opt, '-DNOMINMAX', '-DWIN32_LEAN_AND_MEAN', '-D_WIN32_WINNT=0x0A00',
               '-Ivendor', '-Ivendor/sqlite-amalgamation-3490100', '-Isrc', '-Wall', '-Wextra', '-Wpedantic') + $covFlags

    if ($Coverage) {
        New-Item -ItemType Directory -Force (Join-Path $build 'cov') | Out-Null
        Get-ChildItem (Join-Path $build 'cov') -Filter '*.gcda' -ErrorAction SilentlyContinue | Remove-Item -Force
        Get-ChildItem $build -Filter '*.gcda' -ErrorAction SilentlyContinue | Remove-Item -Force
        Get-ChildItem $build -Filter '*.gcno' -ErrorAction SilentlyContinue | Remove-Item -Force
    }

    if (-not (Test-Path 'build/sqlite3.o')) {
        Invoke-Compiler $cc @('-O2', '-c', 'vendor/sqlite-amalgamation-3490100/sqlite3.c', '-o', 'build/sqlite3.o')
    }
    if (-not (Test-Path 'build/gtest-all.o')) {
        Invoke-Compiler $cpp @('-std=c++17', '-O2', '-Ivendor/googletest/include', '-Ivendor/googletest',
                               '-c', 'vendor/googletest/src/gtest-all.cc', '-o', 'build/gtest-all.o')
    }
    if (-not (Test-Path 'build/gtest_main.o')) {
        Invoke-Compiler $cpp @('-std=c++17', '-O2', '-Ivendor/googletest/include', '-Ivendor/googletest',
                               '-c', 'vendor/googletest/src/gtest_main.cc', '-o', 'build/gtest_main.o')
    }

    $units = @('crypto', 'db', 'validator', 'order_ops', 'service')
    foreach ($unit in $units) {
        Invoke-Compiler $cpp ($flags + @('-c', "src/$unit.cpp", '-o', "build/$unit.o"))
    }

    $coreObjects = @('build/crypto.o', 'build/db.o', 'build/validator.o', 'build/order_ops.o',
                     'build/service.o', 'build/sqlite3.o')
    $winLibs = @('-lbcrypt', '-lws2_32', '-lcrypt32', '-lshell32', '-pthread') + $covFlags
    $gtestFlags = @('-Ivendor/googletest/include')
    $gtestObjects = @('build/gtest-all.o', 'build/gtest_main.o')

    Invoke-Compiler $cpp ($flags + @('src/main.cpp') + $coreObjects + $winLibs + @('-o', 'build/campus_server.exe'))
    Invoke-Compiler $cpp ($flags + @('tests/service_test.cpp') + $coreObjects + $winLibs + @('-o', 'build/campus_tests.exe'))
    Invoke-Compiler $cpp ($flags + $gtestFlags + @('tests/unit_gtest.cpp') + $coreObjects + $gtestObjects + $winLibs + @('-o', 'build/campus_unit_tests.exe'))
    Invoke-Compiler $cpp ($flags + $gtestFlags + @('tests/integration_gtest.cpp') + $coreObjects + $gtestObjects + $winLibs + @('-o', 'build/campus_integration_tests.exe'))

    if ($Test) {
        & './build/campus_unit_tests.exe'
        if ($LASTEXITCODE -ne 0) { throw 'GTest unit tests failed' }
        & './build/campus_integration_tests.exe'
        if ($LASTEXITCODE -ne 0) { throw 'GTest integration tests failed' }
        & './build/campus_tests.exe'
        if ($LASTEXITCODE -ne 0) { throw 'Business end-to-end tests failed' }
    }
    Write-Host 'Build complete: backend/build/campus_server.exe'
} finally { Pop-Location }
