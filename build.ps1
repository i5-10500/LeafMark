$ErrorActionPreference = "Stop"
Set-Location $PSScriptRoot
New-Item -ItemType Directory -Force tmp,outputs | Out-Null
function Assert-Success { if ($LASTEXITCODE) { throw "Build step failed ($LASTEXITCODE)" } }
if (!(Test-Path tmp/scintilla/win32/makefile)) {
    curl.exe -fsSL https://www.scintilla.org/scintilla446.zip -o tmp/s.zip
    Assert-Success
    if ((Get-FileHash tmp/s.zip).Hash -ne 'AA5C65AEBBE83184D7B243D29656F17A6F176CFC3898DB85B02A5F4F138F9552') { throw 'Invalid Scintilla archive' }
    tar -xf tmp/s.zip -C tmp
    Assert-Success
}
if (!(Test-Path tmp/md/src/md4c.c)) {
    git clone --depth 1 --branch release-0.5.2 https://github.com/mity/md4c.git tmp/md
    Assert-Success
}
if ((git -C tmp/md rev-parse HEAD) -ne '729e6b8b320caa96328968ab27d7db2235e4fb47') { throw 'Invalid MD4C revision' }
# Recreate the two local layout hooks from pristine, pinned sources on each build.
if ((Get-FileHash tmp/s.zip).Hash -ne 'AA5C65AEBBE83184D7B243D29656F17A6F176CFC3898DB85B02A5F4F138F9552') { throw 'Invalid Scintilla archive' }
$zip = [IO.Compression.ZipFile]::OpenRead((Resolve-Path tmp/s.zip).Path)
try {
    foreach ($file in 'EditView','Editor') {
        $path = "scintilla/src/$file.cxx"
        $reader = [IO.StreamReader]::new($zip.GetEntry($path).Open())
        try { $original = $reader.ReadToEnd() } finally { $reader.Dispose() }
        if ($file -eq 'EditView') {
            $offset = $original.IndexOf('// Calculate line start positions based upon width.')
            $insert = (Get-Content src/preview-wrap.inc -Raw -Encoding utf8)
            $updated = $original.Insert($offset, $insert + [Environment]::NewLine)
            $updated = (Get-Content src/line-wrap.h -Raw -Encoding utf8) + [Environment]::NewLine + $updated
        } else {
            # Obtain the trailing edge at a wrap using Scintilla's existing PointEnd flag.
            $offset = $original.IndexOf('LocationFromPosition(lParam)', $original.IndexOf('case SCI_POINTXFROMPOSITION:'))
            $updated = $original.Insert($offset + 'LocationFromPosition(lParam'.Length, ', wParam == 1 ? peSubLineEnd : peDefault')
        }
        $target = (Resolve-Path "tmp/$path").Path
        if ([IO.File]::ReadAllText($target) -cne $updated) { [IO.File]::WriteAllText($target,$updated) }
    }
} finally { $zip.Dispose() }
mingw32-make -C tmp/scintilla/win32 -j6 NO_CXX11_REGEX=1 ../bin/libscintilla.a
Assert-Success
gcc -O2 -c tmp/md/src/md4c.c -o tmp/md.o
Assert-Success
windres app.rc tmp/app.o
Assert-Success
g++ -std=c++17 -O2 -Wall -I tmp/scintilla/include -I tmp/md/src src/main.cpp tmp/app.o tmp/md.o tmp/scintilla/bin/libscintilla.a -o outputs/LeafMark.exe -static -s -municode -mwindows -luxtheme -ladvapi32 -ldwmapi -lcomdlg32 -lgdi32 -luser32 -limm32 -lole32 -luuid -loleaut32 -lmsimg32 -lwindowscodecs
Assert-Success
