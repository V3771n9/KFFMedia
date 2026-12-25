"""Verify the local linker output and the UPD before copying it to salida."""
import argparse
import hashlib
import re
from pathlib import Path

POC7_SHA = '425dc738f6d2d67027cb099a73f1133130cba99199dfb1d1b1bfa4273c46f803'


BASE_SOURCES = {
    'firmware/loader.c': 'a18cacac8fc65e130a2ee3706c26748b1ef0ba1801265565dba2eea659ea47c5',
    'firmware/menu_sd.c': '3797d00ec5c1a1d095344a5be151e89b561a29dfc4bd09151bbfd6fcb7a230b7',
    'firmware/stm32h7b0xx/c64_interface.c': '28d71c2c5e5aa099a76157d98d68dd30d2050351a0d4f56293f98c7ac0164f4e',
    'firmware/cartridges/kff.c': '7c01645bec44820b54fbb9b3775c8103d11f4777c8a0c9c435edc4c56863e22f',
    'firmware/stm32h7b0xx/STM32H7B0VBTx_FLASH.ld': 'a97ba9e9cd2cfe9a9911d28049e9bc21e8c832fc9e480c16d71aef204596850e',
    'launcher/crt0.crt.s': 'c08b25a40883e2a6981a992b9733deabfbe61d96f70033a3d3944cfe890dc483',
    'launcher/eapi-kung_fu_flash.s': 'b09915bf857db7b34c4482d5ff95fb611bc609feadc7f8f4a77e3d0e17e66223',
}

def check_sources():
    root=Path(__file__).resolve().parents[1]
    for name, expected in BASE_SOURCES.items():
        data=(root/name).read_bytes().replace(b"\r\n", b"\n")
        if hashlib.sha256(data).hexdigest()!=expected: raise ValueError("fuente critica distinta de POC7: "+name)


def verify(rom, upd, map_text, base=None):
    def require(ok, message):
        if not ok: raise ValueError(message)
    require(len(rom)==16384 and len(upd)==131072, 'tamano de launcher o UPD')
    require(upd[0x1c000:]==rom and upd[0x18000:0x1c000]==b'\xff'*0x4000, 'limites de las regiones del UPD')
    decoded=''.join(chr(b&127 if b&128 else b+32 if 65<=b<=90 else b) for b in rom[:16])
    require(decoded=='Kung Fu Flash v2','firma del actualizador')
    seg={name:(int(lo,16),int(hi,16)) for name,lo,hi in re.findall(
        r'^(\w+)\s+([0-9A-Fa-f]{6})\s+([0-9A-Fa-f]{6})\s+[0-9A-Fa-f]{6}\s+',map_text,re.M)}
    for name,lo,hi in [('LOWCODE',0x8000,0x80ff),('CODE',0x8100,0xb7ff),('RODATA',0x8100,0xb7ff),
                       ('EAPI',0xf800,0xfaff),('ULTIMAX',0xfb00,0xfbff),
                       ('MENUEXT',0xbc00,0xbff9),('VECTORS',0xfffa,0xffff)]:
        require(name in seg and lo<=seg[name][0]<=seg[name][1]<=hi,'mapa de '+name)
    require(seg['EAPI']==(0xf800,0xfa51) and seg['ULTIMAX'][0]==0xfb00,'posicion EAPI/reset')
    vec=[int.from_bytes(rom[i:i+2],'little') for i in (0x3ffa,0x3ffc,0x3ffe)]
    require(vec[1]==0xfb00 and vec[0]==vec[2] and 0xfb00<vec[0]<=seg['ULTIMAX'][1],'vectores 6502')
    require(rom[0x3b00:0x3b05]==bytes.fromhex('78 a2 ff 9a d8'),'entrada reset 6502')
    require(rom[0x3c00:0x3c10]!=b'\xff'*16,'extension de menu ausente')
    if base is not None:
        require(hashlib.sha256(base).hexdigest()==POC7_SHA,'la referencia no es la POC7 probada')
        require(base[0x1f800:0x1fc00]==upd[0x1f800:0x1fc00] and base[-6:]==upd[-6:],
                'EAPI, arranque o vectores cambiaron respecto a POC7')
    return hashlib.sha256(upd).hexdigest()


if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('rom',type=Path);p.add_argument('upd',type=Path);p.add_argument('map',type=Path)
    p.add_argument('--poc7',type=Path);a=p.parse_args()
    try:
        check_sources()
        print('UPD validado, SHA256',verify(a.rom.read_bytes(),a.upd.read_bytes(),a.map.read_text(),
                                              a.poc7.read_bytes() if a.poc7 else None))
    except (OSError,ValueError) as exc: p.exit(1,'ERROR: '+str(exc)+'\n')
