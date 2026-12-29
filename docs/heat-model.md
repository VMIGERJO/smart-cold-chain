# Heat model and practice trips

The [forecast](forecast.md) has to learn from many trips, and there are no real ones yet. A heat model of a cool box makes them. **All these trips are simulated.** A model that trains on them may learn only this heat model, so hardware gate 6 judges the prediction on real trips alone.

## The box

`simulation/cool_box.cpp` divides the box into a few lumps that each have one temperature. This is called a lumped model.

- The ice packs. They stay at 0 °C while they melt, which takes 334 kJ for each kg. Packs from a freezer start colder.
- The load, split into an outer fifth and a middle. The probe is in the middle, so it notices a change late.
- The air inside. It holds almost no heat, so what flows in flows out at once.

Heat flows between them, and in from the outside through the walls. An open lid adds a second way in. The model calculates this every 5 seconds.

| Figure | Value | Where it comes from |
| --- | --- | --- |
| Heat for 1 °C in ice, water | 2.1 and 4.186 kJ/kg | Textbook |
| Heat for 1 °C in the load | 3.5 kJ/kg | Estimate: mostly water, with packaging |
| Leak through the walls | 0.3 to 0.9 W/°C | Estimate for foam boxes of 3 to 5 cm |
| Extra leak with the lid open | 2.5 to 6 W/°C | Estimate |
| Air to packs, air to load, inside the load, packs to load | See the code | Estimates |

## The trips

`cold_chain_practice_trips` first draws a plan for each trip, and then runs it. The probe driver and alarm of the device measure the box, so the readings have the steps, small errors and failures of the simulated probes.

| Part of the plan | Range |
| --- | --- |
| Profile | 60% cold storage, 20% red cells, 20% platelets |
| Load | 0.5 to 8 kg |
| Ice packs | 1 to 6 of 0.4 kg. One in five trips has them straight from the freezer |
| Packs for platelets | 0 to 8, with water at 20 to 24 °C |
| Length | 6 to 30 hours |
| Outside | A day average of 0 to 32 °C (platelets 12 to 32), with up to four stays indoors |
| Lid | Up to six openings of 1 to 12 minutes. In 15% of the trips it is also left open for 30 to 240 minutes |
| Probes | The load probe is up to 0.2 °C off. One in five trips has damaged answers |

These choices make about a third of the trips too cold and more than a third too warm. Real trips go wrong far less often, so a share of alarms on these trips says nothing about real ones.

## Four sets

Each trip belongs to one set as a whole. Two minutes of the same trip look alike, so a model that trained on one half would find the other half easy.

| Set | Trips | Use |
| --- | --- | --- |
| train | 600 | Learning |
| validation | 150 | Choosing between models and settings |
| test | 150 | The final result, once |
| other-boxes | 100 | A second test, with walls of 1.2 to 2.0 W/°C and loads of 10 to 15 kg, which no other set has |

The trip number decides the set. Making more trips therefore moves none of them.

## The files

`simulated-<set>.csv` has one line for each minute, with what the device would store:

| Column | Meaning |
| --- | --- |
| `trip`, `minute` | Trip number, and minutes since the start, from 1 |
| `load`, `air` | Hundredths of a °C. Empty when the reading failed |
| `load_status`, `air_status` | 0 is good. The other numbers are in [temperature-probes.md](temperature-probes.md), in the order of `SensorStatus` |
| `alarm` | 0 none, 1 too cold, 2 too warm, 3 no reading |

`simulated-trips.csv` has the plan and the first breach of each trip. A real device knows only the profile and its limits, so a prediction must not use the other columns.

The same seed makes the same files again on the same computer. On another kind of processor a rounding difference could change a reading by one step of the probe.

## Known limits

- No figure was measured on a real cool box. Gate 5 has to replace the estimates.
- The load never freezes in the model. That only matters below 0 °C, after the alarm.
- Air inside a real box is colder at the bottom. Sun on the box, damp air and a box on its side are missing too.
- Records don't say whether the lid is open, because the lid switch has no driver yet. A prediction sees only the temperatures.
