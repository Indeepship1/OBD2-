# Hardware

## Main board: Waveshare ESP32-S3-Touch-LCD-4.3B

Confirmed from Waveshare's wiki (ESP32-S3-Touch-LCD-4.3B):

- **Module:** ESP32-S3-WROOM-1-N16R8 (16 MB flash, 8 MB PSRAM)
- **Screen:** 4.3" 800×480, capacitive 5-point touch over I2C, with interrupt
- **Power:** **7–36 V DC wide-voltage input** on a screw terminal, so it runs directly from the truck's 12 V with no converter. USB-C is for flashing and bench power.
- **Onboard:** CAN transceiver (CAN 2.0) on a screw terminal; termination resistor switch; microSD slot; RS485; I2C terminal
- **Isolated I/O:** optocoupler-isolated digital inputs (5–36 V) and digital outputs (5–36 V, up to 450 mA sink), controlled through a CH422G expander. One output can drive the alert beeper.
- **Also:** RTC battery socket (keeps time while asleep); 3.7 V Li-ion connector (not used)
- **Connections:** CAN, I2C, RS485 and the isolated I/O come out on 3.5 mm screw terminals. **There is no free UART connector**, so the GPS must use I2C.

## Pins used by the firmware

From Waveshare's wiki for the 4.3B.

| Function | Pins |
|---|---|
| RGB LCD | HSYNC 46, VSYNC 3, DE 5, PCLK 7; B3–B7 = 14, 38, 18, 17, 10; G2–G7 = 39, 0, 45, 48, 47, 21; R3–R7 = 1, 2, 42, 41, 40 |
| I2C bus (CH422G, GT911 touch, RTC, I2C terminal) | SDA 8, SCL 9 |
| Touch interrupt | 4 |
| CAN | TX 15, RX 16 |
| microSD (SPI) | MOSI 11, SCK 12, MISO 13; CS on CH422G EXIO4 |
| RS485 | RX 43, TX 44 |

CH422G expander: EXIO1 touch reset, EXIO2 backlight, EXIO3 LCD reset, EXIO4 SD chip select, EXIO0/EXIO5 isolated inputs DI0/DI1. Isolated outputs DO0/DO1 are its open-drain outputs; **DO0 drives the alert beeper**.

### To verify on the first power-up

These come from Waveshare's published defaults and are marked `VERIFY` in `firmware/src/board.cpp`:

- **Panel timings** (16 MHz pixel clock, porches 8/8, pulse 4). A shifted or flickering picture means adjust these.
- **Touch orientation.** If taps land mirrored, flip the swap/invert flags.
- **Beeper polarity on DO0.**

The firmware uses ESP-IDF 4.4's RGB driver (Arduino-ESP32 2.0.17), which has one frame buffer in PSRAM. Some tearing is possible during swipes. If it bothers you, moving to Arduino-ESP32 3.x (ESP-IDF 5) allows double buffering.

## Truck connection

| OBD-II pin | Signal | Goes to |
|---|---|---|
| 16 | +12 V battery (always on) | inline fuse (2 A) → 4.3B 7–36 V input |
| 4 / 5 | Chassis / signal ground | 4.3B GND |
| 6 | CAN-H (500 kbit/s on 2008+ vehicles) | 4.3B CAN-H |
| 14 | CAN-L | 4.3B CAN-L |

The CAN termination switch on the board stays **off** in the truck, because the truck's network is already terminated. It's turned **on** for the desk test against `desk-truck/`.

## Parts list

See the README. GPS: u-blox NEO-M8N (UART) through an SC16IS750 I2C-to-UART bridge on the 4.3B I2C terminal.
