# Fetches the pinned OpenUSD SDK into .ost/, a store of its own, so other OpenStrata runtimes on this machine stay
# as they are. Needs the `ost` command. docs/reference/dependencies.md explains the pin.
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false

$artifact = 'sha256:03c5a8edcf9f362bebf9d84afd53f4e8e84b24edfa333ad375b0871a1feae463'
$remote = 'oci://ghcr.io/animu-sphere/openstrata-runtime-cy2026-lookdev@sha256:21cb5fe4c725c9918f6b18fe79b957cfec9d6032e3a40e2e8290ed2dcb70331f'

$previousHome = $env:OST_HOME
$env:OST_HOME = Join-Path (Split-Path $PSScriptRoot) '.ost'
try {
    New-Item -ItemType Directory -Force $env:OST_HOME | Out-Null
    ost artifact verify $artifact --json *> $null
    if ($LASTEXITCODE -ne 0) {
        ost artifact pull $remote --expect-artifact $artifact --require-kind runtime `
            --require-openusd cy2026/windows/x86_64/vulkan --require-openusd-version 26.08 `
            --require-sbom --require-provenance
        if ($LASTEXITCODE -ne 0) { throw 'OpenUSD SDK download failed' }
    }
    ost runtime pull cy2026 --profile lookdev --from-artifact $artifact --force
    if ($LASTEXITCODE -ne 0) { throw 'OpenUSD SDK could not be unpacked' }
} finally {
    $env:OST_HOME = $previousHome
}
