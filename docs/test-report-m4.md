# M4 test report

Date: 28 December 2026. Scope: trips, alarms, the gateway program, the dashboard and the signed report, on a Mac and on GitHub. All tests pass: 213 in C++, with checks for memory errors and undefined behaviour switched on, 58 in Python and 33 for the demo.

The cool box is a simple curve. Probes, flash and radio are simulated too, so all results here are simulated.

| Requirement | Test | Result |
| --- | --- | --- |
| CC-02 | Each profile, at its limits and one hundredth of a degree outside them | Alarm outside, none at the limit |
| CC-03 | A load that cools by up to 0.5 °C a minute, with a probe that is 0.5 °C off | Alarm before 1 °C |
| CC-05 | Power cut at every kind of step while a trip starts, with full and empty sectors | The old trip with all its records, or the new one with none |
| CC-05 | A new trip while the gateway misses records | Refused |
| CC-05 | A new trip after the log was erased | Sent. The gateway keeps the old trip as well |
| CC-05 | Whole trip of 7 hours through all parts, with an open lid, a radio outage and 20 minutes without power | Only the minutes without power are missing |
| CC-05 | Every bit of a stored record changed, one at a time | Always noticed |
| CC-05 | Every character of a report changed, one at a time | Always noticed |
| CC-05 | A report with a key that isn't trusted, another kind of signature, or a summary that doesn't follow from the records | Refused |
| CC-05 | Changes and deletions in the database | Refused. A change made around that is noticed when the trip is opened |
| CC-06 | The same bytes read by the C++ and the Python code | The same values |
| CC-08 | Alarm out of reach, after a power cut and with a failing probe | Given |
| CC-10 | Sound, light and text when an alarm starts and after it is silenced | As designed, in the code only |
| DEMO-01 | The dashboard's data for that trip, and a report checked by the command line | Correct. A changed report is refused |
| DEMO-02 | The gateway's Python code inside the demo | Reads the same temperatures as the device stored |

A day out of reach now takes 4 hours and 58 minutes to catch up, 19 more than in M3, because a record is one byte longer on the radio.

To check that the tests can fail, 49 faults were put in the code one at a time. The tests caught 45. Three new tests catch the other four: a damaged question by radio, a skipped number in the chain, and readings exactly at a limit.

## Not proven yet

- That people hear, see and understand the alarm (hardware gate 4). Buzzer, light and display have no drivers yet.
- Any of this on a real board. The firmware compiles with a flash area for trips, and nothing more.
- The connection to a real gateway board over USB. A program on the same computer takes its place.
- More than two loggers for each gateway. Its duty cycle doesn't allow more at one message a minute.
- How the dashboard behaves with months of trips.
- Security: radio messages are not signed, the signing key is a plain file, and there is no sign-in.
- That the alarm for CC-03 comes in time in a real box. The cooling speed is an assumption until gate 5.
