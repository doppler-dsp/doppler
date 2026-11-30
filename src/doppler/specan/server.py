"""
FastAPI + WebSocket spectrum analyzer server (web mode).

Endpoints
---------
GET  /              → Serve index.html
WS   /ws            → Stream SpectrumFrame JSON at ~30 fps
POST /tune          → Update center, span, rbw, level
GET  /state         → Return current config as JSON
"""

from __future__ import annotations

import asyncio
import contextlib
import json
import logging
import sys
import time
from functools import partial
from pathlib import Path
from typing import TYPE_CHECKING, Any

from fastapi import FastAPI, WebSocket, WebSocketDisconnect
from fastapi.responses import HTMLResponse
from fastapi.staticfiles import StaticFiles

if TYPE_CHECKING:
    from collections.abc import Callable
    from concurrent.futures import Future

    from doppler.specan.config import SpecanConfig
    from doppler.specan.engine import SpecanEngine, SpectrumFrame
    from doppler.specan.runner import FrameLoop
    from doppler.specan.source import Source

log = logging.getLogger(__name__)

# -----------------------------------------------------------------------
# Application
# -----------------------------------------------------------------------

app = FastAPI(title="doppler specan", docs_url=None, redoc_url=None)

_STATIC = Path(__file__).parent / "static"
app.mount("/static", StaticFiles(directory=_STATIC), name="static")

# Injected at startup via main(). While the loop runs, only its thread may
# change the engine, the source or the config: use _loop.submit().
_engine = None
_source = None
_cfg = None
_loop: FrameLoop | None = None

# What /state answers. The loop's thread replaces it and never changes it in
# place, so any thread can read it without waiting for a step.
_state: dict[str, Any] = {}

# -----------------------------------------------------------------------
# HTTP routes
# -----------------------------------------------------------------------


@app.get("/", response_class=HTMLResponse)
async def index() -> str:
    return (_STATIC / "index.html").read_text(encoding="utf-8")


@app.get("/state")
async def get_state() -> dict:
    return _state


def _save_state() -> None:
    """Save a copy of the settings for ``/state``.

    Runs on the loop's thread, or before it starts.
    """
    global _state
    _state = _read_state()


def _read_state() -> dict[str, Any]:
    if _cfg is None:
        return {}
    from doppler.specan.source import DemoSource

    state: dict[str, Any] = {
        "source": _cfg.source,
        "center": _cfg.center,
        "span": _cfg.span,
        "rbw": _cfg.rbw,
        "level": _cfg.level,
    }
    if isinstance(_source, DemoSource):
        t0 = _source._tones[0]
        state["demo"] = {
            "tone_freq": t0["fn"],
            "tone_power": t0["dbm"],
            "noise_floor": _source._noise_floor_dbm,
            "tones": _source.get_tones(),
        }
    return state


def _apply_cmd(cmd: dict) -> None:
    """Apply a control command. Runs on the loop's thread, between steps."""
    try:
        _change_settings(cmd)
    finally:  # a command that fails part-way has still changed something
        _save_state()


def _change_settings(cmd: dict) -> None:
    from doppler.specan.source import DemoSource

    if _engine is None:
        return
    if "center" in cmd:
        _cfg.center = float(cmd["center"])
        _engine.retune(_cfg.center)
    if "span" in cmd:
        _cfg.span = float(cmd["span"])
        _engine.zoom(_cfg.span)
    if "rbw" in cmd:
        _cfg.rbw = float(cmd["rbw"])
        _engine.zoom(_cfg.span)
    if "level" in cmd:
        _cfg.level = float(cmd["level"])
    if isinstance(_source, DemoSource):
        if "tone_freq" in cmd:
            _source.set_tone_freq(float(cmd["tone_freq"]))
        if "tone_power" in cmd:
            _source.set_tone_power(float(cmd["tone_power"]))
        if "noise_floor" in cmd:
            _source.set_noise_floor(float(cmd["noise_floor"]))
        if "chirp" in cmd:
            # true → default sweep rate; false → off; float → explicit rate
            v = cmd["chirp"]
            if v is True:
                _source.set_chirp(0.025)
            elif v is False or v == 0:
                _source.set_chirp(0.0)
            else:
                _source.set_chirp(float(v))
        if "add_tone" in cmd:
            v = cmd["add_tone"]
            freq_hz = float(v.get("freq_hz", 0.0))
            dbm = float(v.get("power_dbm", -20.0))
            # NCO runs at input rate; fn is offset from DC normalised
            # to input sample rate, not the (possibly decimated) fs_out.
            fn = (freq_hz - _source._cf) / _source._fs
            _source.add_tone(fn, dbm)
        if "remove_tone" in cmd:
            _source.remove_tone(int(cmd["remove_tone"]))


@app.post("/tune")
async def tune(body: dict) -> dict:
    """
    Update display or demo parameters.

    Body keys (all optional):
      center      float  Hz
      span        float  Hz
      rbw         float  Hz
      level       float  dBm
      tone_freq   float  normalised [0, 1)  (demo source only)
      tone_power  float  dBm               (demo source only)
      noise_floor float  dBm               (demo source only)

    Answers once the change is applied, so ``/state`` already shows it. On a
    quiet stream that can wait for the source's receive to time out. If the
    server shuts down first, the change is not applied and the reply says so.
    """
    if _loop is None:
        return {"ok": False, "error": "engine not ready"}
    change = asyncio.wrap_future(_loop.submit(lambda: _apply_cmd(body)))
    # wait(), not a bare await: a cancelled change means the loop is
    # stopping, which is a reply, not a cancelled request.
    await asyncio.wait([change])
    if change.cancelled():
        return {"ok": False, "error": "shutting down: change not applied"}
    change.result()
    return {"ok": True}


# -----------------------------------------------------------------------
# WebSocket — stream frames
# -----------------------------------------------------------------------

_FRAME_RATE = 30
_FRAME_DT = 1.0 / _FRAME_RATE


@app.websocket("/ws")
async def websocket_endpoint(ws: WebSocket) -> None:
    await ws.accept()
    log.info("specan client connected")

    # Outgoing frames and incoming commands run as two independent tasks
    # rather than one loop interleaving them via a timeout-cancelled
    # receive_text(). Cancelling receive_text() mid-flight (the previous
    # `asyncio.wait_for(ws.receive_text(), timeout=0.001)` pattern) desyncs
    # Starlette's WebSocket receive state: after the first cancellation, a
    # rapid burst of client messages (e.g. a slider drag) applies partway
    # through and then every *subsequent* command over that connection --
    # including unrelated controls sent well afterward -- is silently
    # dropped for the rest of the connection's lifetime (gh-475).
    send_task = asyncio.create_task(_send_frames(ws))
    recv_task = asyncio.create_task(_recv_commands(ws))
    done, pending = await asyncio.wait(
        {send_task, recv_task}, return_when=asyncio.FIRST_COMPLETED
    )
    for task in pending:
        task.cancel()
    for task in pending:
        with contextlib.suppress(asyncio.CancelledError):
            await task
    for task in done:
        exc = task.exception()
        if exc is not None and not isinstance(exc, WebSocketDisconnect):
            log.warning("specan websocket error: %s", exc)
    log.info("specan client disconnected")


async def _send_frames(ws: WebSocket) -> None:
    """Send *ws* the newest frame, at up to ``_FRAME_RATE`` fps.

    Frames that came and went since the last send are dropped, and one this
    client already has is not sent again. Nothing here touches the source,
    so every client sees the same stream, and each frame carries the tones
    saved with it.
    """
    sent = 0
    while True:
        t0 = asyncio.get_event_loop().time()

        loop = _loop  # shutdown clears it
        latest = loop.latest if loop is not None else None

        if latest and latest.frame is not None and latest.number != sent:
            sent, frame = latest.number, latest.frame
            payload = json.dumps(
                {
                    "fft_size": frame.fft_size,
                    "fs_out": frame.fs_out,
                    "center_freq": frame.center_freq,
                    "span": frame.span,
                    "rbw": frame.rbw,
                    "db": frame.db,
                    "peaks": [
                        {"freq_hz": p.freq_hz, "db": p.db} for p in frame.peaks
                    ],
                    "tones": latest.saved,
                }
            )
            await ws.send_text(payload)

        elapsed = asyncio.get_event_loop().time() - t0
        await asyncio.sleep(max(0.0, _FRAME_DT - elapsed))


async def _recv_commands(ws: WebSocket) -> None:
    """Queue incoming tune commands from *ws* as they arrive.

    A plain, uncancelled ``receive_text()`` -- never raced against a
    timeout -- so the WebSocket's receive state can't desync (gh-475). It
    does not wait for a command to be applied either: the loop keeps them in
    order, and one it cannot apply is logged.
    """
    while True:
        cmd = json.loads(await ws.receive_text())
        loop = _loop  # shutdown clears it
        if loop is not None:
            loop.submit(partial(_apply_cmd, cmd)).add_done_callback(
                _log_failed_cmd
            )


def _log_failed_cmd(done: Future) -> None:
    if not done.cancelled() and (exc := done.exception()) is not None:
        log.warning("specan command error: %s", exc)


def _save_tones(frame: SpectrumFrame) -> list[dict]:
    """The demo's tones as *frame*'s step left them, to publish with it.

    Runs on the loop's thread, before the next step: the chirp moves at the
    start of a read, so reading the tones later can give a later step's.
    """
    from doppler.specan.source import DemoSource

    _save_state()
    return _source.get_tones() if isinstance(_source, DemoSource) else []


class _ErrorLog:
    """Log a step's error, but not every repeat of it.

    A new error is logged at once, even between repeats of another. The same
    error (its type and message) is logged again only once ``REPEAT_S`` has
    passed. The loop retries a failing step up to 20 times a second.
    """

    REPEAT_S = 60.0

    def __init__(self, clock: Callable[[], float] = time.monotonic) -> None:
        self._clock = clock
        self._logged: dict[str, float] = {}

    def __call__(self, exc: Exception) -> None:
        now = self._clock()
        # Forget what may be logged again, so messages that keep changing
        # cannot grow this without limit.
        self._logged = {
            k: t for k, t in self._logged.items() if now - t < self.REPEAT_S
        }
        key = f"{type(exc).__name__}: {exc}"
        if key not in self._logged:
            self._logged[key] = now
            log.warning("frame error: %s", exc)


def _make_loop(engine: SpecanEngine, source: Source) -> FrameLoop:
    """The loop that serves every client.

    A live source paces itself. Demo and file sources keep the one step per
    display frame they have always had here: the demo's chirp moves once per
    read, so reading faster would speed it up.
    """
    from doppler.specan.runner import FrameLoop

    return FrameLoop(
        engine,
        source,
        interval=0.0 if source.live else _FRAME_DT,
        on_frame=_save_tones,
        on_error=_ErrorLog(),
    )


# -----------------------------------------------------------------------
# Entry point
# -----------------------------------------------------------------------


def _is_wsl() -> bool:
    try:
        return (
            "microsoft"
            in Path("/proc/version").read_text(encoding="utf-8").lower()
        )
    except OSError:
        return False


def _close() -> None:
    """Stop the loop, then close the source and engine. Once only."""
    global _loop

    from doppler.specan.runner import close_if_stopped

    loop, _loop = _loop, None
    if loop is not None:
        close_if_stopped(loop.stop(_cfg.timeout), _source, _engine)


def main(
    host: str = "127.0.0.1",
    port: int = 8765,
    open_browser: bool = True,
    cfg: SpecanConfig | None = None,
) -> None:
    global _engine, _source, _cfg, _loop

    import uvicorn
    from uvicorn.main import STARTUP_FAILURE

    from doppler.specan.engine import SpecanEngine
    from doppler.specan.source import make_source

    class _Server(uvicorn.Server):
        async def shutdown(self, *args: Any, **kwargs: Any) -> None:
            # uvicorn waits here for open requests, and a /tune waits for
            # the loop, which may be stuck in a read: release it first.
            if _loop is not None:
                _loop.request_stop()
            await super().shutdown(*args, **kwargs)
            # uvicorn raises the signal that stopped it again after this,
            # and SIGTERM's default action then ends the process, so no
            # cleanup after run() would happen.
            _close()

    _cfg = cfg
    _source = make_source(cfg)
    _engine = SpecanEngine(cfg)
    _loop = _make_loop(_engine, _source)
    _save_state()

    url = f"http://{host}:{port}"
    print(f"  doppler specan  →  {url}")

    if open_browser and not _is_wsl():
        import threading
        import webbrowser

        threading.Timer(1.0, lambda: webbrowser.open(url)).start()

    # Reading starts now and runs until shutdown, with or without a client.
    _loop.start()
    server = _Server(
        uvicorn.Config(
            app,
            host=host,
            port=port,
            log_level="warning",
            ws_ping_interval=None,
        )
    )
    # What uvicorn.run() does around a server, which it cannot be given.
    try:
        server.run()
    except KeyboardInterrupt:
        pass
    finally:
        _close()  # a server that never started never shut down
    if not server.started:
        sys.exit(STARTUP_FAILURE)
