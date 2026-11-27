// Vehicle profile: 2020 Toyota Tacoma (3rd gen, "N300").
// Every Tacoma-specific number the display uses lives here, so tire size,
// engine, or alert limits can be changed without touching the UI code.
window.VEHICLE_PROFILE = {
  name: "2020 Tacoma",

  // "V6" = 3.5L 2GR-FKS (278 hp, D-4S port + direct injection)
  // "I4" = 2.7L 2TR-FE (159 hp)
  engine: "V6",
  engines: {
    V6: { label: "3.5L V6 2GR-FKS", redlineRpm: 6000, shiftHintRpm: 5200, idleRpm: 650, finalDrive: 3.909 },
    I4: { label: "2.7L I4 2TR-FE",  redlineRpm: 5200, shiftHintRpm: 4600, idleRpm: 700, finalDrive: 4.300 },
  },

  // Aisin AC60E 6-speed automatic gear ratios. The display works out the
  // current gear from RPM ÷ wheel speed, since generic OBD doesn't report it.
  // Manual-transmission trucks: set transmission to "6MT" (ratios approximate; verify for your truck).
  transmission: "AC60E",
  gearRatios: {
    AC60E: [3.600, 2.090, 1.488, 1.000, 0.687, 0.580],
    "6MT": [4.007, 2.507, 1.553, 1.000, 0.818, 0.704],
  },
  // Tire diameters in inches. The ECU computes speed assuming the factory
  // tire, so on upsized tires the OBD speed (and dash speedo) reads low.
  //   stockTireDiameterIn  – what the truck was built with (TRD Off-Road 265/70R16 ≈ 30.6")
  //   actualTireDiameterIn – what's on it now (e.g. 285/70R17 ≈ 32.7")
  // The display shows corrected speed/distance and uses the stock size for gear math.
  stockTireDiameterIn: 30.6,
  actualTireDiameterIn: 30.6,

  fuelTankGal: 21.1,

  // Alert limits (°F, volts, %). warn = amber tile, crit = red banner.
  limits: {
    coolant_f:   { warnHigh: 220, critHigh: 230 },  // thermostat opens ~180°F; normal cruise 190–205°F
    atf_pan_f:   { warnHigh: 220, critHigh: 245 },  // Toyota WS fluid; sustained >220°F shortens fluid life
    atf_conv_f:  { warnHigh: 230, critHigh: 255 },  // post-converter runs hotter than the pan
    iat_f:       { warnHigh: 140 },
    voltage:     { warnLow: 12.2, critLow: 11.8, warnHigh: 15.0 }, // engine running: 13.8–14.6 is healthy
    fuel_pct:    { warnLow: 15, critLow: 7 },       // 15% ≈ 3 gal ≈ 55–60 mi
    load_pct:    { warnHigh: 90 },
  },

  // Night palette switches automatically between these hours (24h clock).
  night: { startHour: 19, endHour: 7 },

  // Pages the driver steps through (tap left/right third of screen, or a button).
  pages: ["drive", "tow", "trail", "diag"],
};
