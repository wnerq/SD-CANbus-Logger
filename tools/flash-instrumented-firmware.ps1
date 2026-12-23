param(
    [string]$Port = '',
    [switch]$BuildOnly
)

$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path -Parent $PSScriptRoot
$pioExe = $null
foreach ($name in @('pio', 'platformio')) {
    $cmd = Get-Command $name -ErrorAction SilentlyContinue
    if ($cmd) { $pioExe = $cmd.Source; break }
}
if (-not $pioExe) {
    $candidates = @(
        (Join-Path $repoRoot '.venv\Scripts\pio.exe'),
        (Join-Path $env:USERPROFILE '.platformio\penv\Scripts\pio.exe'),
        (Join-Path $env:USERPROFILE '.platformio\penv\Scripts\platformio.exe')
    )
    foreach ($candidate in $candidates) {
        if ($candidate -and (Test-Path -LiteralPath $candidate)) {
            $pioExe = $candidate
            break
        }
    }
}
if (-not $pioExe) {
    throw 'PlatformIO CLI (pio) is not installed or is not on PATH. Install PlatformIO Core or add ~/.platformio/penv/Scripts to PATH, then rerun this script.'
}

Push-Location $repoRoot
try {
    & $pioExe run -e esp32dev
    if ($LASTEXITCODE -ne 0) { throw "Firmware build failed with exit code $LASTEXITCODE." }

    $firmwareBin = Join-Path $repoRoot '.pio\build\esp32dev\firmware.bin'
    if (-not (Test-Path -LiteralPath $firmwareBin)) { throw "Build succeeded but firmware image was not found: $firmwareBin" }
    Write-Host "Instrumented firmware built: $firmwareBin"
    if ($BuildOnly) { return }

    $uploadArguments = @('run', '-e', 'esp32dev', '-t', 'upload')
    if ($Port) { $uploadArguments += @('--upload-port', $Port) }
    & $pioExe @uploadArguments
    if ($LASTEXITCODE -ne 0) { throw "Firmware upload failed with exit code $LASTEXITCODE." }
    Write-Host 'Upload completed. Reconnect to the logger and verify /api/status reports firmware V19.'
}
finally {
    Pop-Location
}
