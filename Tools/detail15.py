import unreal as u
lib=u.EditorAssetLibrary
for n in ['B01','B02']:
 root='/Game/XianYing/Characters/Grandfather/'+n+'_Grandfather_Final'
 for p in lib.list_assets(root):
  if 'Grandfather_BaseColor.' not in p:continue
  o=u.load_asset(p)
  if not isinstance(o,u.Texture2D):continue
  o.modify()
  o.set_editor_property('never_stream',True)
  o.set_editor_property('mip_gen_settings',u.TextureMipGenSettings.TMGS_SHARPEN2)
  o.set_editor_property('compression_quality',u.TextureCompressionQuality.TCQ_HIGHEST)
  o.set_editor_property('filter',u.TextureFilter.TF_TRILINEAR)
  assert lib.save_loaded_asset(o,False)
  u.log('XY15 improved '+p)

