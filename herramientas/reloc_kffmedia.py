#!/usr/bin/env python3
"""Prepare menu SIDs from a local collection. Try native relocation first, then an eight-second preview."""
import argparse
import shutil
import struct
import subprocess
import tempfile
from pathlib import Path

TRAMPOLINE_ADDR = 0x4000
TARGET_PAGE = 0x41          # $4100 (deja $4000-$40FF para el wrapper)
TARGET_START = 0x4100
TARGET_END = 0x8000         # limite exclusivo ($7FFF)
ZP_RANGE = "f0-ff"          # Libre segun ld.crt.cfg ($0002-$001B ocupado por cc65)


def parse_psid(data: bytes) -> dict:
    if len(data) < 0x76 or data[:4] not in (b"PSID", b"RSID"):
        raise ValueError("Invalid PSID/RSID header")
    ver, off, load, init, play, songs, first, speed = struct.unpack_from(">7HI", data, 4)
    if ver not in (1, 2, 3, 4) or off != (0x76 if ver == 1 else 0x7C) or off >= len(data):
        raise ValueError("Unsupported version or offset")
    if not 1 <= first <= songs <= 256:
        raise ValueError("Invalid subtune count")
    flags = struct.unpack_from(">H", data, 0x76)[0] if ver >= 2 else 0
    extra = (data[0x7A] if ver >= 3 else 0, data[0x7B] if ver >= 4 else 0)
    payload = data[off:]
    if load == 0:
        if len(payload) < 3:
            raise ValueError("Missing load address")
        load = int.from_bytes(payload[:2], "little")
        payload = payload[2:]
    end = load + len(payload)
    if not payload or end > 0x10000:
        raise ValueError("Payload outside 64 KiB")
    init = init or load
    return dict(
        magic=data[:4].decode(),
        ver=ver,
        load=load,
        end=end,
        init=init,
        play=play,
        songs=songs,
        first=first,
        speed=speed,
        clock=(flags >> 2) & 3,
        flags=flags,
        extra=extra,
        title=data[0x16:0x36],
        author=data[0x36:0x56],
        released=data[0x56:0x76],
        payload=payload,
    )


def prefilter(s: dict) -> None:
    if s["magic"] != "PSID":
        raise ValueError("RSID needs control of the machine")
    if s["flags"] & 3:
        raise ValueError("Flags MUS/PSID-specific")
    if any(s["extra"]):
        raise ValueError("Additional SID chip required")
    if not s["play"]:
        raise ValueError("PLAY=0 (custom IRQ)")
    if s["speed"] & ((1 << min(s["songs"], 32)) - 1):
        raise ValueError("CIA timing")
    if not (s["load"] <= s["init"] < s["end"] and s["load"] <= s["play"] < s["end"]):
        raise ValueError("INIT/PLAY outside payload")
    if len(s["payload"]) > (TARGET_END - TARGET_START):
        raise ValueError("Payload exceeds window $4100-$7FFF")


def build_trampoline(real_init: int, real_play: int, first_song: int) -> bytes:
    """Genera 256 bytes para $4000-$40FF.
    $4000: INIT (guarda $F0-$FF, llama real_init con A=first_song-1, restaura $F0-$FF)
    $4003: PLAY (guarda $F0-$FF, llama real_play, restaura $F0-$FF)
    No usa ZP adicional ni toca IRQs.
    """
    class Asm:
        def __init__(self, origin):
            self.origin = origin
            self.buf = bytearray()
            self.labels = {}
            self.fix = []

        def L(self, name):
            self.labels[name] = self.origin + len(self.buf)

        def emit(self, *b):
            self.buf.extend(b)

        def ab(self, op, target):
            self.emit(op)
            if isinstance(target, str):
                self.fix.append((len(self.buf), target, False))
                self.emit(0, 0)
            else:
                self.emit(target & 255, target >> 8)

        def br(self, op, target):
            self.emit(op)
            self.fix.append((len(self.buf), target, True))
            self.emit(0)

        def finish(self):
            for i, name, rel in self.fix:
                v = self.labels[name]
                if rel:
                    d = v - (self.origin + i + 1)
                    if not -128 <= d <= 127:
                        raise ValueError(f"Branch out of range: {name}")
                    self.buf[i] = d & 255
                else:
                    self.buf[i:i + 2] = v.to_bytes(2, "little")
            return bytes(self.buf)

    a = Asm(TRAMPOLINE_ADDR)
    # Vectores fijos en $4000 y $4003 para sid_menu.s
    a.ab(0x4C, "do_init")   # $4000
    a.ab(0x4C, "do_play")   # $4003

    a.L("enter")
    a.emit(0xD8, 0xA2, 15)  # CLD; LDX #15
    a.L("save_zp")
    a.ab(0xBD, 0xF0)        # LDA $F0,X
    a.ab(0x9D, "host_zp")   # STA host_zp,X
    a.ab(0xBD, "sid_zp")    # LDA sid_zp,X
    a.ab(0x9D, 0xF0)        # STA $F0,X
    a.emit(0xCA)            # DEX
    a.br(0x10, "save_zp")   # BPL save_zp
    a.emit(0x60)            # RTS

    a.L("leave")
    a.emit(0xD8, 0xA2, 15)  # CLD; LDX #15
    a.L("rest_zp")
    a.ab(0xBD, 0xF0)        # LDA $F0,X
    a.ab(0x9D, "sid_zp")    # STA sid_zp,X
    a.ab(0xBD, "host_zp")   # LDA host_zp,X
    a.ab(0x9D, 0xF0)        # STA $F0,X
    a.emit(0xCA)            # DEX
    a.br(0x10, "rest_zp")   # BPL rest_zp
    a.emit(0x60)            # RTS

    a.L("do_init")
    a.emit(0xA9, 0x00, 0xA2, 24)  # mute SID
    a.L("mute_lp")
    a.ab(0x9D, 0xD400)
    a.emit(0xCA)
    a.br(0x10, "mute_lp")
    a.emit(0xA2, 15)        # limpiar sid_zp (16 bytes)
    a.L("clr_zp")
    a.ab(0x9D, "sid_zp")
    a.emit(0xCA)
    a.br(0x10, "clr_zp")
    a.ab(0x20, "enter")
    a.emit(0xA9, (first_song - 1) & 0xFF)
    a.emit(0xA2, 0x00, 0xA0, 0x00)
    a.ab(0x20, real_init)
    a.ab(0x20, "leave")
    a.emit(0x60)

    a.L("do_play")
    a.ab(0x20, "enter")
    a.ab(0x20, real_play)
    a.ab(0x20, "leave")
    a.emit(0x60)

    a.L("host_zp")
    a.emit(*([0] * 16))
    a.L("sid_zp")
    a.emit(*([0] * 16))

    code = a.finish()
    if len(code) > 256:
        raise ValueError(f"Trampoline exceeds 256 bytes ({len(code)})")
    return code + bytes(256 - len(code))


def build_wrapped_psid(reloc_sid: dict) -> bytes:
    """Arma el PSID final: cabecera v2 + trampoline ($4000) + payload ($4100+)."""
    pad_len = reloc_sid["load"] - TARGET_START
    if pad_len < 0 or reloc_sid["end"] > TARGET_END:
        raise ValueError(
            f"Relocalizado fuera de rango: ${reloc_sid['load']:04X}-${reloc_sid['end']:04X}"
        )
    tramp = build_trampoline(reloc_sid["init"], reloc_sid["play"], reloc_sid["first"])
    body = tramp + bytes(pad_len) + reloc_sid["payload"]

    hdr = bytearray(0x7C)
    hdr[:4] = b"PSID"
    struct.pack_into(
        ">7HI",
        hdr,
        4,
        2,                      # version 2
        0x7C,                   # data offset
        TRAMPOLINE_ADDR,        # load = $4000
        TRAMPOLINE_ADDR,        # init = $4000
        TRAMPOLINE_ADDR + 3,    # play = $4003
        reloc_sid["songs"],
        reloc_sid["first"],
        0,                      # speed VBI
    )
    hdr[0x16:0x36] = reloc_sid["title"]
    hdr[0x36:0x56] = reloc_sid["author"]
    hdr[0x56:0x76] = reloc_sid["released"]
    struct.pack_into(">H", hdr, 0x76, reloc_sid["flags"])
    return bytes(hdr) + body


def run_sidreloc(bin_path: str, src: Path, dst: Path) -> None:
    cmd = [
        bin_path,
        "-p", f"{TARGET_PAGE:02x}",
        "-z", ZP_RANGE,
        str(src),
        str(dst),
    ]
    res = subprocess.run(cmd, capture_output=True, text=True)
    if res.returncode != 0 or not dst.exists():
        err = (res.stderr or res.stdout or "unknown error").strip().splitlines()
        msg = err[-1] if err else f"code {res.returncode}"
        raise RuntimeError(f"sidreloc failed: {msg}")


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("origen", type=Path, help="Source folder with original SID files")
    p.add_argument("destino", type=Path, help="Destination for converted _preview.sid files")
    p.add_argument("--sidreloc", default="sidreloc", help="Path to sidreloc")
    p.add_argument("--no-fallback", action="store_true",
                   help="Disable short preview fallback")
    p.add_argument("--fallback-seconds", type=float, default=8.0,
                   help="Fallback duration in seconds (default 8.0, maximum 12.9)")
    p.add_argument("--separar-8s", "--separate-clips", action="store_true",
                   help="Put short previews in the 8s subfolder")
    args = p.parse_args()

    bin_path = shutil.which(args.sidreloc) or (args.sidreloc if Path(args.sidreloc).exists() else None)
    if not bin_path:
        p.error("Install sidreloc or provide its path using --sidreloc")

    if not args.origen.exists():
        p.error(f"Source folder not found: {args.origen}")

    use_fallback = not args.no_fallback
    fallback_render = fallback_make = None
    if use_fallback:
        from preparar_sid import render as fallback_render
        from sid8b import make_psid as fallback_make

    args.destino.mkdir(parents=True, exist_ok=True)
    destino_8s = args.destino / "8s" if args.separar_8s else args.destino
    if args.separar_8s:
        destino_8s.mkdir(parents=True, exist_ok=True)

    sids = sorted(f for f in args.origen.rglob("*") if f.is_file() and f.suffix.lower() == ".sid")
    ok_nat = ok_8b = fail = skip = 0

    with tempfile.TemporaryDirectory() as tmp:
        tmp_dir = Path(tmp)
        for src in sids:
            out_name = f"{src.stem}_preview.sid"
            out_nat = args.destino / out_name
            out_8s = destino_8s / out_name
            if out_nat.exists() or out_8s.exists():
                skip += 1
                print(f"[SKIP]      {out_name}")
                continue
            raw = src.read_bytes()
            try:
                orig = parse_psid(raw)
                prefilter(orig)
                tmp_reloc = tmp_dir / src.name
                run_sidreloc(bin_path, src, tmp_reloc)
                reloc = parse_psid(tmp_reloc.read_bytes())
                wrapped = build_wrapped_psid(reloc)
                out_nat.write_bytes(wrapped)
                ok_nat += 1
                print(f"[OK-NATIVE] {src.name} -> {out_name} ({len(wrapped)} bytes, {reloc['songs']} tunes)")
            except Exception as exc:
                if use_fallback:
                    try:
                        frames = fallback_render(raw, seconds=args.fallback_seconds)
                        clip = fallback_make(frames, src.stem)
                        out_8s.write_bytes(clip)
                        ok_8b += 1
                        loc = "8s/" if args.separar_8s else ""
                        print(f"[OK-8S]     {src.name} -> {loc}{out_name} ({len(clip)} bytes, {args.fallback_seconds}s, one shot)")
                        continue
                    except Exception as exc2:
                        fail += 1
                        print(f"[FAIL]      {src.name}: native=({exc}) | 8S=({exc2})")
                else:
                    fail += 1
                    print(f"[FAIL]      {src.name}: {exc}")

    print(f"\nSummary: {ok_nat} native,  {ok_8b} previews 8s, {skip} skipped (already present), {fail} incompatible.")


if __name__ == "__main__":
    main()