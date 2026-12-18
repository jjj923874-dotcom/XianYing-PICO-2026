"""Bake the aligned workbench PLY and 5,000 world-space Niagara seeds."""
import argparse
import collections
import json
import math
import random
import struct
from pathlib import Path

POINT_COUNT = 5000
# GS component world transform in L_Darkroom. The GaussianSplat PLY factory
# first converts RH right/down/forward meters to UE forward/right/up centimeters.
TRANSLATION = (62.909850, 1131.303571, 473.469514)
QUATERNION = (-0.001828, 0.000064, 0.035246, -0.999377)
ROUTE_START = (-1275.0, 975.0)
ROUTE_END = (-260.946015, 116.208226)
TRAY_CENTER = (-178.029722, 137.299650)
SPLAT = struct.Struct("<14f")
SQRT_HALF = math.sqrt(0.5)


def world_position(row):
    x, y, z = 100 * row[2], 100 * row[0], -100 * row[1]
    qx, qy, qz, qw = QUATERNION
    dx, dy, dz = 2 * (qy*z - qz*y), 2 * (qz*x - qx*z), 2 * (qx*y - qy*x)
    return (
        TRANSLATION[0] + x + qw*dx + qy*dz - qz*dy,
        TRANSLATION[1] + y + qw*dy + qz*dx - qx*dz,
        TRANSLATION[2] + z + qw*dz + qx*dy - qy*dx,
    )


def is_workbench(x, y, z):
    dx, dy = x - TRAY_CENTER[0], y - TRAY_CENTER[1]
    along, depth = (dx - dy) * SQRT_HALF, (dx + dy) * SQRT_HALF
    return -105 <= along <= 108 and -79 <= depth <= 122 and -14 <= z <= 151


def bake(source, output):
    rng = random.Random(261212)
    with source.open("rb") as scan:
        header = []
        while line := scan.readline():
            header.append(line)
            if line == b"end_header\n":
                break
        data = scan.read()
    properties = [line.split()[-1].decode() for line in header if line.startswith(b"property float ")]
    expected = ["x", "y", "z", "rot_0", "rot_1", "rot_2", "rot_3",
                "scale_0", "scale_1", "scale_2", "opacity", "f_dc_0", "f_dc_1", "f_dc_2"]
    if b"format binary_little_endian 1.0\n" not in header or properties != expected:
        raise ValueError("Expected the Darkroom_Full binary Gaussian PLY layout")
    vertex_line = next(line for line in header if line.startswith(b"element vertex "))
    total = int(vertex_line.split()[-1])
    if len(data) != total * SPLAT.size:
        raise ValueError("Unexpected PLY payload size")

    vx, vy = ROUTE_END[0] - ROUTE_START[0], ROUTE_END[1] - ROUTE_START[1]
    length = math.hypot(vx, vy)
    vx, vy = vx / length, vy / length
    cells = collections.defaultdict(list)
    crop = bytearray()
    for i, row in enumerate(SPLAT.iter_unpack(data)):
        x, y, z = world_position(row)
        if is_workbench(x, y, z):
            offset = i * SPLAT.size
            crop.extend(data[offset:offset + SPLAT.size])
            continue
        if not 17 <= z <= 270 or row[10] < -1.4:
            continue
        dx, dy = x - ROUTE_START[0], y - ROUTE_START[1]
        along, across = dx * vx + dy * vy, -dx * vy + dy * vx
        if not -95 <= along <= length + 60 or abs(across) > 405:
            continue
        # One candidate per voxel first, then sample uniformly over space.
        # Favor compact, opaque source points to keep the room's edges readable.
        key = (math.floor(x / 14), math.floor(y / 14), math.floor(z / 14))
        compactness = max(row[7:10])
        weight = min(row[10], 4) * 0.24 - max(compactness + 3.5, 0)
        candidates = cells[key]
        candidate = (weight + rng.random(), (x, y, z), row[11:14])
        if len(candidates) < 3:
            candidates.append(candidate)
            candidates.sort(reverse=True)
        elif candidate > candidates[-1]:
            candidates[-1] = candidate
            candidates.sort(reverse=True)

    if not crop:
        raise ValueError("No source points overlap the workbench")
    population = [cell[0] for cell in cells.values()]
    if len(population) < POINT_COUNT:
        population.extend(item for cell in cells.values() for item in cell[1:])
    if len(population) < POINT_COUNT:
        raise ValueError("Insufficient occupied voxels along the darkroom path")

    seeds = []
    for _, (x, y, z), dc in rng.sample(population, POINT_COUNT):
        red, green, blue = [max(0, min(1, 0.5 + 0.282095 * value)) for value in dc]
        # Lift the dark scan colors gently and keep the darkroom's warm palette.
        tint = (0.32 + 0.90*red, 0.10 + 0.57*green, 0.09 + 0.55*blue)
        seeds.append([round(value, 4) for value in (x, y, z, *tint, rng.uniform(0.42, 0.76))])

    count = len(crop) // SPLAT.size
    output.mkdir(parents=True, exist_ok=True)
    (output / "GS_Darkroom_DreamWorkbench.ply").write_bytes(
        b"".join(header).replace(vertex_line, f"element vertex {count}\n".encode()) + crop
    )
    (output / "DreamPoints.json").write_text(json.dumps(seeds, separators=(",", ":")))
    print(f"Workbench {count:,} / {total:,} source splats. Niagara seeds {len(seeds):,}.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    bake(args.source, args.output)
