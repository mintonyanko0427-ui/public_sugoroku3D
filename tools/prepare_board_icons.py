# Generate antialiased UI mip levels from the provided original PNGs.
from pathlib import Path
from PIL import Image
import struct
assets=Path(__file__).resolve().parents[1]/'assets'
for name in ['dice_icon','map_icon','Joy-Con_buttonlayout']:
    image=Image.open(assets/(name+'.png')).convert('RGBA')
    image=image.crop(image.getbbox())
    for width in (64,128,256,512):
        level=image.resize((width,round(image.height*width/image.width)),Image.Resampling.LANCZOS)
        (assets/(name+'_'+str(width)+'.rgba')).write_bytes(struct.pack('<II',*level.size)+level.tobytes())
