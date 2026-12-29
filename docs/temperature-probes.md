# Temperature probes

Two DS18B20 probes share one data wire: one in the load, one for the outside air. The driver reports a temperature only when it is fresh and checked. In every other case it stores the reason instead (CC-06).

## One wire, two probes

1-Wire is a bus: several devices on one data wire, where the board always speaks first. Each probe has a unique number from the factory, and the driver calls a probe by that number. Swapping the two plugs therefore cannot swap load and air.

Both probes measure at the same time, so one wait of 750 ms covers both.

Each bit is a low pulse on the wire, and its length is the value. `PinOneWire` makes those pulses with a plain pin. During a pulse nothing else may use the processor, because 20 µs too late is a wrong bit. The simulated wire checks every pulse against the datasheet.

The numbers are learned once: plug in one probe and give the command `probe load` or `probe air` over USB, see [the firmware](firmware.md).

## What is stored when something fails

| Status | Meaning |
| --- | --- |
| Ok | A new temperature with a correct checksum |
| Missing | No answer: unplugged, broken, or the wire is shorted |
| Checksum error | Three answers in a row arrived damaged |
| Not measured | The probe answered, but without a new measurement |
| Out of range | Outside -55 to 125 °C |

## Wrong values that look right

These three have a correct checksum, so each needs its own check.

- **85 °C.** A probe that has just started holds this value. The driver refuses exactly 85.00 °C, even if it is real.
- **The previous temperature.** A probe that missed the start command still holds its old value. The driver checks that the probe reports itself as busy right after the start.
- **0 °C.** On a shorted wire every bit reads as zero, and so does the checksum of zeros. The driver also checks the settings byte, which is never zero.

## Known limits

- The probes need their own power wire. A probe powered from the data wire cannot report that it is busy.
- The checksum has 8 bits. It catches every change of up to three bits, but about 1 in 256 badly scrambled answers would still pass.
- The driver starts the second probe while the first is measuring. The simulator allows this, but the datasheet does not say it outright, so it has to be checked on real probes.

The behaviour comes from the [DS18B20 datasheet](https://cdn.sparkfun.com/datasheets/Sensors/Temp/DS18B20.pdf). The simulated probes in `tests` follow the same commands.
