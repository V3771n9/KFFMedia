"""Exercise the linked launcher opcodes against simulated VIC, RAM and KFF I/O."""
import sys
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'herramientas'))
from py65.devices.mpu6502 import MPU
rom=next((ROOT/'launcher/build').glob('*.bin'))
symbols={name.lstrip('.'):int(addr,16) for _,addr,name in
         (ln.split() for ln in Path(str(rom)+'.lbl').read_text().splitlines())}
class Bus(list):
    def __getitem__(self,addr):
        if addr==0xde00: return next(self.data)
        return super().__getitem__(addr)
    def __setitem__(self,addr,val):
        if isinstance(addr,int):
            assert not 0x4000<=addr<=0xbfff and not 0xd400<=addr<0xd420
        super().__setitem__(addr,val)

class Machine:
    def __init__(self):
        self.mem=Bus(bytearray(65536));self.mem[0x8000:0xc000]=rom.read_bytes()
        self.cpu=MPU(memory=self.mem)
    @property
    def a(self): return self.cpu.a
    def run(self,name,irq=False):
        self.cpu.sp=255
        self.cpu.stPushWord(0x01ff)
        self.cpu.pc=symbols[name]
        next_irq=self.cpu.processorCycles+16000
        for _ in range(160000):
            if irq and self.cpu.processorCycles>=next_irq:
                self.cpu.irq();next_irq+=16000
            self.cpu.step()
            if self.cpu.pc==0x0200: return
        raise AssertionError('routine failed to return: '+name)
m=Machine();m.mem[0xdd00]=3
for reg,val in ((0xd011,27),(0xd016,8),(0xd018,23),(0xd021,6)): m.mem[reg]=val
colors=bytes(range(16))*64;m.mem[0xd800:0xdc00]=colors
m.run('_vic_toggle');m.run('vic_request');assert m.a==7
m.run('vic_request');assert not m.a
for kind in (1,2):
    bitmap=bytes(range(256))*32
    matrix=b'Q'*1024;color=b'\x0e'*1024
    m.mem.data=iter(bytes([kind,9])+(bitmap if kind==1 else b'')+matrix+color)
    m.run('_vic_draw');assert next(m.mem.data,None) is None
    if kind==1: assert m.mem[0x2000:0x4000]==list(bitmap)
    assert m.mem[0xc00:0x1000]==list(matrix) and m.mem[0xd800:0xdc00]==list(color)
    assert m.mem[0xd018]==(0x38 if kind==1 else 0x36)
    m.run('_vic_hide')
    assert m.mem[0xd800:0xdc00]==list(colors)
    assert [m.mem[a] for a in (0xd011,0xd016,0xd018,0xd021)]==[27,8,23,6]
    m.mem[0xa2]+=4;m.run('vic_request');assert m.a==7
m.run('_vic_toggle');m.run('vic_mark');m.mem[0xa2]+=12;m.run('vic_request');assert not m.a
print('OK: real ROM, bitmap and text fallback transfers, color and register restore, sticky view, toggle off')

# An installed periodic SID routine counts its calls in a separate test byte.
# Snapshot its payload and allow no KFF or VIC writes into the music area.
m.mem[0x4003:0x4008]=bytes([0xee,0x00,0x16,0x60,0xea])
m.mem[symbols['_sid_state']]=1
m.mem[0xfffe:0x10000]=symbols['sid_irq'].to_bytes(2,'little')
m.mem[0xea31:0xea34]=bytes([0xe6,0xa2,0x40])  # KERNAL jiffy + RTI
m.cpu.p &= ~m.cpu.INTERRUPT
before=m.mem[0x4000:0x8000]
for kind in (1,2,1):
    m.mem.data=iter(bytes([kind,6])+(bitmap if kind==1 else b'')+matrix+color)
    m.run('_vic_draw',irq=True)
assert m.mem[0x1600]>3 and m.mem[0x4000:0x8000]==before
m.run('_vic_hide')
assert m.mem[0xd800:0xdc00]==list(colors)
print('OK: repeated bitmap / fallback transitions while linked SID IRQ kept ticking')

class KeyBus(Bus):
    ctrl = False
    cursors = 0
    def __getitem__(self, addr):
        if addr == 0xdc01:
            row = list.__getitem__(self,0xdc00)
            if row == 0x7f: return 0xfb if self.ctrl else 0xff
            if row == 0xfe: return 0xff ^ self.cursors
        return super().__getitem__(addr)

keys=Machine()
keys.mem=KeyBus(keys.mem)
keys.cpu.memory=keys.mem
for ctrl,mask,expected in [(False,4,0),(True,4,9),(True,4,1),(False,4,1),
                           (False,0,0),(True,128,10),(True,128,1),(True,0,0)]:
    keys.mem.ctrl=ctrl
    keys.mem.cursors=mask
    keys.mem[0x28d]=4 if ctrl else 0
    keys.mem[0xdc00]=0x55
    keys.mem[0xdc02]=0xa5
    keys.mem[0xdc03]=0x5a
    keys.run('_gallery_keys')
    assert keys.a==expected,(ctrl,mask,expected,keys.a)
    assert [keys.mem[i] for i in (0xdc00,0xdc02,0xdc03)]==[0x55,0xa5,0x5a]
print('OK: lower cursor keys, CTRL latch, release order and CIA restoration')
