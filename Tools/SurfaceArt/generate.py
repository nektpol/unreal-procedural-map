"""Generate seamless PWG ground layers. Requires numpy and Pillow."""
import json
import sys
import zlib
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

N = 1024
Y, X = np.mgrid[:N, :N].astype('f') / N


def noise(rng, size):
    # Periodic cubic interpolation with two extra knots on either side.
    knots = rng.standard_normal((size, size), dtype='f')
    padded = Image.fromarray(np.pad(knots, 2, mode='wrap'))
    box = (2, 2, size+2, size+2)
    return np.asarray(padded.resize((N, N), Image.Resampling.BICUBIC, box=box))


def marks(rng, kind, count, radius, field):
    canvas = Image.new('L', (N, N), 128)
    pen = ImageDraw.Draw(canvas)
    for _ in range(count):
        x, y = rng.integers(N, size=2)
        r = radius * rng.uniform(.32, 1.32)
        angle = rng.uniform(0, 6.283) if kind != 'blade' else field[y,x]*.6+rng.normal(-.6,.34)
        value = int(rng.choice([58, 80, 175, 198, 226]))
        shapes = []

        def shape(points, v=value):
            shapes.append((points,v))

        if kind in ('blade','needle'):
            for j in range(3 if kind=='blade' else 1):
                u = .35*(j-1)
                w = .14 if kind=='blade' else .045
                shape([(0,0),(.38,u*.35-w),(.95-abs(u)*.6,u),(.34,u*.35+w)])
        elif kind in ('moss','clover','heath'):
            petals = {'moss':7,'clover':3,'heath':5}[kind]
            for j in range(petals):
                a = j*6.283/petals
                s = rng.uniform(.55,1)
                w = .24 if kind=='heath' else .4
                shape([(s*(u*np.cos(a)-v*np.sin(a)),s*(u*np.sin(a)+v*np.cos(a)))
                       for u,v in [(0,0),(.51,-w),(.92,-w*.66),(1,0),(.88,w),(.45,w*.88)]],
                      value+int(rng.integers(-18,18)))
        elif kind=='fern':
            shape([(-.9,0),(.4,-.04),(1,0),(.4,.04)])
            for u in np.linspace(-.75,.65,7):
                for sign in (-1,1):
                    shape([(u,0),(u+.1,sign*.15),(u+.31,sign*.38*(1-abs(u)*.6)),(u+.15,0)])
        elif kind=='leaf':
            shape([(-.9,0),(-.36,-.38),(.21,-.37),(1,0),(.14,.41),(-.47,.31)])
            shape([(-.9,0),(-.36,-.38),(.21,-.37),(1,0)],value+23)
            shape([(-1.18,0),(-.23,-.04),(.8,0),(-.24,.04)],value-30)
        else:
            width = rng.uniform(.3,.85)
            shape([(-.76,-.11),(-.37,-width),(.54,-width*.79),(1,.05),(.26,width),(-.66,width*.7)])
            shape([(-.76,-.11),(-.37,-width),(.54,-width*.79),(.03,.07)],value+26)
            shape([(-.66,width*.7),(.03,.07),(1,.05),(.26,width)],value-32)
        c,s = np.cos(angle)*r,np.sin(angle)*r
        for points,v in shapes:
            coords=[(round(x+c*u-s*w),round(y+s*u+c*w)) for u,w in points]
            # Wrap polygons whole so their painted edges match across UV boundaries.
            for dx in ([0,N] if x<2*r else [0,-N] if x>N-2*r else [0]):
                for dy in ([0,N] if y<2*r else [0,-N] if y>N-2*r else [0]):
                    pen.polygon([(a+dx,b+dy) for a,b in coords],fill=v)
    return (np.asarray(canvas,dtype='f')-128)/100


def soften(a):
    return (4*a+sum(np.roll(a,j,i) for i in (0,1) for j in (-1,1)))/8


def bake(directory, recipe):
    name,kind,dark,light,count,radius,rough = recipe
    rng = np.random.default_rng(zlib.crc32(name.encode()))
    broad,mid,small,grain = [noise(rng,n) for n in (5,16,63,248)]
    brush = soften(marks(rng,kind,count,radius,broad))
    tone = .45+.095*broad+.073*mid+.046*small+.025*grain
    if kind=='ripple':
        drift = noise(rng, 3)
        phase = 2*np.pi*(3*X+13*Y)+2.7*drift+1.15*broad+.15*mid
        wind = np.clip(.46+.36*noise(rng, 4)+.09*mid,0,1)
        tone += wind*(.17*np.sin(phase)+.035*np.sin(2*phase))
    # Soft bands and split-colour silhouettes keep the ground legible from above.
    tone = .68*tone+.32*np.round(tone*5)/5
    t = np.clip(tone+.51*brush,0,1)
    lo,hi = [np.array(list(bytes.fromhex(h)),dtype='f') for h in (dark,light)]
    color = lo+(hi-lo)*t[:,:,None]
    h = np.clip(.5+.32*(tone-.45)+.23*np.abs(brush)+.075*brush+.017*grain,0,1)
    smooth = soften(soften(h))
    normal = np.stack([(np.roll(smooth,1,i)-np.roll(smooth,-1,i))*2.4 for i in (1,0)]+[np.ones_like(h)],axis=-1)
    normal /= np.linalg.norm(normal,axis=-1,keepdims=True)
    packed = np.stack([.96+.12*(h-.5)-.55*np.maximum(smooth-h,0),rough-.12*(t-.5),h],axis=-1)
    for suffix,data in [('BC',color),('N',127.5+127.5*normal),('ARH',255*packed)]:
        pixels = np.clip(np.rint(data),0,255).astype('uint8')
        for axis in (0,1):
            delta = np.abs(pixels.astype('f')-np.roll(pixels,1,axis))
            assert delta.take(0,axis).mean() < 2*delta.mean()+1, (name,suffix,axis)
        Image.fromarray(pixels).save(directory/f'T_PWG_{name}_{suffix}.png')


if __name__ == '__main__':
    root = Path(sys.argv[1])
    recipes = json.loads(Path(__file__).with_name('layers.json').read_text())
    for biome,pair in recipes.items():
        if sys.argv[2:] and biome not in sys.argv[2:]:
            continue
        folder = root/biome
        folder.mkdir(parents=True,exist_ok=True)
        for layer in pair:
            bake(folder,layer)
        print(biome,flush=True)
