import base64
import json
from typing import Any

import pytest
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey

from cold_chain_gateway.keys import SigningKey, verify
from cold_chain_gateway.records import BadDataError
from cold_chain_gateway.report import BadReportError, check_report, make_report
from tests.build import START, TripBuilder, example, trip_bytes

KEY = SigningKey(Ed25519PrivateKey.from_private_bytes(bytes(range(32))))  # for tests only
OTHER_KEY = SigningKey(Ed25519PrivateKey.from_private_bytes(bytes(32)))


def report_of(trip: TripBuilder, key: SigningKey = KEY) -> str:
    return make_report(trip.trip, trip.records, trip.gaps, START + 9999, key.public, key.sign)


def encode(data: bytes) -> str:
    return base64.urlsafe_b64encode(data).rstrip(b"=").decode()


def decode(text: str) -> bytes:
    return base64.urlsafe_b64decode(text + "=" * (-len(text) % 4))


def signed_again(report: str, change: dict[str, Any]) -> str:
    """A report with other contents, signed by the real gateway after all."""
    envelope = json.loads(report)
    contents = {**json.loads(decode(envelope["payload"])), **change}
    payload = encode(json.dumps(contents).encode())
    signature = KEY.sign(f"{envelope['protected']}.{payload}".encode())
    return json.dumps({**envelope, "payload": payload, "signature": encode(signature)})


def test_a_report_can_be_checked() -> None:
    trip = example()
    checked = check_report(report_of(trip), [OTHER_KEY.public, KEY.public], verify)
    assert checked.trip.number == 1
    assert [record.load for record in checked.records][:4] == [500, 600, 700, 850]
    assert checked.made_at == START + 9999


def test_the_signature_follows_the_jws_standard() -> None:
    envelope = json.loads(report_of(example()))
    assert json.loads(decode(envelope["protected"]))["alg"] == "Ed25519"
    signed = f"{envelope['protected']}.{envelope['payload']}".encode()
    assert verify(KEY.public, decode(envelope["signature"]), signed)


def test_every_changed_character_is_noticed() -> None:
    trip = TripBuilder()
    trip.add()
    report = report_of(trip)
    envelope = json.loads(report)
    for name, text in envelope.items():
        for i, character in enumerate(text):
            changed = text[:i] + ("A" if character != "A" else "B") + text[i + 1 :]
            # The last character can hold bits that mean nothing.
            if decode(changed) == decode(text) and name == "signature":
                continue
            with pytest.raises(BadReportError):
                check_report(json.dumps({**envelope, name: changed}), [KEY.public], verify)


def test_a_key_that_is_not_trusted_is_refused() -> None:
    report = report_of(example(), OTHER_KEY)
    with pytest.raises(BadReportError, match="not trusted"):
        check_report(report, [KEY.public], verify)
    with pytest.raises(BadReportError, match="not trusted"):
        check_report(report, [], verify)


def test_the_report_cannot_choose_its_own_kind_of_signature() -> None:
    envelope = json.loads(report_of(example()))
    header = json.loads(decode(envelope["protected"]))
    for change in ({"alg": "none"}, {"alg": "HS256"}, {"crit": ["x"]}):
        protected = encode(json.dumps({**header, **change}).encode())
        with pytest.raises(BadReportError, match="kind of signature"):
            check_report(json.dumps({**envelope, "protected": protected}), [KEY.public], verify)


def test_cc05_damaged_records_are_never_signed() -> None:
    trip = example()
    trip.records[2] = trip.records[2][:20] + b"\x01" + trip.records[2][21:]
    with pytest.raises(BadDataError):
        report_of(trip)


# A faulty gateway could sign nonsense. The checker works everything out again.
def test_mistakes_of_the_gateway_are_noticed() -> None:
    trip = example()
    report = report_of(trip)
    contents = json.loads(decode(json.loads(report)["payload"]))
    joined = decode(contents["records"])
    changes: list[dict[str, Any]] = [
        {"summary": {**contents["summary"], "highest": 790}},
        {"summary": {**contents["summary"], "alarms": []}},
        {"simulated": False},
        {"trip": encode(trip_bytes(high=900))},
        {"records": encode(joined[:-64])},
        {"records": encode(joined[:-1])},
        {"gaps": {}},
        {"gaps": None},
        {"gaps": {"x": "AAAA"}},
        {"made_at": None},
        {"version": 2},
        {"format": "other"},
    ]
    assert check_report(signed_again(report, {}), [KEY.public], verify)
    for change in changes:
        with pytest.raises(BadReportError):
            check_report(signed_again(report, change), [KEY.public], verify)


@pytest.mark.parametrize(
    "text",
    [
        *("", "{}", "[]", "5", "null", "not json", '{"protected": 5}', '{"protected": "é"}'),
        *(b"\xff\xfe", "[" * 100_000, '{"protected": "e30", "payload": "e30"}'),
    ],
)
def test_other_files_are_refused(text: str | bytes) -> None:
    with pytest.raises(BadReportError):
        check_report(text, [KEY.public], verify)
