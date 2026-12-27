"""Measures operating KumiUSD's prim tree and property list on stages with many prims, and prints a Markdown summary.

    python benchmarks/interaction/run.py <empty output directory> [--frames 10] [--repeats 3]

Needs a finished build and tools/setup-openusd.ps1, and the Python that the SDK requires. Leave the desktop alone while
it runs. docs/performance/baselines.md explains the results.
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
PRIMS = (1000, 10000, 100000)
ATTRIBUTES = 5000


def run(scene, frames, output):
    environment = dict(os.environ, HGI_ENABLE_VULKAN="1")
    for name in ("HGIVULKAN_DEBUG", "PYTHONHOME", "PXR_PLUGINPATH_NAME"):
        environment.pop(name, None)
    environment["PATH"] = os.pathsep.join(
        [str(SDK / "bin"), str(SDK / "lib"), str(pathlib.Path(sys.base_prefix)), environment["PATH"]])
    done = subprocess.run([str(KUMIUSD), "--interaction-benchmark", str(output), "--frames", str(frames), "--no-vsync",
                           str(scene)], env=environment, capture_output=True, text=True, encoding="utf-8", timeout=600)
    if done.returncode:
        raise SystemExit(f"{output.stem} failed ({done.returncode}):\n{done.stdout}{done.stderr}")
    return json.loads(output.read_text(encoding="utf-8"))


def percentile(samples, share):
    ordered = sorted(samples)
    return ordered[min(len(ordered) - 1, int(len(ordered) * share))]


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("output", type=pathlib.Path)
    parser.add_argument("--frames", type=int, default=10, help="samples of each step in a run")
    parser.add_argument("--repeats", type=int, default=3)
    options = parser.parse_args()
    output = options.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    if any(output.iterdir()):
        raise SystemExit("The output directory is not empty")

    steps = {}  # Name: samples of both parts, by number of prims.
    scenes = {}
    for prims in PRIMS:
        scenes[prims] = output / f"prims-{prims}.usda"
        subprocess.run([sys.executable, str(HERE / "make_scene.py"), str(scenes[prims]), str(prims), str(ATTRIBUTES)],
                       check=True)
        print(prims, "prims: SHA-256", hashlib.sha256(scenes[prims].read_bytes()).hexdigest())
    for repeat in range(options.repeats):
        for prims, scene in scenes.items():
            result = run(scene, options.frames, output / f"prims-{prims}.{repeat}.json")
            if result["prims"] != prims + 2:
                raise SystemExit(f"The tree showed {result['prims']} rows")
            for step, parts in result.items():
                if isinstance(parts, dict):
                    samples = steps.setdefault(step, {}).setdefault(prims, ([], []))
                    samples[0].extend(parts["update_ms"])
                    samples[1].extend(parts["frame_ms"])
            print("Finished", prims, "prims, run", repeat, file=sys.stderr, flush=True)

    (output / "results.json").write_text(json.dumps(
        {step: {prims: {"update_ms": parts[0], "frame_ms": parts[1]} for prims, parts in by_prims.items()}
         for step, by_prims in steps.items()}, indent=1), encoding="utf-8")

    header = " | ".join(f"{prims:,} prims" for prims in PRIMS) + " |\n|" + " --- |" * (len(PRIMS) + 1)
    print("\nMilliseconds from the input until the frame is submitted, p50 (p95, p99)\n\n| Step | " + header)
    for step, by_prims in steps.items():
        totals = [[sum(pair) for pair in zip(*by_prims[prims])] for prims in PRIMS]
        print("| " + " | ".join([step] + ["%.1f (%.1f, %.1f)" % tuple(percentile(total, share) for share in
                                                                       (0.5, 0.95, 0.99)) for total in totals]) + " |")
    print("\nOf these, p50 until the panels have their new state, and of the frame\n\n| Step | " + header)
    for step, by_prims in steps.items():
        print("| " + " | ".join([step] + ["%.1f, %.1f" % tuple(percentile(part, 0.5) for part in by_prims[prims])
                                          for prims in PRIMS]) + " |")


if __name__ == "__main__":
    main()
