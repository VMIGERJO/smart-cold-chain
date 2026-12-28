# M2 test report

Date: 28 December 2026. Scope: measuring, checking, applying and storing a three-point calibration, on a Mac. All 102 tests pass, with checks for memory errors and undefined behaviour switched on.

The probes, their errors and the reference readings are invented. The simulated reference is always exactly right, which no real thermometer is. All results here are simulated.

| Requirement | Test | Result |
| --- | --- | --- |
| CC-01 | 1,000 simulated probes, each up to about 2 °C off along a curve, calibrated at -10, 20 and 50 °C and checked at every tenth of a degree between | Before: 763 were somewhere more than 0.5 °C off. After: never more than 0.13 °C |
| CC-01 | Correction at the three points, between them and outside them | As calculated by hand |
| CC-01 | A warmer reading never comes out colder | Pass, with steep corrections |
| CC-01 | Points in the wrong order, too close together, more than 2 °C off or without a date | Refused |
| CC-01, CC-06 | A point measured while the temperature moves, or with an unplugged probe | Refused |
| CC-05 | A power cut at each byte of storing a new calibration, 20 variants each | The old or the new calibration in 1,300 cuts, never a mix. The store still works afterwards |
| CC-05 | Each of the 512 bits of a stored calibration flipped in turn | Every change noticed. The calibration before it is used |
| CC-05 | A write that did not stick, a failed read, a full store | Reported. Nothing stored earlier is lost |
| CC-06 | Each record holds the number of the calibration that corrected it | Pass. Records from M1 are still readable |

To check that the tests can fail, 18 faults were put in the code one at a time, such as a correction with the wrong sign or a skipped hash check. The tests caught all 18.

The demo runs the same code in the browser, including a calibration that is still there after a power cut.

## Not proven yet

- CC-01 on real probes. That needs a reference thermometer at three points (hardware gate 2), and the uncertainty of that thermometer comes on top of the figures above.
- Whether ten readings within 0.13 °C are steady enough in a real water bath.
- How far a real probe drifts between calibrations.
- The `logger` program has room for calibrations in its partition table, but does not use them yet. That comes with the code for the 1-Wire pin.
