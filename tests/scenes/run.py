"""Lets a person's input and an agent do the same on the published scenes, and compares what comes of it.

    python tests/scenes/run.py <empty output directory> [--kitchen <Kitchen_set.usd>] [--chess <chess_set.usda>]
                                [--validation]

docs/performance/workloads.md names the scenes' sources and checksums, which this checks. Each scene is opened with Storm
and with Merlin. The output holds the traces, an image after each step, and the size and time of the agent's replies.

Needs a finished build, tools/setup-openusd.ps1 and tools/setup-merlin.ps1, and the Python that the SDK requires.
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
RENDERERS = {"storm": "HdStormRendererPlugin", "merlin": "HdMerlinRendererPlugin"}
# Name: the prim to work with, which nothing hides from the first view's direction, a variant to choose, a checksum.
SCENES = {
    "kitchen": ("/Kitchen_set/Props_grp/North_grp/NorthWall_grp/CupCBlue_1", "shadingVariant", "Red",
                "c137c7262b870244888515911829ea321abb90cc8339f7831daa0dbf9464f537"),
    "chess": ("/ChessSet/Black/King", "shadingVariant", "White",
              "ec6922b0ad62037896d04aaf348af8954475eb5d1e4cef86d293b3a78fca0b7d"),
}
CHECKSUM = "import pathlib, sys, real_scene; print(real_scene.checksum(pathlib.Path(sys.argv[1]))[1])"


def sdk_environment():
    environment = dict(os.environ, HGI_ENABLE_VULKAN="1",
                       PXR_PLUGINPATH_NAME=str(ROOT / "install/hydra-merlin/lib/usd/hdMerlin/resources"))
    for name in ("HGIVULKAN_DEBUG", "PYTHONHOME"):
        environment.pop(name, None)
    environment["PATH"] = os.pathsep.join(
        [str(SDK / "bin"), str(SDK / "lib"), str(pathlib.Path(sys.base_prefix)), environment["PATH"]])
    return environment


def checksum(scene):
    path = os.pathsep.join([str(SDK / "lib/python"), str(ROOT / "benchmarks/usdview_comparison")])
    done = subprocess.run([sys.executable, "-c", CHECKSUM, str(scene)], env=dict(sdk_environment(), PYTHONPATH=path),
                          stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True, check=True, timeout=120)
    return done.stdout.split()[-1]


def test(name, scene, renderer, output, validation):
    subject, variant_set, variant, _ = SCENES[name]
    environment = dict(sdk_environment(), **({"HGIVULKAN_DEBUG": "1"} if validation else {}))
    done = subprocess.run([str(KUMIUSD), "--scene-test", str(output), "--subject", subject, variant_set, variant,
                           "--renderer", RENDERERS[renderer], str(scene)], env=environment, capture_output=True,
                          text=True, encoding="utf-8", errors="replace", timeout=300)
    output.with_suffix(".log").write_text(done.stdout + done.stderr, encoding="utf-8")
    if done.returncode:
        return f"failed: {(done.stderr.strip().splitlines() or ['without a message'])[-1][:1000]}"
    results = json.loads((output / "replies.json").read_text(encoding="utf-8"))
    replies = results["replies"]
    slowest = max(replies, key=lambda reply: reply["ms"])
    largest = max(replies, key=lambda reply: reply["bytes"])
    return (f"passed: {results['prims']} prims, images differ by at most {max(results['image_difference_percent']):.4f}%; "
            f"{len(replies)} replies, median {sorted(reply['ms'] for reply in replies)[len(replies) // 2]:.0f} ms, "
            f"slowest {slowest['tool']} with {slowest['ms']:.0f} ms, "
            f"largest {largest['tool']} with {largest['bytes'] / 1024:.0f} KiB")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("output", type=pathlib.Path)
    parser.add_argument("--kitchen", type=pathlib.Path, help="the root layer of Pixar's Kitchen Set")
    parser.add_argument("--chess", type=pathlib.Path, help="the root layer of the Open Chess Set")
    parser.add_argument("--validation", action="store_true",
                        help="fail on errors of the Khronos validation layer too; times then say nothing")
    options = parser.parse_args()
    scenes = {name: getattr(options, name).resolve() for name in SCENES if getattr(options, name)}
    if not scenes:
        parser.error("Name at least one scene")
    output = options.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    if any(output.iterdir()):
        raise SystemExit("The output directory is not empty")

    failed = False
    # Two windows at a time: more would share the GPU's memory without finishing much sooner.
    with concurrent.futures.ThreadPoolExecutor(2) as pool:
        for name, found in zip(scenes, pool.map(checksum, scenes.values())):
            if found != SCENES[name][3]:
                raise SystemExit(f"{name} is not the scene that docs/performance/workloads.md names: SHA-256 {found}")
        runs = {f"{name}-{renderer}": pool.submit(test, name, scene, renderer, output / f"{name}-{renderer}",
                                                       options.validation)
                for name, scene in scenes.items() for renderer in RENDERERS}
        for run, result in runs.items():
            print(run, result.result(), flush=True)
            failed |= not result.result().startswith("passed")
    return failed


if __name__ == "__main__":
    sys.exit(main())
