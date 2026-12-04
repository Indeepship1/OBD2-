# Display design: how information reaches the driver

The screen is glanced at for about half a second at a time, while driving. Every
decision below comes from that.

## Principles

1. **Readable in one glance, from arm's length.** The main readings are at least
   40 px tall on a 5" screen. The speed is the largest thing on the screen. Labels
   are small and grey; values are large and bright.
2. **Color means something, or it isn't used.** In normal operation the whole
   screen is grey and white. **Amber** = keep an eye on it. **Red + banner** =
   act now. If you see color, something changed. You never have to read a number
   to know things are fine.
3. **Quiet when nothing is wrong.** Temperatures and voltage repaint once a
   second, not 10× a second, so digits don't flicker between 194 and 195 and
   pull your eye. RPM rounds to 50s. Range rounds to 5 mi and elevation to 50 ft.
4. **Alerts must persist before they fire.** A reading has to stay in the red for
   3 seconds before the banner appears, so one bad sample can't scare you. Tap the
   banner to snooze that alert for 5 minutes. The tile stays red.
5. **Banners say what to do, not just what's wrong.** `TRANS 249°F — SLOW DOWN · USE S4`
   rather than `ATF TEMP HIGH`. Holding the Tacoma's shifter in S4 keeps the
   converter locked and stops the 5th/6th-gear hunting that overheats ATF on grades.
6. **No small touch targets.** The only touch input is tapping the left or right
   third of the screen to change pages. You can do it without looking. A
   steering-column button that sends a keypress works too.
7. **Night palette.** After 7 pm (adjustable) the screen switches to a warm, dimmed
   palette with no pure white, so it doesn't hurt night vision or reflect in the windshield.

## Why these four pages

| Page | When you'd use it | What's on it |
|---|---|---|
| **Drive** (default) | Daily driving | Speed, gear, RPM shift light, coolant, trans temp, fuel % and range, battery, live/trip MPG |
| **Tow** | Trailer, loaded bed, long grades | Both ATF temps and coolant, each with a 10-minute trend line and a dashed warning line, plus engine load and intake air |
| **Trail** | Off-road, 4LO | Elevation, throttle %, RPM bar (wheel speed means little at a crawl), temps, voltage |
| **Diag** | Parked, or when the check-engine light comes on | Stored codes, short/long fuel trims for both V6 banks, timing, MAF, connection info |

A **CHECK ENGINE** badge with the code count shows on every page, so you can
look at the details on Diag once you've stopped.

## Why these values, for a Tacoma specifically

- **Transmission temperature** is the reading 3rd-gen Tacoma owners most want, and
  the factory cluster doesn't show it. The AC60E runs about 160–180°F in normal
  driving. It can pass 220°F when towing on grades in hot weather. Fluid life
  drops quickly above that.
- **Exact coolant temperature.** The factory gauge is buffered: the needle sits
  dead center across a wide temperature range, so it hides early overheating.
- **Corrected speed.** Many Tacomas run larger-than-stock tires, which makes the
  factory speedometer read low. `actualTireDiameterIn` in the profile fixes the
  speed, trip, and MPG shown here.
- **Gear indicator.** The 6-speed hunts between 5th and 6th on highway grades.
  Seeing the gear helps you decide when to drop to S5 or S4.
- **Battery voltage.** It catches a failing alternator or a voltage drop from
  aftermarket lights, a fridge, or a winch before the truck won't start.

## Screen sizes

The layout is sized in viewport units, so the same file fills an 800×480 (5") or
1024×600 (7") screen without changes. Tested at both.
