# Changelog

## 1.1.0

* New CAT command `AP`: switches the ATU relays of the band in use without storing, to try settings by hand. The stored
  match is used again after `AP<bb>,-;`, a band change, a tune or power-off. `AM` stores as before.
* Checked in a simulation on a PC, not on the amplifier yet.

## 1.0.0

* First stable release. The code is the same as 1.0.0-rc2, only the version number has changed.
* The CAT commands keep their meaning in all 1.x versions.
* Documentation: test results from the amplifier.

## 1.0.0-rc2

* A tune measures the antenna with all ATU relays off first and leaves them off if the match is already
  good. Before, it added L and C even to a perfectly matched antenna.

## 1.0.0-rc1

* The PA switches off if the control loop or the measurement stops, and stays off until PTT is
  released: "CONTROL STALLED!" on the display, new `ST` bit 8 (0x0100).
* Documentation: what has been tested, fan and cooling, this changelog.

## 0.3.4

* A tune needs a carrier of at least 0.5 W. Without one, `TU` reports the new state 5.
* Only a successful tune is stored. A failed one keeps the previous match.
* A band without a stored match releases all ATU relays instead of keeping the previous band's.

## 0.3.3

* `AM` reads, sets, stores and erases the ATU relays of each band.

## 0.3.2

* `UP` needs a confirmation: `UP1;` returns a token that has to be sent back within 5 s.

## 0.3.1

* `UP1;` no longer switches the amplifier off.

## 0.3.0

* `UP1;` starts the vendor bootloader's update mode over CAT.

## 0.2.8

* `BL` switches the LCD backlight, stored in the EEPROM.
* `FP` and `FR` read the fan PWM output and the fan speed.

## 0.2.7

* First public release. CAT port at 115200 baud.
