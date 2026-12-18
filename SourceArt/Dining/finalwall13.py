import unreal as u,math,os
root='/Game/XianYing/Environments/PortraitWall'
path=root+'/GS_Wall_Living13'
if not u.EditorAssetLibrary.does_asset_exist(path):
 task=u.AssetImportTask()
 for k,v in dict(filename=os.path.join(os.path.dirname(__file__),'../Wall/living13.ply'),destination_path=root,destination_name='GS_Wall_Living13',automated=True,save=True).items():task.set_editor_property(k,v)
 u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
 u.log(str(task.get_editor_property('imported_object_paths')))
asset=u.load_asset(path)
assert asset
level=u.get_editor_subsystem(u.LevelEditorSubsystem)
assert level.load_level('/Game/XianYing/Maps/Tests/L_VR45')
actors=u.get_editor_subsystem(u.EditorActorSubsystem)
a=next((o for o in actors.get_all_level_actors() if o.actor_has_tag('XY13Wall')),None)
if not a:a=actors.spawn_actor_from_class(u.GaussianSplatActor,u.Vector())
a.set_editor_property('tags',['XY13Wall'])
a.set_actor_label('GS_Wall_Living13')
c=a.get_component_by_class(u.GaussianSplatComponent)
c.set_editor_property('asset',asset)
ang=1.895
co,si=math.cos(ang),math.sin(ang)
x,z=5.55,-3.6
a.set_actor_scale3d(u.Vector(2.25,2.25,2.25))
a.set_actor_location_and_rotation(u.Vector((-.63+co*x+si*z)*225,(.178+si*x-co*z)*225,4.312*225),u.Rotator(yaw=math.degrees(math.atan2(co,-si))),False,True)
u.log('XY12 bounds '+str(a.get_actor_bounds(False)))
assert level.save_current_level()
u.log('XY13 Wall saved')


