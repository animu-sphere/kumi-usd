"""Measures the bounds of a stage after changes of prims, and prints a Markdown summary.

    python benchmarks/bounds/run.py <empty output directory> [--island <island.usda>] [--samples 5] [--repeats 3]
                                    [--checksum]

It uses a stage with 100,000 prims of its own and, with --island, the Moana Island Scene; docs/performance/workloads.md
names its source. --checksum also reads all of the island's layers, but not its textures, which the bounds do not
depend on. Needs a finished build and tools/setup-openusd.ps1, and the Python that the SDK requires. It opens no window.
docs/performance/baselines.md explains the results.
"""

import argparse
import json
import os
import pathlib
import subprocess
import sys

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent.parent
SDK = ROOT / ".ost/runtimes/openstrata-cy2026-windows-x86_64-py313-lookdev"
BENCHMARK = ROOT / "build/windows-release/benchmarks/bounds/bounds_benchmark.exe"
ISLAND_PRIMS = ["/island/" + name for name in ("isKava", "isBeach", "isMountainB", "isCoral", "isDunesB")]


def percentile(samples, share):
    ordered = sorted(samples)
    return ordered[min(len(ordered) - 1, int(len(ordered) * share))]


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("output", type=pathlib.Path)
    parser.add_argument("--island", type=pathlib.Path, help="the root layer of the Moana Island Scene")
    parser.add_argument("--samples", type=int, default=5, help="of each step in a run")
    parser.add_argument("--repeats", type=int, default=3)
    parser.add_argument("--checksum", action="store_true")
    options = parser.parse_args()
    output = options.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    if any(output.iterdir()):
        raise SystemExit("The output directory is not empty")

    environment = dict(os.environ, PXR_USDC_EMIT_DEPRECATION_WARNINGS="0", PYTHONPATH=str(SDK / "lib/python"))
    for name in ("PYTHONHOME", "PXR_PLUGINPATH_NAME"):
        environment.pop(name, None)
    environment["PATH"] = os.pathsep.join(
        [str(SDK / "bin"), str(SDK / "lib"), str(pathlib.Path(sys.base_prefix)), environment["PATH"]])

    flat = output / "prims-100000.usda"
    subprocess.run([sys.executable, str(HERE.parent / "interaction/make_scene.py"), str(flat), "100000", "10"],
                   check=True)
    scenes = {"100,000 prims": (flat, ["/Many/Prim000002"])}
    if options.island:
        scenes["Moana Island Scene"] = (options.island.resolve(), ISLAND_PRIMS)
        if options.checksum:
            program = ("import pathlib, sys; sys.path.insert(0, sys.argv[1]); import real_scene; "
                       "print('Moana Island Scene: %d layers, SHA-256 %s' "
                       "% real_scene.checksum(pathlib.Path(sys.argv[2]).resolve(), textures=False))")
            done = subprocess.run([sys.executable, "-c", program, str(HERE.parent / "usdview_comparison"),
                                   str(options.island)], env=environment, check=True, stdout=subprocess.PIPE, text=True)
            print(done.stdout.strip().splitlines()[-1], flush=True)

    results = {name: {} for name in scenes}
    for repeat in range(options.repeats):
        for index, (name, (scene, prims)) in enumerate(scenes.items()):
            file = output / f"{index}.{repeat}.json"
            done = subprocess.run([str(BENCHMARK), str(file), str(options.samples), str(scene), *prims],
                                  env=environment, capture_output=True, text=True, encoding="utf-8", timeout=600)
            if done.returncode:
                raise SystemExit(f"{name} failed ({done.returncode}):\n{done.stdout}{done.stderr}")
            for step, samples in json.loads(file.read_text(encoding="utf-8")).items():
                results[name].setdefault(step, []).extend(samples)
            print("Finished", name, "run", repeat, file=sys.stderr, flush=True)

    (output / "results.json").write_text(json.dumps(results, indent=1), encoding="utf-8")
    for name, steps in results.items():
        print(f"\n{name}: milliseconds, p50 (p95, p99)\n\n| Step | Samples | Bounds | Edit and settle |\n"
              "| --- | --- | --- | --- |")
        for step, samples in steps.items():
            if step.startswith("settle: "):
                continue
            settle = steps.get("settle: " + step)
            print("| " + " | ".join([step, str(len(samples))] + [
                "%.1f (%.1f, %.1f)" % tuple(percentile(each, share) for share in (0.5, 0.95, 0.99)) if each else "-"
                for each in (samples, settle)]) + " |")


if __name__ == "__main__":
    main()
