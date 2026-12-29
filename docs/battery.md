# Battery warning

The logger runs on three AA cells in a row, Energizer L91 (lithium iron disulfide). It measures their voltage every minute, stores it in the record and warns when they are nearly empty (CC-04). LOW BATTERY appears on the display and in the records, without sound. An alarm or an early warning about the temperature comes first on the display.

**How sure is the level? Not very.** It was read from one printed graph and never tested on real cells. Gate 4 has to empty a real pack.

## Why it is difficult

Most batteries lose voltage steadily. These cells keep nearly the same voltage until the end and then drop fast, so a reading halfway says little about what is left. A percentage on the display would be a guess, and there is none.

The [handbook of the maker](https://data.energizer.com/pdfs/lithiuml91l92_appman.pdf) (Form 12004-A, page 13, figure 14) has a graph for a steady 1 mA at 21 °C. Read by eye:

| Hours | One cell | Three cells |
| --- | --- | --- |
| First half | 1.7 V | 5.1 V |
| 2,000 | 1.58 V | 4.74 V |
| 3,000 | 1.50 V | 4.50 V |
| 3,300 | 1.45 V | 4.35 V |
| 3,480 | 0.8 V | 2.4 V |

## The level

The warning comes after three readings in a row below 4.35 V. On the graph some 150 mAh is left then. The logger is estimated to use 1.7 mA on average, so that is about three days, and a trip of 48 hours takes about 82 mAh. Neither figure was measured.

It goes away only at 4.65 V, which takes new cells. One low reading is not enough, because the voltage dips for a moment when the radio sends. After a restart the logger continues with the warning from its last record.

## What can shift it

- **Cold.** A cold cell gives a lower voltage, so the warning comes early. By how much at 1 mA is not in the graph.
- **Short pulses.** The graph is for a steady current. The logger uses little most of the time and more when it sends.
- **The measurement.** Espressif [measured](https://developer.espressif.com/blog/2025/08/adc-performance/) up to 30 mV too low on this chip after its own correction. The resistors halve the voltage, so that becomes 60 mV on the pack. Two resistors of 1% can add 44 mV either way. Together the warning can come anywhere from about 4.31 to 4.45 V.
- **Other cells.** Alkaline AA cells start lower, at about 4.8 V for three, and pass 4.35 V when much of their charge is left. The warning then comes far too early.

## Measuring without emptying it

The pack can give 5.4 V and the pin takes 2.9 V, so two resistors of 1 MΩ halve it. They use 2.6 µA all the time. With such large resistors the pin needs a small store of charge, a capacitor of 100 nF. The logger takes the average of 16 measurements.
