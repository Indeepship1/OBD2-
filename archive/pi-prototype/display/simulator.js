// Simulated Tacoma: emits the same raw frame format the Python OBD service
// sends, so the display can be built and tested on a laptop.
// Cycles through scenarios: city → highway → towing up a grade (ATF heats
// up and trips the alert) → trail crawl at altitude → back to city.
(function () {
  const P = window.VEHICLE_PROFILE;
  const eng = P.engines[P.engine];
  const ratios = P.gearRatios[P.transmission];
  const revsPerMile = 63360 / (Math.PI * P.stockTireDiameterIn);

  const SCENARIOS = [
    { name: "city",    dur: 70, targetSpeed: t => (Math.sin(t / 9) > -0.2 ? 38 : 0), load: 1.0, baro: 101, low4: false },
    { name: "highway", dur: 60, targetSpeed: () => 72, load: 1.0, baro: 100, low4: false },
    { name: "tow",     dur: 90, targetSpeed: () => 58, load: 2.4, baro: 92,  low4: false },
    { name: "trail",   dur: 70, targetSpeed: t => 3.5 + 2 * Math.sin(t / 4), load: 1.6, baro: 78, low4: true },
  ];

  // ?scenario=tow (or city/highway/trail) starts in that scenario, warmed up
  const startName = new URLSearchParams(location.search).get("scenario");
  const startIdx = Math.max(0, SCENARIOS.findIndex(x => x.name === startName));
  const s = {
    t: 0, scen: startIdx, scenT: 0,
    speed: 0, gear: 1, coolant: 120, atfPan: 95, atfConv: 100,
    fuel: 62, odoFuelBurn: 0,
    dtcs: [],
  };
  if (startName) {   // skip warm-up so the preview shows realistic temps
    s.coolant = 195; s.atfPan = startName === "tow" ? 215 : 165; s.atfConv = s.atfPan + 10;
    s.speed = SCENARIOS[startIdx].targetSpeed(0);
  }

  function step(dt) {
    s.t += dt; s.scenT += dt;
    let sc = SCENARIOS[s.scen];
    if (s.scenT > sc.dur) { s.scen = (s.scen + 1) % SCENARIOS.length; s.scenT = 0; sc = SCENARIOS[s.scen]; }

    // speed approaches target with a little noise
    const target = sc.targetSpeed(s.scenT);
    const accel = (target - s.speed) * 0.25 + (Math.random() - 0.5) * 0.8;
    s.speed = Math.max(0, s.speed + Math.max(-4, Math.min(3, accel)) * dt);

    // simple shift schedule: pick the highest gear keeping rpm above a floor
    const tcase = sc.low4 ? 2.566 : 1.0;  // Tacoma 4LO transfer case ratio
    const rpmFor = g => s.speed * revsPerMile / 60 * ratios[g - 1] * eng.finalDrive * tcase;
    const floor = accel > 1 ? 2200 * sc.load / 1.6 : 1250;
    let g = ratios.length;
    while (g > 1 && rpmFor(g) < floor) g--;
    s.gear = g;
    let rpm = rpmFor(g);
    if (s.speed < 1.5) rpm = eng.idleRpm + Math.random() * 20;            // stopped / converter slip
    else if (s.speed < 12) rpm = Math.max(rpm * 1.12, 1000);            // unlocked converter
    rpm = Math.min(rpm + (Math.random() - 0.5) * 30, eng.redlineRpm + 150);

    const throttle = Math.max(0, Math.min(100, 12 + accel * 18 * sc.load + (sc.load - 1) * 18 + Math.random() * 3));
    const load = Math.max(15, Math.min(100, 16 + throttle * 0.7 + s.speed * 0.2 + (sc.load - 1) * 20)); // speed term ≈ aero drag of a brick-shaped truck
    const maf = (1 + rpm / 1000 * load / 100 * 45) * (sc.baro / 101);      // 3.5L: ~5 g/s idle, ~40 g/s at 70 mph

    // thermal model
    const cTarget = 196 + (load > 70 ? (load - 70) * 0.5 : 0) + (sc.name === "trail" ? 6 : 0);
    if (s.coolant < 180) s.coolant += 0.9 * dt;                       // warm-up, thermostat closed
    else s.coolant += (cTarget - s.coolant) * 0.02 * dt;
    const aTarget = sc.name === "tow" ? 252 :   // hard summer climb with a trailer
                   sc.name === "trail" ? 200 : 168;
    s.atfPan += (aTarget - s.atfPan) * 0.03 * dt;
    s.atfConv += (aTarget + 12 - s.atfConv) * 0.03 * dt;

    // fuel: gal = g/s ÷ (14.7 AFR × 2797 g/gal)
    s.fuel = Math.max(0, s.fuel - (maf / (14.7 * 2797)) * dt / P.fuelTankGal * 100);

    // throw a pending code during the trail scenario to show the DTC UI
    if (sc.name === "trail" && s.scenT > 30 && !s.dtcs.length) s.dtcs = [["P0171", "System too lean (Bank 1)"]];
    if (sc.name === "city" && s.scenT < 1) s.dtcs = [];

    const voltage = (rpm > 400 ? 14.2 : 12.5) + (Math.random() - 0.5) * 0.15 - (sc.name === "trail" ? 0.25 : 0);

    return {
      t: Date.now(),
      source: "sim",
      scenario: sc.name,
      speed_mph: s.speed,
      rpm,
      coolant_f: s.coolant,
      atf_pan_f: s.atfPan,
      atf_conv_f: s.atfConv,
      iat_f: 78 + (s.speed < 10 ? 18 : 0) + (sc.name === "tow" ? 10 : 0),
      load_pct: load,
      throttle_pct: throttle,
      maf_gs: maf,
      fuel_pct: s.fuel,
      voltage,
      baro_kpa: sc.baro,
      stft_b1: (Math.random() - 0.5) * 6 + (s.dtcs.length ? 7 : 0),
      ltft_b1: 2.3 + (s.dtcs.length ? 9.4 : 0),
      stft_b2: (Math.random() - 0.5) * 6,
      ltft_b2: 1.6,
      timing_deg: 8 + (100 - load) * 0.22,
      mil: s.dtcs.length > 0,
      dtcs: s.dtcs,
    };
  }

  window.SimSource = {
    start(onFrame, hz = 10) {
      let last = performance.now();
      return setInterval(() => {
        const now = performance.now();
        // ?fast=N runs the simulation N× real time to preview scenarios quickly
        const speedup = Number(new URLSearchParams(location.search).get("fast")) || 1;
        onFrame(step(((now - last) / 1000) * speedup));
        last = now;
      }, 1000 / hz);
    },
  };
})();
