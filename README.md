# OpenXPA125B

Open source replacement firmware for the **Xiegu XPA125B** HF/6 m power amplifier, with a
CAT interface on the rear 3.5 mm jack.

> **Status: 0.3.3, experimental, not yet tested on hardware.** Read the disclaimer below before
> you flash anything.

It keeps the stock behaviour (display, front keys, band filter switching in AUTO or MANUAL mode,
TX sequencing, automatic tuner with per-band memory, measurement, protection, ALC and fan) and adds
a CAT slave interface to:

* switch the amplifier (PA) on and off, and power the unit down
* control the ATU (on/off, start a tune, read the result)
* read, set and store the ATU relays of each band by hand, for when the tuner misses the best match
* choose AUTO (band voltage from the radio) or MANUAL band selection, and set the band
* read ALC level, input/output SWR, input/output power, temperature, current and voltage
* read the fault flags: high SWR, high reverse power, high power, over current, over driving,
  ALC out of control, low efficiency, over temperature
* key the amplifier over CAT
* switch the LCD backlight on and off (stored in the EEPROM)
* read the fan PWM output and the fan speed from the tachometer
* start a firmware update (vendor XMODEM) over CAT, without touching the keys

The protocol is described in [`firmware/docs/cat-protocol.md`](firmware/docs/cat-protocol.md).

![Screen](firmware/docs/screen-emulated.png)

## Repository layout

| Path | Contents |
|---|---|
| `firmware/` | PlatformIO project (VS Code), STM32CubeF1 HAL, see [`firmware/README.md`](firmware/README.md) |
| `tools/xgf_tool.py` | packs a firmware image into an `.xgf` update file and back |
| `tools/gen_temp_table.py` | generates the temperature conversion tables |
| `keys/` | where you put the update-file key (not included, see below) |
| `docs/hardware-map.md` | pin map, peripherals, measurement and control logic of the XPA125B |

## Quick start

1. Install [VS Code](https://code.visualstudio.com/) and the PlatformIO IDE extension.
2. Get the update-file key from your own amplifier (next section) and save it as
   `keys/AES-256.key`.
3. Open the `firmware/` folder in VS Code and run **PlatformIO: Build**.
4. Send `firmware/.pio/build/xpa125b/OpenXPA125B.xgf` to the amplifier with the vendor's normal
   XMODEM update procedure.

Without the key the build still produces `firmware.bin` and `firmware.elf`, which you can flash
over SWD (see [`firmware/README.md`](firmware/README.md)); only the `.xgf` step is skipped.

## The update-file key

Vendor update files (`.xgf`) are encrypted with AES-256. **The key is not part of this
repository**, and neither is any vendor firmware. You have to extract the key from your own
unit:

1. Follow the method documented for other Xiegu radios in
   [OpenHamradioFirmware/G90Tools](https://github.com/OpenHamradioFirmware/G90Tools): connect an
   SWD probe and dump the MCU's RAM while the bootloader is receiving an official firmware update.
2. Decrypt the official update with candidate keys from the dump. `xgf_tool.py` does the search:
   ```
   python3 tools/xgf_tool.py findkey ramdump.bin official.xgf official.bin -o keys/AES-256.key
   ```
   `official.bin` is the decrypted start of the official image (for example read back over SWD
   from 0x08004000). The tool tries every 32-byte window of the dump and keeps the one that turns
   the first block of the `.xgf` into the first block of the plain image.
3. Check it: `python3 tools/xgf_tool.py info official.xgf` should report a valid vector table.

`keys/*.key` is listed in `.gitignore`. Please do not commit or publish the key.

## Disclaimer

* This project is **not affiliated with, endorsed by or supported by Xiegu** or its distributors.
  "Xiegu" and "XPA125B" are used only to name the hardware this firmware runs on.
* The software is provided **without any warranty**, as stated in the GPL. It is experimental and
  has not been tested on hardware. Wrong output states can damage the amplifier, the radio
  connected to it or other equipment.
* Installing third-party firmware **will most likely void your warranty**. You can go back to the
  stock firmware at any time with an official update file, because the vendor bootloader is never
  modified.
* **You, the operator, are responsible** for operating within your licence and the radio
  regulations that apply to you, including power limits, permitted bands and spurious emissions.

## License

OpenXPA125B is free software: you can redistribute it and/or modify it under the terms of the
GNU General Public License as published by the Free Software Foundation, either version 3 of the
License, or (at your option) any later version. See [`LICENSE`](LICENSE).

The STM32CubeF1 HAL is downloaded by PlatformIO at build time and stays under ST's own license.
