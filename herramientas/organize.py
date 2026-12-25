# Python 3.9+ / Windows. No requiere paquetes adicionales.
import argparse
import csv
import hashlib
import os
import shutil
import sys
import tempfile
from collections import Counter, defaultdict
from datetime import datetime
from pathlib import Path, PureWindowsPath as Win
from uuid import uuid4

EXT = {'.prg', '.p00', '.crt', '.rom', '.d64', '.d71', '.d81', '.t64'}
TIPOS = {'loadingscreens': '_lscr', 'screenshots': '_scrs', 'thumbnails': '_art'}
ALIAS = {'demon attack': 'demon attack (j1)', 'knight rider': 'knight rider (j1)'}

def archivos(raiz):
    def fallo(error):
        raise error
    for carpeta, subcarpetas, archivos_en_carpeta in os.walk(raiz, onerror=fallo):
        subcarpetas[:] = [s for s in subcarpetas if s.casefold() != 'kffmedia']
        for nombre in archivos_en_carpeta:
            yield Win(*(Path(carpeta, nombre).relative_to(raiz).parts))

def catalogo(origen, sd):
    juegos = defaultdict(list)
    for g in sorted(archivos(sd)):
        if g.suffix.lower() in EXT:
            juegos[g.stem.casefold()].append(g)
    medios = []
    for m in sorted(archivos(origen)):
        categoria = next((parte.casefold() for parte in m.parts[:-1] if parte.casefold() in TIPOS), None)
        if categoria is None or m.suffix.lower() not in {'.kla', '.vdc'}:
            continue
        suf = TIPOS[categoria]
        titulo = m.stem
        if titulo.casefold().endswith(suf):
            titulo = titulo[:-len(suf)]
        if suf=='_art' and titulo.casefold().endswith('-slideshow'):
            titulo=titulo[:-10]; suf='_art_02'
        medios.append((m,titulo,suf))
    return juegos, medios

def candidatas(titulo,juegos):
    k=titulo.casefold()
    return juegos.get(k) or juegos.get(ALIAS.get(k,''),[])

def es_crt_az(g):
    return len(g.parts)==2 and len(g.parts[0])==1 and g.parts[0].lower() in 'abcdefghijklmnopqrstuvwxyz' and g.suffix.lower()=='.crt'

def prioridad(g):
    if es_crt_az(g): return 0
    if g.parent==Win('PRGs/Uncrunched') and g.suffix.lower()=='.prg': return 1
    return 2

def seleccionar(opciones,modo):
    if modo=='all': return opciones
    if modo=='crt': return [g for g in opciones if es_crt_az(g)]
    if modo=='prg': return [g for g in opciones if g.suffix.lower()=='.prg']
    if not opciones: return []
    mejor=min(map(prioridad,opciones)); empatadas=[g for g in opciones if prioridad(g)==mejor]
    return empatadas if len({(g.parent,g.stem.casefold()) for g in empatadas})==1 else []

def planear(juegos,medios,modo,manual):
    plan=[]; propietarios=defaultdict(set)
    for src,t,suf in medios:
        opts=candidatas(t,juegos)
        elegidos=manual.get(t.casefold(),seleccionar(opts,modo))
        destinos=defaultdict(list)
        for g in elegidos:
            dest=g.parent/'KFFMedia'/(g.stem+suf+src.suffix.lower())
            destinos[dest].append(g); propietarios[dest].add(src)
        motivo='' if destinos else ('NO MATCH' if not opts else 'NO SELECTION')
        plan.append([src,t,destinos,motivo])
    for fila in plan:
        if any(len(propietarios[d])>1 for d in fila[2]): fila[3]='MULTIPLE SOURCES'
    return plan

def local(raiz,rel):
    return raiz.joinpath(*rel.parts)

def firma(p):
    with p.open('rb') as f:
        h=hashlib.sha256()
        for bloque in iter(lambda:f.read(1024*1024),b''): h.update(bloque)
        return h.digest()

def igual(p,h):
    return p.is_file() and firma(p)==h

def publicar(origen,dest,h):
    # Archivo temporal en la misma carpeta. Publicación exclusiva en FAT/NTFS.
    if dest.exists():
        if not igual(dest,h): raise ValueError(f'Different destination: {dest}')
        return
    dest.parent.mkdir(parents=True,exist_ok=True)
    fd,temp=tempfile.mkstemp(prefix='.kff-',suffix='.tmp',dir=dest.parent); temp=Path(temp)
    try:
        with os.fdopen(fd,'wb') as out, origen.open('rb') as inp:
            shutil.copyfileobj(inp,out); out.flush(); os.fsync(out.fileno())
        if firma(temp)!=h: raise ValueError(f'Verification failed for {dest}')
        try:
            if os.name=='nt': os.rename(temp,dest)
            else: os.link(temp,dest)
        except FileExistsError:
            if not igual(dest,h): raise ValueError(f'Different destination: {dest}')
    finally:
        temp.unlink(missing_ok=True)

def procesar(fila,oroot,droot,accion):
    rel,_,grupos,motivo=fila
    if motivo: return motivo,''
    src=local(oroot,rel)
    if not src.is_file(): return 'MISSING SOURCE','Source path unavailable'
    for _,juegos in grupos.items():
        if not any(local(droot,g).is_file() for g in juegos):
            return 'MISSING GAME',str(juegos[0])
    destinos=[local(droot,d) for d in grupos]
    h=None
    for d in destinos:
        if d.exists():
            if h is None: h=firma(src)
            if not igual(d,h): return 'CONFLICT',str(d)
    if accion=='preview': return 'READY',''
    if h is None: h=firma(src)
    for d in destinos: publicar(src,d,h)
    if not all(igual(d,h) for d in destinos): raise ValueError('Incomplete or changed destination')
    return 'COPIED', ''

def ejecutar(plan,oroot,droot,accion,carpeta):
    carpeta.mkdir(parents=True,exist_ok=True)
    informe=carpeta/(datetime.now().strftime('%Y%m%d_%H%M%S_')+accion+'_'+uuid4().hex[:6]+'.csv')
    cuenta=Counter()
    with informe.open('x',encoding='utf-8-sig',newline='') as out:
        w=csv.writer(out,delimiter=';')
        w.writerow(['status','source','game','destination','detail'])
        for i,fila in enumerate(plan,1):
            try: estado,nota=procesar(fila,oroot,droot,accion)
            except (OSError,ValueError) as e: estado,nota='ERROR',str(e)
            cuenta[estado]+=1
            for d,gs in fila[2].items():
                w.writerow([estado,local(oroot,fila[0]),' | '.join(str(local(droot,g)) for g in gs),local(droot,d),nota])
            if not fila[2]: w.writerow([estado,local(oroot,fila[0]),'','',nota])
            if i%250==0:
                out.flush();print(f'\r{i}/{len(plan)}',end='',flush=True)
    print('\n',', '.join(f'{n} {s}' for s,n in cuenta.items()),'\nReport:',informe)
    return cuenta

def main():
    parser = argparse.ArgumentParser(description='Match converted artwork to the games on a microSD card.')
    parser.add_argument('source', type=Path, help='Artwork tree containing Screenshots, LoadingScreens or Thumbnails')
    parser.add_argument('card', type=Path, help='Card root or game collection folder')
    parser.add_argument('--mode', choices=['preferred','all','crt','prg'], default='preferred')
    parser.add_argument('--copy', action='store_true', help='Copy matched files after scanning')
    parser.add_argument('--reports', type=Path, default=Path('reports'))
    args = parser.parse_args()
    source, card = args.source.resolve(), args.card.resolve()
    if source == card or not source.is_dir() or not card.is_dir():
        parser.error('Choose two different, existing directories.')
    games, artwork = catalogo(source, card)
    plan = planear(games, artwork, args.mode, {})
    counts = ejecutar(plan, source, card, 'copy' if args.copy else 'preview', args.reports)
    return int(bool(counts['ERROR'] or counts['CONFLICT']))

if __name__ == '__main__':
    sys.exit(main())
