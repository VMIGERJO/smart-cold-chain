# M7 test report

Date: 29 December 2026. Scope: the complete firmware for the logger, its drivers, and whole trips in Espressif's emulator of the ESP32-S3. All tests pass: 410 in C++ with checks for memory errors and undefined behaviour switched on, 60 in Python, 48 for the demo and 8 in the emulator.

**No board was used.** The emulator runs the program that was compiled for the chip, but the probes, radio, display, button, buzzer, light and cool box around it are simulated.

## A whole trip

Four hours, with limits of 2 to 6 °C. Someone chooses them with the button, the lid is open from minute 60 to 130, the gateway is out of reach from minute 80 to 150, and the power fails three times.

| What was checked | Result |
| --- | --- |
| Limits chosen with one button (CC-02) | Trip started with 2 to 6 °C |
| Records at the gateway (CC-05) | None missing, none damaged. The 70 minutes out of reach were caught up |
| Time after a power cut (CC-06) | Told by the gateway, and the times keep rising |
| Alarm (CC-08, CC-10) | In the first minute above 6 °C, on buzzer, light and display. A press stopped the buzzer, and the light went on |
| Report | Signed, checked and valid, with the same summary as the dashboard |

## An AI model that never finishes (CC-08)

M6 left this open. In minute 30, during an alarm, the model started and never returned.

- The buzzer and the light went on during the hang.
- After 30 seconds the watchdog restarted the chip, which gave "task watchdog" as the reason.
- No reading was lost, and none was late, because the model runs after the reading is stored and sent.
- The display then said NO FORECAST, and the model stayed off.

## Power cuts

In the emulator the power failed 20 times in an hour, each at a random moment within 30 ms after a measurement. All stored records came back, and the gateway received them all. With a cut every three minutes, sending falls behind, because each restart begins without saved airtime. It caught up after the last cut.

None of these cuts left half a record, because the emulator writes to its flash in one go. The cuts in the middle of a write were tested on a laptop in M1.

## The drivers

| Driver | Tested against |
| --- | --- |
| Probe wire | Pulses with the lengths from the DS18B20 datasheet, with other tasks that interrupt between bits |
| Radio | A simulated SX1262 that understands the commands of RadioLib. Frequency, power, spreading factor and oscillator voltage were read back from it |
| Display | A simulated display that decodes the bytes, so the tests read the text |
| Button | Contacts that bounce, short and long presses |

RadioLib's own calculation of the airtime agrees with ours for every message length.

To check that the tests can fail, 30 faults were put in the new code one at a time. The tests noticed 25. New tests catch four of the others: a trip that didn't note that the clock was unset, calibration points used twice, a wire that breaks during a reset, and a pulse that another task could stretch. The fifth fault removed a line that turned out to do nothing, so it is gone.

## Found on the way

- **The watchdog could have restarted a healthy logger.** After hours without a gateway, sending can take a large part of a minute, longer than its 30 seconds. It is now reset at each message.
- **The emulator had two problems of its own.** It kept its second processor core busy, so waiting took hours, and its watchdog never went off on this chip. [The firmware design](firmware.md) says how the emulator program gets around both.

## Size

The logger takes 355 kB of the 3 MB for programs, model included, and 75 kB of the 342 kB of memory before it starts.

## Not proven yet

- Anything on a real board: pins, SPI, USB, light sleep, and the pulses on a real wire.
- Battery life (CC-04). Neither the current in light sleep nor that of the radio was measured.
- The power and range of the radio (gate 3).
- Accuracy with real probes (CC-01, gate 2).
- Whether people hear the buzzer, see the light and understand the menu (gate 4).
- How long the AI model takes on the chip. The emulator doesn't imitate the speed of the memory.
- The watchdog in the real chip. Its settings are those of ESP-IDF, but the emulator needed help to apply them.
- The gateway board. Its program compiles for the chip, but only its parts were tested, on a laptop.
- The environmental tests. [The plan](environmental-test-plan.md) is written and nothing in it was done.

Not built yet: a driver for the lid switch, a warning for a low battery, and encryption or signatures for the radio messages.
