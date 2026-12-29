# Radio link

The device sends each stored record to a gateway by LoRa, a slow radio technique with a long range. Records that cannot be sent wait in the [record log](record-log.md) and follow later (CC-05). All of this runs on simulated radios so far.

## How a record travels

1. The device stores a record, and only then sends it.
2. The gateway calculates the hash of the record again. That hash also covers the record before it, so it matches only if nothing is missing or changed.
3. The gateway stores the record and answers with the number of the next record it needs.
4. The device continues from that number.

After a restart or a message without an answer, the device first tells which [trip](trips.md) it is on and asks where the gateway is. That question is short, so an hour out of reach costs little airtime. Neither side has to remember anything else: the device doesn't write to its flash for the radio.

## Messages

Numbers are stored lowest byte first. The tag is the first 8 bytes of the hash of a record.

| Message | Bytes | Contents |
| --- | --- | --- |
| Question | 35 | Kind, the 26 bytes of the trip that are in use, tag of the trip |
| Records | 21 + 14 per record | Kind, device ID, number the gateway needs, tag of the last record, then 1 to 10 records |
| Records after a gap | 57 + 14 per record | The same, with the number of the first record and the full hash before it |
| Answer | 25 | Kind, device ID, number of the next record needed, tag of the record before it, the time |

The time is only in the answer to a question. A device uses it when nobody set its clock since it got power, and ignores it otherwise.

A record of 64 bytes travels as 14: time, two temperatures, two calibration numbers, one status byte and the alarm. The gateway knows the rest or can calculate it.

If the device finds a damaged record in its log, it skips it and says which numbers are missing. The gateway then has a visible gap.

## Airtime (CC-09)

The settings are designed with reference to ETSI EN 300 220-2 V3.3.1 (March 2025), and to Commission Implementing Decision (EU) 2025/105. For 868.0 to 868.6 MHz both allow at most 25 mW e.r.p. and a duty cycle of 1%, which is 36 seconds of transmitting in any hour. The limit counts for each transmitter, so the gateway has its own.

`DutyCycle` saves up airtime. Every hour adds 27 seconds, and at most 9 can be saved. No hour can then hold more than 36, whenever it starts. A device starts with nothing saved, so restarting again and again doesn't get round the limit. In the first minute there is only enough for the question, and the first record follows in the second.

| Situation, at spreading factor 9 and 125 kHz | Airtime |
| --- | --- |
| One record | 0.25 s |
| Ten records in one message | 0.82 s |
| Question | 0.25 s |
| Answer | 0.21 s |
| A normal hour, 60 records | 14.8 s for the device, 12.3 s for the gateway |

## The real radio

`LoraRadio` drives the SX1262 chip through RadioLib 8.0.0. The tests run that same library against a simulated chip that understands its SPI commands, and read the frequency, power and other settings back from it.

The chip sends with 13 dBm. The antenna is sold as 2 dBi, and e.r.p. compares with a dipole of 2.15 dBi, so 12.85 dBm or 19 mW leaves the antenna on paper. A second calculation of the airtime, by RadioLib, gives the same figures as ours for every message length.

After listening, the chip goes to sleep and keeps its settings. If a command fails, the next message starts the chip from the beginning.

## Choices

- **Spreading factor 9.** One step higher reaches further, but takes almost twice as long, and a record every minute would then use most of the airtime. The range test (hardware gate 3) can change it.
- **At most ten records in a message**, so a message takes less than a second. A longer one is lost more easily.
- **The device waits for a whole minute after a lost message.** Trying again at once would use up the airtime while the gateway is out of reach.

## Known limits

- **Messages are neither encrypted nor signed.** Anyone near can read them, and someone who builds their own radio could send false records or answers, or set the clock of a device that just got its batteries. The records in the device stay as they are.
- **One gateway can answer two devices** that each send every minute, because of its own duty cycle. More devices need answers in a band with a higher limit, or a longer time between messages.
- **Two devices that send at the same moment** disturb each other, and will do so again a minute later. There is no random delay yet.
- **If the last record in the log is damaged after it was sent,** the gateway has a record that the device doesn't. The device notices, reports `kDisagrees` and sends nothing more until the next trip.
- Records of layout version 1 cannot be sent. No board has ever stored one.
- The driver has only met a simulated radio chip. The power that really leaves the antenna is not measured, and neither is the range (hardware gate 3).
