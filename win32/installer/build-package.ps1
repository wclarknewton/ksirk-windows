param(
    [string]$Version = "1.0.0",
    [string]$BuildDir = "",
    [string]$OutDir = ""
)

$ErrorActionPreference = "Stop"

$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$repoRoot = (Resolve-Path (Join-Path $scriptDir "..\..")).Path
$workspaceRoot = Split-Path -Parent $repoRoot

if (-not $BuildDir) { $BuildDir = Join-Path $workspaceRoot "build-win32" }
if (-not $OutDir)   { $OutDir   = Join-Path $workspaceRoot "release" }

$msysBash = "C:\msys64\usr\bin\bash.exe"
if (-not (Test-Path $msysBash)) {
    throw "MSYS2 bash not found at $msysBash"
}

function ConvertTo-MsysPath([string]$winPath) {
    $drive = $winPath.Substring(0, 1).ToLowerInvariant()
    $rest = $winPath.Substring(2) -replace '\\', '/'
    return "/$drive$rest"
}

Write-Host "=== 1. Building Release ksirk-win32.exe ==="
$win32SrcUnix = ConvertTo-MsysPath $repoRoot
$buildDirUnix = ConvertTo-MsysPath $BuildDir

$env:MSYSTEM = "UCRT64"
& $msysBash -lc "set -e; cmake -S '$win32SrcUnix/win32' -B '$buildDirUnix' -G Ninja -DCMAKE_BUILD_TYPE=Release; cmake --build '$buildDirUnix' -j; strip '$buildDirUnix/ksirk-win32.exe'"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "=== 2. Staging clean distribution files ==="
$stageDir = Join-Path $OutDir "stage\KsirK-Win32"
if (Test-Path $stageDir) { Remove-Item -Recurse -Force $stageDir }
New-Item -ItemType Directory -Force -Path `
    "$stageDir\skins\default\Data", `
    "$stageDir\skins\default\Images" | Out-Null

Copy-Item -Force (Join-Path $BuildDir "ksirk-win32.exe") "$stageDir\"
Copy-Item -Force (Join-Path $repoRoot "COPYING") "$stageDir\"
Copy-Item -Force (Join-Path $repoRoot "ksirk\skins\default\Data\world.desktop") "$stageDir\skins\default\Data\"
Copy-Item -Force (Join-Path $repoRoot "ksirk\skins\default\Images\pool.svg") "$stageDir\skins\default\Images\"
Copy-Item -Force (Join-Path $repoRoot "ksirk\skins\default\Images\map.png") "$stageDir\skins\default\Images\"
Copy-Item -Force (Join-Path $repoRoot "ksirk\skins\default\Images\map-mask.png") "$stageDir\skins\default\Images\"

Write-Host "=== 3. Creating Portable ZIP ==="
$zipPath = Join-Path $OutDir "KsirK-Win32-$Version-Portable.zip"
if (Test-Path $zipPath) { Remove-Item -Force $zipPath }
Compress-Archive -Path "$stageDir\*" -DestinationPath $zipPath -CompressionLevel Optimal

Write-Host "=== 4. Building NSIS Setup Installer ==="
$setupPath = Join-Path $OutDir "KsirK-Win32-$Version-Setup.exe"
$nsiPath = Join-Path $scriptDir "ksirk-win32.nsi"
$licensePath = Join-Path $repoRoot "COPYING"
$iconPath = Join-Path $repoRoot "favicon.ico"

$makensis = "C:\msys64\ucrt64\bin\makensis.exe"
if (-not (Test-Path $makensis)) {
    throw "makensis.exe not found at $makensis (install via: pacman -S mingw-w64-ucrt-x86_64-nsis)"
}

& $makensis `
    "-DAPP_VERSION=$Version" `
    "-DSTAGE_DIR=$stageDir" `
    "-DLICENSE_FILE=$licensePath" `
    "-DICON_FILE=$iconPath" `
    "-DOUT_FILE=$setupPath" `
    $nsiPath
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host ""
Write-Host "=== Packaging Complete! ==="
Get-Item $setupPath, $zipPath | Select-Object FullName, @{Name='SizeMB';Expression={[math]::Round($_.Length/1MB, 2)}} | Format-Table -AutoSize
