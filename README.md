# OpenXPA125B

Open source replacement firmware for the **Xiegu XPA125B** HF/6 m power amplifier, with a
CAT interface on the rear 3.5 mm jack.

> **Status: 1.1.0.** At least three XPA125B are running with this firmware, all without any problem.
> A few items are not confirmed on hardware yet, see [What has been tested](#what-has-been-tested).
> Read the disclaimer below before you flash anything.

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
* read the fan PWM output and the fan speed, if you have added a fan (see below)
* start a firmware update (vendor XMODEM) over CAT, without touching the keys

The protocol is described in [`firmware/docs/cat-protocol.md`](firmware/docs/cat-protocol.md).

To control the amplifier over the network, see the companion project
[ESP32-OpenXPA125B](https://github.com/Fun4Hams/ESP32-OpenXPA125B). An ESP32 on the CAT jack provides a
web page, REST, WebSocket and MQTT, and can make the amplifier follow the band and PTT of a radio or SDR.

![Screen](firmware/docs/screen-emulated.png)

Changes between versions are listed in [`CHANGELOG.md`](CHANGELOG.md).

## Fan and cooling

The XPA125B has no fan from the factory, only the 4-pin header P6 on the main board (GND, supply
voltage, tachometer, PWM). If your amplifier gets too hot you can add a 4-pin PWM fan. The header
carries the amplifier's supply voltage, so the fan has to tolerate up to about 15 V. The firmware
switches it on from 40 °C, like stock.

Without a fan the amplifier relies on its heatsink. Like stock, the firmware asks the radio for less
power through the ALC line above 60 °C, but **it never switches the PA off because of temperature**.
The power reduction only works if the ALC line of the ACC socket is connected to the radio.

## Automatic power-on for remote operation

After a power cut the XPA125B stays off until somebody presses the power key. Firmware can't change
that: the processor has no supply until the key is pressed, so `PS1` over CAT is not possible either.
For a remote site, a small hardware modification makes the amplifier start whenever DC is present.

> **Not confirmed on an amplifier yet.** The modification is derived from the main board schematic
> V1.03 and the firmware source. Other board versions may differ. You do it at your own risk.

**How it works:** the P-channel MOSFET Q10 switches the supply of the control electronics. The power
key turns it on by pulling its gate low through R71, and the firmware then holds it on with the
transistor Q11 (signal PWR_EN). A bridge from collector to emitter of Q11 does the same permanently.

**What to do:**

1. Disconnect the DC supply and the radio, and wait for the capacitors to discharge.
2. Find Q11 (DTC114EKA, 3 pins) on the main board, next to R71 and C223, between the relay K9 and U10.
3. Identify the pins with a multimeter: the emitter is connected to GND, the collector to one end of
   R71 (1 kΩ). The third pin is the base input, PWR_EN. Leave it alone.
4. Connect collector and emitter with a solder bridge or a short wire. **Don't ground the other end
   of R71**: that is the gate of Q10, and without R71 the Zener diode D17 would be across the supply.
5. Before you apply DC, measure again: collector to GND is a short, the gate side of R71 to GND is
   about 1 kΩ, and PWR_EN is not shorted to GND.
6. Test on the bench with a current-limited supply and without RF: the amplifier must start as soon
   as DC is applied, and again after each interruption. Only then install it at the remote site.

To undo the modification, remove the bridge.

**What changes:**

* The PA, ATU and band settings come back from the EEPROM as they were. If the PA was on, it is switched
  in at the next PTT, also after a power cut. Send `OP0;` first if you don't want that.
* **The amplifier can't be switched off any more, only restarted.** Holding the power key or sending
  `PS0;` switches the PA out and restarts the firmware. To switch it off, switch the DC supply, for a
  remote site with a remotely controlled supply or a relay rated for the full current.
* The control electronics draw current whenever DC is present.
* An interrupted firmware update still needs somebody at the amplifier. The bootloader doesn't enter the
  update mode by itself: hold PA + BAND while DC is applied, then press PA (UPDATE).

For control over the network, combine this with
[ESP32-OpenXPA125B](https://github.com/Fun4Hams/ESP32-OpenXPA125B).

## What has been tested

At least three XPA125B are running with OpenXPA125B, all without any problem.

The individual functions below were checked on one XPA125B at a 12 V supply, with the version it was confirmed with:

| Works on the amplifier | Version |
|---|---|
| Display, front keys, band selection by band voltage | 0.2.1 |
| Output power and meters from 160 m to 10 m, the same as with the stock firmware | 0.2.2 |
| High reverse power trip and its message | 0.2.4 |
| Tuning with the key and over CAT | 0.2.5 |
| LCD backlight switch (`BL`) | 0.2.8 |
| Entering the update mode over CAT with a single `UP1;` | 0.3.1 |
| `TX1` drops out after the `TO` time when the CAT cable is unplugged | 1.0.0-rc2 |
| ATU relays set by hand over CAT (`AM`), on 40 m, kept after power-off | 1.0.0-rc2 |
| Tuning leaves the ATU relays off on a matched load, on 40 m | 1.0.0-rc2 |
| Firmware update over CAT: `UP` with the confirmation token and a complete upload | 1.0.0-rc2 |
| Tuning without a carrier ends with "NO CARRIER" and keeps the stored match | 1.0.0-rc2 |
| 20 minutes of FT8 without a fault or a false "CONTROL STALLED!" | 1.0.0-rc2 |
| Live ATU setting without storing (`AP`), on 40 m | 1.1.0 |

| Not confirmed on the amplifier yet | Since |
|---|---|
| A tune that runs but finds no match is not stored | 0.3.4 |
| PA off when the control loop or the measurement stops | 1.0.0-rc1 |
| Output power on 6 m, and at 13.8 V | |
| Fan output and speed (`FP`, `FR`), no fan fitted | 0.2.8 |
| [Automatic power-on](#automatic-power-on-for-remote-operation) (hardware modification) | |

The items in the second table were checked in a simulation on a PC or in an emulator, except the
output power, the fan and the automatic power-on.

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
* The software is provided **without any warranty**, as stated in the GPL. It has only been
  used on a few amplifiers so far. Wrong output states can damage the amplifier, the radio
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
