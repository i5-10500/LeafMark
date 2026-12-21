$ErrorActionPreference = 'Stop'
Set-Location (Split-Path $PSScriptRoot)
g++ -std=c++17 -O2 -static -I tmp/md/src tests/markdown.cpp tmp/md.o -o tmp/tests.exe
if ($LASTEXITCODE) { throw 'Test build failed' }
./tmp/tests.exe
if ($LASTEXITCODE) { throw 'Markdown tests failed' }
