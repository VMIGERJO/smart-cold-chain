"""Makes the signed report of a trip, and checks one.

A report is a JSON Web Signature (RFC 7515) with an Ed25519 key, so other software can check it too.
It holds the original bytes of every record. A checker therefore needs no trust in the summary: it
goes through the chain of hashes and works the summary out again.
"""

import base64
import binascii
import hashlib
import json
from collections.abc import Callable, Mapping, Sequence
from dataclasses import dataclass
from typing import Any

from cold_chain_gateway.records import (
    RECORD_SIZE,
    BadDataError,
    Record,
    Trip,
    hash_trip,
    read_chain,
)
from cold_chain_gateway.summary import summarise

FORMAT = "smart-cold-chain/trip-report"
VERSION = 1
ALGORITHM = "Ed25519"

# The platform supplies these. This code never contains its own cryptography.
Sign = Callable[[bytes], bytes]
Verify = Callable[[bytes, bytes, bytes], bool]  # public key, signature, data


class BadReportError(Exception):
    """The report must not be trusted. The message says why."""


@dataclass(frozen=True)
class CheckedReport:
    trip_id: str
    trip: Trip
    records: list[Record]
    made_at: int
    signed_by: str


def fingerprint(public_key: bytes) -> str:
    return hashlib.sha256(public_key).hexdigest()


def _to_text(data: bytes) -> str:
    return base64.urlsafe_b64encode(data).rstrip(b"=").decode()


def _to_bytes(text: object) -> bytes:
    if not isinstance(text, str):
        raise BadReportError("The file is not a trip report.")
    try:
        return base64.b64decode(text + "=" * (-len(text) % 4), altchars=b"-_", validate=True)
    except (binascii.Error, ValueError) as error:
        raise BadReportError("The file is damaged.") from error


def _to_object(data: str | bytes) -> dict[str, Any]:
    try:
        value = json.loads(data)
    except (ValueError, RecursionError) as error:
        raise BadReportError("The file is not a trip report.") from error
    if not isinstance(value, dict):
        raise BadReportError("The file is not a trip report.")
    return value


def make_report(
    trip_data: bytes,
    records: Sequence[bytes],
    gaps: Mapping[int, bytes],
    made_at: int,
    public_key: bytes,
    sign: Sign,
) -> str:
    """Raises BadDataError instead of signing records that are not intact."""
    trip, decoded = read_chain(trip_data, records, gaps)
    contents = {
        "format": FORMAT,
        "version": VERSION,
        "made_at": made_at,
        "simulated": trip.simulated,
        "trip": _to_text(trip_data),
        "records": _to_text(b"".join(records)),
        "gaps": {str(sequence): _to_text(previous) for sequence, previous in gaps.items()},
        "summary": summarise(trip, decoded),
    }
    header = _to_text(json.dumps({"alg": ALGORITHM, "kid": fingerprint(public_key)}).encode())
    payload = _to_text(json.dumps(contents, separators=(",", ":")).encode())
    signature = sign(f"{header}.{payload}".encode())
    return json.dumps(
        {"payload": payload, "protected": header, "signature": _to_text(signature)}, indent=1
    )


def check_report(text: str | bytes, trusted_keys: Sequence[bytes], verify: Verify) -> CheckedReport:
    """Raises BadReportError unless everything in the report is right."""
    envelope = _to_object(text)
    header = _to_object(_to_bytes(envelope.get("protected")))
    if header.get("alg") != ALGORITHM or set(header) != {"alg", "kid"}:
        raise BadReportError("The report has a kind of signature that is not used here.")
    keys = {fingerprint(key): key for key in trusted_keys}
    key = keys.get(header["kid"]) if isinstance(header["kid"], str) else None
    if key is None:
        raise BadReportError("The report was signed with a key that is not trusted here.")
    signed = f"{envelope['protected']}.{envelope.get('payload')}".encode()
    if not verify(key, _to_bytes(envelope.get("signature")), signed):
        raise BadReportError("The signature does not match. The report was changed after signing.")

    # From here on the contents come from a trusted gateway. The rest catches its mistakes.
    contents = _to_object(_to_bytes(envelope.get("payload")))
    if contents.get("format") != FORMAT or contents.get("version") != VERSION:
        raise BadReportError("The report has a version that this program does not know.")
    try:
        trip_data = _to_bytes(contents["trip"])
        joined = _to_bytes(contents["records"])
        gaps = {int(sequence): _to_bytes(text) for sequence, text in contents["gaps"].items()}
        made_at = int(contents["made_at"])
        if len(joined) % RECORD_SIZE != 0:
            raise BadReportError("The last record in the report is not complete.")
        records = [joined[i : i + RECORD_SIZE] for i in range(0, len(joined), RECORD_SIZE)]
        trip, decoded = read_chain(trip_data, records, gaps)
    except (AttributeError, KeyError, TypeError, ValueError) as error:
        raise BadReportError("The report is not complete.") from error
    except BadDataError as error:
        raise BadReportError(f"The records are not intact: {error}.") from error
    if contents.get("summary") != summarise(trip, decoded):
        raise BadReportError("The summary does not follow from the records.")
    if contents.get("simulated") is not trip.simulated:
        raise BadReportError("The report does not say correctly whether the trip was simulated.")
    return CheckedReport(
        hash_trip(trip_data).hex(), trip, decoded, made_at, signed_by=header["kid"]
    )
