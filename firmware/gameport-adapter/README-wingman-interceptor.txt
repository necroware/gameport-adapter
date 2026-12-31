WingMan Interceptor (gameport/ADI) -> USB via Pro Micro (ATmega32U4)
Working firmware (based on necroware/gameport-adapter, with Interceptor fixes)

WIRING (DB15 breakout -> Pro Micro):
  DB15 1  (+5V)   -> VCC
  DB15 8  (+5V)   -> VCC
  DB15 9  (+5V)   -> VCC
  DB15 4  (GND)   -> GND
  DB15 5  (GND)   -> GND
  DB15 2  (data)  -> D10  (gameport data0)
  DB15 3  (trigger/clock) -> A0  (gameport axis/trigger)
  DB15 7  (data)  -> D8   (gameport data1)

Note: Pins 10/12/14 are NOT required for this firmware (the Interceptor works
on the standard ADI pair 2/7 with trigger on 3).

WHAT WAS CHANGED (vs upstream necroware/gameport-adapter):
  - gameport-adapter.ino: hardcoded Logitech ADI mode (return new Logitech;)
  - Logitech.h: TIMEOUT 32 -> 100, enable delay 5000us -> 4000us (issue #29)
  - Logitech.h: accept packet.size >= declared size (tolerates 1 trailing edge)
  - Logitech.h: Z axis inverted (axis 2) for WingMan Interceptor
  - Utilities.h: NDEBUG defined (debug off). Comment out #define NDEBUG to enable serial debug.

BUILD / FLASH (Arduino IDE):
  1. Install "Arduino AVR Boards" (for Arduino Leonardo / Pro Micro).
  2. Open gameport-adapter-interceptor.ino in Arduino IDE (keep all files in the same folder).
  3. Board: "Arduino Leonardo" (or SparkFun Pro Micro 5V/16MHz). Port: the Pro Micro COM port.
  4. Upload. The device appears as a USB HID game controller (no Windows driver needed).

BUILD / FLASH (arduino-cli):
  arduino-cli compile --fqbn arduino:avr:leonardo gameport-adapter-interceptor
  arduino-cli upload  --fqbn arduino:avr:leonardo --port COMx gameport-adapter-interceptor

JOYSTICK: Logitech WingMan Interceptor (ADI/digital, id=4, 3 axes, 9 buttons, 3 hats)
TESTED: Windows 10, Pro Micro 5V/16MHz, detected as "WMCOM" / HID game controller.


