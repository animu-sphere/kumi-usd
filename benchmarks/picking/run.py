"""Measures picking and highlighting in KumiUSD's view with Storm and Merlin, and prints a Markdown summary.

    python benchmarks/picking/run.py <empty output directory> [--frames 50] [--repeats 1]

Needs a finished build, tools/setup-openusd.ps1 and tools/setup-merlin.ps1, and the Python that the SDK requires. Leave
the desktop alone while it runs. docs/performance/baselines.md explains the results.
"""

import argparse
import hashlib
import json
import os
import pathlib
import subprocess
import sys

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent.parent
SDK = ROOT / ".ost/runtimes/openstrata-cy2026-windows-x86_64-py313-lookdev"
KUMIUSD = ROOT / "build/windows-release/apps/kumi-usd/kumi-usd.exe"
MERLIN = ROOT / "install/hydra-merlin/lib/usd/hdMerlin/resources"
RENDERERS = {"Storm": "HdStormRendererPlugin", "Merlin": "HdMerlinRendererPlugin"}
VIEWPORTS = ("1280x720", "2560x1440")
MEASURES = {"pick_ms": "Pick", "frame_ms": "Frame", "highlighted_frame_ms": "Frame with a highlight"}


def run(scene, renderer, viewport, frames, output):
    environment = dict(os.environ, HGI_ENABLE_VULKAN="1", PXR_PLUGINPATH_NAME=str(MERLIN))
    for name in ("HGIVULKAN_DEBUG", "PYTHONHOME"):
        environment.pop(name, None)
    environment["PATH"] = os.pathsep.join(
        [str(SDK / "bin"), str(SDK / "lib"), str(pathlib.Path(sys.base_prefix)), environment["PATH"]])
    done = subprocess.run([str(KUMIUSD), "--pick-benchmark", str(output), "--viewport", viewport, "--frames",
                           str(frames), "--no-vsync", "--camera", "/Camera", "--renderer", RENDERERS[renderer],
                           str(scene)], env=environment, capture_output=True, text=True, encoding="utf-8", timeout=300)
    if done.returncode:
        raise SystemExit(f"{output.stem} failed ({done.returncode}):\n{done.stdout}{done.stderr}")
    return json.loads(output.read_text(encoding="utf-8"))


def percentile(samples, share):
    ordered = sorted(samples)
    return ordered[min(len(ordered) - 1, int(len(ordered) * share))]


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("output", type=pathlib.Path)
    parser.add_argument("--frames", type=int, default=50, help="samples of each measure in a run")
    parser.add_argument("--repeats", type=int, default=1)
    options = parser.parse_args()
    output = options.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    if any(output.iterdir()):
        raise SystemExit("The output directory is not empty")

    spheres = output / "spheres.usda"
    subprocess.run([sys.executable, str(ROOT / "benchmarks/usdview_comparison/make_scene.py"), str(spheres)],
                   check=True)
    scenes = {"flat": ROOT / "tests/fixtures/flat_shapes.usda", "spheres": spheres}
    print("spheres: SHA-256", hashlib.sha256(spheres.read_bytes()).hexdigest())

    results = {}
    for repeat in range(options.repeats):
        for scene, path in scenes.items():
            for viewport in VIEWPORTS:
                for renderer in RENDERERS:
                    key = f"{scene}, {viewport}, {renderer}"
                    result = run(path, renderer, viewport, options.frames,
                                 output / f"{scene}-{viewport}-{renderer}.{repeat}.json")
                    total = results.setdefault(key, {"hits": result["hits"], **{name: [] for name in MEASURES}})
                    if result["hits"] != total["hits"]:
                        raise SystemExit(f"{key}: two runs hit different prims")
                    for name in MEASURES:
                        total[name].extend(result[name])
                    print("Finished", key, "run", repeat, file=sys.stderr, flush=True)
    (output / "results.json").write_text(json.dumps(results, indent=None, separators=(",", ":")), encoding="utf-8")

    for scene in scenes:
        for viewport in VIEWPORTS:
            hits = [results[f"{scene}, {viewport}, {renderer}"]["hits"] for renderer in RENDERERS]
            prims = set(hits[0]) | set(hits[1])
            differ = sum(abs(hits[0].get(prim, 0) - hits[1].get(prim, 0)) for prim in prims) // 2
            print(f"{scene}, {viewport}: of {options.frames} picks, {differ} hit something else with the other renderer")
    print("\nMilliseconds, p50 (p95, maximum)\n\n| Scene, viewport, renderer | " + " | ".join(MEASURES.values()) + " |\n|" +
          " --- |" * (len(MEASURES) + 1))
    for key, result in results.items():
        print("| " + " | ".join([key] + ["%.2f (%.2f, %.2f)" % tuple(percentile(result[name], share) for share in
                                                                       (0.5, 0.95, 1)) for name in MEASURES]) + " |")


if __name__ == "__main__":
    main()
