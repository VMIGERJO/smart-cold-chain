# M3 test report

Date: 28 December 2026. Scope: sending records from the device to a gateway over a simulated radio, on a Mac. All 150 tests pass, with checks for memory errors and undefined behaviour switched on.

The simulated radio keeps every message on the air for the calculated time. It can be out of reach, lose messages, flip bits and fail to send. It knows nothing about distance, walls or other transmitters. All results here are simulated.

| Requirement | Test | Result |
| --- | --- | --- |
| CC-05 | One record a minute for ten hours | Each arrived within its own minute |
| CC-05, CC-09 | An hour out of reach after two hours of recording | No gaps. All 61 waiting records arrived in the first minute back in reach |
| CC-05, CC-09 | A day out of reach, 1,440 records | No gaps. Caught up in 4 hours and 39 minutes, within the duty cycle |
| CC-05, CC-09 | 20 runs of 25 hours, with 20% of messages lost, 10% damaged, outages, and restarts on both sides | No gaps in any run, and never a wrong record at the gateway |
| CC-05 | 100 power cuts while a record was being stored | The gateway has exactly what the log has |
| CC-05 | Records damaged in the log before they were sent | The others arrive, and the gateway sees which are missing |
| CC-05 | A gateway that cannot store, or that lost everything | Nothing confirmed that isn't stored. Everything is sent again |
| CC-05 | The log was erased, or its last record disappeared after it was sent | Noticed. The two logs are not mixed |
| CC-06 | Every field of a record, after the radio | The same as in the log |
| CC-09 | Airtime for spreading factors 7, 9, 10, 11 and 12 | The same as calculated separately |
| CC-09 | 50 random runs of 12 hours that send as much as they can, with restarts | At most 36 s in every possible hour, and more than 34 s in the busiest |
| CC-09 | A device that restarts every 25 seconds, for five hours | Within the limit |

The duty cycle is checked by the simulator, which adds up the messages itself and does not use the code under test.

To check that the tests can fail, 29 faults were put in the code one at a time, such as a skipped hash check or a gateway that ignores its airtime. The tests caught 28. The last one made the log read one record twice, which changes no result.

## Not proven yet

- Range, with the box open and closed, and a real outage of an hour (hardware gate 3).
- That the real radio needs the airtime that was calculated, and stays at or below 25 mW e.r.p.
- How often real messages are lost, and whether spreading factor 9 is the right choice.
- Battery use of the radio.
- The driver for the real radio. It is planned for M7, tested against a mock.
- Security: messages are neither encrypted nor signed.
