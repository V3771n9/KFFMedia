"""Convert one VBI/single-SID PSID into a short KFFMedia preview, offline.
Subset of documented NMOS 6502 instructions. Unsupported operations abort
the export. Never execute the tune on the host CPU or on the cartridge.
"""
import argparse
import struct
from pathlib import Path
from sid8b import MAX_FRAMES, make_psid

N,V,D,I,Z,C = 128,64,8,4,2,1


class CPU:
    def __init__(self, load, blob):
        self.mem = bytearray(65536)
        self.mem[load:load+len(blob)] = blob
        self.reg = bytearray(25)
        self.a = self.x = self.y = 0
        self.p = 0x20
        self.sp = 255

    def read(self, addr):
        addr &= 65535
        if 0xd000 <= addr < 0xe000:
            raise ValueError(f'unsupported hardware read ${addr:04X}')
        return self.mem[addr]

    def write(self, addr, value):
        addr &= 65535
        if 0xd400 <= addr < 0xd419:
            self.reg[addr-0xd400] = value
        elif addr < 2 or 0xd000 <= addr < 0xe000 or 0x0314 <= addr < 0x031a:
            raise ValueError(f'unsupported bank, IRQ or hardware access ${addr:04X}')
        else:
            self.mem[addr] = value

    def byte(self):
        value = self.read(self.pc)
        self.pc = (self.pc+1) & 65535
        return value

    def word(self):
        return self.byte() | self.byte()<<8

    def nz(self, v):
        v &= 255
        self.p = (self.p & ~(N|Z)) | (v & 128) | (Z if not v else 0)
        return v

    def flag(self, flag, value):
        self.p = self.p | flag if value else self.p & ~flag

    def push(self, v):
        self.mem[256+self.sp] = v & 255
        self.sp = (self.sp-1) & 255

    def pop(self):
        self.sp = (self.sp+1) & 255
        return self.mem[256+self.sp]

    def address(self, mode):
        if mode == 'imm':
            a = self.pc
            self.byte()
            return a
        if mode in ('abs','abx','aby'):
            return (self.word() + {'abs':0,'abx':self.x,'aby':self.y}[mode]) & 65535
        a = self.byte()
        if mode == 'izx':
            a = (a+self.x) & 255
        if mode in ('izx','izy'):
            ptr = self.read(a) | self.read((a+1)&255)<<8
            return (ptr + (self.y if mode=='izy' else 0)) & 65535
        return (a + {'zp':0,'zpx':self.x,'zpy':self.y}[mode]) & 255

    def compare(self, a, b):
        self.nz(a-b)
        self.flag(C, a>=b)

    def call(self, pc):
        self.pc = pc
        self.sp = 255
        self.push(0xff)
        self.push(0xfe)
        for _ in range(40000):
            op = self.byte()
            group, mode = op>>5, (op>>2)&7
            if op & 3 == 1 and op != 0x89:
                addr = self.address(('izx','zp','imm','abs','izy','zpx','aby','abx')[mode])
                if group==4:
                    self.write(addr,self.a)
                    continue
                val=self.read(addr)
                if group in (3,7):
                    if self.p & D: raise ValueError('unsupported decimal arithmetic')
                    add = val if group==3 else 255-val
                    total = self.a+add+(self.p&1)
                    self.flag(V, ~(self.a^add) & (self.a^total) & 128)
                    self.flag(C, total>255)
                    self.a=self.nz(total)
                elif group==6: self.compare(self.a,val)
                else: self.a=self.nz({0:self.a|val,1:self.a&val,2:self.a^val,5:val}[group])
            elif op in SHIFTS:
                kind, mode = SHIFTS[op]
                addr = None if mode=='acc' else self.address(mode)
                v = self.a if addr is None else self.read(addr)
                carry = self.p&1
                if kind in ('asl','rol'):
                    self.flag(C,v&128)
                    v=(v<<1) | (carry if kind=='rol' else 0)
                elif kind in ('lsr','ror'):
                    self.flag(C,v&1)
                    v=(v>>1) | ((carry<<7) if kind=='ror' else 0)
                else: v += 1 if kind=='inc' else -1
                if addr is None: self.a=self.nz(v)
                else: self.write(addr,self.nz(v))
            elif op in OTHER:
                kind, mode = OTHER[op]
                addr=self.address(mode)
                if kind.startswith('st'): self.write(addr,getattr(self,kind[-1]))
                elif kind.startswith('ld'): setattr(self,kind[-1],self.nz(self.read(addr)))
                elif kind=='bit':
                    val=self.read(addr)
                    self.flag(Z,not (self.a&val))
                    self.p=(self.p&0x3f)|(val&0xc0)
                else: self.compare(getattr(self,kind[-1]),self.read(addr))
            elif op&31==16:
                offset=self.byte()
                if bool(self.p & (N,V,C,Z)[op>>6])==bool(op&32):
                    self.pc=(self.pc + (offset if offset<128 else offset-256))&65535
            elif op==0x20:
                dst=self.word()
                self.push((self.pc-1)>>8);self.push(self.pc-1)
                self.pc=dst
            elif op==0x60:
                self.pc=((self.pop() | self.pop()<<8)+1)&65535
                if self.pc==0xffff and self.sp==255: return
            elif op==0x4c: self.pc=self.word()
            elif op==0x6c:
                a=self.word()
                self.pc=self.read(a) | self.read((a&0xff00)|((a+1)&255))<<8
            elif op in FLAGS:
                mask, state=FLAGS[op];self.flag(mask,state)
            elif op in TRANSFER:
                dest, src=TRANSFER[op]
                v=getattr(self,src)
                setattr(self,dest,v if dest=='sp' else self.nz(v))
            elif op in (0xe8,0xca,0xc8,0x88):
                reg='x' if op in (0xe8,0xca) else 'y'
                setattr(self,reg,self.nz(getattr(self,reg)+(1 if op in (0xe8,0xc8) else -1)))
            elif op in (0x48,0x08): self.push(self.a if op==0x48 else self.p|0x30)
            elif op==0x68: self.a=self.nz(self.pop())
            elif op==0x28: self.p=self.pop()|0x20
            elif op!=0xea: raise ValueError(f'opcode ${op:02x} en ${(self.pc-1)&65535:04x} unsupported')
        raise ValueError('INIT/PLAY exceeded the instruction limit')


SHIFTS={}
for op, name in ((0,'asl'),(0x20,'rol'),(0x40,'lsr'),(0x60,'ror'),(0xc0,'dec'),(0xe0,'inc')):
    for offset,mode in ((6,'zp'),(10,'acc'),(14,'abs'),(22,'zpx'),(30,'abx')):
        if mode!='acc' or op<128: SHIFTS[op+offset]=(name,mode)
OTHER={}
for name, pairs in (
        ('ldx',[(0xa2,'imm'),(0xa6,'zp'),(0xb6,'zpy'),(0xae,'abs'),(0xbe,'aby')]),
        ('ldy',[(0xa0,'imm'),(0xa4,'zp'),(0xb4,'zpx'),(0xac,'abs'),(0xbc,'abx')]),
        ('stx',[(0x86,'zp'),(0x96,'zpy'),(0x8e,'abs')]),
        ('sty',[(0x84,'zp'),(0x94,'zpx'),(0x8c,'abs')]),
        ('cpx',[(0xe0,'imm'),(0xe4,'zp'),(0xec,'abs')]),
        ('cpy',[(0xc0,'imm'),(0xc4,'zp'),(0xcc,'abs')]),('bit',[(0x24,'zp'),(0x2c,'abs')])):
    OTHER.update({op:(name,mode) for op,mode in pairs})
FLAGS={0x18:(C,0),0x38:(C,1),0x58:(I,0),0x78:(I,1),0xb8:(V,0),0xd8:(D,0),0xf8:(D,1)}
TRANSFER={0xaa:('x','a'),0xa8:('y','a'),0x8a:('a','x'),0x98:('a','y'),0xba:('x','sp'),0x9a:('sp','x')}


def render(data, seconds, song=None):
    if len(data)<118 or data[:4]!=b'PSID': raise ValueError('PSID required')
    ver,off,load,init,play,songs,first,speed=struct.unpack_from('>7HI',data,4)
    if ver not in (1,2,3,4) or off!=(118 if ver==1 else 124) or off>=len(data):
        raise ValueError('incompatible header')
    song=first if song is None else song
    flags=0 if ver==1 else int.from_bytes(data[118:120],'big')
    if (not 1<=song<=songs<=256 or speed & (1<<min(31,song-1)) or not play or
            flags&3 or (flags>>2)&3==2 or (ver>=3 and any(data[122:124]))):
        raise ValueError('a PAL/VBI single-chip PSID with an explicit PLAY address is required')
    blob=data[off:]
    if not load:
        load=int.from_bytes(blob[:2],'little');blob=blob[2:]
    init=init or load
    if not blob or load+len(blob)>65536 or not all(load<=a<load+len(blob) for a in (init,play)):
        raise ValueError('INIT/PLAY addresses outside payload')
    count=round(seconds*50)
    if not 1<=count<=MAX_FRAMES: raise ValueError('supported duration: 0.02 to 12.90 seconds')
    cpu=CPU(load,blob)
    cpu.a=song-1
    cpu.call(init)
    frames=bytearray()
    for _ in range(count):
        cpu.call(play)
        frames.extend(cpu.reg)
    return frames


def main():
    p=argparse.ArgumentParser(description='Create a KFFMedia short preview from an existing PSID.')
    p.add_argument('entrada',type=Path);p.add_argument('salida',type=Path)
    p.add_argument('--song',type=int,help='subtune number starting at 1')
    p.add_argument('--seconds',type=float,default=8)
    args=p.parse_args()
    try:
        data=args.entrada.read_bytes()
        frames=render(data,args.seconds,args.song)
        clip=make_psid(frames,args.entrada.stem)
        with args.salida.open('xb') as file: file.write(clip)
    except (ValueError,OSError) as exc: p.exit(1,f'Could not create preview: {exc}\n')
    print(f'{len(frames)//25} frames at 50 Hz; {args.salida}')


if __name__=='__main__':
    main()
