"""Connects the gateway's code to the page. Only the demo uses this file."""

import json

from cold_chain_gateway.report import BadReportError, check_report, make_report
from cold_chain_gateway.summary import view
from pyodide.ffi import to_js


def make(data, made_at, public_key, sign):
    return make_report(
        data.trip.to_bytes(),
        [record.to_bytes() for record in data.records],
        {sequence: previous.to_bytes() for sequence, previous in data.gaps},
        made_at,
        public_key.to_bytes(),
        lambda data: sign(to_js(data)).to_bytes(),
    )


def check(text, public_key, verify):
    try:
        checked = check_report(
            text,
            [public_key.to_bytes()],
            lambda key, signature, data: verify(to_js(key), to_js(signature), to_js(data)),
        )
    except BadReportError as error:
        return json.dumps({"valid": False, "reason": str(error)})
    return json.dumps(
        {
            "valid": True,
            "made_at": checked.made_at,
            "signed_by": checked.signed_by,
            "trip": view(checked.trip_id, checked.trip, checked.records),
        }
    )
