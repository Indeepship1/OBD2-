# Vehicle profiles

A profile tells the monitor what it knows about one truck:

- stock tire size, for speed correction
- gear ratios, axle and low-range ratios, for the gear readout and 4LO detection
- alert limits
- the manufacturer-specific readings ("enhanced PIDs") to request on top of standard OBD-II, such as transmission temperature

Profiles live in [`ui/profiles.c`](../ui/profiles.c) as a C table, so the board needs no file system to read them. The desktop test (`make simrun` in `tools/mockups`) checks the table for mistakes: duplicate ids, gear ratios out of order, alert limits in the wrong order, text that won't fit on screen.

## How much to trust each value

Every value records its source:

| Label | Meaning |
|---|---|
| **verified** | Read correctly on a real truck by this project |
| **published** | Manufacturer spec: brochure, service manual, window sticker |
| **community** | Forums or open PID databases, not yet confirmed here |
| **guess** | Placeholder; expect it to change |

**Nothing is *verified* yet.** That starts with the test drive in step 7. Until then, treat every enhanced reading as unconfirmed. The firmware ignores replies outside a plausible range, such as a transmission temperature below −30 °C or above 170 °C.

## Profiles

| Make | Profile (chip) | Years | Fuel | Gear readout | Trans temp | Stock tire |
|---|---|---|---|---|---|---|
| Toyota | Tacoma 2016–23 | 2016–2023 | gas | **yes**: AC60E, 3.909 axle, 2.566 low (published) | mode 22 1627/1628 (community) | 265/70R16 (published, TRD Off-Road) |
| Toyota | 4Runner 2010–24 | 2010–2024 | gas | yes: A750F, 3.727, 2.566 (community) | assumed same as Tacoma (guess) | 265/70R17 (community) |
| Toyota | Tundra 2014–21 | 2014–2021 | gas | yes: AB60F, 4.30, 2.618 (community) | assumed same as Tacoma (guess) | 275/65R18 (guess) |
| Ford | F-150 2015+ | 2015+ | gas | off: axle varies by trim | mode 22 1E1C (guess: scaling unconfirmed) | ask owner |
| Ford | Ranger 2019+ | 2019+ | gas | off | 1E1C (guess) | ask owner |
| Ford | Bronco 2021+ | 2021+ | gas | off | 1E1C (guess) | ask owner |
| Ford | Super Duty gas | 2017+ | gas | off | 1E1C (guess) | ask owner |
| Ford | Super Duty diesel | 2017+ | diesel | off | 1E1C (guess) | ask owner |
| Chevy / GMC | Silverado / Sierra 1500 | 2014+ | gas | off | mode 22 1940 from TCM 7E2 (community) | ask owner |
| Chevy / GMC | HD gas | 2015+ | gas | off | 1940 (community) | ask owner |
| Chevy / GMC | HD Duramax | 2015+ | diesel | off | 1940 (community) | ask owner |
| Chevy / GMC | Colorado / Canyon | 2015+ | gas | off | 1940 (community) | ask owner |
| Ram | 1500 | 2013+ | gas | off | none yet | ask owner |
| Ram | 2500 / 3500 gas | 2014+ | gas | off | none yet | ask owner |
| Ram | 2500 / 3500 Cummins | 2013+ | diesel | off | none yet | ask owner |
| Jeep | Wrangler 2018+ | 2018+ | gas | off: axle and transfer case vary | none yet | ask owner |
| Jeep | Gladiator 2020+ | 2020+ | gas | off | none yet | ask owner |
| Nissan | Frontier | 2005+ | gas | off | none yet | ask owner |
| Nissan | Titan | 2004+ | gas | off | none yet | ask owner |
| Nissan | Titan XD gas | 2016–2024 | gas | off | none yet | ask owner |
| Nissan | Titan XD Cummins | 2016–2019 | diesel | off | none yet | ask owner |
| Generic | Gas | any 2008+ | gas | off | none | ask owner |
| Generic | Diesel | any 2010+ | diesel | off | none | ask owner |

**Gear readout.** The gear needs the transmission ratios, the axle ratio and the stock tire size. Where the axle ratio varies by trim, the readout is off and the Gear tile shows "—". Learning the gearing automatically from a few minutes of driving is a possible later addition.

**Diesel page.** Exhaust temperature, boost and fuel rail pressure come from standard OBD-II readings that most 2010+ diesels support. DPF soot and DEF level are make-specific and aren't mapped yet for any make.

**Alert limits (°F).**

| Group | Trans (warn / critical) | Converter | Coolant | Exhaust (diesel) |
|---|---|---|---|---|
| Toyota | 220 / 245 | 230 / 255 | 220 / 230 | — |
| Other gas | 220 / 245 | 230 / 255 | 225 / 240 | — |
| Diesel | 220 / 245 | 230 / 255 | 225 / 240 | 1200 / 1300 |

## VIN suggestion

The first boot reads the VIN and suggests a profile:

- **Model year** from the 10th character (standard).
- **Make** from the first 3 characters (the world manufacturer id).
- **Model** only where the VIN reliably identifies it: Toyota's Baja plant (`3TM…`) builds only the Tacoma, 5th-gen 4Runner (`JTE?U5JR`), Wrangler JL (`1C4HJX`), Gladiator (`1C6JJT`). The model is only suggested if the year falls inside the profile's range, so a 2024+ Tacoma (new generation) gets the Toyota models list rather than a wrong suggestion.

Otherwise the picker opens on that make's models. The full VIN is never shown on screen.

## Owner's truck

- 2020 Toyota Tacoma TRD Off-Road, 3.5L V6 (2GR-FKS), 6-speed automatic (AC60E)
- **Tires: 285/70R17**, about 32.7" tall. The stock TRD Off-Road size is 265/70R16, about 30.6".
- The factory speedometer reads about 6.4% low (65 on the dash is about 69 mph). The monitor shows corrected speed. Set it on the tire screen: **ORIGINAL 265/70R16**, **NOW 285/70R17**.

## Adding or fixing a truck

1. Edit the table in `ui/profiles.c`. Mark every value with its honest source.
2. Run `make simrun LVGL_DIR=…` in `tools/mockups`. The table checks must pass.
3. Once a value reads correctly on a real truck, change it to `SRC_VERIFIED` and note the truck (year, trim) here.
