# Builds the pinned Hydra Merlin plugin against the OpenUSD SDK in .ost/ and installs it into install/hydra-merlin,
# where the build looks for it. KumiUSD does not link Merlin; OpenUSD loads it at run time.
# Run tools/setup-openusd.ps1 first, then this from the same v143 developer prompt as the build, so that the ABI
# matches. docs/reference/dependencies.md explains the pin.
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true

$revision = 'd0b7b983b4c9075f65dafc098084fdb6d1dde3f6'

$root = Split-Path $PSScriptRoot
$source = Join-Path $root 'build/hydra-merlin/source'
$build = Join-Path $root 'build/hydra-merlin/build'
$openusd = Join-Path $root '.ost/runtimes/openstrata-cy2026-windows-x86_64-py313-lookdev'
if (-not (Test-Path $openusd)) { throw 'The OpenUSD SDK is missing. Run tools/setup-openusd.ps1 first.' }

if (-not (Test-Path (Join-Path $source '.git'))) { git init --quiet $source }
git -C $source fetch --depth 1 https://github.com/animu-sphere/hydra-merlin.git $revision
git -C $source -c advice.detachedHead=false checkout --quiet $revision

cmake -S $source -B $build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=cl `
    "-DCMAKE_PREFIX_PATH=$openusd" "-DCMAKE_INSTALL_PREFIX=$(Join-Path $root 'install/hydra-merlin')" `
    -DMERLIN_ENABLE_VULKAN=ON -DMERLIN_ENABLE_HYDRA2=ON -DMERLIN_BUILD_VIEWPORT=OFF -DMERLIN_BUILD_TESTS=OFF `
    -DMERLIN_GENERATE_RENDERER_REPORT=OFF # It would need a GPU while building.
cmake --build $build
cmake --install $build
