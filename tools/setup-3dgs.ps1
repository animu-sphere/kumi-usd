# Builds the pinned USD 3DGS plugins against the OpenUSD SDK in .ost/ and installs them into install/usd-3dgs-plugins,
# where the build looks for them. KumiUSD does not link them; OpenUSD loads them when a stage names a splat file.
# Run tools/setup-openusd.ps1 first, then this from the same v143 developer prompt as the build, so that the ABI
# matches. docs/reference/dependencies.md explains the pin.
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true

$revision = '6af864a1e9d05b41744d6b23b2661271eb8e2e83'

$root = Split-Path $PSScriptRoot
$source = Join-Path $root 'build/usd-3dgs-plugins/source'
$build = Join-Path $root 'build/usd-3dgs-plugins/build'
$openusd = Join-Path $root '.ost/runtimes/openstrata-cy2026-windows-x86_64-py313-lookdev'
if (-not (Test-Path $openusd)) { throw 'The OpenUSD SDK is missing. Run tools/setup-openusd.ps1 first.' }

if (-not (Test-Path (Join-Path $source '.git'))) { git init --quiet $source }
git -C $source fetch --depth 1 https://github.com/animu-sphere/usd-3dgs-plugins.git $revision
git -C $source -c advice.detachedHead=false checkout --quiet --force $revision # The build writes to tracked files.

cmake -S $source -B $build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=cl `
    "-DCMAKE_PREFIX_PATH=$openusd" "-DCMAKE_INSTALL_PREFIX=$(Join-Path $root 'install/usd-3dgs-plugins')" `
    -DUSD3DGS_BUILD_TESTS=OFF
cmake --build $build
cmake --install $build
