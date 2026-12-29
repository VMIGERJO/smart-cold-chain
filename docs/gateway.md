# Gateway and signed report

The gateway has two parts. A board receives the radio messages, and a Python program on a computer stores the records, shows the dashboard and exports reports. The program is in [`gateway`](../gateway/README.md).

## Between board and computer

They exchange lines of text over a USB cable. Bytes are written as hexadecimal digits.

| Board | Computer |
| --- | --- |
| `trip <32 bytes>` | `at <hash of the trip> <next number> <last hash>` |
| `record <64 bytes> <hash before it>` | `saved <hash of the record>` |
| `time` | `time <seconds since 1970>` |
| Anything the computer refuses | `no` |

The computer checks every hash itself and answers `saved` only after SQLite has written the record to disk. The board then confirms it to the device. A record that gets no answer stays in the device and comes again.

The Python code that reads trips and records was written apart from the C++ code, and the tests compare both with the same bytes.

## Storage

Triggers in the database refuse every change and deletion. Someone with the file can remove them, so the chain of hashes is checked again each time a trip is opened. Every export is noted with its time and hash.

## Report

A report is a JSON Web Signature (RFC 7515) with an Ed25519 key, named as in RFC 9864. It holds:

- the original bytes of the trip and every record,
- the hash before each gap, if records are missing,
- a summary with the extremes, alarms and periods without readings,
- whether the trip was simulated.

From a logger that records them, the summary also has the openings of the lid, the last battery voltage and since when the battery was low. Reports from before that still match, because their records don't have these fields.

A check goes in this order: is the key trusted, does the signature match, does the chain of hashes hold, and does the same summary follow from the records? The report cannot choose another kind of signature or bring its own key.

The hashes alone don't stop someone who recalculates all of them. The signature does, because that needs the private key.

The mean kinetic temperature is one temperature with the same effect as the whole trip, calculated with 83.144 kJ/mol. It is there for information and never cancels an alarm. The program doesn't say whether a load can still be used. That is for the responsible pharmacist.

## Known limits

- **The key is a file without a password.** Only its own user can read it. Someone who takes over that account can sign anything.
- **The time in the report comes from the computer.** No outside party confirms it.
- **The signature covers what the gateway received.** The messages by radio are encrypted and checked with a key that both boards have. Someone who takes that key from a board could send false records, see [the radio link](radio-link.md).
- **There is no sign-in.** The program only listens on the computer itself.
- **Nobody replaces or withdraws keys yet.** Whoever checks a report has to get the public key in a way they trust.
- The program reads the USB port of a gateway board (`--serial`), but no real board was ever on it. The tests use a pseudo-terminal, which is a cable in software.
- EU GMP Annex 11, about computerised systems, is being revised. A draft was published in July 2025, and no final text was found in December 2026. The design doesn't refer to it.
