# OpenXPA125B firmware

Open replacement firmware for the Xiegu XPA125B, with a CAT interface on the rear jack.
**Status: 1.0.0-rc2**, see [What has been tested](../README.md#what-has-been-tested). It reproduces the stock behaviour: display, front keys,
band filter switching (AUTO from the radio's band voltage or MANUAL), TX sequencing, the automatic
tuner with per-band memory, measurement, protection, ALC and fan, plus the CAT interface.

Built on the **STM32CubeF1 HAL** (PlatformIO `framework = stm32cube`) with its own startup code
and HAL configuration (`include/stm32f1xx_hal_conf.h`).

## Build (VS Code + PlatformIO)

1. Open the `firmware/` folder in VS Code with the PlatformIO IDE extension installed.
2. Put the AES key at `../keys/AES-256.key`, or point the `XPA_AES_KEY` environment
   variable at the key file. The key is not part of the repository; see the top-level README
   for how to extract it from your own unit.
3. Run **Build**. The outputs are in `.pio/build/xpa125b/`:
   * `firmware.elf` / `firmware.bin` (plain image linked at 0x08004000)
   * `OpenXPA125B.xgf` (encrypted image for the vendor XMODEM updater, made by `../tools/xgf_tool.py`)

The post-build script installs `cryptography` into PlatformIO's Python if it is missing.
If the key is missing, the build still succeeds and only skips the `.xgf` with a warning.
There is also a `Makefile` for a plain `arm-none-eabi-gcc` build (`make`, output in `build/`).
By default it uses the HAL that PlatformIO downloaded (`~/.platformio/packages/framework-stm32cubef1`),
or `make CUBE=/path/to/STM32CubeF1`.

## Flashing

* **Vendor updater (XMODEM):** send `OpenXPA125B.xgf` exactly like an official update.
  The bootloader at 0x08000000–0x08003FFF is never touched, so you can always go back to the
  stock `.xgf`. With OpenXPA125B already installed, CAT `UP1;` plus the returned token enters the update mode without the
  PA + BAND keys (see `docs/cat-protocol.md`).
* **SWD (ST-Link):** PlatformIO **Upload** writes `firmware.bin` to **0x08004000**
  (`board_upload.offset_address`), so the bootloader is kept. Do not flash the `.bin` to 0x08000000.

## What it does (same as stock unless noted)

* **Display:** ST7565 128×64, same bus timing and init as stock. Shows AUTO/MANUAL, band, RX/TX,
  PA and ATU state, output power large plus a 0–125 W bar,
  input power, SWR in/out, voltage, current and temperature. Values over the stock limits
  (SWR > 3, Pin > 10 W, Pout > 110 W, V > 15 V, I > 25 A, T > 70 °C) are shown inverted. Trips show
  the stock texts ("HIGH SWR!" …) in a banner; a tune shows "TUNING…" and then the result.
* **Keys:** PA press toggles the PA setting. BAND release steps the band in MANUAL; BAND long press
  toggles AUTO/MANUAL. ATU release toggles the ATU; ATU long press tunes. Holding POWER switches off.
  Band, PA and ATU keys are ignored during TX, like stock.
* **Band filters:** in AUTO the band comes from the band voltage (`ADC / 156 + 0.3 − 1`, two equal
  reads), in MANUAL from the keys or CAT. The band is frozen during TX. Each band maps to one of the
  seven LPF relays (160, 80, 60/40, 30/20, 17/15, 12/10, 6 m) in the BU2152 relay word.
* **TX sequencing:** debounced PTT. On the first TX cycle with the ATU on, the stored match for the
  band is applied (or a tune runs if there is none), then PA_PEN goes high if the PA is on.
* **ATU:** tune = PA out, check drive < 10 W, TUNE + ATU_EN on, per-band L/C masks, a 2 × 17 × 17
  coarse grid then the stock fine search, success at metric ≤ 650. The result is stored per band at
  EEPROM 0x400 + 4·band in the stock format, so matches carry over from the stock firmware.
  Unlike stock, a tune needs a carrier (≥ 0.5 W), a failed tune is not stored, and a band without a
  stored match has all ATU relays released instead of keeping the previous band's.
  CAT `AM` reads, sets and stores the relays of any band by hand (new).
* **Protection/ALC/fan:** the stock ADC-interrupt code (trips, PI ALC loop on the DAC, fan curve).
* **Settings** use the stock EEPROM layout and defaults (AUTO, band 6 m, PA off, ATU on).
  OpenXPA125B adds two settings at addresses stock does not use: the CAT keying timeout (0x010)
  and the LCD backlight on/off (0x014, CAT `BL`, default on, as in stock).
* **Fan readout (new):** CAT `FP` reports the fan PWM duty the fan curve sets, `FR` the fan speed
  from the tachometer on PC9 (FAN_SPEED1), which stock leaves unused. The tacho is only read. The
  amplifier comes without a fan, see [Fan and cooling](../README.md#fan-and-cooling).

Differences to stock, all on the safe side: PA_PEN is only raised when exactly one LPF relay is
selected and no trip is latched; the ATU memory is applied at boot only when it is marked valid;
the stock FT-817 polling and the boot-time power-key service mode are not ported. The temperature
tables in `src/temp_table.c` are generated from sensor models by `../tools/gen_temp_table.py`.

## Safety design

Read `../docs/hardware-map.md` before changing pin code.

* `board_init_safe()` sets the pins up in the same order as stock: output latches are written
  first, then pin modes, so no output ever drives a wrong level.
* PWR_EN (PE3) goes high right after GPIO init, as in stock. Holding the power key, or sending
  `PS0;`, runs the stock shutdown sequence.
* At boot the relay shift register gets `00 00 00`, then the 6 m LPF, like stock. PA_PEN and TUNE
  stay low; the DAC sits at 2730 (no ALC reduction) and the fan PWM at 0.
* If the clock or any peripheral fails to initialise, all RF outputs stay idle.
* The control loop and the measurement interrupt watch each other (not in stock). If the loop stops for
  0.5 s, the interrupt drops PA_PEN; if the measurements stop for 0.1 s, the loop does. The PA then
  stays off until PTT is released ("CONTROL STALLED!", `ST` bit 8). There is no hardware watchdog: its
  reset would let PWR_EN float and switch the unit off, and it would keep running into the
  bootloader during a CAT update.
* Unexpected interrupts and faults drop PA_PEN, ATU_EN and TUNE.
* The CAT jack is a pure slave port (115200 8N1).

## Layout

| Path | Contents |
|---|---|
| `platformio.ini` | PlatformIO env `xpa125b` (STM32F103VET6, `stm32cube`, custom startup) |
| `ld/xpa125b_app.ld` | linker script, flash origin 0x08004000 |
| `scripts/make_xgf.py` | post-build: `.bin` → `.xgf` |
| `include/stm32f1xx_hal_conf.h` | HAL module selection |
| `include/board.h`, `src/board.c` | pin map and safe init |
| `src/startup.c` | vectors, reset, SystemInit (VTOR) |
| `src/system.c` | 64 MHz clock config, SysTick → `HAL_IncTick` |
| `src/uart.c` | USART3 CAT port, interrupt ring buffers |
| `src/relay.c` | SPI2 → BU2152 relay word: LPF, ATU L/C/type |
| `src/adc.c`, `src/pwm_dac.c` | ADC1 scan + DMA, TIM1 fan/backlight PWM, ALC DAC |
| `src/meas.c` | measurement, protection, ALC loop, fan (ADC interrupt) |
| `src/amp.c` | control loop: keys, band select, TX sequencing, tune, settings |
| `src/atu.c` | tune search (coarse grid + fine search) |
| `src/eeprom.c` | AT24C32 on bit-banged I2C, stock layout |
| `src/keys.c` | key scan with press/long/repeat/release events |
| `src/lcd.c`, `src/ui.c` | ST7565 driver, screen layout |
| `src/temp_table.c` | temperature tables, generated by `../tools/gen_temp_table.py` |
| `src/cat.c` | CAT parser, see `docs/cat-protocol.md` |
