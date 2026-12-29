# Record log

The log keeps every confirmed reading through a power cut, reset or empty battery (CC-05). `Append` returns `kOk` only after the record is in flash and has been read back. From then on it stays.

## How flash behaves

Flash can turn a bit from 1 to 0 one write at a time, but back to 1 only by erasing a whole 4,096-byte sector. Power can fail halfway through a write, which leaves a slot with some bytes written and some not. The log therefore only ever adds to the end, and never changes what is there.

## Record (CC-06)

Each record is 64 bytes. Numbers are stored lowest byte first.

| Bytes | Field |
| --- | --- |
| 0 | Marker, always `0xCC` |
| 1 | Layout version, now 4 |
| 2 | Flags. Bit 0: the clock had been set. Bits 1 and 2, the lid since the record before: 0 unknown, 1 closed, 2 opened. Bit 3: the [battery](battery.md) is low |
| 3 | [Alarm](trips.md) after this reading: 0 none, 1 too cold, 2 too warm, 3 no reading |
| 4-7 | Sequence number |
| 8-11 | Time in seconds since 1970, or since power-on if the clock was not set |
| 12-19 | Device ID |
| 20-23 | Load sensor: hundredths of a °C, status. Byte 23 is the battery voltage in steps of 25 mV, or 0 |
| 24-27 | Air sensor: hundredths of a °C, status, spare |
| 28-29 | Number of the [calibration](calibration.md) that corrected the load temperature, or 0 |
| 30-31 | The same for the air temperature |
| 32-63 | SHA-256 of the previous record's hash followed by bytes 0-31 |

Version 1 had zeros in bytes 28-31, so its records are read as not calibrated. Versions 1 and 2 had a zero in byte 3. Versions 1 to 3 had zeros for the lid and the battery. A log can hold records of version 3 and 4 after an update, and the gateway reads both.

Because each hash includes the one before, changing a record breaks the link to the next. The first record is linked to the hash of its [trip](trips.md). The size is a multiple of 32 because encrypted flash on the ESP32-S3 is written in blocks of 32 bytes.

## After a restart

`Mount` reads all slots and checks every link.

- An unfinished write is skipped and counted as torn. Its reading was never confirmed. The next record links to the last intact one.
- A record that changed after it was stored is counted as damaged. If the damage is in its data, only that record is lost. If it is in its hash, the next record is lost as well, because it can no longer be checked.

## Choices

- **A full log refuses new records.** It never overwrites old ones. The 4 MB partition holds 65,536 records, which is 45 days at one a minute.
- **After a failed write the log must be mounted again.** The slot may hold nothing, half a record or a whole one, and only a scan can tell. Continuing without a scan could lose the next record.
- **Erasing starts at the end**, so a power cut leaves the oldest records in order.

## Known limits

- If the very last record is damaged after it was stored, it looks the same as an unfinished write and is counted as torn. If the record was already sent, the [radio link](radio-link.md) shows the difference.
- The hashes detect accidents and simple edits. Someone who can rewrite the whole flash can also calculate new hashes. The [signed report](gateway.md) covers what has reached the gateway.
- `Mount` reads the whole partition. How long that takes on the chip, and what it costs in battery at every wake-up, is not measured.
