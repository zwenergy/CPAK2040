$ErrorActionPreference = 'Stop'
$compiler = Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
Push-Location (Join-Path $PSScriptRoot '..\..')
try {
    New-Item -ItemType Directory -Force .build, artifacts | Out-Null
    & $compiler /nologo /warnaserror /optimize /out:.build\PakFilesTests.exe tools\windows\PakFiles.cs tests\PakFilesTests.cs
    if ($LASTEXITCODE) { throw 'Test compilation failed' }
    & .\.build\PakFilesTests.exe
    if ($LASTEXITCODE) { throw 'Pack file tests failed' }
    & $compiler /nologo /warnaserror /target:winexe /optimize /out:artifacts\CPAK2040-Pack-Manager.exe tools\windows\PakFiles.cs tools\windows\PakManager.cs
    if ($LASTEXITCODE) { throw 'Pack Manager compilation failed' }
} finally {
    Pop-Location
}
