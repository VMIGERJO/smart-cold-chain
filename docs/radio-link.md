# Radio link

The device sends each stored record to a gateway by LoRa, a slow radio technique with a long range. Records that cannot be sent wait in the [record log](record-log.md) and follow later (CC-05). All of this runs on simulated radios so far.

## How a record travels

1. The device stores a record, and only then sends it.
2. The gateway calculates the hash of the record again. That hash also covers the record before it, so it matches only if nothing is missing or changed.
3. The gateway stores the record and answers with the number of the next record it needs.
4. The device continues from that number.

After a restart or a message without an answer, the device first asks where the gateway is. That question is short, so an hour out of reach costs little airtime. Neither side has to remember anything else: the device doesn't write to its flash for the radio.

## Messages

Numbers are stored lowest byte first. The tag is the first 8 bytes of the hash of a record.

| Message | Bytes | Contents |
| --- | --- | --- |
| Question | 9 | Kind, device ID |
| Records | 21 + 13 per record | Kind, device ID, number the gateway needs, tag of the last record, then 1 to 10 records |
| Records after a gap | 57 + 13 per record | The same, with the number of the first record and the full hash before it |
| Answer | 21 | Kind, device ID, number of the next record needed, tag of the record before it |

A record of 64 bytes travels as 13: time, two temperatures, two calibration numbers and one status byte. The gateway knows the rest or can calculate it.

If the device finds a damaged record in its log, it skips it and says which numbers are missing. The gateway then has a visible gap.

## Airtime (CC-09)

The settings are designed with reference to ETSI EN 300 220-2 V3.3.1 (March 2025), and to Commission Implementing Decision (EU) 2025/105. For 868.0 to 868.6 MHz both allow at most 25 mW e.r.p. and a duty cycle of 1%, which is 36 seconds of transmitting in any hour. The limit counts for each transmitter, so the gateway has its own.

`DutyCycle` saves up airtime. Every hour adds 27 seconds, and at most 9 can be saved. No hour can then hold more than 36, whenever it starts. A device starts with nothing saved, so restarting again and again doesn't get round the limit.

| Situation, at spreading factor 9 and 125 kHz | Airtime |
| --- | --- |
| One record | 0.25 s |
| Ten records in one message | 0.78 s |
| Question | 0.14 s |
| Answer | 0.19 s |
| A normal hour, 60 records | 14.8 s for the device, 11.1 s for the gateway |

## Choices

- **Spreading factor 9.** One step higher reaches further, but takes almost twice as long, and a record every minute would then use most of the airtime. The range test (hardware gate 3) can change it.
- **At most ten records in a message**, so a message takes less than a second. A longer one is lost more easily.
- **The device waits for a whole minute after a lost message.** Trying again at once would use up the airtime while the gateway is out of reach.

## Known limits

- **Messages are neither encrypted nor signed.** Anyone near can read them, and someone who builds their own radio could send false records or answers. The records in the device stay as they are.
- **One gateway can answer two devices** that each send every minute, because of its own duty cycle. More devices need answers in a band with a higher limit, or a longer time between messages.
- **Two devices that send at the same moment** disturb each other, and will do so again a minute later. There is no random delay yet.
- **If the last record in the log is damaged after it was sent, or the log is erased,** the gateway has records that the device doesn't. The device notices, reports `kDisagrees` and sends nothing more. A new trip therefore needs a trip number, which doesn't exist yet.
- Records of layout version 1 cannot be sent. No board has ever stored one.
- The driver for the real radio isn't written yet. It must also keep the power at or below 25 mW e.r.p., antenna included, and keep the saved airtime through deep sleep.
