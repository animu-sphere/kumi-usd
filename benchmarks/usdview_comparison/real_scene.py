"""Writes a layer that adds a moving camera to a published scene, and prints a checksum of the scene.

    python benchmarks/usdview_comparison/real_scene.py <kitchen or chess> <the scene's root layer> <output.usda>

The scene itself is neither changed nor copied. docs/performance/workloads.md names the sources. Needs the SDK's Python
modules; run.py sets them up.
"""

import hashlib
import math
import pathlib
import sys

from pxr import Gf, Usd, UsdGeom, UsdUtils

FRAMES = 48
SWAY = 30  # Degrees to each side.
# Name: what the camera looks at, its distance, how far it looks down in degrees, and its clipping range.
VIEWS = {
    "kitchen": ((60, 0, 110), 750, 15, (10, 5000)),
    "chess": ((0, 0.03, 0), 0.95, 35, (0.05, 20)),
}


def checksum(scene, textures=True):
    """Of the relative paths and contents of all files that the scene uses, so that other files beside it do not count.

    Git can check out text with other line ends, so these do not count either.
    Without `textures`, only of the USD layers.
    """
    layers, assets, unresolved = UsdUtils.ComputeAllDependencies(str(scene))
    if unresolved:
        raise SystemExit(f"{scene} lacks files: {unresolved}")
    files = {pathlib.Path(layer.realPath) for layer in layers}
    if textures:
        files |= {pathlib.Path(asset) for asset in assets}
    digest = hashlib.sha256()
    for name, file in sorted((file.resolve().relative_to(scene.parent).as_posix(), file) for file in files):
        data = file.read_bytes()
        if b"\0" not in data:
            data = data.replace(b"\r\n", b"\n")
        digest.update(f"{name}\0{hashlib.sha256(data).hexdigest()}\n".encode())
    return len(files), digest.hexdigest()


def main(name, scene, output):
    scene = pathlib.Path(scene).resolve()
    target, distance, down, clipping = VIEWS[name]
    source = Usd.Stage.Open(str(scene))
    up = UsdGeom.GetStageUpAxis(source)

    stage = Usd.Stage.CreateNew(output)
    stage.GetRootLayer().subLayerPaths.append(scene.as_posix())
    UsdGeom.SetStageUpAxis(stage, up)  # A sublayer does not pass on these.
    UsdGeom.SetStageMetersPerUnit(stage, UsdGeom.GetStageMetersPerUnit(source))
    stage.SetStartTimeCode(0)
    stage.SetEndTimeCode(FRAMES)
    stage.SetTimeCodesPerSecond(24)

    camera = UsdGeom.Camera.Define(stage, "/Camera")
    camera.CreateHorizontalApertureAttr(36)
    camera.CreateVerticalApertureAttr(20.25)
    camera.CreateFocalLengthAttr(35)
    camera.CreateClippingRangeAttr(Gf.Vec2f(*clipping))
    camera.AddTranslateOp(opSuffix="target").Set(Gf.Vec3d(*target))
    turn = camera.AddRotateZOp() if up == UsdGeom.Tokens.z else camera.AddRotateYOp()
    for frame in range(FRAMES + 1):
        turn.Set(SWAY * math.sin(2 * math.pi * frame / FRAMES), frame)
    camera.AddRotateXOp().Set((90 if up == UsdGeom.Tokens.z else 0) - down)
    camera.AddTranslateOp(opSuffix="distance").Set(Gf.Vec3d(0, 0, distance))
    stage.GetRootLayer().Save()
    print("%s: %d files, SHA-256 %s" % ((name,) + checksum(scene)))


if __name__ == "__main__":
    main(*sys.argv[1:])
