# Builds the pinned Hydra Lotus plugin against the OpenUSD SDK in .ost/ and installs it into install/hydra-lotus,
# where the build looks for it. KumiUSD does not link Lotus; OpenUSD loads it at run time.
# Run tools/setup-openusd.ps1 first, then this from the same v143 developer prompt as the build, so that the ABI
# matches. docs/reference/dependencies.md explains the pin.
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true

$revision = 'aecac45c475130d2cc82111a1506dd9d9fbe718b'

$root = Split-Path $PSScriptRoot
$source = Join-Path $root 'build/hydra-lotus/source'
$build = Join-Path $root 'build/hydra-lotus/build'
$openusd = Join-Path $root '.ost/runtimes/openstrata-cy2026-windows-x86_64-py313-lookdev'
if (-not (Test-Path $openusd)) { throw 'The OpenUSD SDK is missing. Run tools/setup-openusd.ps1 first.' }

if (-not (Test-Path (Join-Path $source '.git'))) { git init --quiet $source }
git -C $source fetch --depth 1 https://github.com/animu-sphere/hydra-lotus.git $revision
git -C $source -c advice.detachedHead=false checkout --quiet $revision

cmake -S $source -B $build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=cl `
    "-DCMAKE_PREFIX_PATH=$openusd" "-DCMAKE_INSTALL_PREFIX=$(Join-Path $root 'install/hydra-lotus')" `
    -DLOTUS_ENABLE_VULKAN=ON -DLOTUS_ENABLE_HYDRA2=ON -DLOTUS_ENABLE_VIEWPORT=OFF -DLOTUS_BUILD_TESTS=OFF
cmake --build $build
cmake --install $build

# Lotus does not install these, and the package has to pass them on.
$licenses = Join-Path $root 'install/hydra-lotus/share/licenses'
New-Item -ItemType Directory -Force $licenses | Out-Null
Copy-Item "$source/LICENSE", "$source/THIRD_PARTY_NOTICES.md" $licenses
Copy-Item "$source/third_party/*" $licenses -Recurse -Force
