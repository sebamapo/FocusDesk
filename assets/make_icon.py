"""Regenerate the existing FocusDesk clock mark at Windows icon sizes (Pillow)."""
from pathlib import Path
from math import cos, sin, radians
from PIL import Image, ImageDraw

size=1024
scale=size/64
image=Image.new('RGBA',(size,size))
draw=ImageDraw.Draw(image)
green='#12614c'
lime='#d8f4b3'
draw.rounded_rectangle((0,0,size-1,size-1),radius=17*scale,fill=green)
def stroke(points):
    coords=[(x*scale,y*scale) for x,y in points]
    draw.line(coords,fill=lime,width=int(5*scale),joint='curve')
    for x,y in (coords[0],coords[-1]):
        r=2.5*scale
        draw.ellipse((x-r,y-r,x+r,y+r),fill=lime)
# Match the 290-degree arc and rounded hands drawn by MainWindow::appIcon.
draw.arc(tuple(v*scale for v in (12.5,12.5,51.5,51.5)),30,320,fill=lime,width=int(5*scale))
for angle in (40,330):
    x,y=(32+17*cos(radians(angle)))*scale,(32-17*sin(radians(angle)))*scale
    r=2.5*scale
    draw.ellipse((x-r,y-r,x+r,y+r),fill=lime)
stroke([(32,22),(32,32),(41,36)])
path=Path(__file__).parent
image.save(path/'focusdesk.ico',sizes=[(s,s) for s in (16,20,24,32,40,48,64,96,128,256)])
image.resize((256,256),Image.Resampling.LANCZOS).save(path/'focusdesk.png')
