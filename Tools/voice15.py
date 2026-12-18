import unreal as u
def info(*x):u.log('XY15 '+' '.join(map(str,x)))
seq=u.load_asset('/Game/XianYing/Cinematics/LS_A_Darkroom_Voice')
snd=u.load_asset('/Game/XianYing/Audio/Dialogue/Darkroom/S_Darkroom_Narration15')
assert snd and seq
seq.modify()
seq.set_playback_end(1380)
count=0
for t in seq.get_tracks():
 for s in t.get_sections():
  if isinstance(s,u.MovieSceneAudioSection):
   s.modify();s.set_sound(snd);s.set_range(45,1352);count+=1
   info('narration',s.get_sound(),s.get_start_frame(),s.get_end_frame())
assert count==1 and u.EditorAssetLibrary.save_loaded_asset(seq,False)
level=u.get_editor_subsystem(u.LevelEditorSubsystem)
assert level.load_level('/Game/XianYing/Maps/Production/L_Darkroom')
actors=u.get_editor_subsystem(u.EditorActorSubsystem)
for a in actors.get_all_level_actors():
 if a.get_actor_label()=='A03_Voice_Cues':assert actors.destroy_actor(a)
 if a.get_actor_label()=='A02_Voice_Sequence':info('sequence',a.get_editor_property('playback_settings'))
 c=a.get_component_by_class(u.GaussianSplatComponent)
 if c:info('map',c.get_editor_property('asset'))
assert level.save_current_level()
for n in ['B01','B02']:
 root='/Game/XianYing/Characters/Grandfather/'+n+'_Grandfather_Final'
 for path in u.EditorAssetLibrary.list_assets(root):
  o=u.load_asset(path)
  if isinstance(o,u.MaterialInstanceConstant):info('material',path,o.get_editor_property('parent'),o.get_editor_property('base_property_overrides'))
  if isinstance(o,u.Texture2D):info('texture',path,o.blueprint_get_size_x(),o.get_editor_property('max_texture_size'),o.get_editor_property('lod_bias'))
  if isinstance(o,u.SkeletalMesh):info('mesh',path,o.get_editor_property('materials'))
info('done')
