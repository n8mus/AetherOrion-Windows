# Cut the AetherSDR-Orion Windows zip from an already-built tree.
#
# Run from a shell where dumpbin resolves (x64 Native Tools prompt), in the
# repo root, after `cmake --build build --target AetherSDR`:
#
#     powershell -ExecutionPolicy Bypass -File packaging\windows\make-orion-zip.ps1 -Version v0.1.0-2026.12.16
#
# The proprietary sdrplay_api.dll is NEVER in the zip: the operator's own
# SDRplay API install provides it at run time.
param(
    [Parameter(Mandatory = $true)][string]$Version,
    [string]$BuildDir = "build",
    # Qt the tree was built with; default is what CMake recorded.
    [string]$QtDir = ""
)

$ErrorActionPreference = "Stop"
function Fail([string]$msg) { Write-Host "PACKAGE: $msg" -ForegroundColor Red; exit 1 }

if (-not (Test-Path "$BuildDir\AetherSDR-Orion-Windows.exe")) { Fail "build AetherSDR first" }
if (-not $QtDir) {
    $line = Select-String -Path "$BuildDir\CMakeCache.txt" -Pattern '^Qt6_DIR:[^=]*=(.+)$' | Select-Object -First 1
    if (-not $line) { Fail "Qt6_DIR not in CMakeCache.txt - pass -QtDir" }
    $QtDir = (Resolve-Path (Join-Path $line.Matches[0].Groups[1].Value "..\..\..")).Path
}
$windeployqt = Join-Path $QtDir "bin\windeployqt.exe"
if (-not (Test-Path $windeployqt)) { Fail "no windeployqt at $windeployqt" }

$name  = "AetherSDR-Orion-Windows-$Version-win64"
$out   = "$BuildDir\package"
$stage = "$out\$name"
if (Test-Path $stage) { Remove-Item -Recurse -Force $stage }
New-Item -ItemType Directory -Force -Path $stage | Out-Null

foreach ($f in "AetherSDR-Orion-Windows.exe", "aether-dv-waveform.exe", "AetherDV.cfg") {
    if (-not (Test-Path "$BuildDir\$f")) { Fail "$f is missing from $BuildDir" }
    Copy-Item "$BuildDir\$f" $stage
}

# windeployqt treats any Qt6* DLL as a Qt module and looks for it in Qt's bin.
Copy-Item third_party\qtkeychain\bin\qt6keychain.dll (Join-Path $QtDir "bin") -Force
$env:PATH = "$(Join-Path $QtDir 'bin');$((Resolve-Path third_party\fftw3\bin).Path);$env:PATH"
& $windeployqt "$stage\AetherSDR-Orion-Windows.exe" --release --no-translations --no-system-d3d-compiler
if ($LASTEXITCODE -ne 0) { Fail "windeployqt failed" }
# SQLite (our log) and ODBC (reading HRD Logbook); the other drivers need
# client libraries we lack.
Get-ChildItem "$stage\sqldrivers\*.dll" | Where-Object { $_.Name -notin "qsqlite.dll", "qsqlodbc.dll" } | Remove-Item
Copy-Item third_party\qtkeychain\bin\qt6keychain.dll $stage -Force
Copy-Item third_party\fftw3\bin\libfftw3-3.dll, third_party\fftw3\bin\libfftw3f-3.dll $stage
Get-ChildItem "$BuildDir\*.dll" | Where-Object { -not (Test-Path (Join-Path $stage $_.Name)) } |
    ForEach-Object { Copy-Item $_.FullName $stage }

# Microsoft C++ runtime, so a fresh PC needs nothing installed first.
$runtime = "$out\msvc-runtime"
powershell -NoProfile -ExecutionPolicy Bypass -File packaging\windows\stage-msvc-runtime.ps1 -OutputDir $runtime
if ($LASTEXITCODE -ne 0) { Fail "MSVC runtime staging failed" }
Copy-Item "$runtime\*.dll" $stage -Force

New-Item -ItemType Directory -Force "$stage\licenses" | Out-Null
Copy-Item LICENSE, THIRD_PARTY_LICENSES "$stage\licenses"
Copy-Item third_party\fftw3\COPYING "$stage\licenses\FFTW-COPYING.txt"
Copy-Item packaging\windows\README-WINDOWS-ORION.txt "$stage\README-WINDOWS.txt"

if (Get-ChildItem -Recurse $stage -Filter "sdrplay_api*") { Fail "SDRplay files in the package - never bundle them" }
powershell -NoProfile -ExecutionPolicy Bypass -File packaging\windows\check-deploy-dependencies.ps1 -DeployDir $stage
if ($LASTEXITCODE -ne 0) { Fail "the package is not self-contained" }

$zip = "$out\$name.zip"
if (Test-Path $zip) { Remove-Item $zip }
Compress-Archive -Path "$stage\*" -DestinationPath $zip
$hash = (Get-FileHash $zip -Algorithm SHA256).Hash.ToLower()
Write-Host ("built: {0} ({1:N1} MB)" -f $zip, ((Get-Item $zip).Length / 1MB))
Write-Host "sha256: $hash"
