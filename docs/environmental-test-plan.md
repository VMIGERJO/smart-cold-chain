# Environmental test plan

How the finished logger will be tested against cold, heat, damp, rain, drops and vibration. Nothing in this plan has been run. Gate 7 does that, after the device works on a desk (gate 4).

The tests are designed with reference to MIL-STD-810H Change 1 (2022) and STANAG 4370 edition 8 (2025), checked on 29 December 2026. They are done at home with a freezer, a warm box and a garden hose, so they find weak points in one prototype. They are not a formal test campaign, and a pass here says nothing about compliance with those standards.

## What the device goes through

Both standards start with a life cycle profile: what happens to the equipment, where and for how long. The tests follow from it. This one is invented for a logger that travels with a cool box.

| Stage | How long | What it meets |
| --- | --- | --- |
| Shelf | Months | 5 to 35 °C, dry. Batteries in or out |
| Packing | An hour | From a warm room to the cool box and back. Wet and gloved hands. Falls from a table |
| Road and air transport | Up to 12 hours | Vibration, -10 to +50 °C in a parked vehicle or aircraft hold |
| Waiting outside | Up to 12 hours | Rain, sun, cold nights. Water vapour that condenses when the box comes back inside |
| Return | An hour | Hose or cloth, disinfectant |

The electronics box sits on the outside of the cool box. Only the load probe and its cable are inside.

The working range is -10 to +50 °C. That is the range in CC-01, and AAMedP-1.1, the NATO publication on medical equipment for air evacuation, uses the same one. Storage is not tested outside it.

## Before and after every test

A test needs the same check on both sides, or a fault that was there already gets the blame.

1. `status` over USB: records, torn and damaged slots, clock. Write the numbers down.
2. Load probe in stirred ice water, next to the reference thermometer. The difference stays within 0.5 °C (CC-01).
3. Warm the load probe above its limit. Buzzer, light and text all start (CC-10), and the button stops the sound.
4. The gateway receives every record of the test, and the exported report is valid (CC-05, CC-06).
5. Look at the outside, then open the box: water, cracks, loose parts, corrosion. Take a photo.

The logger runs during every test, on a trip of its own. A gap in the records is a failure, and the report of that trip goes with the results.

## Tests

Run them in this order. Vibration and drops can open a seal, and only the rain test after them shows it.

| ID | Test | Reference | How | Pass |
| --- | --- | --- | --- | --- |
| ENV-01 | Heat, working | 810H method 501 | Whole logger at +50 °C for 4 hours in an insulated box with a small heater and its own thermostat, reference thermometer beside it | No gap in the records, display readable, all checks pass |
| ENV-02 | Cold, working | 810H method 502 | Whole logger at -10 °C for 4 hours in a freezer. The air probe reads the freezer | As ENV-01. The buzzer is as loud as before at 1 m, by a phone app |
| ENV-03 | Fast change | 810H method 503 | From the freezer at -10 °C to a room above 20 °C within a minute, 3 times, an hour on each side | No water inside, no false alarm from the load probe |
| ENV-04 | Damp | 810H method 507 | 5 days in a closed box above a tray of water, warm by day and cool by night | No drops inside, no corrosion, probe readings unchanged |
| ENV-05 | Vibration | 810H method 514 | Strapped to the cool box in a car over 2 hours of normal and bad roads. A phone records the acceleration | No gap, no loose part, no restart in the log |
| ENV-06 | Drop | 810H method 516 | One fall on each of the 6 sides, from table height (75 cm) onto a wooden board | Works after each fall. A scratch is fine, a crack is not |
| ENV-07 | Rain | 810H method 506, IEC 60529 | 10 minutes of hose spray from all sides, first without electronics and with dry tissue inside (CASE-01), then with the working logger | Tissue dry both times |
| ENV-08 | Sun and gloves | Plan, CASE-04 and CASE-05 | Read the display through the lid in direct sunlight at arm's length. Use the button with thick gloves | Another person reads the temperature and stops the sound without help |

The reference numbers name the method that inspired each test. Durations and heights are our own choice, small enough for one prototype.

## What is most likely to fail

- **Batteries in the cold.** Their voltage drops, and the radio takes its largest current in a short burst. A restart during sending in ENV-02 points at this. The restart reason is in the log on the serial pins.
- **The cable gland.** The probe cable leaves through it, so it is tested wet (ENV-07) after it was shaken and dropped.
- **Condensation.** The box is closed in a warm room, and that air holds water that ends up on the coldest part. ENV-03 looks for it.
- **The probe connector.** Vibration can open a contact for a moment. The log shows that as a missing reading, and three in a row give the alarm.
- **The clock.** Its crystal runs slower when it is cold or hot. Compare the time of the logger with the computer after ENV-01 and ENV-02.

## Safety

The heater has its own thermostat, and someone stays near it. Lithium AA batteries stay below +60 °C, the maximum of their maker. A box that got wet or cracked is opened with the batteries out.

## Not in this plan

Low pressure in an aircraft, salt, sand, solar heating over days, and electromagnetic interference. An air evacuation service would ask for the first and the last, and those need a laboratory.

## Report

One page for each test: date, who did it, photos, the check before and after, the exported trip and what went wrong. A test that failed stays in the report, with the change that followed and the second run.
