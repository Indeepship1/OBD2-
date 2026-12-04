"""Background thread that polls the Tacoma over an ELM327-compatible adapter.

An ELM327 over CAN manages roughly 15–30 queries a second (an OBDLink is at
the fast end, cheap clones at the slow end), so polling is split:
  * FAST PIDs (speed, rpm, MAF, throttle, load) every cycle
  * two SLOW PIDs per cycle, round-robin (temps, fuel, voltage, trims)
  * trouble codes every 30 s
PIDs that never answer (e.g. bank-2 trims on the 4-cylinder) are dropped
after a few tries so they don't slow the loop.
"""

import itertools
import logging
import threading
import time

import obd

import tacoma_pids as T

log = logging.getLogger("reader")

DTC_INTERVAL_S = 30
MAX_MISSES = 5


class TacomaReader(threading.Thread):
    def __init__(self, port=None, on_frame=None, on_status=None):
        super().__init__(daemon=True)
        self.port = port                      # None = auto-detect
        self.on_frame = on_frame or (lambda f: None)
        self.on_status = on_status or (lambda ok, detail: None)
        self._halt = threading.Event()
        self.conn = None

    def stop(self):
        self._halt.set()

    # ------------------------------------------------------------ connection
    def _connect(self):
        self.on_status(False, f"connecting {self.port or '(auto)'}…")
        # fast=False: some ELM327 clones choke on python-OBD's response-count optimization
        conn = obd.OBD(self.port, fast=False, timeout=1.0, check_voltage=True)
        if conn.status() != obd.OBDStatus.CAR_CONNECTED:
            detail = {
                obd.OBDStatus.NOT_CONNECTED: "no adapter found",
                obd.OBDStatus.ELM_CONNECTED: "adapter found, no ECU – ignition off?",
                obd.OBDStatus.OBD_CONNECTED: "adapter on, ignition off",
            }.get(conn.status(), str(conn.status()))
            conn.close()
            self.on_status(False, detail)
            return None
        self.on_status(True, f"{conn.port_name()} · {conn.protocol_name()}")
        log.info("connected: %s %s", conn.port_name(), conn.protocol_name())
        return conn

    def _find_atf_header(self, conn):
        for header in T.ATF_HEADERS:
            cmds = T.atf_commands(header)
            r = conn.query(cmds["atf_pan_f"], force=True)
            if not r.is_null():
                log.info("ATF temp answers on header %s", header.decode())
                return cmds
        log.warning("no ATF temperature response on %s", [h.decode() for h in T.ATF_HEADERS])
        return {}

    # ------------------------------------------------------------ polling
    def run(self):
        while not self._halt.is_set():
            try:
                self.conn = self._connect()
                if not self.conn:
                    self._halt.wait(5)
                    continue
                self._poll(self.conn)
            except Exception:                               # keep the display alive no matter what
                log.exception("reader error")
                self.on_status(False, "reader error – reconnecting")
            finally:
                if self.conn:
                    self.conn.close()
                    self.conn = None
            self._halt.wait(3)

    def _poll(self, conn):
        fast = dict(T.FAST)
        slow = dict(T.SLOW)
        slow.update(self._find_atf_header(conn))
        misses = {k: 0 for k in list(fast) + list(slow)}
        frame = {k: None for k in misses}
        frame.update(mil=False, dtcs=[], source="obd")
        slow_cycle = itertools.cycle(list(slow))
        last_dtc = 0.0
        consecutive_fail = 0

        def query(key, cmd):
            if misses.get(key, 0) >= MAX_MISSES:
                return None
            r = conn.query(cmd, force=True)
            if r.is_null():
                misses[key] = misses.get(key, 0) + 1
                if misses[key] == MAX_MISSES:
                    log.info("dropping %s (no response)", key)
                return None
            misses[key] = 0
            return T.to_display(key, r.value)

        while not self._halt.is_set():
            got = 0
            for key, cmd in fast.items():
                v = query(key, cmd)
                frame[key] = v
                got += v is not None
            for _ in range(2):
                key = next(slow_cycle)
                v = query(key, slow[key])
                if v is not None:
                    frame[key] = v

            if time.time() - last_dtc > DTC_INTERVAL_S:
                last_dtc = time.time()
                status = conn.query(obd.commands.STATUS, force=True)
                if not status.is_null():
                    frame["mil"] = bool(status.value.MIL)
                dtc = conn.query(obd.commands.GET_DTC, force=True)
                if not dtc.is_null():
                    frame["dtcs"] = [[code, desc] for code, desc in dtc.value]

            # Ignition off / adapter unplugged: every fast PID goes silent.
            consecutive_fail = consecutive_fail + 1 if got == 0 else 0
            if consecutive_fail >= 5 or conn.status() != obd.OBDStatus.CAR_CONNECTED:
                self.on_status(False, "ECU stopped answering")
                return

            frame["t"] = int(time.time() * 1000)
            self.on_frame(dict(frame))
