# Prepares a hosted Windows runner for the build that docs/guides/build.md describes: the v143 developer environment,
# the Vulkan SDK and `ost`. Later steps of the job get the environment through GITHUB_ENV. Downloads are checked against
# the hashes here. When a version changes, change docs/reference/dependencies.md too.
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$ProgressPreference = 'SilentlyContinue' # It makes downloads slow.

$tools = Join-Path $env:RUNNER_TEMP 'tools' # Outside the checkout, which has to stay as committed.
New-Item -ItemType Directory -Force $tools | Out-Null
$before = @{}
Get-ChildItem env: | ForEach-Object { $before[$_.Name] = $_.Value }

function Get-Checked([string]$Url, [string]$Name, [string]$Sha256) {
    $file = Join-Path $tools $Name
    New-Item -ItemType Directory -Force (Split-Path $file) | Out-Null
    Invoke-WebRequest $Url -OutFile $file -MaximumRetryCount 3 -RetryIntervalSec 5
    $actual = (Get-FileHash -Algorithm SHA256 $file).Hash
    if ($actual -ne $Sha256) { throw "$Url has the SHA-256 $actual, expected $Sha256" }
    $file
}

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$studio = & $vswhere -latest -version '[17,18)' -products * -property installationPath
if (-not $studio) { throw 'Visual Studio 2022 is missing' }
cmd /c "`"$studio\VC\Auxiliary\Build\vcvars64.bat`" >nul && set" | ForEach-Object {
    $name, $value = $_ -split '=', 2
    if ($name) { Set-Item "env:$name" $value }
}

$vulkan = '1.4.350.0'
$sdk = Join-Path $tools "vulkan-sdk-$vulkan"
$installer = Get-Checked "https://sdk.lunarg.com/sdk/download/$vulkan/windows/vulkan_sdk.exe" 'vulkan_sdk.exe' `
    855b27ba05d2d8119c5114c5d4ff870ca38f2c632b11e1bb9923b9b7e6ecfe7b
& $installer --root $sdk --accept-licenses --default-answer --confirm-command install copy_only=1 | Out-Default
# Installed like this it lacks two parts. HgiVulkan's headers include VMA, and programs need the loader, which comes
# with a graphics driver elsewhere.
Get-Checked 'https://raw.githubusercontent.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator/v3.3.0/include/vk_mem_alloc.h' `
    "vulkan-sdk-$vulkan/Include/vma/vk_mem_alloc.h" 90ce12fc4a2466235a09ae02905dd0c13aee80c1bbf11b331ab61230c2ceb112 | Out-Null
$runtime = "VulkanRT-X64-$vulkan-Components"
$archive = Get-Checked "https://sdk.lunarg.com/sdk/download/$vulkan/windows/$runtime.zip" "$runtime.zip" `
    23ce69f32cef3e2799617e2b1776cd0c71030d23a91f8375821cc40d76b185b9
Expand-Archive $archive $tools -Force
$loader = Join-Path $tools "$runtime/x64"
if (-not (Test-Path "$loader/vulkan-1.dll")) { throw 'The Vulkan loader is missing from its archive' }

$archive = Get-Checked 'https://github.com/animu-sphere/open-strata/releases/download/v0.23.22/ost-cli-x86_64-pc-windows-msvc.zip' `
    'ost.zip' 5043005d58be5419cae833222268a3027311ab0838f421e97d758dd7ebc2eb22
Expand-Archive $archive "$tools/ost" -Force
$ost = Get-ChildItem "$tools/ost" -Recurse -Filter ost.exe | Select-Object -First 1
if (-not $ost) { throw 'ost.exe is missing from its archive' }

$env:VULKAN_SDK = $sdk
$env:VULKAN_LOADER = $loader # For the step that starts the package.
$env:PATH = @($ost.DirectoryName, "$sdk\Bin", $loader, $env:PATH) -join ';'

Get-ChildItem env: | Where-Object { $before[$_.Name] -cne $_.Value } | ForEach-Object {
    "$($_.Name)=$($_.Value)" | Out-File -Append -Encoding utf8 $env:GITHUB_ENV
}
Write-Host "MSVC $env:VCToolsVersion"
cmake --version
python --version
slangc -version
ost --version
