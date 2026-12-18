"""Export the shared Blender particle geometry and timed camera poses.

Run with Blender in background mode with the source file already open.
"""
import json
import math
import os
import struct
from pathlib import Path

import bpy
import numpy as np
from mathutils import Vector

output = Path(os.environ["XIANYING_BLENDER_PREVIEW_BAKE"])
scene = bpy.context.scene
particles, = [obj for obj in scene.objects if obj.type == "MESH"
              and obj.data.attributes.get("rest_center") is not None]
mesh = particles.data
if not particles.matrix_world.is_identity:
    raise ValueError("Expected the particle mesh at the Blender world origin")

point_count = len(mesh.vertices)
quad_count = len(mesh.polygons)
corner_counts = np.empty(quad_count, dtype=np.int32)
mesh.polygons.foreach_get("loop_total", corner_counts)
if quad_count == 0 or not np.all(corner_counts == 4):
    raise ValueError("The preview expects four corners per source particle")
corners = np.empty(quad_count * 4, dtype=np.int32)
mesh.loops.foreach_get("vertex_index", corners)
corners = corners.reshape((-1, 4))

positions = np.empty(point_count * 3, dtype=np.float32)
mesh.vertices.foreach_get("co", positions)
positions = positions.reshape((-1, 3))
centers = np.empty(point_count * 3, dtype=np.float32)
mesh.attributes["rest_center"].data.foreach_get("vector", centers)
centers = centers.reshape((-1, 3))
if not np.allclose(centers[corners], centers[corners[:, :1]], atol=0.0001, rtol=0):
    raise ValueError("Each quad must share a rest center across all four corners")
centers = centers[corners[:, 0]]
colors = np.empty(point_count * 4, dtype=np.float32)
mesh.attributes["Color"].data.foreach_get("color_srgb", colors)
colors = np.rint(colors.reshape((-1, 4)).clip(0.0, 1.0) * 255.0).astype(np.uint8)

# Separate the geometry into world-space tiles for conservative per-tile frustum culling.
tile_coordinates = np.floor(centers / (3.0, 3.0, 3.0)).astype(np.int32)
tiles, tile_index = np.unique(tile_coordinates, axis=0, return_inverse=True)
format = np.dtype([("center", "<f4", 3), ("vertices", "<f4", (4, 3)), ("colors", "u1", (4, 4))])
output.mkdir(parents=True, exist_ok=True)
chunks = []
for index, _ in enumerate(tiles):
    selected = np.flatnonzero(tile_index == index)
    rows = np.empty(len(selected), dtype=format)
    rows["center"] = centers[selected]
    rows["vertices"] = positions[corners[selected]]
    rows["colors"] = colors[corners[selected]]
    filename = f"Tile_{index:03}.bin"
    with (output / filename).open("wb") as stream:
        stream.write(struct.pack("<4sI", b"XYP1", len(rows)))
        rows.tofile(stream)
    chunks.append(filename)

# The geometry modifier is unchanged in the source file. Skip its evaluation while sampling the camera.
for modifier in particles.modifiers:
    modifier.show_viewport = False
camera = scene.camera
poses = []
for frame in range(scene.frame_start, scene.frame_end + 1):
    scene.frame_set(frame)
    matrix = camera.evaluated_get(bpy.context.evaluated_depsgraph_get()).matrix_world
    pos = matrix.translation
    forward = matrix.to_quaternion() @ Vector((0, 0, -1))
    # Blender uses right-handed axes, with Y forward in this scene.
    x, y, z = pos.y * 100, pos.x * 100, pos.z * 100
    yaw = math.degrees(math.atan2(forward.x, forward.y))
    pitch = math.degrees(math.atan2(forward.z, math.hypot(forward.x, forward.y)))
    poses.append((x, y, z, pitch, yaw))

fps = scene.render.fps / scene.render.fps_base
length_cm = sum(math.dist(a[:3], b[:3]) for a, b in zip(poses, poses[1:]))
(output / "scene.json").write_text(json.dumps({
    "tiles": chunks,
    "quad_count": quad_count,
    "duration": (len(poses) - 1) / fps,
    "length_cm": length_cm,
    "horizontal_fov": math.degrees(camera.data.angle_x),
    "poses": poses,
}))
print(f"EXPORTED {quad_count:,} original particle quads in {len(chunks)} tiles; "
      f"{len(poses)} camera samples; {length_cm / 100:.2f} m.")
