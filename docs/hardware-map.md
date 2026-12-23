# XPA125B hardware map

This page describes the XPA125B main board (XPA125B-MB V1.03) and how the
amplifier behaves with its stock firmware, as far as OpenXPA125B needs it.
It is written from measurements, the board's net labels and observation of
the original firmware's behaviour. It contains no vendor code.

Markers: **[obs]** observed on the stock firmware, **[sch]** taken from the
board's net labels and parts, **[inf]** inferred, to be checked on hardware.

---

## 1. MCU and memory

| Item | Value |
|---|---|
| MCU | STM32F103VET6, LQFP100, 512 KiB flash, 64 KiB SRAM [sch] |
| Bootloader | 0x0800_0000 to 0x0800_3FFF (16 KiB, vendor XMODEM updater). Not part of an update file, never touched by OpenXPA125B |
| Application | linked at **0x0800_4000**, vector table there (VTOR = 0x08004000) |
| Initial SP | the bootloader (V1.0.00) only checks `(SP & 0x2FFE0000) == 0x20000000` before it jumps. OpenXPA125B uses 0x2000_8000 and the lower 32 KiB of SRAM; 0x2000_FFF0 holds the CAT update marker (see below) |
| Watchdog | not used [obs]. OpenXPA125B: control loop and measurement interrupt supervise each other |

### Clocks [obs]

* HSI only, no crystal fitted. PLL source HSI/2 = 4 MHz, ×16, so **SYSCLK = 64 MHz**.
* AHB 64 MHz, APB1 32 MHz, APB2 64 MHz, ADC clock 10.67 MHz (/6). Flash: 2 wait states, prefetch on.
* JTAG is disabled and **SWD stays enabled** (PA13/PA14), which frees PB3, PB4 and PA15 for the LCD.

---

## 2. Pin map

Mode notation: `OUT_PP` push-pull output, `OUT_OD` open-drain output, `AF` alternate function,
`IN_PU` input with pull-up, `AN` analog.

| Pin (LQFP) | Net | Mode | Function | Safe / idle state |
|---|---|---|---|---|
| PA0 (23) | n.c. | AN, ADC ch0 | sampled, unused | none |
| PA1 (24) | BAND_VOLT | AN, ADC ch1 | band voltage from ACC pin 3, through a buffer and a ÷2 divider | input |
| PA2 (25) | PIN_FWD | AN, ADC ch2 | **input** coupler, forward detector | input |
| PA3 (26) | PIN_REV | AN, ADC ch3 | **input** coupler, reverse detector | input |
| PA4 (29) | DAC_OUT2 → ALC | AN, DAC ch1 | ALC to the radio, through a ×2 op-amp to ACC pin 4 | DAC 2730 (≈2.0 V, ≈4.0 V on ACC = no reduction) |
| PA5 (30) | PA_ISEN | AN, ADC ch5 | PA supply current, current sense amplifier on 2 × 10 mΩ | input |
| PA6, PA7 (31, 32) | n.c. | AN, ADC ch6, ch7 | sampled, unused | none |
| PA9 (68) | FAN_PWM | AF_PP, TIM1_CH2 | fan PWM, 100 k pull-down | **low = fan off** |
| PA10 (69) | **not connected** (schematic V1.03) | AF_PP, TIM1_CH3 | stock runs 90 % PWM here, but the pin goes nowhere, so the backlight is not dimmed | low |
| PA13 / PA14 | SWDIO / SWCLK | SWD | debug | none |
| PB0 (35) | PA_TEMP | AN, ADC ch8 | heatsink temperature (see §4.6) | input |
| PB1 (36) | **PA_PEN** | OUT_PP | **PA enable / TX**: switches the PA drain supply relay and the input/output T/R relays | **LOW** (bypass, PA unpowered) |
| PB2 (37) | BOOT1 (10 k to GND) | OUT_PP | toggled once per measurement pass, handy scope test point | low |
| PB3 (89) | LCD_BL | OUT_PP | LCD backlight on/off, straight to front panel connector P11 pin 14 (the driver is on the front panel board) | high once running (OpenXPA125B: low if switched off with CAT `BL0`) |
| PB4 (90) | LCD_CS | OUT_PP | LCD chip select | high |
| PB5 (91) | LCD_RESET | OUT_PP | LCD reset | high |
| PB6 (92) | I2C1_SCL | OUT_OD, bit-banged | AT24C32 EEPROM | high |
| PB7 (93) | I2C1_SDA | OUT_OD, bit-banged | EEPROM data, 4.7 k pull-ups | high |
| PB8 (95) | LCD_RD | OUT_PP | LCD E strobe | high |
| PB9 (96) | KEY_00 | IN_PU | **PA key**, active low | none |
| PB10 (47) | CAT_TX | AF_PP, USART3_TX | rear 3.5 mm jack, 3.3 V TTL | idle high |
| PB11 (48) | CAT_RX | IN, USART3_RX | same jack | none |
| PB12 (51) | SPI_LATCH | OUT_PP | BU2152 STB, pulsed low then high after each 24-bit word | high |
| PB13 (52) | SPI_SCK | AF_PP, SPI2_SCK | BU2152 clock | none |
| PB14 (53) | (MISO, not connected) | OUT_PP | unused | high |
| PB15 (54) | SPI_MOSI | AF_PP, SPI2_MOSI | BU2152 data | none |
| PC2 (17) | PO_REV | AN, ADC ch12 | **output** coupler reverse | input |
| PC3 (18) | PO_FWD | AN, ADC ch13 | **output** coupler forward | input |
| PC4 (33) | ATU_G | AN, ADC ch14 | ATU tuning-bridge detector, valid while TUNE = 1 | input |
| PC5 (34) | VOLT_IN | AN, ADC ch15 | supply voltage, 8:1 divider | input |
| PC9 (66) | FAN_SPEED1 | IN | fan tachometer, 1 k pull-up to 3.3 V, 100 Ω / 1 nF filter (unused by stock; OpenXPA125B counts it for CAT `FR`) | none |
| PC11 (79) | LCD_WR | OUT_PP | LCD R/W | high |
| PC12 (80) | LCD_RS | OUT_PP | LCD A0 (command/data) | high |
| PD0..PD7 (81..88) | LCD_D0..D7 | OUT_PP | 8-bit LCD data bus, bit-banged | high |
| PD8 (55) | n.c. | IN_PU | **board-variant strap**, selects the temperature conversion (§4.6). Reads 1 on V1.03 | none |
| PE0 (97) | KEY_01 | IN_PU | **BAND key**, active low | none |
| PE1 (98) | KEY_02 | IN_PU | **ATU key**, active low | none |
| PE2 (1) | PWR_KEY | IN_PU | power key sense, active low | none |
| PE3 (2) | **PWR_EN** | OUT_PP | **self-hold of the main power switch**. Low = the unit switches off once the key is released | must go **high right after GPIO init** and stay high |
| PE4 (3) | **ATU_EN** | OUT_PP | ATU in-line relay | low = ATU bypassed |
| PE5 (4) | **TUNE** | OUT_PP | switches the tuning attenuator/bridge in during an ATU tune | **LOW** |
| PE8 (39) | PTT | IN_PU | **PTT from ACC pin 2**, level shifted, active low. The manual warns that more than 3.2 V on ACC PTT destroys the MCU | none |

GPIO init writes the output latches **before** switching pins to output, so no pin ever drives a
wrong level: PE3, PE4, PE5, PB1, PB3 := 0; PB4..PB8, PB12, PB14, PC11, PC12, PD0..PD7 := 1.

### Rear ACC mini-DIN-6

| Pin | Signal |
|---|---|
| 1 | n.c. |
| 2 | PTT in (pull-up to +12 V, level shifted to PE8) |
| 3 | band voltage in (to PA1) |
| 4 | ALC out (from the DAC) |
| 5 | n.c. |
| 6 | GND |

### Rear 3.5 mm jack ("CI-V")

TX (PB10) and RX (PB11) on tip and ring, GND on the sleeve. **The vendor bootloader uses the same
port for XMODEM updates**, so the CAT interface shares it with the bootloader.

### Vendor bootloader V1.0.00 (Sep 5 2018), as read from a unit

* At power-on it sets PWR_EN, PA_PEN low, then samples PA (PB9) and BAND (PE0) every ≈5 ms. Both held
  for more than ≈55 ms: menu "UPDATE" (PA) / "EXIT" (ATU). Otherwise it releases PWR_EN and jumps to
  0x0800_4000 (VTOR is left at 0x0800_0000; the application sets its own).
* There is no software trigger (no RAM, backup register, EEPROM or UART check).
* With no valid application it does not enter the update mode; it hangs with PWR_EN still high.
* UPDATE erases 0x0800_4000..0x0807_C7FF, then receives XMODEM-1K on USART3 at 115200 8N1.
* OpenXPA125B's CAT `UP` (two stages: `UP1`, then the token) restarts the bootloader without a hardware reset (a reset floats PWR_EN for milliseconds, which
  switches the unit off: Q11 base has only 1 nF / 20 kΩ) and re-enters its update routine (`firmware/src/bootjump.c`),
  only if the bootloader's CRC-32 is 0x4963BFD4.

---

## 3. Peripherals

| Peripheral | Setting | Use |
|---|---|---|
| ADC1 | scan, continuous, 12 ranks: ch0, 1, 2, 3, 5, 6, 7, 8, 12, 13, 14, 15, all 239.5-cycle sample time, DMA circular | one sweep ≈ 283 µs, so the measurement code runs at ≈3.5 kHz [inf] |
| ADC rank order | 0 PA0, 1 BAND_VOLT, 2 PIN_FWD, 3 PIN_REV, 4 PA_ISEN, 5 PA6, 6 PA7, 7 PA_TEMP, 8 PO_REV, 9 PO_FWD, 10 ATU_G, 11 VOLT_IN | |
| ADC reference | VREF+ = **3.000 V** (LM4040-3.0) | 1 LSB = 0.732 mV |
| DAC ch1 (PA4) | software trigger | ALC |
| SPI2 | master, mode 0, 8 bit, MSB first, PCLK1/32 = 1 MHz, software NSS | BU2152 relay shift register |
| USART3 | stock: 4800 8N1. OpenXPA125B: 115200 8N1 | CAT jack |
| TIM1 | PSC 71, ARR 5000, ≈178 Hz PWM. CH2 fan, CH3 on PA10 (n.c., stock "backlight" 90 %) | |
| I2C1 | not used, the EEPROM is bit-banged | |

---

## 4. Measurement chain

Everything below runs after each ADC sweep.

### 4.1 Per-channel filter
`y = a·raw + (1 − a)·y` per ADC rank, with

| rank | 0 | 1 BAND | 2 PIN_FWD | 3 PIN_REV | 4 ISEN | 5 | 6 | 7 TEMP | 8 PO_REV | 9 PO_FWD | 10 ATU_G | 11 VOLT |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| a | 0.9 | 0.01 | 1.0 | 1.0 | 0.75 | 0.5 | 0.5 | 0.0005 | 1.0 | 1.0 | 1.0 | 0.001 |

### 4.2 Peak hold
RF readings use fast attack, slow release: if `x > y` then `y = x`, otherwise `y = y − 0.001·y`.

### 4.3 Quantities
Valid while PTT is active and the PA is on, or during an ATU tune; otherwise power is 0 and SWR 1.0.

| Quantity | Formula |
|---|---|
| SWR input | `swr(Vf_in, Vr_in, min 0.5 V)` |
| SWR output | `swr(PO_FWD_pk, PO_REV_pk, min 50 counts)` |
| Input power [W] | `2·1.47·V²`, V = peak detector volts (`counts·3/4096`) |
| Output power [W] | `5.597e-5·x² + 0.01467·x`, x = peak counts |
| Supply voltage [mV] | `VOLT_IN·5.859375` (= ·3000/4096·8) |
| PA current [A] | `ISEN·0.00732421875` (100 mV/A) |
| Efficiency | `(Pout_f + Pout_r) / (I·V)` |
| ATU metric | TUNE = 0: 5-sample average of `PIN_REV·1000/PIN_FWD`, then ½ IIR. TUNE = 1: `0.85·prev + 0.15·ATU_G/2` |

`swr(f, r, min)`: 1.0 if both are below `min` or `r ≤ 0`; 99.9 if `f ≤ r`; otherwise `(1+ρ)/(1−ρ)`
with ρ = r/f on detector voltages, clamped to 99.9.

For the first 500 passes after PTT (≈140 ms) all RF readings are forced to 0 / SWR 1.0 while the
relays settle.

### 4.4 Band voltage
`band = (int)(BAND_VOLT/156 + 0.3) − 1`, clamped to 0..10, accepted after two equal reads 20 ms
apart. This matches the manual's 230 mV per band (160 m = 230 mV … 6 m = 2530 mV).

### 4.5 ALC (PI loop to 100 W)
```
err   = 100 − Pout_f − Pout_r + term_I + term_T + term_drive   (terms ≤ 0)
integ = clamp(integ + 0.05·err, ±2047)
out   = clamp(5·err + integ, 1 … 2730)
DAC   = fault ? 2730 : out        // 2730 = no reduction
```
Fold-back terms: drive `(10 − Pin)·10` from 10 W, temperature `(60 − T)·2.5` from 60 °C,
current `(20 − I)·10` from 20 A. Outside TX the DAC is 2730 and the integrator is cleared.

### 4.6 Temperature
* **PD8 = 1** (V1.03 boards): the NTC (10 k, MF52AT class) sits in the PA bias network and PA_TEMP
  is the bias rail × 820/1820. Rising temperature lowers the reading: about 25 °C at 3794 counts,
  60 °C at 3523, 100 °C at 3444; the useful range is 8 °C to 131 °C.
* **PD8 = 0** (other variant): a plain NTC divider, 10 k NTC (B = 3950 K) to GND, 10 k pull-up from
  3.3 V, read against the 3.0 V reference.

OpenXPA125B builds both conversion tables from these models with `tools/gen_temp_table.py`.

### 4.7 Fan
From 40 °C a run-on timer of ≈9 s is (re)started. While it runs the duty cycle is 35 % at 40 °C
rising linearly to 90 % at 131 °C; otherwise the fan is off.

No fan is fitted from the factory, only the header. The fan connector P6 is a 4-pin PC-fan type (GND, VSYS, tacho, PWM). The tacho line FAN_SPEED1 (PC9)
has a 1 k pull-up to 3.3 V and a 100 Ω / 1 nF filter. Stock configures PC9 (TIM8 CH4) but never
reads it. OpenXPA125B samples it once per measurement pass, counts falling edges over ≈1 s windows
and reports RPM assuming 2 pulses per revolution.

---

## 5. Control logic

The control loop runs every 20 ms, the keys are scanned every 25 ms.

### Settings in the AT24C32 EEPROM

| Address | Meaning | Default |
|---|---|---|
| 0x000 | band mode: 1 = AUTO (band voltage), 0 = MANUAL | AUTO |
| 0x004 | manual band 0..10 | 10 (6 m) |
| 0x008 | PA on/off | off |
| 0x00C | ATU on/off | on |
| 0x010 | CAT keying timeout (OpenXPA125B only, unused by stock) | 10 s |
| 0x014 | LCD backlight: 1 = on, 0 = off (OpenXPA125B only, unused by stock) | on |
| 0x400 + 4·band | ATU memory: `0xAA, w[23:16], w[15:8], w[7:0]` (24-bit relay word) | none |

OpenXPA125B uses the same layout, so settings and stored tunes carry over in both directions.

### Keys
Masks: PA = 1 (PB9), BAND = 2 (PE0), ATU = 4 (PE1), PWR = 8 (PE2).

| Event | Action |
|---|---|
| PA press | toggle PA on/off |
| BAND long press | toggle AUTO / MANUAL |
| BAND release (MANUAL) | next band, 160 → … → 6 → 160 |
| ATU release | toggle ATU on/off |
| ATU long press | start a tune |
| PWR held | shutdown: PA_PEN low, 1 s, PWR_EN low, wait for release, reset |

Apart from tune and power, keys are ignored during TX.

### Bands and LPF
160 m → LPF 0, 80 m → 1, 60/40 m → 2, 30/20 m → 3, 17/15 m → 4, 12/10 m → 5, 6 m → 6.
The band is frozen during TX. On a band change the LPF bit is set, then that band's stored ATU word
is applied if it is valid (0xAA). Otherwise stock leaves the previous band's L/C in line; OpenXPA125B
releases all ATU relays.

### BU2152 relay word (24 bits, MSB first as 3 bytes, then a latch pulse)

| Bits | Meaning |
|---|---|
| 11..5 | LPF select: index n → bit (11 − n), exactly one set |
| 19..12 | ATU capacitors: C byte bit i → word bit 12 + i, relay RLY_C(7−i). RLY_C0..C7 = 10, 22, 39, 82, 2×82, 4×82, 8×82, 16×82 pF |
| 0, 23, 22, 2, 3, 4, 1, 21 | ATU inductors: L byte bits 0..7 = relays RLY_L7..L0 (values are not in the schematic) |
| 20 | ATU network type: 0 = C on the amplifier side, 1 = C on the antenna side (from the schematic, K22) |

At boot the word is 0 (all relays released), then LPF 6 is selected.

### TX sequencing
1. PTT (PE8 low) is accepted after two equal reads.
2. On release PA_PEN drops at once.
3. First TX cycle: if the ATU is on and the band has no stored tune, a tune starts; otherwise the
   stored tune is applied and ATU_EN set.
4. If the PA is on, PA_PEN goes high.

There is no RF-sense keying.

### ATU tune
* PA_PEN off. Aborts if input power ≥ 10 W.
* TUNE and ATU_EN on, per-band L/C masks.
* Coarse search: 2 network types × 17 L × 17 C steps (`0, 1, 2, 3, 4, 7, 8, 15, 16, 31, 32, 63, 64, 127, 128, 254, 255`),
  stops early at metric ≤ 150. Then a fine search around the best point.
* Success at metric ≤ 650: the word is stored at 0x400 + 4·band. TUNE off at the end.
* Stock also stores a failed tune, takes the zero reading without RF for a perfect match, and at PTT
  checks the 10 W limit while the readings are still blanked. OpenXPA125B waits for a carrier (≥ 0.5 W; 0.3 s
  at PTT, 2 s for a manual tune), then checks the limit, gives up if the carrier is lost for 0.5 s, and
  stores only a successful tune.
* The coarse search skips the first L = 0 row and the first C = 0 point, because the relays are already
  there, so stock usually stops with some L and C in line even at SWR 1.0. OpenXPA125B measures with all
  relays off first and keeps that at metric ≤ 150.

### Protection
Active only while PTT is active and the PA is on. Each condition has a counter that counts up on a
violation and down otherwise. Times assume ≈3.5 kHz [inf].

| Bit | Text | Condition | Trip after |
|---|---|---|---|
| 0x02 | HIGH SWR! | SWR out ≥ 35 | 1562 passes (≈0.44 s) |
| 0x01 | HIGH REVERSE POWER! | Pout reverse ≥ 20 W | 1562 (≈0.44 s) |
| 0x40 | OVER DRIVING! | Pin ≥ 10 W | 93 750 (≈27 s) |
| 0x08 | OVER CURRENT! | I ≥ 27 A | 93 750 (≈27 s) |
| 0x20 | ALC OUT OF CONTROL! | ALC at minimum and Pout ≥ 120 W | 3125 (≈0.9 s) |
| 0x10 | LOW EFFICIENCY! | Pin > 0.5 W and efficiency < 15 % (not during a tune) | 1562 (≈0.44 s) |

On a trip PA_PEN goes low and the DAC goes to 2730. The fault stays latched until PTT is released.
OpenXPA125B adds bit 0x100 "CONTROL STALLED!": the control loop has not run for 1766 passes (≈0.5 s), or
the measurements have stopped for 0.1 s.
The manual's limits (SWR 3, 25 A, 15 V, 100 °C) are display warnings only; there is no
over-voltage or over-temperature trip.

### Stock CAT port
The stock firmware polls an FT-817 style radio at 4800 baud on the jack but does not use the
frequency for band selection. There is no CAT slave in stock. OpenXPA125B replaces this with the
slave protocol in `firmware/docs/cat-protocol.md`.

---

## 6. Rules for firmware changes

* Link at 0x08004000, keep the initial SP at or below 0x20008428, clock from HSI.
* Safe defaults: PA_PEN = 0, TUNE = 0, ATU_EN = 0 until settings are loaded, relay word 0 then one
  LPF bit, fan PWM 0, DAC 2730. **PWR_EN high early.** Never raise PA_PEN without exactly one LPF bit.
* Keep the 140 ms hold-off after PTT and drop PA_PEN at once on release.
* Verify on hardware before relying on them: the ADC pass rate (PB2),
  the L/C relay order and the TUNE relay function.
