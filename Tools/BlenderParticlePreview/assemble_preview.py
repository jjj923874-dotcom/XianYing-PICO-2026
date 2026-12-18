"""Create the standalone UE headset preview from export_scene.py."""
import json
import os
from pathlib import Path

import unreal as u

folder = "/Game/XianYing/Environments/Darkroom/BlenderParticlePreview"
map_path = "/Game/XianYing/Maps/Tests/L_Test_BlenderParticleRoute"
bake = Path(os.environ["XIANYING_BLENDER_PREVIEW_BAKE"])
assets = u.get_editor_subsystem(u.EditorAssetSubsystem)
actors = u.get_editor_subsystem(u.EditorActorSubsystem)
factory = u.AssetToolsHelpers.get_asset_tools()
edit = u.MaterialEditingLibrary


def require(value, message):
    if not value:
        raise RuntimeError(message)
    return value


def existing(name):
    path = f"{folder}/{name}"
    return assets.load_asset(path) if assets.does_asset_exist(path) else None


def create_collection(first_camera):
    name = "MPC_BlenderPreviewCamera"
    asset = existing(name)
    if asset:
        return asset
    asset = require(factory.create_asset(name, folder, u.MaterialParameterCollection,
                                         u.MaterialParameterCollectionFactoryNew()),
                    "Could not create preview camera parameters")
    camera = u.CollectionVectorParameter()
    camera.set_editor_property("parameter_name", "PreviewCamera")
    camera.set_editor_property("default_value", u.LinearColor(*first_camera[:3], 1.0))
    asset.set_editor_property("vector_parameters", [camera])
    require(assets.save_loaded_asset(asset, False), "Could not save preview camera parameters")
    return asset


def connect_preview_color(material, color):
    # The static-mesh builder stores vertex colors in sRGB bytes. Its vertex-color
    # material input supplies those normalized bytes directly to the shader.
    decode = edit.create_material_expression(material, u.MaterialExpressionCustom, -165, -260)
    decode.set_editor_property("output_type", u.CustomMaterialOutputType.CMOT_FLOAT3)
    decode.set_editor_property("description", "Decode Blender vertex colors from sRGB")
    pin = u.CustomInput()
    pin.set_editor_property("input_name", "Encoded")
    decode.set_editor_property("inputs", [pin])
    decode.set_editor_property("code", """
    float3 srgb = saturate(Encoded.rgb);
    return lerp(srgb / 12.92, pow((srgb + 0.055) / 1.055, 2.4), step(0.04045, srgb));
    """)
    require(edit.connect_material_expressions(color, "", decode, "Encoded"),
            "Could not wire the source vertex colors")
    require(edit.connect_material_property(decode, "", u.MaterialProperty.MP_EMISSIVE_COLOR),
            "Could not wire the decoded colors")


def create_material(collection):
    name = "M_BlenderParticleFaces"
    material = existing(name)
    if material:
        return material
    material = require(factory.create_asset(name, folder, u.Material, u.MaterialFactoryNew()),
                       "Could not create particle face material")
    material.set_editor_property("shading_model", u.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("two_sided", True)
    color = edit.create_material_expression(material, u.MaterialExpressionVertexColor, -420, -260)
    connect_preview_color(material, color)

    xy = edit.create_material_expression(material, u.MaterialExpressionTextureCoordinate, -540, 0)
    z = edit.create_material_expression(material, u.MaterialExpressionTextureCoordinate, -540, 100)
    z.set_editor_property("coordinate_index", 1)
    base = edit.create_material_expression(material, u.MaterialExpressionWorldPosition, -540, 200)
    base.set_editor_property("world_position_shader_offset", u.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
    camera = edit.create_material_expression(material, u.MaterialExpressionCollectionParameter, -540, 330)
    camera.set_editor_property("collection", collection)
    camera.set_editor_property("parameter_name", "PreviewCamera")
    time = edit.create_material_expression(material, u.MaterialExpressionTime, -540, 460)
    node = edit.create_material_expression(material, u.MaterialExpressionCustom, -130, 150)
    node.set_editor_property("output_type", u.CustomMaterialOutputType.CMOT_FLOAT3)
    node.set_editor_property("description", "Blender distance and drift")
    inputs = []
    wires = [(xy, "CenterXY"), (z, "CenterZ"), (base, "BasePosition"),
             (camera, "PreviewCamera"), (time, "SceneSeconds")]
    for _, name in wires:
        pin = u.CustomInput()
        pin.set_editor_property("input_name", name)
        inputs.append(pin)
    node.set_editor_property("inputs", inputs)
    node.set_editor_property("code", """
    float3 center = float3(CenterXY, CenterZ.x);
    float3 centerCm = center * 100.0;
    // Smootherstep, between the original Blender near and far distances.
    float t = saturate((distance(centerCm, PreviewCamera.xyz) - 120.0) / 280.0);
    float weight = t * t * t * (t * (t * 6.0 - 15.0) + 10.0);
    // UE swaps the Blender X and Y axes. Keep the original phase per axis.
    float3 driftCm = 13.0 * sin(center * float3(17.7, 14.1, 21.2) + SceneSeconds);
    return weight * (driftCm + 0.72 * (centerCm - BasePosition));
    """)
    for source, pin_name in wires:
        require(edit.connect_material_expressions(source, "", node, pin_name), f"Could not wire {pin_name}")
    require(edit.connect_material_property(node, "", u.MaterialProperty.MP_WORLD_POSITION_OFFSET),
            "Could not wire Blender displacement")
    edit.recompile_material(material)
    require(assets.save_loaded_asset(material, False), "Could not save face material")
    return material


def view_rotation(pitch, yaw):
    rotation = u.Rotator()
    rotation.pitch = pitch
    rotation.yaw = yaw
    return rotation


def configure_preview_camera(tour, scene):
    camera = tour.get_component_by_class(u.CameraComponent)
    camera.modify()
    camera.set_editor_property("field_of_view", scene["horizontal_fov"])
    settings = camera.get_editor_property("post_process_settings")
    # Match the fixed-exposure, flat vertex-color preview in Blender Workbench.
    properties = {
        "auto_exposure_method": u.AutoExposureMethod.AEM_MANUAL,
        "auto_exposure_apply_physical_camera_exposure": False,
        "auto_exposure_bias": 0.0,
        "tone_curve_amount": 0.0,
        "expand_gamut": 0.0,
        "bloom_intensity": 0.0,
        "vignette_intensity": 0.0,
    }
    for name, value in properties.items():
        settings.set_editor_property(f"override_{name}", True)
        settings.set_editor_property(name, value)
    camera.set_editor_property("post_process_settings", settings)
    camera.set_editor_property("post_process_blend_weight", 1.0)


def assemble():
    if assets.does_asset_exist(map_path):
        raise RuntimeError(f"Preview map already exists at {map_path}")
    scene = json.loads((bake / "scene.json").read_text())
    poses = scene["poses"]
    collection = create_collection(poses[0])
    material = create_material(collection)
    geometry = []
    for filename in scene["tiles"]:
        name = f"SM_BlenderParticles_{Path(filename).stem}"
        mesh = existing(name)
        if mesh is None:
            mesh = require(u.BlenderParticlePreviewAssetLibrary.create_particle_tile(
                str(bake / filename), f"{folder}/{name}", material
            ), f"Could not build {filename}")
            require(assets.save_loaded_asset(mesh, False), f"Could not save {name}")
        geometry.append(mesh)

    world = require(u.EditorLoadingAndSavingUtils.new_blank_map(False), "Could not create the independent preview map")
    settings, = u.GameplayStatics.get_all_actors_of_class(world, u.WorldSettings)
    settings.set_editor_property("default_game_mode", u.DarkroomRoutePreviewGameMode.static_class())
    for mesh in geometry:
        actor = require(actors.spawn_actor_from_class(u.StaticMeshActor, u.Vector(0, 0, 0)),
                        "Could not place a particle tile")
        actor.set_actor_label(mesh.get_name())
        component = actor.get_component_by_class(u.StaticMeshComponent)
        component.set_static_mesh(mesh)
        actor.set_actor_enable_collision(False)
        component.set_collision_profile_name("NoCollision")
        component.set_cast_shadow(False)

    x, y, z, pitch, yaw = poses[0]
    start = require(actors.spawn_actor_from_class(u.PlayerStart, u.Vector(x, y, z), view_rotation(pitch, yaw)),
                    "Could not place the VR spawn")
    start.set_actor_label("BlenderPreview_Entry")
    tour = require(actors.spawn_actor_from_class(u.DarkroomTour, u.Vector(0, 0, 0)),
                   "Could not create the fixed route")
    tour.set_actor_label("BlenderPreview_CameraRoute")
    route = tour.get_editor_property("route")
    route.clear_spline_points(False)
    for index, (x, y, z, _, _) in enumerate(poses):
        route.add_spline_point(u.Vector(x, y, z), u.SplineCoordinateSpace.WORLD, False)
        route.set_spline_point_type(index, u.SplinePointType.LINEAR, False)
    route.update_spline()
    if abs(route.get_spline_length() - scene["length_cm"]) > 0.5:
        raise RuntimeError(f"UE spline length does not match the Blender source: {route.get_spline_length()}")
    tour.set_editor_property("authored_view_rotations", [view_rotation(pitch, yaw) for _, _, _, pitch, yaw in poses])
    tour.set_editor_property("authored_view_parameters", collection)
    tour.set_editor_property("eye_height", 0.0)
    tour.set_editor_property("intro_seconds", 2.0)
    tour.set_editor_property("travel_seconds", scene["duration"])
    tour.set_editor_property("auto_start", True)
    configure_preview_camera(tour, scene)
    require(u.EditorLoadingAndSavingUtils.save_map(world, map_path), "Could not save the independent preview map")
    u.log(f"XY_PARTICLE_PREVIEW_ASSEMBLED {len(geometry)} tiles, {scene['quad_count']} original quads, "
          f"{route.get_spline_length():.2f} cm, {scene['duration']:.3f} s")


if __name__ == "__main__":
    assemble()
