"""Run with UE's Python commandlet after bake_scan.py."""
import json
import os
from pathlib import Path

import unreal as u

SOURCE = "/Game/XianYing/Maps/Production/L_Darkroom"
LEVEL = "/Game/XianYing/Maps/Tests/L_Test_DarkroomDream"
FOLDER = "/Game/XianYing/Environments/Darkroom/Dream"
TEMPLATE = "/Niagara/DefaultAssets/Templates/BehaviorExamples/InfiniteParticleLifetime"
DATA = Path(os.environ["XIANYING_DREAM_BAKE"])
BASELINE = "/Game/XianYing/Environments/Darkroom/GS_Darkroom_Workbench_Test"
assets = u.get_editor_subsystem(u.EditorAssetSubsystem)
actor_tools = u.get_editor_subsystem(u.EditorActorSubsystem)
asset_tools = u.AssetToolsHelpers.get_asset_tools()
editing = u.MaterialEditingLibrary


def require(value, message):
    if not value:
        raise RuntimeError(message)
    return value


def create_material():
    path = FOLDER + "/M_DreamDust"
    if assets.does_asset_exist(path):
        return assets.load_asset(path)
    material = require(
        asset_tools.create_asset("M_DreamDust", FOLDER, u.Material, u.MaterialFactoryNew()),
        "Could not create dust material",
    )
    material.set_editor_property("blend_mode", u.BlendMode.BLEND_ADDITIVE)
    material.set_editor_property("shading_model", u.MaterialShadingModel.MSM_UNLIT)
    editing.set_material_usage(material, u.MaterialUsage.MATUSAGE_NIAGARA_SPRITES)
    color = editing.create_material_expression(material, u.MaterialExpressionParticleColor, -470, -40)
    uv = editing.create_material_expression(material, u.MaterialExpressionTextureCoordinate, -470, 220)
    radial = editing.create_material_expression(material, u.MaterialExpressionCustom, -180, 200)
    radial.set_editor_property("output_type", u.CustomMaterialOutputType.CMOT_FLOAT1)
    uv_input = u.CustomInput()
    uv_input.set_editor_property("input_name", "UV")
    radial.set_editor_property("inputs", [uv_input])
    radial.set_editor_property(
        "code", "float2 p = UV * 2.0 - 1.0; float f = saturate(1.0 - dot(p, p)); return f * f;"
    )
    mask = editing.create_material_expression(material, u.MaterialExpressionMultiply, 100, 170)
    require(editing.connect_material_expressions(uv, "", radial, "UV"), "Could not wire UVs")
    require(editing.connect_material_expressions(radial, "", mask, "A"), "Could not wire radial mask")
    require(editing.connect_material_expressions(color, "A", mask, "B"), "Could not wire particle alpha")
    require(editing.connect_material_property(color, "RGB", u.MaterialProperty.MP_EMISSIVE_COLOR),
            "Could not wire dust color")
    require(editing.connect_material_property(mask, "", u.MaterialProperty.MP_OPACITY),
            "Could not wire dust opacity")
    editing.recompile_material(material)
    require(assets.save_loaded_asset(material, False), "Could not save dust material")
    return material


def import_workbench():
    name = "GS_Darkroom_DreamWorkbench"
    task = u.AssetImportTask()
    for key, value in {
        "filename": str(DATA / f"{name}.ply"),
        "destination_path": FOLDER,
        "destination_name": name,
        "factory": u.GaussianSplatFactory(),
        "automated": True,
        "save": False,
    }.items():
        task.set_editor_property(key, value)
    asset_tools.import_asset_tasks([task])
    result = task.get_objects()
    if len(result) != 1 or result[0].get_path_name() != f"{FOLDER}/{name}.{name}":
        raise RuntimeError(f"Unexpected workbench import {result!r}")
    bench = result[0]
    require(assets.save_loaded_asset(bench, False), "Could not save workbench")
    u.log(f"DarkroomDream asset {bench.get_path_name()} has {assets.find_asset_data(bench.get_path_name()).get_tag_value('NumSplats')} splats")
    return bench


def assemble():
    require(not assets.does_asset_exist(LEVEL), f"Prototype level already exists: {LEVEL}")
    material = create_material()
    template = require(u.load_object(None, TEMPLATE + ".InfiniteParticleLifetime"), "Could not load Niagara template")
    system_path = FOLDER + "/NS_DreamDust"
    system = assets.load_asset(system_path) if assets.does_asset_exist(system_path) else require(
        u.DarkroomDreamAssetLibrary.create_dream_system(system_path, template, material),
        "Could not create compiled Niagara system",
    )
    points = json.loads((DATA / "DreamPoints.json").read_text())
    if len(points) != 5000:
        raise RuntimeError("Expected exactly 5000 Niagara points")
    require(assets.save_loaded_asset(system, False), "Could not save Niagara system")
    bench = import_workbench()

    world = require(u.EditorLoadingAndSavingUtils.load_map(SOURCE), "Could not load production darkroom")
    require(u.EditorLoadingAndSavingUtils.save_map(world, LEVEL), "Could not duplicate the production level")
    world = require(u.EditorLoadingAndSavingUtils.load_map(LEVEL), "Could not load the copied level")
    if not world.get_path_name().startswith(LEVEL + "."):
        raise RuntimeError(f"Expected cropped version to load, got {world.get_path_name()}")

    tour = None
    scans = []
    for actor in actor_tools.get_all_level_actors():
        if isinstance(actor, u.DarkroomTour):
            if tour:
                raise RuntimeError("Unexpected second tour in the level copy")
            tour = actor
        for component in actor.get_components_by_class(u.SceneComponent):
            if component.get_class().get_name() == "GaussianSplatComponent":
                scans.append(component)
    if tour is None or len(scans) != 1 or scans[0].get_editor_property("asset").get_path_name().split(".")[0] != BASELINE:
        raise RuntimeError("Source map has changed. Expected one tour and the baseline scan.")
    scans[0].set_editor_property("asset", bench)

    dust = require(actor_tools.spawn_actor_from_class(u.NiagaraActor, u.Vector(0, 0, 0)), "Could not place dust")
    dust.set_actor_label("DarkroomDream_Niagara5000")
    particles = dust.get_component_by_class(u.NiagaraComponent)
    particles.set_asset(system)
    arrays = u.NiagaraDataInterfaceArrayFunctionLibrary
    arrays.set_niagara_array_position(particles, "User.ScanPositions", [u.Vector(*point[:3]) for point in points])
    arrays.set_niagara_array_color(particles, "User.ScanColors", [u.LinearColor(*point[3:]) for point in points])
    if len(arrays.get_niagara_array_position(particles, "User.ScanPositions")) != 5000:
        raise RuntimeError("Niagara point positions were not applied")
    tour.set_editor_property("dream_particles", dust)
    u.log(f"DarkroomDream route {tour.get_editor_property('route').get_spline_length():.2f} cm")
    require(u.EditorLoadingAndSavingUtils.save_map(world, LEVEL), "Could not save the dream map")
    u.log("DARKROOM_DREAM_ASSEMBLED")


assemble()
