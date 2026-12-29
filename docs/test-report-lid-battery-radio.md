# Test report: lid switch, battery warning and encrypted radio

Date: 29 December 2026. Scope: the three parts that were still missing from the logger after M7. All tests pass: 454 in C++ with checks for memory errors and undefined behaviour switched on, 71 in Python, 59 for the demo and 11 in the emulator.

**No board was used.** The lid, the battery and the radio around the program are simulated.

## Lid switch (CC-06)

| What was checked | Result |
| --- | --- |
| Opening and closing between two readings | In the next record, once |
| 500 bumps of up to 150 ms with the lid closed | None counted as an opening |
| Four hours in the emulator, lid open from minute 60 to 130 | One opening in the trip summary, with the right times. LID OPEN on the display |

## Battery warning (CC-04)

| What was checked | Result |
| --- | --- |
| Three readings in a row below 4.35 V | LOW BATTERY on the display in the third minute, no sound |
| One or two low readings | No warning |
| New cells | The warning goes away |
| A restart with a low battery | The warning continues from the last record |
| A temperature alarm at the same time | The alarm stays on the display, and the records say that the battery is low |

These tests show that the logger acts on the level. Whether 4.35 V is the right one is not tested, see [battery warning](battery.md).

## Encrypted radio (CC-05, CC-09)

| What was checked | Result |
| --- | --- |
| AES-256-GCM | Same result as a published test case |
| Numbers of messages, over random restarts and lost messages | None used twice, in either direction |
| Power cut at every byte while the key or the session is stored | No session used twice |
| Old messages sent again, also after a restart of the gateway | Refused |
| Messages with a changed bit, or made with another key | Refused |
| Pairing in the emulator, over the simulated USB cable | Both sides report the same key |
| Records of the last firmware version, still in the log after an update | Sent and stored with their own version and hash |

A message with one record is on air for 0.33 seconds, against 0.25 before. A normal hour takes 19.7 of the 36 seconds that are allowed. After 24 hours out of reach, catching up took 358 minutes.

## Can the tests fail?

Eighteen faults were put in the new code one at a time, such as a counter that stands still, a gateway that forgets the last number and an old key that is not wiped. The tests noticed all eighteen.

## Size

The logger takes 433 kB of the 3 MB for programs, against 355 kB before. Most of the difference is the encryption and the voltage measurement.

## Not proven yet

- The lid switch and the voltage measurement on real pins, and whether the magnet keeps the switch closed on the road (gates 1 and 4).
- The level of the battery warning, and how long the logger goes on after it (gate 4).
- What the longer messages cost in battery and range (gates 3 and 4).
- Pairing two real boards.
- The encryption was not reviewed by anyone else.

Not built: encryption of the flash. Someone who holds a board can read its radio key.
