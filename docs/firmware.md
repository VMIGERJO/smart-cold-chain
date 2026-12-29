# Firmware

Two programs for the XIAO ESP32S3 with the Wio-SX1262 radio: the logger in the cool box, and the gateway board on the computer's USB cable. No real board has run them yet. The logger runs in Espressif's emulator on GitHub.

## Layers

| Layer | Where | Runs on |
| --- | --- | --- |
| Device: alarm, storage, menu, console, forecast | `cold_chain_core` | Laptop, emulator, board, browser |
| Drivers for probes, display, button and radio | `cold_chain_core`, `cold_chain_radio` | Laptop, emulator, board |
| Main program: tasks, watchdog, clock, flash | `cold_chain_app`, `esp_platform` | Emulator, board |
| Pins and SPI | `esp_platform`, `firmware/logger` | Board |

The drivers don't touch the chip themselves. They ask a small interface to pull a wire low or to send some bytes, and the board, the emulator and the tests each have their own version of it.

## What happens each minute

1. Measure both probes.
2. Compare the load with the limits, and set buzzer, light and display.
3. Store the record.
4. Send what the gateway doesn't have yet.
5. Calculate the forecast.

The battery voltage is measured in step 1, and the state of the lid goes into the same record.

The most important step comes first, so a later one that fails can't stop it.

A second task drives the buzzer and the light and reads the button and the lid switch, every 50 ms. The alarm therefore goes on while the first task waits for the radio, and a press stops the sound at once.

## One button

| Screen | Short press | Hold for 2 seconds |
| --- | --- | --- |
| Temperature | Stop the sound | Choose limits |
| Limits | Next profile | Start a trip |
| Readings not sent | Back | Erase them and start |

The menu goes away after 30 seconds, or when an alarm starts. A device without a trip starts in the menu.

## Commands over USB

One line of text each, for work at a desk.

| Command | What it does |
| --- | --- |
| `status` | Trip, records, clock, forecast, lid, battery and whether there is a radio key |
| `time <seconds since 1970>` | Sets the clock |
| `probe load`, `probe air` | Remembers the number of the only probe that is plugged in. Used after a restart |
| `trip <1, 2 or 3>`, with `erase` | Starts a trip with that profile. `erase` also loses unsent readings |
| `point <1, 2 or 3> <°C>` | Measures a calibration point beside a reference thermometer |
| `calibrate` | Stores the three points |
| `key <64 hexadecimal digits>` | Stores a new radio key. The answer has the first 8 digits of its hash. The [gateway program](../gateway/README.md) sends this when it pairs two boards |

## Clock

The chip has no battery for its clock, so it forgets the time without power. The gateway tells it again in the answer to the first question. Until then the time counts on from the last stored record, and the record says that the clock was not set. A running clock is changed only by the command over USB.

## Watchdog

The watchdog is a timer in the chip that restarts it unless the program keeps resetting it. The main task has 30 seconds. After a restart the trip, its alarm and the readings are read back from flash, so at most one minute is missed.

The AI model runs last and is the only part that is not our own code. If the chip restarts while the model was busy, the model stays off until the power has been away, see [the forecast](forecast.md).

## Sleep

The board uses light sleep: the processor stops whenever both tasks wait, and the memory stays on. Deep sleep uses less, but it clears the memory, and the airtime of the last hour and the alarm that someone silenced would have to be stored somewhere. Whether light sleep is enough for 48 hours on batteries (CC-04) has to be measured in gates 1 and 4.

## Pins

Taken from the documentation of the makers. Check them on the first board.

| Pin | Use |
| --- | --- |
| GPIO2 | Probes, with a resistor of 4.7 kΩ to 3.3 V. The adapters of the probes have 10 kΩ each, which may be enough: check at gate 1 |
| GPIO3 | Display select |
| GPIO4 | Button, to ground |
| GPIO5 | Light |
| GPIO6 | Buzzer, which sounds while the pin is low, with a resistor of 4.7 kΩ to 3.3 V |
| GPIO7, 8, 9 | SPI clock, data in, data out. Shared by radio and display |
| GPIO38 to 42 | Radio: receiver on, interrupt, busy, select, reset |
| GPIO1 | Battery voltage, halved by two resistors of 1 MΩ, with 100 nF to ground |
| GPIO44 | Lid switch, to ground when the lid is closed |

## Buzzer (CC-10)

The buzzer is a [module with its own transistor](https://www.tinytronics.nl/en/audio/speakers/buzzers/active-buzzer-module-5v). It sounds while its signal pin is low.

Power it from 3.3 V. The shop calls it a 5 V module but lists 3.3 to 5.5 V. With 5 V, a high pin of 3.3 V would probably not switch it off completely, and the module could put more than 3.3 V on the pin, which the chip is not made for. It will be less loud on 3.3 V. Gate 4 has to show whether people still hear it.

What the pin does when nobody controls it:

- **Power on.** The [datasheet](https://documentation.espressif.com/esp32-s3_datasheet_en.pdf) (table 2-2) lists a low level of about 60 µs on GPIO6. That is too short to hear as a beep.
- **Start and restart.** The pin is an input until the program sets it up. The resistor to 3.3 V keeps the buzzer silent in that time. The program sets the high level before it makes the pin an output.
- **Light sleep.** The pin keeps its level.

## Lid switch (CC-06)

A reed switch has two thin strips of metal that touch when a magnet is near. The magnet is in the lid. A closed lid connects the pin to ground, so a broken wire looks like an open lid and gets noticed.

A level counts after 200 ms, because contacts bounce and a bump can move the magnet. An opening between two readings goes into the next record, also when the lid is closed again by then. The display says LID OPEN within a second. The lid gives no sound.

A closed lid lets about 70 µA through the pull-up resistor of the chip. That is some 3 mAh in 48 hours.

## The emulator

QEMU is a program that imitates a chip and runs the same compiled code. Espressif's version has the flash, serial ports, timers, watchdog and SHA-256 of the ESP32-S3. Its pins and its general SPI bus don't work, so the simulated probes, radio chip and display are compiled into the program, below the drivers.

The watchdog needs help too. QEMU copies its settings only when the program writes a bit that the ESP32-S3 doesn't have, so with ESP-IDF alone it never goes off. The emulator program writes that bit once at the start. The timeout, the restart and what the logger does afterwards are the real code.

`cold_chain_bench` on the host plays the rest: the cool box, the gateway's side of the radio, a finger on the button, and the power cable. It pulls the power by killing QEMU, and keeps the file with the flash. The Python gateway receives the records from it, and exports the signed report at the end.

The emulated chip skips the time in which it only waits, so a trip of hours takes minutes. That works only when both processor cores wait. The board leaves the second one off, but QEMU always runs it, so the emulator program puts it to sleep first.

`gateway/tests/test_emulator.py` has the tests. GitHub runs them at every push.

## Known limits

- **Real pins, SPI, sleep and USB** were compiled, but never ran.
- **The buzzer** has not been tried on 3.3 V, and its transistor is not described by the shop.
- **The lid switch and the battery measurement** have only run with simulated pins. The emulator has no ADC, the part of the chip that measures a voltage. The level of the [battery warning](battery.md) is an estimate.
- **While old records are being sent**, up to a quarter of a minute, the menu reacts late. The button still stops the sound.
- **After a restart the display counts every reading as not sent**, until the gateway answers. That takes two or three minutes.
- **The display needs a changing signal every second.** During a hang it gets none for 30 seconds.
