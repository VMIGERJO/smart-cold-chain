# M6 test report

Date: 29 December 2026. Scope: the forecast, a straight line to compare it with, and the alarm when the model fails. All tests pass: 280 in C++, with checks for memory errors and undefined behaviour switched on, 58 in Python and 47 for the demo.

**Every trip here is simulated.** The model learned from the same heat model that made the test trips, so these figures are probably better than on a real cool box.

## Forecast against a straight line (CC-07)

The settings were chosen on the validation trips. After that, both methods ran on the trips that were kept apart. The 600 new trips were made afterwards with another seed, because 149 trips leave a lot to chance.

| Trips | Method | Breaches warned 30 minutes ahead | False warnings | Trips without a mistake |
| --- | --- | --- | --- | --- |
| test, 149 | Straight line | 96 of 103 (93.2%) | 22 | 126 |
| | AI model | 99 of 103 (96.1%) | 15 | 135 |
| other-boxes, 100 | Straight line | 69 of 72 (95.8%) | 7 | 90 |
| | AI model | 71 of 72 (98.6%) | 4 | 95 |
| new, 596 | Straight line | 333 of 380 (87.6%) | 123 | 460 |
| | AI model | 343 of 380 (90.3%) | 57 | 507 |

One test trip and four new trips broke a limit in the first 30 minutes. They are not in the table.

CC-07 asks for 90%. The model reaches that in all three sets, but on the new trips only just: 342 of the 380 were needed. The straight line falls short there.

Average difference between forecast and reading, in °C:

| Trips | Method | 15 min | 30 min | 45 min | 60 min |
| --- | --- | --- | --- | --- | --- |
| test | Straight line | 0.055 | 0.095 | 0.145 | 0.203 |
| | AI model | 0.035 | 0.057 | 0.087 | 0.122 |
| new | Straight line | 0.055 | 0.094 | 0.142 | 0.197 |
| | AI model | 0.035 | 0.058 | 0.088 | 0.124 |

The model warned too late for 35 of the 37 breaches it missed in the new trips, and not at all for two. In 26 of the 37 the lid was open in the last hour. The logger can't see that, because the lid switch has no driver yet.

## The alarm without the model (CC-08)

| Test | Result |
| --- | --- |
| A model that fails, or answers with impossible temperatures | The same alarms and records as with a good one |
| Each of the 9,100 bytes of the model changed, one at a time | Refused every time |
| A model that is missing or cut short, or a hash that cannot be calculated | Refused |
| The compiled demo with a damaged model and an open lid | The alarm starts in the same minute |
| A restart | The forecast continues from the stored readings |

Before the model was checked with a hash, a changed byte crashed the test program.

To check that the tests can fail, 21 faults were put in the new code one at a time. One did not compile, 18 were caught, and two new tests catch the other two: a forecast without a trip, and a warning from forecasts that disagree.

## Not proven yet

- That the forecast works on a real cool box. Gate 6 decides that on real trips only, and the model stays in only if it beats the straight line there.
- That it is fast enough on the ESP32-S3, and what it does to the battery. GitHub compiles it for the chip, but nothing has run on one.
- That the watchdog restarts a logger whose model never finishes (M7).
- That people notice a warning without sound or light (gate 4).
