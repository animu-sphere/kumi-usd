# Fetches the pinned OpenUSD SDK into .ost/, a store of its own, so other OpenStrata runtimes on this machine stay
# as they are. Needs the `ost` command. docs/reference/dependencies.md explains the pin.
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false

$artifact = 'sha256:6d1516cb06529dbe6de70c84553df5fb06ac2237f89df4ea01b73d26201ac91d'
$remote = 'oci://ghcr.io/animu-sphere/openstrata-runtime-cy2026-lookdev@sha256:bb0a3e632555ad482131527a3f6013a848c12e499e5320ddc92251c3f7935f5f'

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
