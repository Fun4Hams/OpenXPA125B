#!/usr/bin/env python3
"""Read the vendor bootloader (0x08000000..0x08003FFF, 16 KB) of an XPA125B
running OpenXPA125B >= 0.2.9, using the read-only CAT command RB.

Live, over the CAT jack (needs pyserial: pip install pyserial):
    python3 tools/dump_bootloader.py --port /dev/tty.usbserial-XXXX -o boot.bin

From a captured terminal log that contains the RB replies (any order,
duplicates allowed, other text ignored):
    python3 tools/dump_bootloader.py --from-log capture.txt -o boot.bin

To capture by hand, send RB0000; RB0020; ... RB3FE0; (512 commands).
"""
import argparse
import re
import sys

BOOT_SIZE = 0x4000
CHUNK = 32
RE_RB = re.compile(r"RB([0-9A-Fa-f]{4}),([0-9A-Fa-f]{64}),([0-9A-Fa-f]{4});")


def parse(text, chunks):
    bad = 0
    for m in RE_RB.finditer(text):
        off = int(m.group(1), 16)
        data = bytes.fromhex(m.group(2))
        if (sum(data) & 0xFFFF) != int(m.group(3), 16) or off % CHUNK or off >= BOOT_SIZE:
            bad += 1
            continue
        chunks[off] = data
    return bad


def read_live(port, baud, chunks, retries=3):
    import serial  # pyserial
    with serial.Serial(port, baud, timeout=0.5) as s:
        s.reset_input_buffer()
        s.write(b"ID;")
        ident = s.read_until(b";").decode(errors="replace")
        if not ident.startswith("IDOpenXPA125B"):
            sys.exit("no OpenXPA125B on %s (got %r)" % (port, ident))
        for off in range(0, BOOT_SIZE, CHUNK):
            for attempt in range(retries):
                s.write(("RB%04X;" % off).encode())
                reply = s.read_until(b";").decode(errors="replace")
                if reply.startswith("E3"):
                    sys.exit("amplifier is keyed or tuning (E3), release PTT and retry")
                if reply.startswith("?"):
                    sys.exit("firmware does not know RB (needs OpenXPA125B >= 0.2.9)")
                tmp = {}
                if parse(reply, tmp) == 0 and off in tmp:
                    chunks[off] = tmp[off]
                    break
            else:
                sys.exit("no valid reply for offset 0x%04X" % off)
            if off % 0x400 == 0:
                print("0x%04X / 0x%04X" % (off, BOOT_SIZE), file=sys.stderr)


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    src = ap.add_mutually_exclusive_group(required=True)
    src.add_argument("--port", help="serial port of the CAT jack")
    src.add_argument("--from-log", metavar="FILE", help="parse a captured log instead")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("-o", "--output", default="boot.bin")
    a = ap.parse_args()

    chunks = {}
    if a.port:
        read_live(a.port, a.baud, chunks)
    else:
        with open(a.from_log, "r", errors="replace") as f:
            bad = parse(f.read(), chunks)
        if bad:
            print("%d replies with a wrong checksum were skipped" % bad, file=sys.stderr)

    missing = [o for o in range(0, BOOT_SIZE, CHUNK) if o not in chunks]
    if missing:
        sys.exit("%d of %d chunks missing, first at 0x%04X" %
                 (len(missing), BOOT_SIZE // CHUNK, missing[0]))
    img = b"".join(chunks[o] for o in range(0, BOOT_SIZE, CHUNK))
    with open(a.output, "wb") as f:
        f.write(img)
    sp = int.from_bytes(img[0:4], "little")
    rv = int.from_bytes(img[4:8], "little")
    print("wrote %s: %d bytes, initial SP 0x%08X, reset vector 0x%08X" %
          (a.output, len(img), sp, rv))


if __name__ == "__main__":
    main()
