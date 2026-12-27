"""Writes the scene of the interaction benchmark: one parent with many prims, and one prim with many attributes.

    python benchmarks/interaction/make_scene.py <output.usda> <number of prims> <number of attributes>

Nothing in it draws, so that the renderer takes little of the time. The output depends on this file and its arguments
only, so its checksum identifies the workload.
"""

import sys


def main(path, prims, attributes):
    with open(path, "w", encoding="utf-8", newline="\n") as file:
        file.write('#usda 1.0\n(\n    startTimeCode = 0\n    endTimeCode = 48\n    timeCodesPerSecond = 24\n)\n\n')
        file.write('def Scope "Detailed"\n{\n    double animated.timeSamples = { 0: 0, 48: 48 }\n')
        file.writelines(f"    double value{index:06} = {index}\n" for index in range(attributes))
        file.write('}\n\ndef Scope "Many"\n{\n')
        file.writelines(f'    def Scope "Prim{index:06}"\n    {{\n    }}\n' for index in range(prims))
        file.write("}\n")


if __name__ == "__main__":
    main(sys.argv[1], int(sys.argv[2]), int(sys.argv[3]))
