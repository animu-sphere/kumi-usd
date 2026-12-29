# Fetches the pinned OpenUSD SDK into .ost/, a store of its own, so other OpenStrata runtimes on this machine stay
# as they are. Needs the `ost` command. docs/reference/dependencies.md explains the pin.
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false

$artifact = 'sha256:a5bf7f2aa5557e7028fbd6e9dee34505d3ebf475d8584ae4ea16a5ea182fafa7'
$remote = 'oci://ghcr.io/animu-sphere/openstrata-runtime-cy2026-lookdev@sha256:8a0e3845ef291db2ace72b1c2ac5b5865945b6b7a8b10768f813ab3c13d7506c'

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
