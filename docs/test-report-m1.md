# M1 test report

Date: 28 December 2026. Scope: two simulated temperature probes and the record log on simulated flash, on a Mac. All 75 tests pass, with checks for memory errors and undefined behaviour switched on.

The flash simulator only lets a write clear bits, stops at any byte and leaves random half-written bits behind. The simulated probes answer the real DS18B20 commands and can fail. All results here are simulated.

## Record log

| Requirement | Test | Result |
| --- | --- | --- |
| CC-05 | 100 random power cuts in one log, repeated with 20 different random sequences | No confirmed record lost or changed in 2,000 cuts |
| CC-05 | A cut at each byte of a write, 20 variants each | No loss in 1,300 cuts. The log still works afterwards |
| CC-05 | A cut at each sector while erasing | The oldest records stay in order. A second erase completes |
| CC-05 | Each of the 512 bits of a stored record flipped in turn | Every change reported |
| CC-05 | A write that did not stick, and a failed check after a write | Reported. Nothing confirmed is lost |
| CC-05 | A full log | New record refused, old ones kept |
| CC-06 | Every field stored and read back, exact byte layout | Pass |

To check that the tests can fail, six faults were put in the log one at a time, such as reusing a half-written slot or skipping the hash check. The tests caught all six.

## Temperature probes

| Requirement | Test | Result |
| --- | --- | --- |
| CC-05, CC-06 | 100 random power cuts while the probes also fail at random, repeated with 20 different random sequences | No confirmed record lost or changed in 2,000 cuts. Every load temperature stored as ok was right |
| CC-01 | The example temperatures from the datasheet, and every hundredth of a degree from -10 to +50 °C | The calculation adds at most 0.04 °C. This says nothing about the accuracy of a real probe |
| CC-06 | Unplugged before or during a measurement, shorted wire, lasting noise | Stored with the reason, never as a temperature |
| CC-06 | Restarted probe (85 °C), missed start (old value), short during a read (0 °C) | Not stored as a temperature |
| CC-06 | One probe fails | The other still works |

Ten faults put in the driver one at a time, such as skipping the checksum or swapping the probes, were all caught.

## Firmware build

GitHub builds both programs for the ESP32-S3 at every push, with ESP-IDF 6.0.3.

| Program | Contents | Result |
| --- | --- | --- |
| `logger` | The record log on real flash calls | Builds, 166,417 bytes |
| `stack_check` | The record log with RadioLib 8.0.0 and esp-tflite-micro 1.4.4 | Builds. Not meant to run |

A build shows that the parts fit together, not that they work on a board.

## Defect found

If a write succeeded but the check after it failed, the next confirmed record was lost at the following restart. A test now covers this, and the log asks to be mounted again after a failed write.

## Not proven yet

- Power cuts on a real board. Real flash can leave a bit that reads differently from one moment to the next, which the simulator does not imitate.
- Real probes: accuracy, wiring and noise, and starting one probe while the other measures. This is for hardware gates 1 and 2.
- The code that puts the 1-Wire signals on a pin of the chip. It comes with the first board. Until then the `logger` program stores every reading as missing.
- Loss through radio failure, the third part of CC-05. That is M3.
- Mount time and battery use on the chip.
- MISRA C++:2023. The compiler warnings and Clang's static analyser are clean, but no MISRA checker has run.
