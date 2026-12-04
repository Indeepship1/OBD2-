"""Tacoma Monitor service: reads OBD-II and serves the display.

    python server.py                       # auto-detect adapter
    python server.py --obd /dev/rfcomm0    # Bluetooth adapter bound with rfcomm
    python server.py --obd /dev/ttyUSB0    # USB adapter (e.g. OBDLink EX)

Then open http://localhost:8080/ (the Pi's kiosk browser does this at boot).
The display gets data over ws://<host>/ws as JSON:
    {"type": "status", "connected": bool, "detail": str}
    {"type": "frame",  "data": {...raw values...}}
"""

import argparse
import asyncio
import json
import logging
from pathlib import Path

from aiohttp import WSMsgType, web

from obd_reader import TacomaReader

DISPLAY_DIR = Path(__file__).resolve().parent.parent / "display"
PUSH_HZ = 10

log = logging.getLogger("server")


class Hub:
    """Holds the latest frame/status and pushes them to connected displays."""

    def __init__(self):
        self.clients: set[web.WebSocketResponse] = set()
        self.frame = None
        self.status = {"type": "status", "connected": False, "detail": "starting"}
        self.loop: asyncio.AbstractEventLoop | None = None

    # called from the reader thread
    def on_frame(self, frame):
        self.loop.call_soon_threadsafe(setattr, self, "frame", frame)

    def on_status(self, ok, detail):
        msg = {"type": "status", "connected": ok, "detail": detail}
        self.loop.call_soon_threadsafe(self._set_status, msg)

    def _set_status(self, msg):
        self.status = msg
        asyncio.ensure_future(self._broadcast(msg))

    async def _broadcast(self, msg):
        data = json.dumps(msg)
        for ws in list(self.clients):
            try:
                await ws.send_str(data)
            except ConnectionError:
                self.clients.discard(ws)

    async def pump(self):
        """Push the newest frame at a fixed rate; drop stale ones rather than queue them."""
        sent = None
        while True:
            await asyncio.sleep(1 / PUSH_HZ)
            if self.frame is not None and self.frame is not sent:
                sent = self.frame
                await self._broadcast({"type": "frame", "data": sent})


async def ws_handler(request):
    hub: Hub = request.app["hub"]
    ws = web.WebSocketResponse(heartbeat=10)
    await ws.prepare(request)
    hub.clients.add(ws)
    await ws.send_str(json.dumps(hub.status))
    try:
        async for msg in ws:
            if msg.type == WSMsgType.ERROR:
                break
    finally:
        hub.clients.discard(ws)
    return ws


async def index(request):
    return web.FileResponse(DISPLAY_DIR / "index.html")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--obd", default=None, help="serial port of the OBD adapter (default: auto-detect)")
    ap.add_argument("--host", default="127.0.0.1", help="bind address (0.0.0.0 to view from a phone)")
    ap.add_argument("--port", type=int, default=8080)
    ap.add_argument("-v", "--verbose", action="store_true")
    args = ap.parse_args()

    logging.basicConfig(level=logging.DEBUG if args.verbose else logging.INFO,
                        format="%(asctime)s %(name)s %(levelname)s %(message)s")
    if not args.verbose:
        logging.getLogger("obd.obd").setLevel(logging.WARNING)   # python-OBD is chatty

    hub = Hub()
    app = web.Application()
    app["hub"] = hub
    app.router.add_get("/", index)
    app.router.add_get("/ws", ws_handler)
    app.router.add_static("/", DISPLAY_DIR)

    async def on_startup(app):
        hub.loop = asyncio.get_running_loop()
        app["pump"] = asyncio.create_task(hub.pump())
        reader = TacomaReader(args.obd, hub.on_frame, hub.on_status)
        reader.start()
        app["reader"] = reader

    async def on_cleanup(app):
        app["reader"].stop()
        app["pump"].cancel()

    app.on_startup.append(on_startup)
    app.on_cleanup.append(on_cleanup)
    web.run_app(app, host=args.host, port=args.port, print=lambda *_: log.info("display at http://%s:%d/", args.host, args.port))


if __name__ == "__main__":
    main()
