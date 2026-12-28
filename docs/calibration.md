# Calibration

A calibration compares a probe with a reference thermometer at three temperatures. The device stores the differences and corrects each later reading with them (CC-01).

## Measuring a point

The probe and the reference sit in the same place, such as a stirred water bath. `MeasurePoint` takes ten readings and stores their average beside the reference temperature. It refuses the point if a reading fails, or if the readings are more than 0.13 °C apart, because then the temperature is still changing.

## Correcting a reading

Between two points the correction follows a straight line. Below the lowest point and above the highest it stays that of the nearest point. Extending the line would make the error grow with the distance.

The error of a probe is usually a curve, so a small error remains between the points. The points should span the range in use. The tests use -10, 20 and 50 °C, the range of CC-01.

All arithmetic is in whole hundredths of a degree and rounds once, at the end.

## Checks before storing

| Check | Reason |
| --- | --- |
| Points from cold to warm, at least 5 °C apart | Points that are close together enlarge small errors, and swapped points would turn the correction around |
| No correction above 2 °C | The DS18B20 may be 2 °C off at most. More points to a typing mistake or a broken probe |
| A date | Otherwise nobody can tell when the next calibration is due |

## Storage

Calibrations have their own 4,096-byte flash sector, which holds 64. Each takes 64 bytes, with numbers stored lowest byte first.

| Bytes | Field |
| --- | --- |
| 0 | Marker, always `0xCA` |
| 1 | Layout version, now 1 |
| 2-3 | Spare |
| 4-7 | Time in seconds since 1970 |
| 8-15 | Factory number of the probe |
| 16-27 | Three points: what the probe showed, then the reference, in hundredths of a °C |
| 28-31 | Spare |
| 32-63 | SHA-256 of bytes 0-31 |

- **A new calibration never replaces an old one.** After a power cut the device still has the old one, and if the write had finished it has the new one.
- **Each record names its calibration.** The number is the position in the sector, counted from 1. With it, the original reading can be worked out again to about a hundredth of a degree. Zero means not corrected.
- **A calibration belongs to one probe**, by factory number. A replacement probe starts without one.

## Known limits

- If the newest calibration is damaged after it was stored, the device goes back to the one before. The number in each record shows which was used, but nothing warns about it yet.
- The hash detects accidents. It doesn't stop someone who can write to the flash.
- The device does not warn when a calibration is old. That needs a real clock.
