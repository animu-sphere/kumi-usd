"""Writes the heavy scene of the usdview comparison: instances of a sphere mesh, seen by a camera that moves around them.

The output depends on this file only, so its checksum identifies the workload.
"""

import math
import sys

SEGMENTS = 64
GRID = (16, 16, 8)
SPACING = 2.4
FRAMES = 48


def numbers(values):
    return ", ".join("%.5g" % value for value in values)


def tuples(values):
    return ", ".join("(%s)" % numbers(value) for value in values)


def main(path):
    points, indices = [], []
    for ring in range(SEGMENTS + 1):
        for segment in range(SEGMENTS):
            a, b = math.pi * ring / SEGMENTS, 2 * math.pi * segment / SEGMENTS
            points.append((math.sin(a) * math.cos(b), math.cos(a), math.sin(a) * math.sin(b)))
    for ring in range(SEGMENTS):
        for segment in range(SEGMENTS):
            following = (segment + 1) % SEGMENTS
            indices += [ring * SEGMENTS + segment, ring * SEGMENTS + following,
                        (ring + 1) * SEGMENTS + following, (ring + 1) * SEGMENTS + segment]
    positions = [tuple((cell - (count - 1) / 2) * SPACING for cell, count in zip((x, y, z), GRID))
                 for x in range(GRID[0]) for y in range(GRID[1]) for z in range(GRID[2])]
    turn = ", ".join("%d: %.5g" % (frame, 30 * math.sin(2 * math.pi * frame / FRAMES)) for frame in range(FRAMES + 1))
    with open(path, "w", encoding="utf-8", newline="\n") as file:
        file.write(f"""#usda 1.0
(
    defaultPrim = "World"
    startTimeCode = 0
    endTimeCode = {FRAMES}
    timeCodesPerSecond = 24
    upAxis = "Y"
)

def Camera "Camera"
{{
    float horizontalAperture = 36
    float verticalAperture = 20.25
    float focalLength = 35
    float2 clippingRange = (1, 500)
    double3 xformOp:translate = (0, 0, 75)
    float xformOp:rotateY.timeSamples = {{ {turn} }}
    uniform token[] xformOpOrder = ["xformOp:rotateY", "xformOp:translate"]
}}

def PointInstancer "World"
{{
    rel prototypes = </World/Sphere>
    int[] protoIndices = [{", ".join(["0"] * len(positions))}]
    point3f[] positions = [{tuples(positions)}]

    def Mesh "Sphere"
    {{
        uniform token subdivisionScheme = "none"
        float3[] extent = [(-1, -1, -1), (1, 1, 1)]
        color3f[] primvars:displayColor = [(0.6, 0.3, 0.1)]
        int[] faceVertexCounts = [{", ".join(["4"] * (SEGMENTS * SEGMENTS))}]
        int[] faceVertexIndices = [{", ".join(map(str, indices))}]
        point3f[] points = [{tuples(points)}]
    }}
}}
""")


if __name__ == "__main__":
    main(sys.argv[1])
