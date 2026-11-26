param([switch]$Test)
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
    $flags = @('-std=c++17','-O1','-DNOMINMAX','-DWIN32_LEAN_AND_MEAN','-D_WIN32_WINNT=0x0A00',
               '-Ivendor','-Ivendor/sqlite-amalgamation-3490100','-Isrc','-Wall','-Wextra','-Wpedantic')
    Invoke-Compiler $cc @('-O2','-c','vendor/sqlite-amalgamation-3490100/sqlite3.c','-o','build/sqlite3.o')
    foreach ($unit in @('db','service')) {
        Invoke-Compiler $cpp ($flags + @('-c',"src/$unit.cpp",'-o',"build/$unit.o"))
    }
    $objects = @('build/db.o','build/service.o','build/sqlite3.o','-lbcrypt','-lws2_32','-lcrypt32','-lshell32','-pthread')
    Invoke-Compiler $cpp ($flags + @('src/main.cpp') + $objects + @('-o','build/campus_server.exe'))
    Invoke-Compiler $cpp ($flags + @('tests/service_test.cpp') + $objects + @('-o','build/campus_tests.exe'))
    if ($Test) {
        & './build/campus_tests.exe'
        if ($LASTEXITCODE -ne 0) { throw 'Business integration tests failed' }
    }
    Write-Host 'Build complete: backend/build/campus_server.exe'
} finally { Pop-Location }
