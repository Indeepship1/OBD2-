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
