param(
    [string]$Port = '',
    [switch]$BuildOnly
)

$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path -Parent $PSScriptRoot
$platformIo = Get-Command pio -ErrorAction SilentlyContinue
if (-not $platformIo) {
    $platformIo = Get-Command platformio -ErrorAction SilentlyContinue
}
if (-not $platformIo) {
    throw 'PlatformIO CLI (pio) is not installed or is not on PATH. Install PlatformIO Core, then rerun this script.'
}

Push-Location $repoRoot
try {
    & $platformIo.Source run -e esp32dev
    if ($LASTEXITCODE -ne 0) { throw "Firmware build failed with exit code $LASTEXITCODE." }

    $firmwareBin = Join-Path $repoRoot '.pio\build\esp32dev\firmware.bin'
    if (-not (Test-Path -LiteralPath $firmwareBin)) { throw "Build succeeded but firmware image was not found: $firmwareBin" }
    Write-Host "Instrumented firmware built: $firmwareBin"
    if ($BuildOnly) { return }

    $uploadArguments = @('run', '-e', 'esp32dev', '-t', 'upload')
    if ($Port) { $uploadArguments += @('--upload-port', $Port) }
    & $platformIo.Source @uploadArguments
    if ($LASTEXITCODE -ne 0) { throw "Firmware upload failed with exit code $LASTEXITCODE." }
    Write-Host 'Upload completed. Reconnect to the logger and verify /api/status reports firmware V19.'
}
finally {
    Pop-Location
}
