"""Starts KumiUSD from its package as on another computer, and compares its images with the development build's.

    python packaging/check.py <empty directory> [<zip>]

It unpacks the zip, by default the one that the build wrote, into a path with a space and Japanese characters and starts it with only Windows in PATH. The place
of MaterialX's library that the OpenUSD SDK has built in is replaced there, because it can exist on this computer. It
fails if a DLL comes from elsewhere than the package and Windows. It opens windows. This does not replace a start on a
computer without the development tools.
"""
import concurrent.futures
import ctypes
import ctypes.wintypes as wintypes
import os
import re
import subprocess
import sys
import time
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SDK = ROOT / ".ost/runtimes/openstrata-cy2026-windows-x86_64-py313-lookdev"
SPLATS = ROOT / "install/usd-3dgs-plugins"
FIXTURES = ROOT / "tests/fixtures"
RUNS = {
    "storm": ("HdStormRendererPlugin", FIXTURES / "flat_shapes.usda"),
    "materialx": ("HdStormRendererPlugin", FIXTURES / "materialx.usda"),
    "merlin": ("HdMerlinRendererPlugin", FIXTURES / "flat_shapes.usda"),
    "lotus": ("HdLotusRendererPlugin", FIXTURES / "flat_shapes.usda"),
    "splats": ("HdMerlinRendererPlugin", SPLATS / "tests/fixtures/three-gaussian-binary-le.ply"),
}


def modules(pid):
    """The files of the DLLs that a process has loaded."""
    kernel, psapi = ctypes.WinDLL("kernel32"), ctypes.WinDLL("psapi")
    kernel.OpenProcess.restype = wintypes.HANDLE
    process = wintypes.HANDLE(kernel.OpenProcess(0x0410, False, pid))
    found, needed = (wintypes.HMODULE * 4096)(), wintypes.DWORD()
    names = set()
    if psapi.EnumProcessModulesEx(process, found, ctypes.sizeof(found), ctypes.byref(needed), 3):
        for module in found[: needed.value // ctypes.sizeof(wintypes.HMODULE)]:
            name = ctypes.create_unicode_buffer(32768)
            psapi.GetModuleFileNameExW(process, wintypes.HMODULE(module), name, len(name))
            if name.value:  # It may be gone by now.
                names.add(name.value)
    kernel.CloseHandle(process)
    return names


def child_of(pid):
    script = f"(Get-CimInstance Win32_Process -Filter 'ParentProcessId={pid} AND Name=\"kumi-usd.exe\"').ProcessId"
    result = subprocess.run(["powershell", "-NoProfile", "-c", script], capture_output=True, text=True)
    return int(result.stdout) if result.stdout.strip() else None


def render(program, environment, name, output, inspect):
    renderer, stage = RUNS[name]
    process = subprocess.Popen(
        [program, "--benchmark", output / f"{name}.json", "--viewport", "640x480", "--frames", "120", "--renderer",
         renderer, stage],
        env=environment, cwd=output, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    loaded = set()
    if inspect:
        time.sleep(1)
        child = child_of(process.pid)  # It has restarted itself to set a variable.
        while child and process.poll() is None:
            loaded |= modules(child)
            time.sleep(0.2)
    text = process.communicate(timeout=100)[0].decode("utf-8", "replace")
    if process.returncode:
        raise RuntimeError(f"{name} failed in {output.name}:\n{text}")
    return (output / f"{name}.ppm").read_bytes(), loaded


def main():
    work = Path(sys.argv[1]).resolve()
    work.mkdir(parents=True, exist_ok=True)
    if any(work.iterdir()):
        sys.exit("The directory is not empty")
    place = work / "with space あ"
    name = f"KumiUSD-{(ROOT / 'VERSION').read_text().strip()}-windows-x64"
    with zipfile.ZipFile(sys.argv[2] if len(sys.argv) > 2 else ROOT / f"dist/{name}.zip") as package:
        package.extractall(place)
    package = place / name

    library = package / "bin/usd_usdMtlx.dll"
    data = library.read_bytes()
    data, replaced = re.subn(rb"[A-Z]:/[\x21-\x7e]+/libraries(?=\0)", lambda m: b"?" * len(m[0]), data)
    if replaced != 1:
        sys.exit(f"Expected one built-in place of MaterialX's library, found {replaced}")
    library.write_bytes(data)

    windows = Path(os.environ["SystemRoot"])
    bare = {name: os.environ[name] for name in ("SystemRoot", "SystemDrive", "TEMP", "TMP", "USERPROFILE",
                                                "LOCALAPPDATA", "APPDATA", "ProgramData") if name in os.environ}
    bare["PATH"] = f"{windows}\\System32;{windows}"
    # Lotus turns this layer on wherever a Vulkan SDK has installed it, which other computers do not have.
    bare["VK_LOADER_LAYERS_DISABLE"] = "VK_LAYER_KHRONOS_validation"
    python = Path(sys.base_prefix)
    development = dict(os.environ, PATH=os.pathsep.join(map(str, (SDK / "bin", SDK / "lib", python, bare["PATH"]))))
    development["PXR_PLUGINPATH_NAME"] = os.pathsep.join(map(str, [
        ROOT / "install/hydra-merlin/lib/usd/hdMerlin/resources",
        ROOT / "install/hydra-lotus/lib/usd/hdLotus/resources",
        *(SPLATS / f"plugin/resources/gaussian-{format}" for format in ("ply", "spz", "sog", "splat"))]))

    sides = {"package": (package / "bin/kumi-usd.exe", bare),
             "development": (ROOT / "build/windows-release/apps/kumi-usd/kumi-usd.exe", development)}
    for side in sides:
        (work / side).mkdir()
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        runs = {(side, name): pool.submit(render, *sides[side], name, work / side, side == "package")
                for name in RUNS for side in sides}
    failed = False
    for name in RUNS:
        try:
            (image, loaded), (expected, _) = (runs[side, name].result() for side in ("package", "development"))
        except RuntimeError as error:
            print(error)
            failed = True
            continue
        header = len(b"P6\n640 480\n255\n")
        colors = len({image[i:i + 3] for i in range(header, len(image) - 2, 3)})
        foreign = sorted(module for module in loaded if not Path(module).is_relative_to(package)
                         and not module.lower().startswith(str(windows).lower()))
        same = image == expected
        good = same and colors > 1 and loaded and not foreign
        failed |= not good
        print(f"{name}: {'ok' if good else 'FAILED'}; image {'the same' if same else 'different'}, {colors} colors, "
              f"{len(loaded)} DLLs" + "".join(f"\n  from elsewhere: {module}" for module in foreign))
    sys.exit(failed)


if __name__ == "__main__":
    main()
