# Changelog

## 0.3.2

- USB gamepad: when another USB device beside the gamepad, such as a mouse,
  was unplugged, the gamepad did nothing any more. Fixed. Tested on a PC with
  raw USB reports through the badge's own USB code. On the badge this build
  only had a start check, to the title screen of Tomb Raider; nobody has tried
  the controller by hand.
- USB gamepad: a USB keyboard or mouse with media keys next to the gamepad made
  the gamepad stop when it was plugged in, and again when it was unplugged.
  Fixed. Tested in the same way.
- Unplugging the last USB device made the app crash. Fixed.
- The app repository entry is for the Tanmatsu only.

## 0.3.1 and older

See the [releases](https://github.com/annejan/tanmatsu-lara/releases).
