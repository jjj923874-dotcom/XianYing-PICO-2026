import unreal as u,json,pathlib
out={}
for name in ['LS_B01_LivingRoom_Final','LS_B02_Garden_Final']:
 seq=u.load_asset('/Game/XianYing/Cinematics/'+name)
 fr=seq.get_display_rate()
 for track in list(seq.get_tracks())+[tr for b in seq.get_bindings() for tr in b.get_tracks()]:
  for section in track.get_sections():
   if isinstance(section,u.MovieSceneAudioSection):
    snd=section.get_sound()
    if snd:
     start=section.get_start_frame()*fr.denominator/fr.numerator
     end=section.get_end_frame()*fr.denominator/fr.numerator
     offset=section.get_editor_property('start_frame_offset').value
     out.setdefault(snd.get_name(),[]).append([start,end,offset])
pathlib.Path(__file__).with_name('timeline.json').write_text(json.dumps(out))
