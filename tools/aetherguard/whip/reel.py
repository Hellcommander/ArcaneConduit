import bpy
from pathlib import Path
s=bpy.context.scene
out=Path(bpy.data.filepath).parent
s.render.use_persistent_data=True
s.cycles.samples=2
s.render.resolution_percentage=60
s.render.image_settings.file_format='FFMPEG' if bpy.app.version<(5,0,0) else 'PNG'
if bpy.app.version>=(5,0,0):
    s.render.image_settings.media_type='VIDEO'
    s.render.image_settings.file_format='FFMPEG'
s.render.ffmpeg.format='MPEG4'
s.render.ffmpeg.codec='H264'
s.render.filepath=str(out/'Whip.mp4')
bpy.ops.render.render(animation=True)
