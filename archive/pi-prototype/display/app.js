// Tacoma Monitor – display logic.
// Raw frames come from the Python OBD service over a WebSocket (or from the
// simulator). The display adds the values worked out from them (corrected
// speed, gear, MPG, trip, range, elevation), checks alert limits and renders
// the screen.
(function () {
  const P = window.VEHICLE_PROFILE;
  const ENG = P.engines[P.engine];
  const RATIOS = P.gearRatios[P.transmission];
  const LOW_RANGE = 2.566;                                   // Tacoma 4LO transfer case
  const REVS_PER_MILE = 63360 / (Math.PI * P.stockTireDiameterIn);
  const TIRE_CORR = P.actualTireDiameterIn / P.stockTireDiameterIn;
  const PAGES = P.pages;
  const PAGE_LABEL = { drive: "DRIVE", tow: "TOW", trail: "TRAIL", diag: "DIAGNOSTICS" };
  const STALE_MS = 3000;

  const params = new URLSearchParams(location.search);
  const $ = id => document.getElementById(id);
  const app = $("app");
  const store = {
    get(k) { try { return JSON.parse(localStorage.getItem(k)); } catch { return null; } },
    set(k, v) { try { localStorage.setItem(k, JSON.stringify(v)); } catch { /* storage unavailable */ } },
  };

  // ---------------------------------------------------------------- state
  let frame = null;          // latest raw frame
  let frameAt = 0;
  let linkState = "down";    // ok | sim | down
  let linkInfo = "";
  const derived = {};
  const history = {};        // key -> [{t, v}] for sparklines
  const HISTORY_KEYS = ["atf_pan_f", "atf_conv_f", "coolant_f"];
  const HISTORY_MAX = 300;   // 300 samples × 2 s = 10 minutes
  let lastHistoryAt = 0;

  // Trip survives a display restart; a fresh trip starts after 30 min without data.
  let trip = store.get("trip");
  if (!trip || Date.now() - trip.lastT > 30 * 60e3) trip = { mi: 0, gal: 0, lastT: Date.now() };

  // ---------------------------------------------------------------- data link
  function onFrame(f) {
    const now = Date.now();
    if (frame && f.speed_mph != null && f.maf_gs != null) {
      const dt = Math.min((now - frameAt) / 1000, 2);          // ignore long gaps
      trip.mi  += (f.speed_mph * TIRE_CORR) * dt / 3600;
      trip.gal += f.maf_gs / (14.7 * 2797) * dt;               // MAF g/s → gal (stoich gasoline)
      trip.lastT = now;
    }
    frame = f; frameAt = now;
    if (now - lastHistoryAt > 2000) {
      lastHistoryAt = now;
      for (const k of HISTORY_KEYS) {
        if (f[k] == null) continue;
        (history[k] ||= []).push(f[k]);
        if (history[k].length > HISTORY_MAX) history[k].shift();
      }
      store.set("trip", trip);
    }
  }

  function startSim(reason) {
    linkState = "sim"; linkInfo = reason;
    window.SimSource.start(onFrame);
  }

  function connect() {
    if (params.has("sim") || location.protocol === "file:") return startSim("simulator");
    const url = params.get("ws") || `ws://${location.host}/ws`;
    let ws, everOpened = false;
    const open = () => {
      ws = new WebSocket(url);
      ws.onopen = () => { everOpened = true; };
      ws.onmessage = ev => {
        const msg = JSON.parse(ev.data);
        if (msg.type === "status") { linkState = msg.connected ? "ok" : "down"; linkInfo = msg.detail || ""; }
        else if (msg.type === "frame") onFrame(msg.data);
      };
      ws.onclose = () => {
        linkState = "down"; linkInfo = "service offline – retrying";
        // No service at all (e.g. opened from a plain web server): fall back to sim.
        if (!everOpened && params.has("fallback")) return startSim("simulator (no service)");
        setTimeout(open, 2000);
      };
    };
    open();
  }

  // ---------------------------------------------------------------- derived values
  function computeGear(f) {
    if (!(f.speed_mph > 5 && f.rpm > 500)) return { gear: null, low: false };
    const base = f.speed_mph * REVS_PER_MILE / 60 * ENG.finalDrive;
    const observed = f.rpm / base;
    let best = { err: Infinity };
    for (const [mult, low] of [[1, false], [LOW_RANGE, true]]) {
      RATIOS.forEach((r, i) => {
        const err = Math.abs(observed - r * mult) / (r * mult);
        if (err < best.err) best = { err, gear: i + 1, low };
      });
    }
    // >7% off any ratio = torque converter slipping or mid-shift: don't guess
    return best.err < 0.07 ? best : { gear: null, low: false };
  }

  function derive(f) {
    const speed = f.speed_mph != null ? f.speed_mph * TIRE_CORR : null;
    derived.speed = speed;
    const g = computeGear(f);
    derived.gear = g.gear; derived.low = g.low;

    // instantaneous MPG from MAF (gallons/hour = g/s × 3600 ÷ (14.7 × 2797 g/gal))
    if (f.maf_gs > 0 && speed != null) {
      const gph = f.maf_gs * 3600 / (14.7 * 2797);
      derived.mpg_inst = speed < 1 ? 0 : Math.min(99, speed / gph);
    }
    derived.mpg_trip = trip.gal > 0.02 ? trip.mi / trip.gal : null;
    derived.trip_mi = trip.mi;
    if (f.fuel_pct != null) {
      const avg = derived.mpg_trip && trip.mi > 5 ? derived.mpg_trip : (P.engine === "V6" ? 19 : 20);
      derived.range = f.fuel_pct / 100 * P.fuelTankGal * avg;
    }
    if (f.baro_kpa != null) {
      // standard-atmosphere altitude; weather swings move this ±200 ft
      derived.elev_ft = 145366.45 * (1 - Math.pow(f.baro_kpa / 101.325, 0.190284));
    }
  }

  // ---------------------------------------------------------------- alerts
  const ALERT_TEXT = {
    // Keep these to one line at 800 px wide. "S4" = shifter in S mode, gear 4:
    // holds the converter locked and stops 5–6 hunting, which is what cooks ATF.
    coolant_f:  v => `ENGINE ${v}°F — EASE OFF`,
    atf_pan_f:  v => `TRANS ${v}°F — SLOW DOWN · USE S4`,
    atf_conv_f: v => `CONVERTER ${v}°F — REDUCE LOAD`,
    voltage:    v => `BATTERY ${v} V — NOT CHARGING`,
    fuel_pct:   v => `FUEL ${v}% — REFUEL NOW`,
  };
  const critSince = {};
  const acked = {};          // key -> time a critical alert was dismissed

  function levelFor(key, v) {
    const L = P.limits[key];
    if (!L || v == null) return "";
    if ((L.critHigh != null && v >= L.critHigh) || (L.critLow != null && v <= L.critLow)) return "crit";
    if ((L.warnHigh != null && v >= L.warnHigh) || (L.warnLow != null && v <= L.warnLow)) return "warn";
    return "";
  }

  function voltageMeaningful(f) {
    // Low voltage only means something with the engine running.
    return f.rpm > 400;
  }

  function evaluateBanner(f) {
    const now = Date.now();
    let msg = null;
    for (const key of Object.keys(ALERT_TEXT)) {
      let v = f[key];
      if (key === "voltage" && !voltageMeaningful(f)) v = null;
      const crit = levelFor(key, v) === "crit";
      if (!crit) { delete critSince[key]; continue; }
      critSince[key] ||= now;
      // must persist 3 s (avoids flicker on a single bad read); dismissed alerts snooze 5 min
      if (now - critSince[key] > 3000 && !(acked[key] && now - acked[key] < 5 * 60e3)) {
        const shown = key === "voltage" ? v.toFixed(1) : Math.round(v);
        msg ||= { key, text: ALERT_TEXT[key](shown) };
      }
    }
    const b = $("banner");
    if (msg) { b.textContent = msg.text; b.dataset.key = msg.key; b.classList.remove("hidden"); }
    else b.classList.add("hidden");
  }
  $("banner").addEventListener("click", e => {
    acked[e.currentTarget.dataset.key] = Date.now();
    e.currentTarget.classList.add("hidden");
  });

  // ---------------------------------------------------------------- render
  const fmt = {
    voltage: v => v.toFixed(1),
    maf_gs: v => v.toFixed(1),
    rpm: v => String(Math.round(v / 50) * 50),
    default: v => Math.round(v).toString(),
  };
  const shiftbar = $("shiftbar");
  const SEGMENTS = 30;
  for (let i = 0; i < SEGMENTS; i++) {
    const seg = document.createElement("i");
    const rpmAt = (i + 1) / SEGMENTS * ENG.redlineRpm;
    if (rpmAt > ENG.redlineRpm * 0.93) seg.className = "red";
    else if (rpmAt > ENG.shiftHintRpm) seg.className = "hint";
    shiftbar.appendChild(seg);
  }
  const segs = [...shiftbar.children];

  function setText(el, text) { if (el.textContent !== text) el.textContent = text; }

  // Temperatures change slowly and flicker between adjacent degrees, which
  // draws the eye. Only repaint slow values once a second.
  const SLOW_KEYS = new Set(["coolant_f", "atf_pan_f", "atf_conv_f", "iat_f", "fuel_pct", "voltage", "baro_kpa"]);
  let lastSlowPaint = 0;

  function render() {
    const now = Date.now();
    const f = frame;
    const stale = !f || now - frameAt > STALE_MS;

    // status strip
    const lb = $("linkBadge");
    const linkText = stale && linkState !== "down" ? "NO DATA" : { ok: "OBD", sim: "SIM", down: "NO LINK" }[linkState];
    setText(lb, linkText + (derived.low && !stale ? " · 4LO" : ""));
    lb.className = "badge link " + (stale ? "down" : linkState);
    setText($("linkDetail"), linkInfo || "--");
    setText($("clock"), new Date().toLocaleTimeString([], { hour: "numeric", minute: "2-digit" }));
    document.querySelectorAll(".tile").forEach(t => t.classList.toggle("stale", stale));
    if (!f) return;

    derive(f);
    const paintSlow = now - lastSlowPaint > 1000;
    if (paintSlow) lastSlowPaint = now;

    // raw-value tiles
    document.querySelectorAll(".tile[data-key]").forEach(tile => {
      const key = tile.dataset.key;
      const v = f[key];
      if (SLOW_KEYS.has(key) && !paintSlow) return;
      const el = tile.querySelector("[data-v]");
      if (el) setText(el, v == null ? "--" : (fmt[key] || fmt.default)(v));
      let lvl = levelFor(key, key === "voltage" && !voltageMeaningful(f) ? null : v);
      tile.classList.toggle("warn", lvl === "warn");
      tile.classList.toggle("crit", lvl === "crit");
    });

    // hero
    setText($("speed"), derived.speed == null ? "--" : Math.round(derived.speed).toString());
    setText($("rpm"), f.rpm == null ? "----" : (Math.round(f.rpm / 50) * 50).toString());
    setText($("gear"), derived.gear ? String(derived.gear) : "–");

    // derived-value slots
    const D = {
      speed: derived.speed == null ? "--" : Math.round(derived.speed),
      gear: derived.gear ?? "–",
      rpm_s: f.rpm == null ? "" : `${Math.round(f.rpm / 50) * 50}`,
      mpg_inst: derived.mpg_inst == null ? "--" : Math.round(derived.mpg_inst),
      mpg_trip: derived.mpg_trip == null ? "--.-" : derived.mpg_trip.toFixed(1),
      trip_mi: derived.trip_mi.toFixed(1),
      range: derived.range == null ? "--" : Math.round(derived.range / 5) * 5,
      elev_ft: derived.elev_ft == null ? "----" : (Math.round(derived.elev_ft / 50) * 50).toLocaleString(),
    };
    document.querySelectorAll("[data-derived]").forEach(el => {
      const k = el.dataset.derived;
      if ((k === "range" || k === "elev_ft") && !paintSlow) return;
      setText(el, String(D[k]));
    });

    // shift light
    const lit = f.rpm ? Math.round(f.rpm / ENG.redlineRpm * SEGMENTS) : 0;
    segs.forEach((s, i) => s.classList.toggle("on", i < lit));

    // MPG bar (0–30 scale) with trip-average tick
    $("mpgFill").style.width = `${Math.min(100, (derived.mpg_inst || 0) / 30 * 100)}%`;
    $("mpgAvgTick").style.left = `${Math.min(100, (derived.mpg_trip || 0) / 30 * 100)}%`;

    // bars
    document.querySelectorAll("[data-bar]").forEach(el => {
      const k = el.dataset.bar;
      const max = k === "rpm" ? ENG.redlineRpm : 100;
      el.style.width = `${Math.min(100, (f[k] || 0) / max * 100)}%`;
    });

    // diagnostics
    const mil = f.mil || (f.dtcs && f.dtcs.length);
    $("milBadge").classList.toggle("hidden", !mil);
    setText($("dtcCount"), f.dtcs && f.dtcs.length ? String(f.dtcs.length) : "");
    if (paintSlow) renderDiag(f);

    if (paintSlow) drawSparks();
    evaluateBanner(f);
  }

  function renderDiag(f) {
    const list = $("dtcList");
    const html = f.dtcs && f.dtcs.length
      ? f.dtcs.map(([code, desc]) => `<li><b>${code}</b>${desc || ""}</li>`).join("")
      : `<li class="ok">No codes stored</li>`;
    if (list.innerHTML !== html) list.innerHTML = html;
    document.querySelectorAll("[data-trim]").forEach(td => {
      const v = f[td.dataset.trim];
      setText(td, v == null ? "--" : (v > 0 ? "+" : "") + v.toFixed(1));
      td.classList.toggle("warn", td.dataset.trim.startsWith("ltft") && v != null && Math.abs(v) > 10);
    });
    document.querySelector(".trims .b2").classList.toggle("hidden", P.engine !== "V6"); // I4 has one bank
  }

  function drawSparks() {
    const css = getComputedStyle(document.documentElement);
    document.querySelectorAll("canvas[data-spark]").forEach(cv => {
      if (!cv.offsetParent) return;                            // page not visible
      const key = cv.dataset.spark;
      const data = history[key] || [];
      const dpr = window.devicePixelRatio || 1;
      const w = cv.clientWidth, h = cv.clientHeight;
      if (cv.width !== w * dpr) { cv.width = w * dpr; cv.height = h * dpr; }
      const ctx = cv.getContext("2d");
      ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
      ctx.clearRect(0, 0, w, h);
      if (data.length < 2) return;
      const L = P.limits[key] || {};
      const lo = Math.min(140, ...data), hi = Math.max((L.critHigh || 250) + 5, ...data);
      const y = v => h - (v - lo) / (hi - lo) * h;
      // warn line
      if (L.warnHigh) {
        ctx.strokeStyle = css.getPropertyValue("--warn"); ctx.globalAlpha = .5;
        ctx.setLineDash([4, 4]); ctx.beginPath();
        ctx.moveTo(0, y(L.warnHigh)); ctx.lineTo(w, y(L.warnHigh)); ctx.stroke();
        ctx.setLineDash([]); ctx.globalAlpha = 1;
      }
      ctx.strokeStyle = css.getPropertyValue("--dim"); ctx.lineWidth = 2;
      ctx.beginPath();
      data.forEach((v, i) => {
        const x = (HISTORY_MAX - data.length + i) / (HISTORY_MAX - 1) * w;
        i ? ctx.lineTo(x, y(v)) : ctx.moveTo(x, y(v));
      });
      ctx.stroke();
    });
  }

  // ---------------------------------------------------------------- pages & input
  let pageIdx = Math.max(0, PAGES.indexOf(params.get("page") || store.get("page") || "drive"));
  const dots = $("pageDots");
  PAGES.forEach(() => dots.appendChild(document.createElement("i")));
  function showPage(i) {
    pageIdx = (i + PAGES.length) % PAGES.length;
    const name = PAGES[pageIdx];
    app.dataset.page = name;
    setText($("pageName"), PAGE_LABEL[name] || name.toUpperCase());
    [...dots.children].forEach((d, j) => d.classList.toggle("on", j === pageIdx));
    store.set("page", name);
    lastSlowPaint = 0;                                         // repaint new page immediately
  }
  $("tapPrev").addEventListener("click", () => showPage(pageIdx - 1));
  $("tapNext").addEventListener("click", () => showPage(pageIdx + 1));
  // Keyboard: a USB/GPIO button on the steering column can send these keys.
  document.addEventListener("keydown", e => {
    if (e.key === "ArrowRight" || e.key === " ") showPage(pageIdx + 1);
    else if (e.key === "ArrowLeft") showPage(pageIdx - 1);
    else if (/^[1-9]$/.test(e.key) && +e.key <= PAGES.length) showPage(+e.key - 1);
    else if (e.key === "n") { nightOverride = nightOverride === null ? !isNight() : null; applyNight(); }
  });
  if (params.has("pointer")) document.body.classList.add("pointer");

  // ---------------------------------------------------------------- night mode
  let nightOverride = params.has("night") ? params.get("night") !== "0" : null;
  function isNight() {
    const h = new Date().getHours();
    return P.night.startHour > P.night.endHour
      ? h >= P.night.startHour || h < P.night.endHour
      : h >= P.night.startHour && h < P.night.endHour;
  }
  function applyNight() {
    document.documentElement.dataset.night = (nightOverride ?? isNight()) ? "1" : "0";
  }
  setInterval(applyNight, 60e3);

  // ---------------------------------------------------------------- go
  applyNight();
  showPage(pageIdx);
  connect();
  setInterval(render, 100);
  render();
})();
