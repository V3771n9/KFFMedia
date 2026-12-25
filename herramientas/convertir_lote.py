#!/usr/bin/env python3
"""KFFMedia POC7: PNG/JPG -> KVD1/KVD2. Requires Pillow and NumPy for color."""
import argparse
import re
from pathlib import Path
from itertools import combinations_with_replacement
from PIL import Image, ImageOps
import numpy as np

# RGBI: bit 0 intensity, bit 1 blue, bit 2 green, bit 3 red.
# Approximate CGA/RGBI palette; actual monitor hues can differ.
PALETTE = np.array([(0,0,0),(85,85,85),(0,0,170),(85,85,255),
 (0,170,0),(85,255,85),(0,170,170),(85,255,255),
 (170,0,0),(255,85,85),(170,0,170),(255,85,255),
 (170,85,0),(255,255,85),(170,170,170),(255,255,255)], dtype=np.float32)
MODES = {'mono': (2,640,200,0), 'color8': (4,320,200,8),
         'color4': (5,320,200,4), 'color2': (6,320,200,2),
         'wide': (7,640,176,8)}
PROFILES = {'portada': ('color2','fit',True), 'vic': ('color8','stretch',False),
            'mapa': ('mono','fit',False), 'mapa-color': ('wide','fit',False),
            'pixelart': ('color4','fit',False), 'rapido': ('color8','fit',False)}
LABELS = {'mono':'640x200 mono | maps, text, diagrams',
          'color8':'320x200 color 8x8 | VIC-II screenshots, fast loading',
          'color4':'320x200 color 8x4 | pixel art, balanced',
          'color2':'320x200 color 8x2 | covers and photos',
          'wide':'640x176 color 8x8 | color maps and diagrams'}
EXTS={'.png','.jpg','.jpeg','.bmp','.webp'}

CATEGORIES = {'art': ('art','artwork','gameart','illustrations'),
              'box': ('box','boxart','boxarts','cover','covers','coverart','portadas','caratulas'),
              'lscr': ('lscr','loadingscreen','loadingscreens','loading','pantallasdecarga'),
              'scrs': ('scrs','screenshot','screenshots','screencaptures','captures','capturas'),
              'map': ('map','maps','mapa','mapas'),
              'logo': ('logo','logos')}
CATEGORY_PROFILES={'art':'portada','box':'portada','lscr':'pixelart','scrs':'pixelart','map':'mapa-color','logo':'portada'}
CATEGORY_PATTERN=re.compile(r'_(art|box|lscr|scrs|map|logo)(?:_([0-9]{2}))?$', re.I)

def detect_category(path):
    m=CATEGORY_PATTERN.search(path.stem)
    if m: return m.group(1).lower()
    for parent in path.parents:
        name=re.sub(r'[^a-z0-9]','',parent.name.casefold())
        for cat,names in CATEGORIES.items():
            if name in names: return cat
    return None

def categorized_stem(path, category):
    m=CATEGORY_PATTERN.search(path.stem)
    if m: return path.stem[:m.start()]+'_'+category+('_'+m.group(2) if m.group(2) else '')
    return path.stem+'_'+category

def recommend(path, size):
    cat=detect_category(path)
    if cat: return CATEGORY_PROFILES[cat], 'category '+cat+' from filename/folder' 
    n=path.stem.casefold()
    if any(w in n for w in ('mapa','map','walkthrough','manual','diagram')): return 'mapa', 'nombre indica mapa/documento'
    if any(w in n for w in ('screen','captura','vicii','vic-ii')) or size in ((320,200),(160,200),(384,272),(384,270),(384,240),(640,400)):
        return 'vic', 'nombre o dimensiones tipicas de captura (heuristica)'
    if any(w in n for w in ('pixelart','pixel_art','sprite')): return 'pixelart', 'nombre indica pixel art'
    return 'portada','perfil general (no identifica contenido de la imagen)'

def prepare(source, w, h, aspect, nearest=False):
    image=ImageOps.exif_transpose(source).convert('RGBA')
    bg=Image.new('RGBA',image.size,(0,0,0,255)); bg.alpha_composite(image)
    rgb=bg.convert('RGB')
    method=Image.Resampling.NEAREST if nearest else Image.Resampling.LANCZOS
    if aspect=='stretch': return rgb.resize((w,h),method)
    # Fit/fill in an approximate 4:3 physical display, then sample non-square VDC pixels.
    physical=(640,round(480*h/200))
    rgb=(ImageOps.pad(rgb,physical,method=method,color=(0,0,0)) if aspect=='fit'
         else ImageOps.fit(rgb,physical,method=method))
    return rgb.resize((w,h),method)

def encode_color(im, cell, dither):
    w,h=im.size
    pixels=np.asarray(im,dtype=np.float32)
    # Shape [block, pixel, channel], block order y then x, scanline bitmap below.
    blocks=pixels.reshape(h//cell,cell,w//8,8,3).transpose(0,2,1,3,4).reshape(-1,cell*8,3)
    pairs=np.array(list(combinations_with_replacement(range(16),2)),dtype=np.int32)
    weights=np.array([.30,.55,.15],dtype=np.float32)
    aidx,bidx=pairs[:,0],pairs[:,1]
    result=[]; attrs=[]
    bayer=np.array([[0,8,2,10],[12,4,14,6],[3,11,1,9],[15,7,13,5]],dtype=np.float32)
    threshold=((np.tile(bayer,(2,2))[:cell,:8].reshape(-1)+.5)/16)
    for i in range(0,len(blocks),96):
        block=blocks[i:i+96]
        d=((block[:,:,None,:]-PALETTE[None,None,:,:])**2*weights).sum(axis=-1)
        errors=np.minimum(d[:,:,aidx],d[:,:,bidx]).sum(axis=1)
        pair=pairs[errors.argmin(axis=1)]
        a,b=pair[:,0],pair[:,1]
        ar=np.arange(len(block))[:,None]; px=np.arange(cell*8)[None,:]
        if dither:
            ca=PALETTE[a][:,None,:]; cb=PALETTE[b][:,None,:]; diff=cb-ca
            t=((block-ca)*diff*weights).sum(axis=-1)/np.maximum((diff**2*weights).sum(axis=-1),1)
            bits=t>threshold
        else:
            bits=d[ar,px,b[:,None]] < d[ar,px,a[:,None]]
        result.append(bits); attrs.append((a<<4)|b)
    bits=np.concatenate(result).reshape(h//cell,w//8,cell,8).transpose(0,2,1,3).reshape(h,w)
    attr=np.concatenate(attrs).astype(np.uint8).reshape(h//cell,w//8)
    packed=np.packbits(bits,axis=1,bitorder='big').tobytes()
    expanded=np.repeat(np.repeat(attr,cell,axis=0),8,axis=1)
    idx=np.where(bits,expanded&15,expanded>>4)
    preview=Image.fromarray(PALETTE[idx].astype(np.uint8))
    return packed+attr.tobytes(),preview

def convert(src,dst,mode,aspect,dither,nearest=False,preview=False,fg=15,bg=0):
    ident,w,h,cell=MODES[mode]
    with Image.open(src) as source:
        im=prepare(source,w,h,aspect,nearest)
    if cell:
        payload, rendered=encode_color(im,cell,dither)
        data=b'KVD2'+bytes([ident])+payload
        assert len(data)==5+w*h//8+(w//8)*(h//cell)
    else:
        mono=im.convert('L').convert('1',dither=Image.Dither.FLOYDSTEINBERG if dither else Image.Dither.NONE)
        data=b'KVD1'+bytes([(fg<<4)|bg])+mono.tobytes()
        idx=np.where(np.asarray(mono),fg,bg)
        rendered=Image.fromarray(PALETTE[idx].astype(np.uint8))
        assert len(data)==16005
    if src.resolve()==dst.resolve(): raise ValueError('Input and output must differ')
    dst.write_bytes(data)
    if preview:
        rendered.resize((640,round(480*h/200)),Image.Resampling.NEAREST).save(dst.with_suffix('.preview.png'))
    return len(data)

def interactive(a):
    print('\nKFFMedia batch image converter\n')
    print('1. Cover / photo       -> 320x200 color 8x2, dithered')
    print('2. VIC-II screenshot      -> 320x200 color 8x8, no dithering')
    print('3. Map / fine print   -> 640x200 monochrome')
    print('4. Color map       -> 640x176 color 8x8')
    print('5. Pixel art           -> 320x200 color 8x4')
    print('6. Fast loading -> 320x200 color 8x8')
    print('7. Auto               -> choose by name and dimensions')
    print('8. Manual              -> choose mode, fit and dithering')
    ans=input('Profile [1]: ').strip() or '1'
    if ans=='8':
        for i,k in enumerate(MODES,1): print(f'{i}. {LABELS[k]}')
        a.mode=list(MODES)[int(input('Mode [1]: ').strip() or '1')-1]
        a.profile='portada'
    else:
        a.profile=dict(zip('1234567',[*PROFILES,'auto']))[ans]
    asp=input('Aspect: fit / fill / stretch [profile default]: ').strip().lower()
    if asp in ('fit','fill','stretch'): a.aspect=asp
    dt=input('Dither: y / n [profile default]: ').strip().lower()
    if dt in ('s','y'): a.dither='on'
    elif dt=='n': a.dither='off'
    if a.category=='none':
        print('Category: none (no suffix), auto (from folder), art, box, lscr, scrs, map, logo')
        cat=input('Category [none]: ').strip().lower() or 'none'
        if cat not in ('none','auto',*CATEGORIES): raise ValueError('Unknown category')
        a.category=cat
    a.recursive=a.recursive or input('Include subfolders? [n]: ').strip().lower() in ('s','y')
    a.preview=a.preview or input('Save preview PNG? [y]: ').strip().lower()!='n'
    a.overwrite=a.overwrite or input('Overwrite existing VDC files? [n]: ').strip().lower() in ('s','y')

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('inputs',nargs='+',type=Path)
    p.add_argument('--profile',choices=[*PROFILES,'auto'],default='portada')
    p.add_argument('--mode',choices=MODES,help='override recommended mode')
    p.add_argument('--category',choices=['none','auto',*CATEGORIES],default='none',help='add semantic filename suffix')
    p.add_argument('--output-dir',type=Path,help='optional destination; collisions are skipped')
    p.add_argument('--aspect',choices=['fit','fill','stretch'])
    p.add_argument('--dither',choices=['on','off'])
    p.add_argument('--recursive',action='store_true');p.add_argument('--overwrite',action='store_true')
    p.add_argument('--preview',action='store_true');p.add_argument('--interactive',action='store_true')
    p.add_argument('--fg',type=int,choices=range(16),default=15);p.add_argument('--bg',type=int,choices=range(16),default=0)
    a=p.parse_args()
    if a.interactive:
        try: interactive(a)
        except (ValueError,KeyError,IndexError,EOFError) as e:
            print('Invalid choice:',e);return 1
    files=[];seen=set();errors=0;ok=0;skip=0;targets=set()
    for path in a.inputs:
        if path.is_dir(): candidates=sorted(path.rglob('*') if a.recursive else path.iterdir())
        elif path.is_file(): candidates=[path]
        else: print('Missing path:',path);errors+=1;continue
        for f in candidates:
            if f.is_file() and f.suffix.lower() in EXTS and not f.stem.endswith('.preview') and f.resolve() not in seen:
                files.append(f);seen.add(f.resolve())
    for src in files:
        category=detect_category(src) if a.category=='auto' else (None if a.category=='none' else a.category)
        stem=categorized_stem(src,category) if category else src.stem
        dst=(a.output_dir or src.parent)/(stem+'.vdc');key=str(dst.resolve()).casefold()
        if key in targets or (dst.exists() and not a.overwrite):
            print('SKIPPED:',dst);skip+=1;continue
        targets.add(key)
        try:
            profile=a.profile
            if profile=='auto':
                if category: profile,reason=CATEGORY_PROFILES[category], 'category '+category
                else:
                    with Image.open(src) as im: profile,reason=recommend(src,im.size)
                print(f'{src.name}: recommended {profile} ({reason})')
            mode,aspect,dither=PROFILES[profile]
            mode=a.mode or mode;aspect=a.aspect or aspect
            if a.dither: dither=a.dither=='on'
            dst.parent.mkdir(parents=True,exist_ok=True)
            n=convert(src,dst,mode,aspect,dither,profile in ('vic','pixelart'),a.preview,a.fg,a.bg)
            print(f'OK: {dst} | {LABELS[mode]} | {n} bytes');ok+=1
        except Exception as e: print(f'ERROR: {src}: {e}');errors+=1
    print(f'Converted: {ok} | Skipped: {skip} | Errors: {errors}')
    return int(bool(errors or not files))
if __name__=='__main__': raise SystemExit(main())
