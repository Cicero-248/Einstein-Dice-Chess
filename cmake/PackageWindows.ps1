# MSYS2 UCRT64 + Qt 6. 运行前先构建 Release 版的 GUI 和 CLI。
param([string]$Build = "build/release", [string]$Output = "build/desktop")

$ErrorActionPreference = "Stop"
$tools = Split-Path -Parent (Get-Command qmake6.exe).Source
$plugins = & "$tools/qmake6.exe" -query QT_INSTALL_PLUGINS
$dump = Join-Path $tools "objdump.exe"
$platforms = Join-Path $Output "platforms"
New-Item -ItemType Directory -Path $platforms -Force | Out-Null
Copy-Item -LiteralPath "$Build/einstein_gui.exe","$Build/einstein_cli.exe" -Destination $Output
Copy-Item -LiteralPath "$plugins/platforms/qwindows.dll" -Destination $platforms

# 只携带此工具链中的运行库。Windows 自带的库使用系统版本。
$visited = @{}
function Copy-EinsteinLibraries([string]$File) {
    Push-Location -LiteralPath (Split-Path -Parent $File)
    try { $imports = & $dump -p (Split-Path -Leaf $File) }
    finally { Pop-Location }
    if ($LASTEXITCODE -ne 0) { throw "Cannot inspect $File" }
    foreach ($line in $imports) {
        if ($line -notmatch 'DLL Name:\s*(\S+\.dll)$') { continue }
        $name = $Matches[1]
        if ($visited.ContainsKey($name)) { continue }
        $visited[$name] = $true
        $library = Join-Path $tools $name
        if (Test-Path -LiteralPath $library) {
            Copy-Item -LiteralPath $library -Destination $Output
            Copy-EinsteinLibraries $library
        }
    }
}
Copy-EinsteinLibraries "$Output/einstein_gui.exe"
Copy-EinsteinLibraries "$platforms/qwindows.dll"
Set-Content -LiteralPath "$Output/qt.conf" -Value "[Paths]","Plugins=." -Encoding ascii
Write-Output "Ready: $Output/einstein_gui.exe"
