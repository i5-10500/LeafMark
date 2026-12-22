$ErrorActionPreference = 'Stop'
Set-Location (Split-Path $PSScriptRoot)
g++ -std=c++17 -O2 -static -I tmp/md/src tests/markdown.cpp tmp/md.o -o tmp/tests.exe
if ($LASTEXITCODE) { throw 'Test build failed' }
./tmp/tests.exe
if ($LASTEXITCODE) { throw 'Markdown tests failed' }
g++ -std=c++17 -O2 -static -DUNICODE -I tmp/scintilla/include -I tmp/md/src tests/preview.cpp tmp/md.o tmp/scintilla/bin/libscintilla.a -o tmp/preview-test.exe -luxtheme -ladvapi32 -ldwmapi -lcomdlg32 -lgdi32 -luser32 -limm32 -lole32 -luuid -loleaut32 -lmsimg32 -lwindowscodecs
if ($LASTEXITCODE) { throw 'Preview test build failed' }
./tmp/preview-test.exe
if ($LASTEXITCODE) { throw 'Preview tests failed' }
