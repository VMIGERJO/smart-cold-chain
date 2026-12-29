# Trips and alarms

A trip starts with an empty log and one set of limits. Each device numbers its own trips from 1, so a logger can go on sending after its log was erased.

## Trip (CC-05)

A trip is 32 bytes. Numbers are stored lowest byte first.

| Bytes | Field |
| --- | --- |
| 0 | Marker, always `0x7C` |
| 1 | Layout version, now 1 |
| 2 | Flags: bit 0 when the clock had been set, bit 1 when the readings are simulated |
| 3 | Profile |
| 4-7 | Number |
| 8-11 | Start, in seconds since 1970, or since power-on if the clock was not set |
| 12-19 | Device ID |
| 20-21 | Low limit, in hundredths of a °C |
| 22-23 | High limit |
| 24-25 | Seconds between two readings |
| 26-31 | Spare |

The first record of a trip is linked to the SHA-256 of these bytes. All records of the trip therefore depend on its number and limits, and nobody can change a limit afterwards without breaking the chain. That hash is also the name of the trip at the gateway.

## Starting a trip

Starting erases the log, which takes several steps. `TripKeeper` writes "starting" to a flash area of its own, erases the log, and then writes "started". After a power cut, `Resume` sees how far it came and finishes the job, so a log never holds records of two trips.

The trips have two sectors that take turns. One is erased only when the other holds the newest trip.

`Logger::StartTrip` refuses while the gateway has not confirmed every record, because erasing would lose them. The caller can insist, for a gateway that is gone for good.

## Profiles (CC-02)

| Profile | Limits |
| --- | --- |
| Cold storage | 2 to 8 °C |
| Red cells and whole blood | 2 to 6 °C |
| Platelets | 20 to 24 °C |

The limits were chosen with reference to AMedP-1.20, edition A version 1 (February 2022). That is the newest edition found in December 2026.

## Alarm (CC-03, CC-08, CC-10)

`AlarmMonitor` compares each reading with the limits and uses nothing else. The logger does this before it stores or sends, so the alarm works when those fail.

- The first reading outside the limits starts the alarm. The limits themselves are allowed.
- It ends when the load is 0.20 °C inside the limits. Otherwise a load near a limit would start and stop it all the time. This is called hysteresis.
- Three failed readings in a row give an alarm too. One failed reading often has no lasting cause.
- A probe that fails during a temperature alarm does not end it.
- Someone can silence the sound. Light and text stay until the alarm ends, and a new alarm sounds again.
- Without an alarm, the display can show a warning from the [forecast](forecast.md). The alarm never depends on it.
- Every record says which alarm was on. After a restart the logger continues with that of the last record.

The low alarm at 2 °C has to come before the load is below 1 °C (CC-03). With a reading every minute that holds while the probe is at most 0.5 °C off and the load cools by at most 0.5 °C a minute.

## Known limits

- Whether people hear and see the alarm is for hardware gate 4. [The firmware](firmware.md) drives a buzzer, a light and a display, but so far only simulated ones.
- If the "started" slot is damaged before the first record is stored, the log is erased once more. It was empty.
- A trip that starts before the clock is set counts its start from power-on.
