# tools

Requires Python 3. `xgf_tool.py` also needs `cryptography` (`pip install cryptography`;
pycryptodome works too).

## xgf_tool.py: update file packer

### .xgf format

| Item | Value |
|---|---|
| Cipher | AES-256, ECB mode |
| IV | none |
| Header / trailer / checksum | none, the `.xgf` is exactly as long as the plain image |
| Padding | to a multiple of 16 bytes with `0xFF` |
| Key | not included, see the top-level README |
| Plain image | application only, linked for **0x08004000** (the bootloader occupies 0x08000000–0x08003FFF) |

### Usage

```
python3 tools/xgf_tool.py encrypt firmware.bin firmware.xgf     # sanity-checks the image first
python3 tools/xgf_tool.py decrypt some.xgf some.bin
python3 tools/xgf_tool.py verify  firmware.bin firmware.xgf
python3 tools/xgf_tool.py info    firmware.xgf
python3 tools/xgf_tool.py findkey ramdump.bin official.xgf official.bin -o keys/AES-256.key
```

The key is read from `keys/AES-256.key` by default (`--key PATH` to override).
`encrypt` refuses images whose initial SP is not in SRAM (or is above what the bootloader
accepts) or whose vectors point outside 0x08004000 + size, so a wrongly linked build cannot be
packed by accident (`--no-check` overrides).

## gen_temp_table.py: temperature tables

Generates `firmware/src/temp_table.c` from the sensor models described in the script and in
`docs/hardware-map.md` §4.6:

```
python3 tools/gen_temp_table.py > firmware/src/temp_table.c
```

## dump_bootloader.py: read the vendor bootloader

Reads the 16 KB vendor bootloader (0x08000000..0x08003FFF) through the read-only CAT command
`RB` (OpenXPA125B 0.2.9 or later) into `boot.bin`, for analysis. Nothing is written to the
amplifier's flash. Needs `pyserial` for the live mode.

```
python3 tools/dump_bootloader.py --port /dev/tty.usbserial-XXXX -o boot.bin
python3 tools/dump_bootloader.py --from-log capture.txt -o boot.bin   # from a terminal log
```

`boot.bin` is vendor code: keep it to yourself, do not commit or publish it.
