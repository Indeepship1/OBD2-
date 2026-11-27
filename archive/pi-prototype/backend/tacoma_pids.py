"""PID definitions for a 2020 Toyota Tacoma.

Standard SAE J1979 (mode 01) PIDs come from python-OBD. Transmission fluid
temperature is NOT in the standard set: Toyota exposes it through mode 22
(manufacturer "read data by identifier").

    22 1627  ATF pan temperature
    22 1628  ATF temperature after the torque converter
    value °C = (A*256 + B) / 256 - 40

These come from the Tacoma owner community (TacomaWorld "Transmission fluid
temperature PIDs" thread), not a Toyota document. Owners report different
request headers working on different trucks, so the service tries each
header in ATF_HEADERS at startup and keeps the first one that answers.
"""

import obd
from obd import OBDCommand, Unit
from obd.protocols import ECU

# Tried in order. 7E0 = engine ECU (the 3rd-gen Tacoma ECM also runs the
# transmission), 7E1 = transmission ECU address on many Toyotas, 701 = header
# reported working by several 2016+ Tacoma owners.
ATF_HEADERS = [b"7E0", b"7E1", b"701"]


def _toyota_temp_decoder(messages):
    # CAN response bytes: 62 16 27 A B  -> data[0]=0x62, data[1:3]=PID, data[3:5]=value
    d = messages[0].data
    if len(d) < 5:
        return None
    raw = d[3] * 256 + d[4]
    celsius = raw / 256.0 - 40
    # A raw 0 (-40°) or anything past 180°C is a junk reply from an ECU that
    # doesn't really support the PID - treat it as no answer so header
    # detection moves on to the next candidate.
    if raw == 0 or celsius > 180:
        return None
    return Unit.Quantity(celsius, Unit.celsius)


def atf_commands(header: bytes):
    """Build the two ATF commands for a given request header."""
    return {
        "atf_pan_f": OBDCommand("ATF_PAN", "ATF pan temperature", b"221627", 5,
                                _toyota_temp_decoder, ECU.ALL, False, header=header),
        "atf_conv_f": OBDCommand("ATF_CONV", "ATF post-converter temperature", b"221628", 5,
                                 _toyota_temp_decoder, ECU.ALL, False, header=header),
    }


C = obd.commands

# Polled every cycle: these drive the speedometer, shift light, gear and MPG.
FAST = {
    "speed_mph":    C.SPEED,
    "rpm":          C.RPM,
    "maf_gs":       C.MAF,
    "throttle_pct": C.THROTTLE_POS,
    "load_pct":     C.ENGINE_LOAD,
}

# Polled every few cycles: slow-moving values.
SLOW = {
    "coolant_f":  C.COOLANT_TEMP,
    "iat_f":      C.INTAKE_TEMP,
    "fuel_pct":   C.FUEL_LEVEL,
    "voltage":    C.ELM_VOLTAGE,       # read by the adapter from OBD pin 16, no ECU round-trip
    "baro_kpa":   C.BAROMETRIC_PRESSURE,
    "timing_deg": C.TIMING_ADVANCE,
    "stft_b1":    C.SHORT_FUEL_TRIM_1,
    "ltft_b1":    C.LONG_FUEL_TRIM_1,
    "stft_b2":    C.SHORT_FUEL_TRIM_2,  # V6 only; I4 won't answer and is skipped
    "ltft_b2":    C.LONG_FUEL_TRIM_2,
}

# Unit conversion into what the display expects.
def to_display(key, quantity):
    if quantity is None:
        return None
    if key.endswith("_f"):
        return quantity.to("degF").magnitude
    if key == "speed_mph":
        return quantity.to("mph").magnitude
    if key == "baro_kpa":
        return quantity.to("kilopascal").magnitude
    if key == "voltage":
        return quantity.to("volt").magnitude
    if key == "maf_gs":
        return quantity.to("gps").magnitude
    if key == "timing_deg":
        return quantity.to("degree").magnitude
    if hasattr(quantity, "magnitude"):
        return float(quantity.magnitude)       # percent, rpm
    return quantity
