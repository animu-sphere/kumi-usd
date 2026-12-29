KumiUSD
=======

An OpenUSD viewer. https://github.com/animu-sphere/kumi-usd

Start bin\kumi-usd.exe and choose a stage, or drop a file on it. It opens
.usd, .usda, .usdc, .usdz and .mtlx files, and Gaussian splats as .ply,
.spz, .sog and .splat. Splats are drawn by the renderer Merlin only: choose
it in the Renderer menu. If they look too dark, turn off "Gaussian sRGB
radiance" there.

The renderer Lotus in the same menu is a path tracer. It needs a graphics
card that traces rays.

It needs 64-bit Windows and a graphics driver with Vulkan 1.3. Nothing is
installed: delete the directory to remove it. Keep its files together.

The second window is a console with messages. Closing it ends KumiUSD.

licenses\ has the licenses of the software in this package, and
share\kumi-usd that of KumiUSD. REVISION.txt names the source it was built
from, and "bin\kumi-usd.exe --version" prints its version. The Visual C++
runtime in bin\ is Microsoft's, distributed under the license terms of
Visual Studio.
