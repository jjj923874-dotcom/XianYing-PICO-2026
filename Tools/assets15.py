import unreal as u
from pathlib import Path
g=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
lib=u.EditorAssetLibrary
def info(*x):u.log('XY15 '+' '.join(map(str,x)))
def imp(file,folder,name):
 path=folder+'/'+name
 if not lib.does_asset_exist(path):
  a=u.AssetImportTask()
  for k,v in dict(filename=str(g/'SourceArt/Darkroom'/file),destination_path=folder,destination_name=name,automated=True,save=True).items():a.set_editor_property(k,v)
  u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([a])
 o=u.load_asset(path);assert o,path
 return o
gs=imp('Darkroom_500k_Final.ply','/Game/XianYing/Environments/Darkroom','Darkroom_500k_Final')
snd=imp('Narration15.wav','/Game/XianYing/Audio/Dialogue/Darkroom','S_Darkroom_Narration15')
seq=u.load_asset('/Game/XianYing/Cinematics/LS_A_Darkroom_Voice')
info('seq',seq.get_display_rate(),seq.get_playback_start(),seq.get_playback_end(),snd.get_editor_property('duration'))
for t in seq.get_tracks():
 for s in t.get_sections():
  if isinstance(s,u.MovieSceneAudioSection):info('sound',s.get_sound(),s.get_start_frame(),s.get_end_frame(),s.get_editor_property('start_frame_offset'))
level=u.get_editor_subsystem(u.LevelEditorSubsystem)
assert level.load_level('/Game/XianYing/Maps/Production/L_Darkroom')
for a in u.get_editor_subsystem(u.EditorActorSubsystem).get_all_level_actors():
 c=a.get_component_by_class(u.GaussianSplatComponent)
 if c:
  info('old',c.get_editor_property('asset'),a.get_actor_bounds(False))
  c.modify();c.set_editor_property('asset',gs);info('new',a.get_actor_bounds(False))
 if 'Tour' in a.get_class().get_name():info('tour',a.get_editor_property('intro_seconds'),a.get_editor_property('travel_seconds'))
 info('actor',a.get_actor_label(),a.get_class().get_name())
assert level.save_current_level()
path='/Game/XianYing/Cinematics/VR45/M_Caption15'
if not lib.does_asset_exist(path):
 mat=u.AssetToolsHelpers.get_asset_tools().create_asset('M_Caption15',path.rsplit('/',1)[0],u.Material,u.MaterialFactoryNew())
 for k,v in dict(blend_mode=u.BlendMode.BLEND_TRANSLUCENT,shading_model=u.MaterialShadingModel.MSM_UNLIT,two_sided=True,disable_depth_test=True).items():mat.set_editor_property(k,v)
 E=u.MaterialEditingLibrary
 tex=E.create_material_expression(mat,u.MaterialExpressionTextureSampleParameter2D,-300,0)
 tex.set_editor_property('parameter_name','Picture')
 tex.set_editor_property('texture',u.load_asset('/Engine/EngineResources/WhiteSquareTexture'))
 assert E.connect_material_property(tex,'RGB',u.MaterialProperty.MP_EMISSIVE_COLOR)
 assert E.connect_material_property(tex,'A',u.MaterialProperty.MP_OPACITY)
 E.recompile_material(mat);assert lib.save_loaded_asset(mat)
info('saved')
