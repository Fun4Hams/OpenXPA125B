#!/usr/bin/env python3
"""
xgf_tool.py - pack / unpack Xiegu XPA125B firmware update files (.xgf)

Format of the vendor update files:
  * The .xgf is the raw application image encrypted with AES-256 in ECB mode.
  * No header, no IV, no checksum, no trailer: len(.xgf) == len(.bin).
  * The plain image length is a multiple of 16; the vendor image ends with
    0xFF fill, so when packing we pad to 16 bytes with 0xFF (erased flash).
  * The plain image is linked for 0x08004000 (the vendor bootloader lives
    in 0x08000000..0x08003FFF and is NOT part of the update file).

The key is not embedded here. Supply it with --key (file with the 32 raw
bytes, or 64 hex chars), or extract it from a RAM dump taken during an
update with the 'findkey' command.

Commands:
  decrypt  IN.xgf OUT.bin           decrypt an update file
  encrypt  IN.bin OUT.xgf           encrypt a raw image (sanity-checks it)
  verify   IN.bin IN.xgf            check that IN.bin encrypts to IN.xgf
  info     IN.bin|IN.xgf            show vector table / version info
  findkey  RAMDUMP.bin IN.xgf IN.bin   search a RAM dump for the key
"""
import argparse
import os
import re
import struct
import sys

BLOCK = 16
APP_BASE = 0x08004000          # link address of the application image
FLASH_END = 0x08080000         # generous upper bound (STM32F103 HD: 512 KiB)
SRAM_BASE = 0x20000000
STOCK_SP_MAX = 0x20008428      # highest initial SP the vendor bootloader accepts
SRAM_END = 0x20010000          # 64 KiB SRAM
PAD_BYTE = 0xFF

HERE = os.path.dirname(os.path.abspath(__file__))
DEFAULT_KEY = os.path.join(HERE, "..", "keys", "AES-256.key")


# --------------------------------------------------------------------------
# AES backend: 'cryptography' preferred, pycryptodome as fallback
# --------------------------------------------------------------------------
def _aes_ecb(key: bytes, data: bytes, encrypt: bool) -> bytes:
    try:
        from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes
        c = Cipher(algorithms.AES(key), modes.ECB())
        op = c.encryptor() if encrypt else c.decryptor()
        return op.update(data) + op.finalize()
    except ImportError:
        pass
    try:
        from Crypto.Cipher import AES
    except ImportError:
        sys.exit("error: need 'cryptography' or 'pycryptodome' "
                 "(pip install cryptography)")
    c = AES.new(key, AES.MODE_ECB)
    return c.encrypt(data) if encrypt else c.decrypt(data)


def load_key(path: str) -> bytes:
    if not os.path.isfile(path):
        sys.exit(f"error: key file not found: {path}\n"
                 "       use --key PATH, or run 'findkey' on a RAM dump")
    raw = open(path, "rb").read()
    if len(raw) == 32:
        return raw
    txt = raw.strip()
    if len(txt) == 32:                      # ASCII key with trailing newline
        return txt
    if re.fullmatch(rb"[0-9a-fA-F\s]+", txt):
        h = bytes.fromhex(re.sub(rb"\s", b"", txt).decode())
        if len(h) == 32:
            return h
    sys.exit(f"error: {path} does not contain a 32-byte AES-256 key")


def read(path):
    with open(path, "rb") as f:
        return f.read()


def write(path, data, force):
    if os.path.exists(path) and not force:
        sys.exit(f"error: {path} exists (use --force to overwrite)")
    with open(path, "wb") as f:
        f.write(data)


# --------------------------------------------------------------------------
# Image sanity checks (protect against flashing garbage / a wrong file)
# --------------------------------------------------------------------------
def check_image(img: bytes):
    """Return a list of problems with a plain application image."""
    problems = []
    if len(img) < 0x130 + 8:
        return ["image too small"]
    sp, reset = struct.unpack_from("<II", img, 0)
    end = APP_BASE + len(img)
    if not (SRAM_BASE < sp <= SRAM_END) or sp & 3:
        problems.append(f"initial SP 0x{sp:08X} is not inside SRAM")
    elif sp > STOCK_SP_MAX:
        problems.append(f"initial SP 0x{sp:08X} is above 0x{STOCK_SP_MAX:08X}; the vendor "
                        f"bootloader rejects it (stock uses 0x20008428)")
    if not (reset & 1):
        problems.append(f"reset vector 0x{reset:08X} has no Thumb bit")
    if not (APP_BASE <= (reset & ~1) < end):
        problems.append(f"reset vector 0x{reset:08X} is outside the image "
                        f"(0x{APP_BASE:08X}..0x{end:08X}); is it linked "
                        f"for 0x{APP_BASE:08X}?")
    for i in range(2, 16):                 # core exception handlers
        v = struct.unpack_from("<I", img, i * 4)[0]
        if v and not (APP_BASE <= (v & ~1) < end):
            problems.append(f"vector {i} 0x{v:08X} points outside the image")
    if APP_BASE + len(img) > FLASH_END:
        problems.append("image larger than flash")
    return problems


def pad(img: bytes) -> bytes:
    r = len(img) % BLOCK
    return img + bytes([PAD_BYTE]) * ((BLOCK - r) % BLOCK)


def encrypt_image(key, img):
    return _aes_ecb(key, pad(img), True)


def decrypt_image(key, xgf):
    if len(xgf) % BLOCK:
        sys.exit("error: .xgf length is not a multiple of 16")
    return _aes_ecb(key, xgf, False)


# --------------------------------------------------------------------------
# Commands
# --------------------------------------------------------------------------
def cmd_decrypt(a):
    img = decrypt_image(load_key(a.key), read(a.input))
    p = check_image(img)
    if p:
        print("warning: decrypted image does not look valid "
              "(wrong key?):\n  " + "\n  ".join(p), file=sys.stderr)
    write(a.output, img, a.force)
    print(f"decrypted {len(img)} bytes -> {a.output}")


def cmd_encrypt(a):
    img = read(a.input)
    p = check_image(img)
    if p:
        msg = "image sanity check failed:\n  " + "\n  ".join(p)
        if not a.no_check:
            sys.exit("error: " + msg + "\n(use --no-check to override)")
        print("warning: " + msg, file=sys.stderr)
    key = load_key(a.key)
    xgf = encrypt_image(key, img)
    if decrypt_image(key, xgf)[:len(img)] != img:   # paranoia
        sys.exit("error: round-trip check failed")
    write(a.output, xgf, a.force)
    print(f"encrypted {len(img)} bytes (+{len(xgf) - len(img)} pad) "
          f"-> {a.output}")


def cmd_verify(a):
    key = load_key(a.key)
    img, xgf = read(a.bin), read(a.xgf)
    ok = encrypt_image(key, img) == xgf
    print("OK: identical" if ok else "MISMATCH")
    return 0 if ok else 1


def cmd_info(a):
    data = read(a.input)
    sp = struct.unpack_from("<I", data, 0)[0]
    if not (SRAM_BASE < sp <= SRAM_END):        # probably encrypted
        data = decrypt_image(load_key(a.key), data)
        print("(input is encrypted, showing decrypted contents)")
    sp, reset = struct.unpack_from("<II", data, 0)
    print(f"size        : {len(data)} bytes (0x{len(data):X})")
    print(f"load address: 0x{APP_BASE:08X}..0x{APP_BASE + len(data) - 1:08X}")
    print(f"initial SP  : 0x{sp:08X}")
    print(f"reset vector: 0x{reset:08X}")
    m = re.search(rb"V\d+\.\d+\.\d+", data)
    if m:
        print(f"version     : {m.group().decode()} (offset 0x{m.start():X})")
    p = check_image(data)
    print("sanity      : " + ("OK" if not p else "; ".join(p)))


def cmd_findkey(a):
    ram, xgf, img = read(a.ramdump), read(a.xgf), read(a.bin)
    found = 0
    for off in range(len(ram) - 31):
        k = ram[off:off + 32]
        if len(set(k)) < 8:
            continue
        if _aes_ecb(k, xgf[:BLOCK], False) == img[:BLOCK]:
            print(f"key at RAM offset 0x{off:X}: {k.hex()}  {k!r}")
            if a.output:
                write(a.output, k, a.force)
                print(f"written to {a.output}")
            found += 1
            break
    if not found:
        print("no key found")
        return 1
    return 0


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--key", default=DEFAULT_KEY,
                    help="AES-256 key file (32 raw bytes or 64 hex chars), "
                         "default: ../keys/AES-256.key")
    ap.add_argument("--force", action="store_true", help="overwrite outputs")
    sub = ap.add_subparsers(dest="cmd", required=True)

    s = sub.add_parser("decrypt"); s.add_argument("input"); s.add_argument("output")
    s.set_defaults(fn=cmd_decrypt)
    s = sub.add_parser("encrypt"); s.add_argument("input"); s.add_argument("output")
    s.add_argument("--no-check", action="store_true",
                   help="encrypt even if the image fails the sanity checks")
    s.set_defaults(fn=cmd_encrypt)
    s = sub.add_parser("verify"); s.add_argument("bin"); s.add_argument("xgf")
    s.set_defaults(fn=cmd_verify)
    s = sub.add_parser("info"); s.add_argument("input"); s.set_defaults(fn=cmd_info)
    s = sub.add_parser("findkey"); s.add_argument("ramdump"); s.add_argument("xgf")
    s.add_argument("bin"); s.add_argument("-o", "--output", help="write key file")
    s.set_defaults(fn=cmd_findkey)

    a = ap.parse_args()
    sys.exit(a.fn(a) or 0)


if __name__ == "__main__":
    main()
