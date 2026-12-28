# M5 test report

Date: 28 December 2026. Scope: the heat model of a cool box and the practice trips made with it, on a Mac and on GitHub. All tests pass: 242 in C++, with checks for memory errors and undefined behaviour switched on, 58 in Python and 43 for the demo.

**Everything here is simulated.** The heat model was compared with calculations, and with one figure from a product list. It was not compared with a real cool box.

## The heat model

| Test | Result |
| --- | --- |
| Heat that came in, against heat stored in packs and load, for 50 hours | Equal within 1 joule |
| Load temperature with melting ice, against a calculation by hand | Equal within 0.001 °C |
| Load without packs, against an exponential curve | Equal within 0.3 °C |
| Heat needed to melt all packs, against the textbook value | Equal within 1% |
| Less ice, thinner walls, an open lid, a warmer day or a lighter load | The load warms up sooner |
| Packs straight from the freezer | The load gets too cold |
| Time until 10 °C at 43 °C outside, for a carrier with the size and packs of [E004-094](https://extranet.who.int/prequal/immunization-devices/e004-094) in the WHO list | 23.6 hours. The list says 33 hours and 18 minutes |

The last result is the only one that involves a real product. The model is of the right order and warms up too soon. Part of the difference may be the inside of that carrier, which the list doesn't describe.

## The trips

| Requirement | Test | Result |
| --- | --- | --- |
| CC-02 | Trips for each profile | All three occur |
| CC-06 | Each line of the files, against the readings of the simulated device | The same, with failed readings left empty |
| CC-07 | Every trip is complete and in one set | Yes |
| CC-07 | Plans of 2,000 trips | No two are the same |
| CC-07 | Walls and loads in the set other-boxes | Outside the range of all other sets |
| CC-08 | The first breach, against the limits | The same minute |
| | The same seed, twice | The same files |

The 1,000 trips of seed 1 hold 1,096,562 readings:

| Set | Trips | Too cold | Too warm | Within the limits | Breach in the first 30 minutes |
| --- | --- | --- | --- | --- | --- |
| train | 600 | 162 | 231 | 207 | 3 |
| validation | 150 | 55 | 47 | 48 | 1 |
| test | 150 | 49 | 55 | 46 | 1 |
| other-boxes | 100 | 15 | 57 | 28 | 0 |

A breach in the first 30 minutes cannot be predicted 30 minutes ahead (CC-07), so M6 has to count those trips separately.

To check that the tests can fail, 44 faults were put in the code one at a time. The first tests caught 31. Six new tests catch the other 13, such as a wrong melting heat, a probe without its error, and a wrong minute in the file with plans.

## Not proven yet

- That a real cool box behaves like this. Most figures of the box are estimates (hardware gate 5).
- That a prediction trained on these trips works on real ones (gate 6).
- How often real trips go wrong. The share here follows from the chosen ranges.
