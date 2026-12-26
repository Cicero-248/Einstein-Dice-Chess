# Run in PowerShell 7 with the MSYS2 UCRT64 toolchain, Qt 6 and NSIS.
param([string]$Build = 'build', [string]$Compiler = 'makensis.exe')
$ErrorActionPreference = 'Stop'
$buildPath = (Resolve-Path -LiteralPath $Build).Path
$stage = Join-Path $buildPath ("setup-" + [guid]::NewGuid().ToString('N'))
$payload = Join-Path $stage 'payload'
& "$PSScriptRoot/PackageWindows.ps1" -Build $buildPath -Output $payload
$share = Join-Path (Split-Path (Get-Command qmake6.exe).Source) '../share'
$licenses = New-Item -ItemType Directory -Path "$payload/licenses"
foreach ($name in 'libb2','brotli','double-conversion','freetype','gettext-runtime','glib2','graphite2','harfbuzz','libiconv','md4c','pcre2','libpng','libstdc++','libgcc','libwinpthread','zlib','zstd','qt6-base') {
    Copy-Item -LiteralPath "$share/licenses/$name" -Destination $licenses.FullName -Recurse
}
Copy-Item "$share/icu/*/LICENSE" -Destination "$licenses/ICU-LICENSE.txt"
Copy-Item "$PSScriptRoot/../src/gui/EinStein.ico" -Destination $stage
Copy-Item "$PSScriptRoot/Installer.nsi" -Destination $stage
Copy-Item "$PSScriptRoot/../README.md" -Destination $payload
# Uninstall only the exact files that we shipped. Never recursively remove user data.
$files = Get-ChildItem -LiteralPath $payload -File -Recurse
$removals = foreach ($file in $files) {
    'Delete "$INSTDIR\' + [IO.Path]::GetRelativePath($payload, $file.FullName) + '"'
}
$removals += foreach ($dir in (Get-ChildItem -LiteralPath $payload -Directory -Recurse | Sort-Object FullName -Descending)) {
    'RMDir "$INSTDIR\' + [IO.Path]::GetRelativePath($payload, $dir.FullName) + '"'
}
$removals | Set-Content "$stage/RemovePayload.nsh" -Encoding utf8BOM
$size = [Math]::Ceiling(($files | Measure-Object Length -Sum).Sum / 1KB)
Push-Location $stage
try {
    & $Compiler -V2 "-DSIZE_KB=$size" Installer.nsi
    if ($LASTEXITCODE) {throw 'NSIS build failed'}
    $setup = Get-Item 'Einstein-Dice-Chess-1.1.0-Windows-x64.exe'
    Copy-Item $setup.FullName -Destination $buildPath
    ((Get-FileHash $setup.FullName).Hash.ToLowerInvariant() + '  ' + $setup.Name) | Set-Content "$buildPath/SHA256SUMS.txt" -Encoding ascii
    Write-Output "Installer: $buildPath/$($setup.Name)"
} finally {Pop-Location}
