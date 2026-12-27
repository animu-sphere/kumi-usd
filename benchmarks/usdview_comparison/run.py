"""Compares usdview with KumiUSD on this machine, one run at a time, and prints a Markdown summary.

    python benchmarks/usdview_comparison/run.py <empty output directory> [--repeats 3] [--quick]
                                                [--kitchen <Kitchen_set.usd>] [--chess <chess_set.usda>]

With --kitchen or --chess it measures these published scenes instead of its own; docs/performance/workloads.md names
their sources.

Needs a finished build, tools/setup-openusd.ps1 and tools/setup-merlin.ps1, and the Python that the SDK requires. Leave
the desktop alone while it runs. docs/performance/baselines.md explains the results.
"""

import argparse
import concurrent.futures
import json
import os
import pathlib
import subprocess
import sys

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent.parent
SDK = ROOT / ".ost/runtimes/openstrata-cy2026-windows-x86_64-py313-lookdev"
KUMIUSD = ROOT / "build/windows-release/apps/kumi-usd/kumi-usd.exe"
STORM, MERLIN = "HdStormRendererPlugin", "HdMerlinRendererPlugin"

# Name: host, renderer, whether Hgi uses Vulkan.
CONFIGURATIONS = {
    "usdview-storm-gl": ("usdview", STORM, False),
    "usdview-storm-vulkan": ("usdview", STORM, True),
    "kumiusd-storm": ("kumiusd", STORM, True),
    "usdview-merlin-cpu": ("usdview", MERLIN, False),
    "usdview-merlin-gpu": ("usdview", MERLIN, True),
    "kumiusd-merlin": ("kumiusd", MERLIN, True),
}


def sdk_environment():
    environment = dict(os.environ)
    for name in ("HGIVULKAN_DEBUG", "HGI_ENABLE_VULKAN", "PYTHONHOME"):
        environment.pop(name, None)
    environment["PATH"] = os.pathsep.join(
        [str(SDK / "bin"), str(SDK / "lib"), str(pathlib.Path(sys.base_prefix)), environment["PATH"]])
    environment["PXR_PLUGINPATH_NAME"] = str(ROOT / "install/hydra-merlin/lib/usd/hdMerlin/resources")
    return environment


def run(configuration, scene, viewport, vsync, frames, output):
    host, renderer, vulkan = CONFIGURATIONS[configuration]
    environment = sdk_environment()
    if vulkan:
        environment["HGI_ENABLE_VULKAN"] = "1"
    if host == "usdview":
        environment["PYTHONPATH"] = str(SDK / "lib/python")
        environment.update(KUMIUSD_BENCHMARK_OUTPUT=str(output), KUMIUSD_BENCHMARK_VIEWPORT=viewport,
                           KUMIUSD_BENCHMARK_FRAMES=str(frames), KUMIUSD_BENCHMARK_VSYNC=str(int(vsync)))
        display_name = {STORM: "GL" if not vulkan else "Storm", MERLIN: "Merlin"}[renderer]
        command = [sys.executable, str(SDK / "bin/testusdview"), "--testScript", str(HERE / "usdview_benchmark.py"),
                   "--renderer", display_name, "--camera", "/Camera", str(scene)]
    else:
        command = [str(KUMIUSD), "--benchmark", str(output), "--viewport", viewport, "--frames", str(frames),
                   "--camera", "/Camera", "--renderer", renderer]
        command += ([] if vsync else ["--no-vsync"]) + [str(scene)]
    done = subprocess.run(command, env=environment, capture_output=True, text=True, timeout=180)
    output.with_suffix(".log").write_text(done.stdout + done.stderr, encoding="utf-8")
    if done.returncode or not output.exists():
        raise SystemExit(f"{output.stem} failed ({done.returncode}):\n{done.stdout}{done.stderr}")
    result = json.loads(output.read_text(encoding="utf-8"))
    if "%dx%d" % tuple(result["viewport"]) != viewport or len(result["frame_ms"]) != frames:
        raise SystemExit(f"{output.stem} did not measure what was asked: {result['viewport']}")
    return result


def percentile(samples, share):
    ordered = sorted(samples)
    return ordered[min(len(ordered) - 1, int(len(ordered) * share))]


def pixels(path):
    data = path.read_bytes()
    header, position = [], 0
    while len(header) < 4:
        end = min(index for index in (data.find(b"\n", position), data.find(b" ", position)) if index >= 0)
        header.append(data[position:end])
        position = end + 1
    return int(header[1]), int(header[2]), data[position:]


def difference(first, second):
    """The share of pixels whose channels differ by more than 2 and by more than 16 of 255.

    Leaves out KumiUSD's caption, and the last row, because KumiUSD's view can end within it.
    """
    width, height, a = pixels(first)
    if (width, height) != pixels(second)[:2]:
        raise SystemExit(f"{first} and {second} have different sizes")
    b = pixels(second)[2]
    counted = above = far = 0
    for y in range(height - 1):
        for x in range(200 if y < 40 else 0, width):
            at = (y * width + x) * 3
            worst = max(abs(a[at + channel] - b[at + channel]) for channel in range(3))
            counted += 1
            above += worst > 2
            far += worst > 16
    return 100 * above / counted, 100 * far / counted


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("output", type=pathlib.Path)
    parser.add_argument("--repeats", type=int, default=3)
    parser.add_argument("--quick", action="store_true", help="one repeat of the first workload, to try the setup")
    parser.add_argument("--kitchen", type=pathlib.Path, help="the root layer of Pixar's Kitchen Set")
    parser.add_argument("--chess", type=pathlib.Path, help="the root layer of the Open Chess Set")
    options = parser.parse_args()
    output = options.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    if any(output.iterdir()):
        raise SystemExit("The output directory is not empty")

    # Name: scene, viewport, vsync, frames.
    workloads = {}
    for name in ("kitchen", "chess"):
        if source := getattr(options, name):
            scene = output / f"{name}.usda"
            environment = dict(sdk_environment(), PYTHONPATH=str(SDK / "lib/python"))
            done = subprocess.run([sys.executable, str(HERE / "real_scene.py"), name, str(source), str(scene)],
                                  env=environment, check=True, stdout=subprocess.PIPE, text=True)
            print(done.stdout.strip().splitlines()[-1], flush=True)
            workloads[f"{name}-720p"] = (scene, "1280x720", False, 300)
            workloads[f"{name}-1440p"] = (scene, "2560x1440", False, 300)
    if not workloads:
        heavy = output / "instances.usda"
        subprocess.run([sys.executable, str(HERE / "make_scene.py"), str(heavy)], check=True)
        flat = ROOT / "tests/fixtures/flat_shapes.usda"
        workloads = {
            "flat-720p": (flat, "1280x720", False, 300),
            "flat-1440p": (flat, "2560x1440", False, 300),
            "instances-720p": (heavy, "1280x720", False, 300),
            "instances-1440p": (heavy, "2560x1440", False, 300),
            "flat-720p-vsync": (flat, "1280x720", True, 180),
        }
    if options.quick:
        workloads = dict(list(workloads.items())[:1])
        options.repeats = 1

    results = {}
    for repeat in range(options.repeats):  # Repeats are interleaved, so that a slow drift affects every configuration.
        for workload, settings in workloads.items():
            for configuration in CONFIGURATIONS:
                name = f"{workload}.{configuration}.{repeat}"
                results.setdefault((workload, configuration), []).append(
                    run(configuration, *settings, output / f"{name}.json"))
                print(name, "p50 %.2f ms" % percentile(results[workload, configuration][-1]["frame_ms"], 0.5),
                      file=sys.stderr, flush=True)

    print("| Workload | Configuration | Frame p50 | p95 | p99 | p50 of each run | Render call p50 | Transfers per frame |")
    print("| --- | --- | --- | --- | --- | --- | --- | --- |")
    for (workload, configuration), runs in results.items():
        frame = [sample for one in runs for sample in one["frame_ms"]]
        call = [sample for one in runs for sample in one["render_call_ms"]]
        transfers = "not reported"
        if "mode" in runs[0]:
            count = len(frame)
            total = lambda key: sum(one[key] for one in runs) / count
            transfers = "%s: %.3g GPU copies, %.3g CPU uploads, %.3g CPU readbacks" % (
                runs[0]["mode"], total("gpu_copies"), total("cpu_uploads"), total("cpu_readbacks"))
        print("| %s | %s | %.2f | %.2f | %.2f | %s | %.2f | %s |" % (
            workload, configuration, percentile(frame, 0.5), percentile(frame, 0.95), percentile(frame, 0.99),
            ", ".join("%.2f" % percentile(one["frame_ms"], 0.5) for one in runs), percentile(call, 0.5), transfers))
    print("\n| Workload | Images compared | Pixels off by more than 2 | More than 16 |\n| --- | --- | --- | --- |")
    compared = [(workload, reference, other) for workload in workloads for reference, other in (
        ("usdview-storm-vulkan", "kumiusd-storm"), ("usdview-merlin-gpu", "kumiusd-merlin"),
        ("usdview-merlin-cpu", "usdview-merlin-gpu"), ("usdview-storm-gl", "usdview-storm-vulkan"))]
    images = [[output / f"{names[0]}.{names[which]}.0.ppm" for names in compared] for which in (1, 2)]
    with concurrent.futures.ProcessPoolExecutor(8) as pool:  # Nothing is measured any more.
        for names, shares in zip(compared, pool.map(difference, *images)):
            print("| %s | %s, %s | %.3f%% | %.3f%% |" % (*names, *shares))


if __name__ == "__main__":
    main()
