"""KFFMedia artwork finder and converter. Requires Tk and Pillow."""
import webbrowser
from urllib.parse import urlsplit, urljoin, unquote
import subprocess
import hashlib
import io
import json
import os
import re
import sqlite3
import unicodedata
from collections import defaultdict
from difflib import SequenceMatcher
from pathlib import Path
from urllib.parse import quote
from urllib.request import Request, urlopen
import tkinter as tk
from tkinter import filedialog, messagebox, ttk
from concurrent.futures import ThreadPoolExecutor

REPO = 'libretro-thumbnails/Commodore_-_64'
KINDS = {'Named_Snaps': 'Screenshot', 'Named_Boxarts': 'Cover', 'Named_Titles': 'Title'}
FORMATS = {'.png', '.jpg', '.jpeg', '.tga', '.webp', '.bmp'}
GAMES = {'.prg', '.crt', '.d64', '.d71', '.d81', '.t64', '.tap', '.p00'}
DATA = Path(os.environ.get('LOCALAPPDATA', Path.home())) / 'KFFMediaBuscador'

def key(name):
    name = unicodedata.normalize('NFKD', name.casefold())
    name = ''.join(c for c in name if not unicodedata.combining(c))
    name = re.sub(r'\b(?:dis[ck]|disco|side|cara|part|parte)\s*[-#]?\s*(?:\d+[ab]?|[a-h])\b', ' ', name)
    name = re.sub(r'\[[^]]*\]|\([^)]*\)', ' ', name).strip()
    name = re.sub(r'^(.+?),\s*(the|an|a)$', r'\2 \1', name)
    return ' '.join(re.findall(r'[a-z0-9]+', name))

def generic(s):
    return not s or bool(re.fullmatch(r'(?:juego|game|disk|prueba|test|untitled|start|boot|loader)\s*\d*|\d{1,2}', s))

def fetch(url):
    with urlopen(Request(url, headers={'User-Agent':'KFFMediaBuscador/1'}), timeout=25) as response:
        return response.read()

def catalog():
    api = 'https://api.github.com/repos/' + REPO + '/git/trees/'
    root = json.loads(fetch(api + 'HEAD'))
    rows = []
    partial = []
    for folder in root['tree']:
        directory = folder['path']
        if directory not in KINDS:
            continue
        data = json.loads(fetch(api + folder['sha']))
        if data.get('truncated'):
            partial.append(KINDS[directory])
        for node in data['tree']:
            filename = node['path']
            if node['type']=='blob' and filename.lower().endswith('.png'):
                url = 'https://raw.githubusercontent.com/' + REPO + '/' + root['sha'] + '/' + directory + '/' + quote(filename)
                rows.append((Path(filename).stem, KINDS[directory], url))
    if not rows:
        raise ValueError('The catalog contains no images.')
    return rows, partial

MEDIA_TYPES = {'.vdc':'VDC', '.kla':'KLA', '.koa':'KLA', '.vic':'VIC',
               '.seq':'SEQ', '.sid':'SID', '.txt':'TXT', '.art':'ART'}

def existing_media(game):
    stem = re.escape(game.stem)
    pattern = re.compile(stem + r'(?:_?(?:scrs|lscr|art|preview|title))?(?:_\d+)?(?:_en)?', re.I)
    files = []
    for folder in (game.parent, game.parent/'KFFMedia'):
        try:
            with os.scandir(folder) as entries:
                for entry in entries:
                    path = Path(entry.name)
                    kind = MEDIA_TYPES.get(path.suffix.lower())
                    if kind and pattern.fullmatch(path.stem) and entry.is_file():
                        files.append((kind,str((folder/path).relative_to(game.parent))))
        except FileNotFoundError:
            if folder == game.parent:
                raise
    return sorted(files,key=lambda item:(item[0],item[1].casefold()))

def scan(root):
    games, images = [], []
    errors = []
    for folder, _, files in os.walk(root, onerror=lambda error: errors.append(str(error))):
        for name in files:
            p = Path(folder, name)
            ext = p.suffix.lower()
            if ext in GAMES:
                games.append(p)
            elif ext in FORMATS:
                stem = re.sub(r'(scrs|lscr)$', '', p.stem, flags=re.I)
                images.append((stem, 'Local', str(p.relative_to(root))))
    return sorted(games), images, errors

def digest(path):
    h = hashlib.sha256()
    with path.open('rb') as f:
        for block in iter(lambda:f.read(1048576), b''):
            h.update(block)
    return h.hexdigest()

def guarded(fn):
    def call(*args):
        try:
            return fn(*args)
        except Exception as error:
            messagebox.showerror('KFFMedia', str(error))
    return call

def game_url(value):
    parsed = urlsplit(value.strip())
    if parsed.scheme != 'https' or parsed.netloc.lower() not in ('lemon64.com','www.lemon64.com') or not re.fullmatch(r'/game/[\w-]+/?', parsed.path):
        raise ValueError('Enter the Lemon64 game URL for this edition.')
    return 'https://www.lemon64.com' + parsed.path.rstrip('/')

def text_of(node):
    return ' '.join(' '.join(node.itertext()).split())


def page_url(doc, supplied, validate):
    links = doc.xpath("//link[contains(concat(' ',normalize-space(@rel),' '),' canonical ')]/@href | //meta[@property='og:url']/@content | //base/@href")
    for link in links + [supplied]:
        try:
            return validate(link)
        except ValueError:
            continue
    raise ValueError('Enter the original game URL above, then open the saved HTML again.')


def image_ref(src, url, local, hosts):
    parsed = urlsplit(src)
    if local and not parsed.scheme and not parsed.netloc and not parsed.path.startswith(('/', chr(92))):
        path = (local.parent / unquote(parsed.path)).resolve()
        if local.parent.resolve() in path.parents and path.is_file():
            return str(path)
    target = urljoin(url,src)
    parsed = urlsplit(target)
    if parsed.scheme == 'https' and parsed.hostname in hosts:
        return target
    return None


def lemon_data(html, url, local=None):
    from lxml.html import fromstring
    doc = fromstring(html)
    headings = doc.xpath('//h1')
    if not headings:
        raise ValueError('No game heading found. Save the complete game page in your browser.')
    url = page_url(doc, url, game_url)
    title = text_of(headings[0])
    fields = []
    labels = {'released','publisher','design','coder','graphics','musician','other','players','genre','language','main control','version note','notes','description'}
    for row in doc.xpath('//tr'):
        cells = row.xpath('./td | ./th')
        if len(cells) < 2:
            continue
        label = text_of(cells[0]).rstrip(':').strip()
        if label.lower() in labels:
            for badge in cells[1].xpath('.//a'):
                if re.fullmatch(r'Info(?:\s*/.*)?',text_of(badge),re.I):
                    badge.drop_tree()
            value = text_of(cells[1])
            if value:
                fields.append(label + ': ' + value)
    images = []
    slug = url.rsplit('/',1)[-1].replace('-','')
    for tag in doc.xpath("//img | //a[@href] | //meta[@property='og:image']"):
        for attr in ('data-src','src','href','content'):
            src = tag.get(attr,'')
            path = unquote(urlsplit(src).path).lower()
            if not path.endswith(('.png','.jpg','.jpeg','.webp','.gif')):
                continue
            if 'screenshot' not in path and slug not in re.sub('[^a-z0-9]','',path) and tag.tag!='meta':
                continue
            target = image_ref(src,url,local,('lemon64.com','www.lemon64.com'))
            if target and target not in images:
                images.append(target)
    return title, '\n'.join([title,'Commodore 64',''] + fields + ['','Source: '+url]), images


def vdc_bytes(source,capture):

    from pathlib import Path
    from itertools import combinations_with_replacement
    from PIL import Image, ImageOps
    try:
        import numpy as np
    except ImportError:
        raise ValueError('VDC conversion requires NumPy. Run py -m pip install numpy')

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
    LABELS = {'mono':'640x200 mono | mapas, texto, diagramas',
              'color8':'320x200 color 8x8 | capturas VIC-II, carga rapida',
              'color4':'320x200 color 8x4 | pixel art, equilibrio',
              'color2':'320x200 color 8x2 | portadas y fotos',
              'wide':'640x176 color 8x8 | mapas/diagramas en color y detalles'}
    EXTS={'.png','.jpg','.jpeg','.bmp','.webp'}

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


    mode,aspect,dither = PROFILES['vic' if capture else 'portada']
    ident,w,h,cell = MODES[mode]
    im = prepare(source,w,h,aspect,nearest=capture)
    payload,_ = encode_color(im,cell,dither)
    return b'KVD2'+bytes([ident])+payload


def kla_bytes(source,capture):

    from collections import Counter
    from itertools import combinations
    from pathlib import Path

    from PIL import Image, ImageOps

    COLORES = tuple(bytes.fromhex(c) for c in (
        '000000','ffffff','813338','75cec8','8e3c97','56ac4d','2e2c9b','edf171',
        '8e5029','553800','c46c71','4a4a4a','7b7b7b','a9ff9f','706deb','b2b2b2'))
    DIST = [[sum(w*(a-b)**2 for a,b,w in zip(p,q,(3,5,2))) for q in COLORES] for p in COLORES]
    FORMATOS = {'.png','.bmp','.jpg','.jpeg','.webp','.gif'}

    def preparar(im, captura):
        im = ImageOps.exif_transpose(im).convert('RGBA')
        fondo = Image.new('RGBA',im.size,(0,0,0,255))
        fondo.alpha_composite(im)
        filtro = Image.Resampling.NEAREST if captura else Image.Resampling.LANCZOS
        if captura and im.size == (160,200):
            return fondo.convert('RGB')
        lienzo = ImageOps.pad(fondo.convert('RGB'),(320,200),method=filtro,color='black')
        return lienzo.resize((160,200),Image.Resampling.NEAREST if captura else Image.Resampling.BOX)

    def reducir(im):
        # Consulta exacta de color; se reutiliza para píxeles iguales.
        cache = {}
        idx = bytearray()
        for rgb in im.getdata():
            if rgb not in cache:
                cache[rgb] = min(range(16),key=lambda i:sum(
                    w*(v-c)**2 for v,c,w in zip(rgb,COLORES[i],(3,5,2))))
            idx.append(cache[rgb])
        return idx

    def koala(im, captura=False):
        pixels = reducir(preparar(im,captura))
        bg = Counter(pixels).most_common(1)[0][0]
        bitmap, screen, color = bytearray(), bytearray(), bytearray()
        for y in range(0,200,8):
            for x in range(0,160,4):
                celda = b''.join(pixels[row*160+x:row*160+x+4] for row in range(y,y+8))
                hist = Counter(celda)
                candidatos = sorted(set(hist)-{bg})
                if len(candidatos)>3:
                    def error(trio):
                        return sum(n*min(DIST[v][j] for j in (bg,*trio)) for v,n in hist.items())
                    candidatos = list(min(combinations(candidatos,3),key=error))
                tonos = [bg]+candidatos+[bg]*(3-len(candidatos))
                mapa = {c:min(range(4),key=lambda j:DIST[c][tonos[j]]) for c in hist}
                for i in range(0,32,4):
                    a,b,c,d = (mapa[v] for v in celda[i:i+4])
                    bitmap.append(a<<6|b<<4|c<<2|d)
                screen.append(tonos[1]<<4|tonos[2])
                color.append(tonos[3])
        return bytes([0,0x60])+bitmap+screen+color+bytes([bg])


    return koala(source,capture)

def write_media(directory, stem, outputs):
    directory.mkdir(parents=True, exist_ok=True)
    result = []
    for suffix, data in outputs:
        path = directory / (stem + suffix)
        try:
            handle = path.open('xb')
        except FileExistsError:
            result.append('Already exists: '+path.name)
            continue
        try:
            with handle:
                handle.write(data)
        except OSError:
            path.unlink()
            raise
        result.append('Created: '+path.name)
    return result

def convert_selection(target, stem, items, formats, capture):
    results = []
    for suffix, load_image in items:
        name = stem + suffix
        try:
            with load_image() as image:
                outputs = []
                for ext in formats:
                    encoder = vdc_bytes if ext == '.vdc' else kla_bytes
                    outputs.append((ext, encoder(image, capture)))
                results.extend(write_media(target, name, outputs))
        except Exception as error:
            results.append(f'Error converting {name}: {error}')
    return results

def conversion_dialog(app, parent, game, items, kind):
    dialog = tk.Toplevel(parent)
    dialog.title(f'Convert {len(items)} image(s) · {game.name}')
    suffixes = {'Screenshot':'scrs','Loading screen':'lscr','Cover':''}
    role = tk.StringVar(value=kind if kind in suffixes else 'Screenshot')
    vdc = tk.BooleanVar(value=True)
    kla = tk.BooleanVar(value=True)
    folder = tk.StringVar(value=str(game.parent/'KFFMedia'))
    ttk.OptionMenu(dialog,role,role.get(),*suffixes).pack(fill='x')
    ttk.Checkbutton(dialog,text='VDC · C128',variable=vdc).pack(anchor='w')
    ttk.Checkbutton(dialog,text='KLA · VIC-II',variable=kla).pack(anchor='w')
    ttk.Entry(dialog,textvariable=folder,width=65).pack(fill='x')
    def browse():
        path = filedialog.askdirectory(parent=dialog,initialdir=game.parent)
        if path:
            folder.set(path)
    ttk.Button(dialog,text='Choose folder…',command=browse).pack()
    @guarded
    def start():
        formats = [ext for ext,on in [('.vdc',vdc.get()),('.kla',kla.get())] if on]
        if not formats or not folder.get().strip():
            raise ValueError('Choose at least one format and an output folder.')
        target = Path(folder.get())
        stem = game.stem + suffixes[role.get()]
        capture = role.get() != 'Cover'
        dialog.destroy()
        app.status.set('Converting '+stem+'…')
        def work():
            return convert_selection(target,stem,items,formats,capture)
        def done(result):
            app.refresh_media()
            app.status.set(' · '.join(result))
            messagebox.showinfo('KFFMedia conversion',str(target)+'\n\n'+'\n'.join(result),parent=parent if parent.winfo_exists() else app.w)
        app.job(work,done)
    ttk.Button(dialog,text='Convert and save',command=start).pack()


def itch_url(value):
    value = value.strip()
    parsed = urlsplit(value)
    if parsed.scheme != 'https' or not re.fullmatch(r'[a-z0-9-]+\.itch\.io',parsed.netloc,re.I) or not re.fullmatch(r'/[\w-]+/?',parsed.path):
        raise ValueError('Enter the itch.io creator’s project URL.')
    return 'https://'+parsed.netloc+parsed.path.rstrip('/')

def itch_data(html,url,local=None):
    from lxml.html import fromstring
    doc = fromstring(html)
    url = page_url(doc,url,itch_url)
    headings = doc.xpath("//h1[contains(concat(' ',normalize-space(@class),' '),' game_title ')]") or doc.xpath('//h1')
    if not headings:
        raise ValueError('Project title missing.')
    title = text_of(headings[0])
    lines = [title]
    for value in doc.xpath("//meta[@property='og:description']/@content")[:1]:
        lines.extend(['',value])
    for row in doc.xpath("//*[contains(concat(' ',normalize-space(@class),' '),' game_info_panel_widget ')]//tr"):
        cells = row.xpath('./td')
        if len(cells)==2 and text_of(cells[0]).lower() in ('author','authors','genre','platforms','release date','status'):
            lines.append(text_of(cells[0])+': '+text_of(cells[1]))
    lines.extend(['','Source: '+url])
    images = []
    for node in doc.xpath("//meta[@property='og:image'] | //a[@data-image_lightbox] | //img[contains(concat(' ',normalize-space(@class),' '),' screenshot ')]"):
        if node.tag=='img' and not local and node.xpath('ancestor::a[@data-image_lightbox]'):
            continue
        src = node.get('content') or node.get('href') or node.get('src')
        if src:
            target = image_ref(src,url,local,('img.itch.zone','img.itch.io'))
            if target and target not in images:
                images.append(target)
    return title,'\n'.join(lines),images


class LemonWindow:
    def __init__(self,app,site='Lemon64'):
        self.site = site
        self.parse = itch_data if site=='itch.io' else lemon_data
        self.validate_url = itch_url if site=='itch.io' else game_url
        if not app.game:
            raise ValueError('Select a game on the card first.')
        try:
            import lxml.html
        except ImportError:
            raise ValueError('Page import requires lxml. Run py -m pip install lxml')
        self.app,self.game = app,app.game
        self.win = tk.Toplevel(app.w)
        self.win.title(site+' · '+self.game.name)
        self.url = ttk.Entry(self.win,width=76)
        self.url.pack(fill='x')
        bar = ttk.Frame(self.win); bar.pack()
        title = app.query.get().strip() or app.game.stem
        search = 'https://www.google.com/search?q='+quote(('site:itch.io ' if site=='itch.io' else 'site:lemon64.com/game/ ')+title)
        for label,fn in [('Find edition',lambda:webbrowser.open(search)),('Open saved HTML',self.open_html)]:
            ttk.Button(bar,text=label,command=guarded(fn)).pack(side='left')
        if site == 'itch.io':
            ttk.Button(bar,text='Read URL',command=guarded(self.load)).pack(side='left')
        else:
            self.note_hint = 'Save the Lemon64 page in your browser as Web page, complete. Open the HTML here. Enter the game URL if the page has no canonical link.'
        ttk.Button(bar,text='Convert to VDC / KLA…',command=guarded(self.convert)).pack(side='left')
        self.note = tk.StringVar(value=getattr(self,'note_hint','Paste the project URL above, or open a complete web page saved with Ctrl+S.'))
        ttk.Label(self.win,textvariable=self.note,wraplength=620).pack()
        self.editor = tk.Text(self.win,width=75,height=12,wrap='word'); self.editor.pack(fill='both',expand=True)
        ttk.Label(self.win,text='Ctrl-click to select images. Shift-click to select a range.').pack()
        self.list = tk.Listbox(self.win,height=6,selectmode=tk.EXTENDED,exportselection=False); self.list.pack(fill='x')
        self.list.bind('<<ListboxSelect>>',guarded(self.preview))
        self.picture = ttk.Label(self.win); self.picture.pack()
        self.images = []
        self.serial = 0
        ttk.Button(self.win,text='Save text sheet…',command=guarded(self.save_txt)).pack(side='left')
        ttk.Button(self.win,text='Save selected image…',command=guarded(self.save_image)).pack(side='left')

    def load(self):
        url = self.validate_url(self.url.get())
        self.note.set('Reading '+self.site+'…')
        def work():
            try:
                return self.parse(fetch(url),url)
            except Exception as exc:
                raise ValueError('Could not read '+self.site+'. Save the complete page in your browser and select Open saved HTML. '+str(exc))
        self.app.job(work,self.show)

    def open_html(self):
        name = filedialog.askopenfilename(parent=self.win,filetypes=[('Saved page','*.html *.htm')])
        if name:
            p = Path(name)
            self.show(self.parse(p.read_bytes(),self.url.get(),p))

    def show(self,result):
        if not self.win.winfo_exists():
            return
        title,txt,self.images = result
        self.serial += 1
        self.editor.delete('1.0','end'); self.editor.insert('1.0',txt)
        self.picture.configure(image='')
        self.list.delete(0,'end')
        for src in self.images:
            self.list.insert('end',unquote(src.split('/')[-1]))
        self.note.set(f'{title} · {len(self.images)} images. Check text and credits before saving.')

    def selected(self):
        if not self.list.curselection():
            raise ValueError('Select an image.')
        return self.images[self.list.curselection()[0]]

    @staticmethod
    def read_image(src):
        from PIL import Image
        data = fetch(src) if src.startswith('https://') else Path(src).read_bytes()
        with Image.open(io.BytesIO(data)) as im:
            return im.convert('RGB')

    def preview(self,event):
        indices = self.list.curselection()
        if not indices:
            self.serial += 1
            self.picture.configure(image='')
            return
        index = self.list.index(tk.ANCHOR)
        src = self.images[index if index in indices else indices[-1]]
        self.serial += 1
        serial = self.serial
        def show(im):
            if self.win.winfo_exists() and serial==self.serial:
                from PIL import ImageTk
                im.thumbnail((360,150))
                self.photo = ImageTk.PhotoImage(im); self.picture.configure(image=self.photo)
        self.app.job(lambda:self.read_image(src),show)

    def destination(self,ending):
        folder = self.game.parent/'KFFMedia'
        folder.mkdir(exist_ok=True)
        p = folder/(self.game.stem+ending)
        i = 2
        while p.exists():
            p = folder/(self.game.stem+'_'+str(i)+ending)
            i += 1
        return filedialog.asksaveasfilename(parent=self.win,initialdir=folder,initialfile=p.name,defaultextension=p.suffix)

    def save_txt(self):
        content = self.editor.get('1.0','end').strip()
        if not content:
            raise ValueError('Load or enter the text first.')
        dest = self.destination('.txt')
        if dest:
            with open(dest,'x',encoding='utf-8') as f:
                f.write(content+'\n')
            self.app.refresh_media()
            self.note.set('Text saved: '+dest)

    def convert(self):
        indices = self.list.curselection()
        if not indices:
            raise ValueError('Select one or more images.')
        items = []
        for index in indices:
            src = self.images[index]
            suffix = '' if index == 0 else f'_{index+1:02d}'
            items.append((suffix, lambda src=src: self.read_image(src)))
        conversion_dialog(self.app,self.win,self.game,items,'Screenshot')

    def save_image(self):
        src = self.selected()
        dest = self.destination('scrs.png')
        if dest:
            buf = io.BytesIO()
            self.read_image(src).save(buf,format='PNG')
            with open(dest,'xb') as f:
                f.write(buf.getvalue())
            self.note.set('Image saved: '+dest)


def capture_files(folder):
    entries = {}
    for path in folder.iterdir():
        if path.suffix.lower() in FORMATS:
            try:
                stat = path.stat()
            except FileNotFoundError:
                continue
            if stat.st_size and path.is_file():
                entries[path] = (stat.st_mtime_ns,stat.st_size)
    return entries

def convert_vice_capture(source,game):
    from PIL import Image
    target = game.parent/'KFFMedia'
    with Image.open(source) as image:
        outputs = [('.vdc',vdc_bytes(image,True)),('.kla',kla_bytes(image,True))]
    base = game.stem+'scrs'
    index = 1
    stem = base
    while any((target/(stem+ext)).exists() for ext,_ in outputs):
        index += 1
        stem = f'{base}_{index:02d}'
    return write_media(target,stem,outputs)

class App:
    def __init__(self, w):
        self.w = w
        self.pool = ThreadPoolExecutor(max_workers=2)
        DATA.mkdir(parents=True, exist_ok=True)
        self.db = sqlite3.connect(str(DATA/'asociaciones.sqlite'))
        self.db.execute('CREATE TABLE IF NOT EXISTS choices (hash TEXT, kind TEXT, title TEXT, source TEXT, PRIMARY KEY(hash,kind))')
        self.vice_process = None
        self.db.execute('CREATE TABLE IF NOT EXISTS vice_settings (name TEXT PRIMARY KEY,value TEXT)')
        self.games, self.local, self.remote, self.rows = [], [], [], []
        self.root = self.game = None
        self.index = defaultdict(list)
        self.cache = DATA/'libretro.json'
        if self.cache.exists():
            try:
                self.remote = json.loads(self.cache.read_text(encoding='utf8'))
            except ValueError:
                pass
        w.title('KFFMedia · Media Finder')
        top = ttk.Frame(w); top.pack(fill='x')
        for title, cmd in [('Open microSD', self.open), ('Lemon64…',lambda:LemonWindow(self)), ('itch.io…',lambda:LemonWindow(self,'itch.io')), ('Update C64 catalog', self.update), ('Local Libretro folder', self.offline)]:
            ttk.Button(top,text=title,command=guarded(cmd)).pack(side='left')
        self.platform = tk.StringVar(value='C64')
        ttk.OptionMenu(top,self.platform,'C64','C64','C128',command=lambda _:self.search()).pack(side='left')
        self.status = tk.StringVar(value='Open a microSD folder. Update the catalog to search Libretro.')
        ttk.Label(w,textvariable=self.status).pack(fill='x')
        panes = ttk.Panedwindow(w,orient='horizontal'); panes.pack(fill='both',expand=True)
        self.files = tk.Listbox(panes,width=32,exportselection=False); panes.add(self.files)
        self.files.bind('<Button-3>',guarded(self.game_menu))
        self.files.bind('<<ListboxSelect>>',guarded(self.select))
        right = ttk.Frame(panes); panes.add(right)
        self.query = ttk.Entry(right); self.query.pack(fill='x')
        self.query.bind('<Return>',lambda _:self.search())
        ttk.Button(right,text='Find title',command=self.search).pack()
        self.hits = tk.Listbox(right,width=52,exportselection=False); self.hits.pack(fill='both',expand=True)
        self.hits.bind('<<ListboxSelect>>',guarded(self.preview))
        self.picture = ttk.Label(right); self.picture.pack()
        for title, cmd in [('Choose local image…',self.manual),('Remember for this game',self.remember),('Save image copy…',self.export),('Convert to VDC / KLA…',self.convert)]:
            ttk.Button(right,text=title,command=guarded(cmd)).pack()
        media = ttk.LabelFrame(panes,text='Game media on the card')
        panes.add(media)
        self.media_note = tk.StringVar(value='Select a game.')
        ttk.Label(media,textvariable=self.media_note,wraplength=260).pack(fill='x')
        self.media_tree = ttk.Treeview(media,show='tree',selectmode='browse')
        self.media_tree.column('#0',width=255)
        scroll = ttk.Scrollbar(media,orient='vertical',command=self.media_tree.yview)
        self.media_tree.configure(yscrollcommand=scroll.set)
        scroll.pack(side='right',fill='y')
        self.media_tree.pack(fill='both',expand=True)
        ttk.Button(media,text='Refresh media',command=self.refresh_media).pack()
        self.media_request = 0
        self.version = 0

    def refresh_media(self):
        self.media_request += 1
        request = self.media_request
        game = self.game
        self.media_tree.delete(*self.media_tree.get_children())
        self.media_note.set('Searching…' if game else 'Select a game.')
        if not game:
            return
        def start():
            if request != self.media_request:
                return
            def read():
                try:
                    return existing_media(game),None
                except OSError as exc:
                    return [],str(exc)
            def show(result):
                if request != self.media_request:
                    return
                files,error = result
                self.media_note.set(error or f'{game.name} · {len(files)} files')
                groups = {}
                for kind,relative in files:
                    if kind not in groups:
                        groups[kind] = self.media_tree.insert('', 'end',text=kind,open=True)
                    self.media_tree.insert(groups[kind],'end',text=relative)
            self.job(read,show)
        self.w.after(120,start)


    def job(self, fn, done):
        future = self.pool.submit(fn)
        @guarded
        def poll():
            if future.done():
                done(future.result())
            else:
                self.w.after(100,poll)
        poll()

    def open(self):
        folder = filedialog.askdirectory()
        if not folder:
            return
        root = Path(folder)
        self.status.set('Reading card…')
        def ready(result):
            self.root = root
            self.games,self.local,errors = result
            self.game = None
            self.refresh_media()
            self.files.delete(0,'end')
            if self.games:
                self.files.insert('end',*(str(p.relative_to(root)) for p in self.games))
            self.reindex()
            self.search()
            self.status.set(f'{len(self.games)} games · {len(self.local)} local images · {len(errors)} unreadable folders')
        self.job(lambda:scan(root),ready)

    def offline(self):
        folder = filedialog.askdirectory(title='Choose the folder containing Named_Snaps, Named_Boxarts or Named_Titles')
        if not folder:
            return
        rows = [(p.stem,kind,str(p)) for directory,kind in KINDS.items()
                for p in (Path(folder)/directory).glob('*.png')]
        if not rows:
            raise ValueError('No PNG files found in the Named_* folders.')
        self.remote = rows
        self.reindex(); self.search()
        self.status.set(f'{len(rows)} local Libretro images available.')

    def update(self):
        self.status.set('Downloading Libretro index…')
        def ready(result):
            rows, partial = result
            self.remote = rows
            tmp = self.cache.with_suffix('.tmp')
            tmp.write_text(json.dumps(rows),encoding='utf8'); tmp.replace(self.cache)
            self.reindex(); self.search()
            self.status.set(f'{len(rows)} C64 images. ' + ('Partial index: '+', '.join(partial) if partial else 'Complete index.'))
        self.job(catalog,ready)

    def reindex(self):
        self.index.clear()
        for row in self.local + self.remote:
            self.index[key(row[0])].append(row)

    def vice_setting(self, key):
        row = self.db.execute('SELECT value FROM vice_settings WHERE name=?',(key,)).fetchone()
        return row[0] if row else ''

    def configure_vice(self):
        platform = self.platform.get()
        exe = filedialog.askopenfilename(title='Select the VICE executable for '+platform,
                                         filetypes=[('VICE','*.exe'),('All files','*')])
        if not exe:
            return False
        folder = filedialog.askdirectory(title='Folder for VICE screenshots',
                                         initialdir=self.vice_setting('folder') or None)
        if not folder:
            return False
        with self.db:
            self.db.executemany('INSERT OR REPLACE INTO vice_settings VALUES(?,?)',
                                [(platform,exe),('folder',folder)])
        return True

    def game_menu(self,event):
        index = self.files.nearest(event.y)
        box = self.files.bbox(index) if self.games else None
        if not box or not box[1] <= event.y < box[1]+box[3]:
            return
        self.files.selection_clear(0,'end')
        self.files.selection_set(index)
        self.select(event)
        menu = tk.Menu(self.w,tearoff=False)
        menu.add_command(label='Open in VICE and convert screenshots',command=guarded(self.start_vice))
        menu.add_command(label='Configure VICE and screenshot folder…',command=guarded(self.configure_vice))
        try:
            menu.tk_popup(event.x_root,event.y_root)
        finally:
            menu.grab_release()

    def start_vice(self):
        platform = self.platform.get()
        if self.vice_process is not None and self.vice_process.poll() is None:
            raise ValueError('Close the previous VICE session before starting another game.')
        if not self.vice_setting(platform) or not self.vice_setting('folder'):
            if not self.configure_vice():
                return
        game = self.game
        folder = Path(self.vice_setting('folder'))
        seen = capture_files(folder)
        flag = '-cartcrt' if game.suffix.lower()=='.crt' else '-autostart'
        process = subprocess.Popen([self.vice_setting(platform),flag,str(game)],cwd=str(folder))
        self.vice_process = process
        message = f'{game.name} · Save VICE PNG screenshots in {folder}'
        self.status.set(message)
        stable = {}
        def watch():
            if self.vice_process is not process:
                return
            try:
                current = capture_files(folder)
            except OSError as exc:
                self.status.set('Could not read screenshot folder: '+str(exc))
                self.w.after(2000,watch)
                return
            changes = [p for p,stamp in current.items() if seen.get(p)!=stamp]
            ready = [p for p in changes if stable.get(p)==current[p]]
            stable.clear()
            stable.update((p,current[p]) for p in changes)
            if ready:
                source = sorted(ready)[0]
                stamp = current[source]
                future = self.pool.submit(convert_vice_capture,source,game)
                def finish():
                    if not future.done():
                        self.w.after(150,finish)
                        return
                    seen[source] = stamp
                    try:
                        result = future.result()
                        self.refresh_media()
                        self.status.set(game.name+' · '+' · '.join(result))
                    except Exception as exc:
                        messagebox.showerror('Screenshot of '+game.name,str(exc))
                    self.w.after(350,watch)
                finish()
            elif changes or process.poll() is None:
                self.w.after(700,watch)
        self.w.after(700,watch)

    def select(self,event):
        if not self.files.curselection():
            return
        self.game = self.games[self.files.curselection()[0]]
        self.refresh_media()
        markers = ' '.join(self.game.relative_to(self.root).parts)
        if re.search(r'(?i)\b(?:c128|commodore[ _-]*128)\b',markers):
            self.platform.set('C128')
        elif re.search(r'(?i)\b(?:c64|commodore[ _-]*64)\b',markers):
            self.platform.set('C64')
        self.hash = digest(self.game)
        title = self.game.stem
        self.reason = 'title'
        if generic(key(title)):
            title = self.game.parent.name if self.game.parent != self.root else ''
            self.reason = 'folder'
            if re.match(r'^(prueba|test|juegos|games|sd_)',title,re.I) or generic(key(title)):
                title = ''
        self.query.delete(0,'end'); self.query.insert(0,title)
        self.search()

    def search(self):
        self.version += 1
        self.picture.configure(image='',text='')
        self.hits.delete(0,'end'); self.rows = []
        if not self.game:
            return
        saved = self.db.execute('SELECT title,kind,source FROM choices WHERE hash=?',(self.hash,)).fetchall()
        ranked = []
        query = key(self.query.get())
        for name, rows in self.index.items():
            if not query:
                break
            exact = name == query
            if not exact and (not name or name[0]!=query[0] or abs(len(name)-len(query))>5):
                continue
            score = 1 if exact else SequenceMatcher(None,name,query).ratio()
            if score < .72:
                continue
            for row in rows:
                if self.platform.get()=='C128' and row[1]!='Local':
                    continue
                near = row[1]=='Local' and (self.root/row[2]).parent in (self.game.parent,self.game.parent/'KFFMedia')
                ranked.append((-score,not near,row,'matching '+self.reason if exact else 'similar'))
        for row in saved:
            self.add(row,'saved')
        for _,__,row,why in sorted(ranked)[:40]:
            if row not in saved:
                self.add(row,why)
        if not self.rows:
            self.picture.configure(text='No match. Enter a title or select a local image.')
        elif saved or (len(ranked)==1 and ranked[0][0]==-1):
            self.hits.selection_set(0); self.preview()

    def add(self,row,why):
        self.rows.append(row)
        title,kind,source = row
        self.hits.insert('end',f'{kind} · {source if kind=="Local" else title} · {why}')

    def selected(self):
        if not self.hits.curselection():
            raise ValueError('Select an image.')
        return self.rows[self.hits.curselection()[0]]

    def read(self,row,root):
        return fetch(row[2]) if row[2].startswith('https://') else (root/row[2]).read_bytes()

    def preview(self,event=None):
        row = self.selected()
        self.version += 1
        version,root = self.version,self.root
        self.picture.configure(image='',text='Loading preview…')
        def render(result):
            if version != self.version:
                return
            from PIL import Image,ImageTk
            with Image.open(io.BytesIO(result)) as im:
                im.thumbnail((380,180))
                self.photo = ImageTk.PhotoImage(im.copy())
            self.picture.configure(image=self.photo,text='')
        self.job(lambda:self.read(row,root),render)

    def manual(self):
        if not self.game:
            return
        file = filedialog.askopenfilename(initialdir=self.game.parent,filetypes=[('Images','*.png *.jpg *.jpeg *.tga *.bmp *.webp')])
        if file:
            p = Path(file)
            try:
                source = str(p.relative_to(self.root))
            except ValueError:
                source = str(p)
            self.add((self.query.get() or p.stem,'Local',source),'manual')
            self.hits.selection_clear(0,'end'); self.hits.selection_set('end')
            self.preview()

    def remember(self):
        title,kind,source = self.selected()
        with self.db:
            self.db.execute('INSERT OR REPLACE INTO choices VALUES(?,?,?,?)',(self.hash,kind,title,source))
        self.status.set('Choice saved on this computer.')

    def convert(self):
        from PIL import Image
        row,root = self.selected(),self.root
        def load_image():
            with Image.open(io.BytesIO(self.read(row,root))) as im:
                return im.copy()
        conversion_dialog(self,self.w,self.game,[('',load_image)],row[1])

    def export(self):
        row = self.selected()
        ext = '.png' if row[2].startswith('https://') else Path(row[2]).suffix
        name = self.game.stem + {'Screenshot':'scrs','Title':'title','Cover':'art'}.get(row[1],'') + ext
        dest = filedialog.asksaveasfilename(initialdir=self.game.parent,initialfile=name,defaultextension=ext)
        if dest:
            data = self.read(row,self.root)
            with open(dest,'xb') as f:
                f.write(data)
            self.status.set('Copy saved: '+dest)

if __name__=='__main__':
    window = tk.Tk()
    try:
        import PIL.ImageTk
        App(window)
        window.mainloop()
    except ImportError:
        messagebox.showerror('KFFMedia','Install Pillow with py -m pip install Pillow')
