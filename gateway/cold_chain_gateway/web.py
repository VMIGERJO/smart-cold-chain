"""The dashboard and its data. For the computer itself only: there is no sign-in."""

import hashlib
import time
from collections.abc import AsyncIterator, Callable
from pathlib import Path
from typing import Annotated, Any

from fastapi import Body, Depends, FastAPI, HTTPException, Response
from fastapi.staticfiles import StaticFiles
from starlette.middleware.trustedhost import TrustedHostMiddleware

from cold_chain_gateway.keys import SigningKey, verify
from cold_chain_gateway.records import BadDataError
from cold_chain_gateway.report import BadReportError, check_report, fingerprint, make_report
from cold_chain_gateway.store import Store, StoredTrip, open_store
from cold_chain_gateway.summary import view

LOCAL_HOSTS = ("localhost", "127.0.0.1")


def create_app(
    database: Path,
    key: SigningKey,
    screen: Path | None = None,
    now: Callable[[], float] = time.time,
) -> FastAPI:
    app = FastAPI(title="Cold chain gateway", docs_url=None, redoc_url=None)
    # Keeps websites that the user visits from reaching the data through a name of their own.
    app.add_middleware(TrustedHostMiddleware, allowed_hosts=list(LOCAL_HOSTS))

    async def get_store() -> AsyncIterator[Store]:
        with open_store(database) as store:
            yield store

    OpenStore = Annotated[Store, Depends(get_store)]  # noqa: N806, a type

    def load(store: Store, trip_id: str) -> StoredTrip:
        try:
            return store.load(trip_id)
        except KeyError:
            raise HTTPException(404, "There is no such trip.") from None

    @app.get("/api/trips")
    async def trips(store: OpenStore) -> list[dict[str, Any]]:
        listed = []
        for trip_id in store.trip_ids():
            trip, _ = StoredTrip(store.load(trip_id).data, [], {}).decode()
            listed.append(
                {"id": trip_id, "number": trip.number, "device": f"{trip.device_id:016X}"}
            )
        return listed

    @app.get("/api/trips/{trip_id}")
    async def trip(trip_id: str, store: OpenStore) -> dict[str, Any]:
        try:
            return view(trip_id, *load(store, trip_id).decode())
        except BadDataError as error:
            raise HTTPException(500, f"The stored records are not intact: {error}.") from error

    @app.post("/api/trips/{trip_id}/report")
    async def report(trip_id: str, store: OpenStore) -> Response:
        stored = load(store, trip_id)
        made_at = int(now())
        try:
            text = make_report(
                stored.data, stored.records, stored.gaps, made_at, key.public, key.sign
            )
        except BadDataError as error:
            raise HTTPException(500, f"The stored records are not intact: {error}.") from error
        digest = hashlib.sha256(text.encode()).digest()
        store.note_export(trip_id, made_at, len(stored.records), digest)
        return Response(text, media_type="application/jose+json")

    @app.post("/api/check")
    async def check(
        text: Annotated[bytes, Body(media_type="application/jose+json")],
    ) -> dict[str, Any]:
        try:
            checked = check_report(text, [key.public], verify)
        except BadReportError as error:
            return {"valid": False, "reason": str(error)}
        return {
            "valid": True,
            "made_at": checked.made_at,
            "signed_by": checked.signed_by,
            "trip": view(checked.trip_id, checked.trip, checked.records),
        }

    @app.get("/api/key")
    async def public_key() -> dict[str, str]:
        return {"public_key": key.public.hex(), "fingerprint": fingerprint(key.public)}

    if screen is not None:
        app.mount("/", StaticFiles(directory=screen, html=True))
    return app
