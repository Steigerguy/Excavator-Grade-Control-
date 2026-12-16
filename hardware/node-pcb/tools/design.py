"""GradeNode rev B: the netlist both the schematic and the PCB are generated from.

One board fits every link (boom, stick, guide link / bucket, tilt bucket, cab):
  ESP32-C3-MINI-1 + Murata SCL3300 inclinometer + SN65HVD230 CAN transceiver
  + 9-36 V buck (LMR16006X) + reverse/over-voltage protection.
  ICM-42688-P gyro footprint is DNP (fit it on the cab board only).
  rev B: J3 input for a boom swing angle sensor (12 V or 3.3 V supply, 0-5 V out),
  read on GPIO3; the status LED moved from GPIO3 to GPIO21.

Edit this file, then run  tools/build.sh  to regenerate everything.
"""

# ---------------------------------------------------------------------------
# ESP32-C3 pin map (keep in sync with firmware/platformio.ini env:node_c3)
#   GPIO0  CAN_TX      GPIO1  CAN_RX     GPIO3  swing sensor (ADC1_CH3, /2 divider)
#   GPIO4  CS gyro     GPIO5  MISO       GPIO6  SCK      GPIO7  MOSI
#   GPIO10 CS SCL3300  GPIO18/19 native USB (programming)  GPIO20 UART0 RX
#   GPIO21 UART0 TX + status LED
#   GPIO2, GPIO8 strap pull-ups, GPIO9 = BOOT (pull-up, pad to GND)
# ---------------------------------------------------------------------------

LCSC_VERIFY = "verify"

# Each part: ref, symbol (lib_id), value, footprint, pins {pin: net}, extra fields
# Symbols prefixed "GradeNode:" are generated in gen_sch.py.
PARTS = [
    # ---- Connector: two cables in parallel (daisy-chain IN / OUT) -------------
    dict(ref="J1", sym="Connector_Generic:Conn_02x04_Odd_Even", value="12V/GND/CANH/CANL",
         fp="Connector_PinHeader_2.54mm:PinHeader_2x04_P2.54mm_Vertical",
         pins={"1": "VIN_RAW", "2": "VIN_RAW", "3": "GND", "4": "GND",
               "5": "CANH", "6": "CANH", "7": "CANL", "8": "CANL"},
         mpn="solder wires direct (or 2x4 2.54 header)", lcsc=""),
    dict(ref="J2", sym="Connector_Generic:Conn_01x08", value="PROG",
         fp="Connector_PinHeader_1.27mm:PinHeader_1x08_P1.27mm_Vertical",
         pins={"1": "+3V3", "2": "GND", "3": "USB_DM", "4": "USB_DP",
               "5": "EN", "6": "BOOT", "7": "U0TX", "8": "U0RX"},
         mpn="pads only, no header fitted - pogo / solder a USB lead", lcsc=""),
    dict(ref="J3", sym="Connector_Generic:Conn_01x04", value="SWING 12V/3V3/SIG/GND",
         fp="Connector_PinHeader_2.54mm:PinHeader_1x04_P2.54mm_Vertical",
         pins={"1": "VIN", "2": "+3V3", "3": "AIN", "4": "GND"},
         mpn="boom swing angle sensor: solder wires direct (boom node only)", lcsc=""),

    # ---- Input protection --------------------------------------------------
    dict(ref="F1", sym="Device:Polyfuse", value="PTC 350mA",
         fp="Fuse:Fuse_1206_3216Metric", pins={"1": "VIN_RAW", "2": "VIN_F"},
         mpn="PTC 1206 0.35A hold >=30V (e.g. Littelfuse 1206L035)", lcsc=LCSC_VERIFY),
    dict(ref="D1", sym="Device:D_TVS", value="SMAJ33A",
         fp="Diode_SMD:D_SMA", pins={"1": "VIN_F", "2": "GND"},
         mpn="SMAJ33A (unidirectional, K=pad1)", lcsc=LCSC_VERIFY),
    dict(ref="D2", sym="Device:D_Schottky", value="PMEG6010CEH",
         fp="Diode_SMD:D_SOD-123F", pins={"1": "VIN", "2": "VIN_F"},
         mpn="PMEG6010CEH 60V 1A (reverse polarity)", lcsc=LCSC_VERIFY),
    dict(ref="C1", sym="Device:C", value="2.2uF 50V", fp="Capacitor_SMD:C_1206_3216Metric",
         pins={"1": "VIN", "2": "GND"}, mpn="X7R 1206 50V", lcsc=LCSC_VERIFY),
    dict(ref="C2", sym="Device:C", value="100nF 50V", fp="Capacitor_SMD:C_0603_1608Metric",
         pins={"1": "VIN", "2": "GND"}, mpn="X7R 0603 50V", lcsc=LCSC_VERIFY),

    # ---- 9-36 V -> 3.3 V buck (LMR16006X, 700 kHz, non-synchronous) ----------
    dict(ref="U1", sym="Regulator_Switching:LMR16006YQ", value="LMR16006XDDCR",
         fp="Package_TO_SOT_SMD:TSOT-23-6",
         pins={"1": "CB", "2": "GND", "3": "FB", "4": "VIN", "5": "VIN", "6": "SW"},
         mpn="LMR16006XDDCR (X = 0.7 MHz)", lcsc=LCSC_VERIFY),
    dict(ref="C3", sym="Device:C", value="100nF", fp="Capacitor_SMD:C_0603_1608Metric",
         pins={"1": "CB", "2": "SW"}, mpn="X7R 0603 25V", lcsc=LCSC_VERIFY),
    dict(ref="D3", sym="Device:D_Schottky", value="PMEG6010CEH",
         fp="Diode_SMD:D_SOD-123F", pins={"1": "SW", "2": "GND"},
         mpn="PMEG6010CEH 60V 1A (catch diode)", lcsc=LCSC_VERIFY),
    dict(ref="L1", sym="Device:L", value="22uH", fp="Inductor_SMD:L_Sunlord_SWPA4020S",
         pins={"1": "SW", "2": "+3V3"}, mpn="Sunlord SWPA4020S220MT (>=0.8A sat)", lcsc=LCSC_VERIFY),
    dict(ref="C4", sym="Device:C", value="22uF 10V", fp="Capacitor_SMD:C_0805_2012Metric",
         pins={"1": "+3V3", "2": "GND"}, mpn="X5R 0805 10V", lcsc=LCSC_VERIFY),
    dict(ref="C5", sym="Device:C", value="22uF 10V", fp="Capacitor_SMD:C_0805_2012Metric",
         pins={"1": "+3V3", "2": "GND"}, mpn="X5R 0805 10V", lcsc=LCSC_VERIFY),
    dict(ref="R1", sym="Device:R", value="100k 1%", fp="Resistor_SMD:R_0603_1608Metric",
         pins={"1": "+3V3", "2": "FB"}, mpn="0603 1%", lcsc=LCSC_VERIFY),
    dict(ref="R2", sym="Device:R", value="30.1k 1%", fp="Resistor_SMD:R_0603_1608Metric",
         pins={"1": "FB", "2": "GND"}, mpn="0603 1%  (Vout = 0.765*(1+R1/R2) = 3.31 V)", lcsc=LCSC_VERIFY),

    # ---- ESP32-C3 module ---------------------------------------------------
    dict(ref="U2", sym="GradeNode:ESP32-C3-MINI-1", value="ESP32-C3-MINI-1-N4",
         fp="GradeNode:ESP32-C3-MINI-1",
         pins={"3": "+3V3", "8": "EN", "12": "CAN_TX", "13": "CAN_RX", "5": "STRAP2",
               "6": "ANG", "18": "CS_GYR", "19": "MISO", "20": "SCK", "21": "MOSI",
               "22": "STRAP8", "23": "BOOT", "16": "CS_SCL", "26": "USB_DM", "27": "USB_DP",
               "30": "U0RX", "31": "U0TX",
               **{str(n): "GND" for n in [1, 2, 11, 14] + list(range(36, 54))}},
         mpn="ESP32-C3-MINI-1-N4", lcsc="C2838502"),
    dict(ref="C6", sym="Device:C", value="10uF", fp="Capacitor_SMD:C_0805_2012Metric",
         pins={"1": "+3V3", "2": "GND"}, mpn="X5R 0805 10V", lcsc=LCSC_VERIFY),
    dict(ref="C7", sym="Device:C", value="100nF", fp="Capacitor_SMD:C_0603_1608Metric",
         pins={"1": "+3V3", "2": "GND"}, mpn="X7R 0603", lcsc=LCSC_VERIFY),
    dict(ref="R3", sym="Device:R", value="10k", fp="Resistor_SMD:R_0603_1608Metric",
         pins={"1": "+3V3", "2": "EN"}, mpn="0603", lcsc=LCSC_VERIFY),
    dict(ref="C8", sym="Device:C", value="1uF", fp="Capacitor_SMD:C_0603_1608Metric",
         pins={"1": "EN", "2": "GND"}, mpn="X7R 0603 (EN power-up delay)", lcsc=LCSC_VERIFY),
    dict(ref="R4", sym="Device:R", value="10k", fp="Resistor_SMD:R_0603_1608Metric",
         pins={"1": "+3V3", "2": "BOOT"}, mpn="0603", lcsc=LCSC_VERIFY),
    dict(ref="R5", sym="Device:R", value="10k", fp="Resistor_SMD:R_0603_1608Metric",
         pins={"1": "+3V3", "2": "STRAP8"}, mpn="0603 (GPIO8 must be high at boot)", lcsc=LCSC_VERIFY),
    dict(ref="R6", sym="Device:R", value="10k", fp="Resistor_SMD:R_0603_1608Metric",
         pins={"1": "+3V3", "2": "STRAP2"}, mpn="0603 (GPIO2 must be high at boot)", lcsc=LCSC_VERIFY),
    dict(ref="R7", sym="Device:R", value="1k", fp="Resistor_SMD:R_0603_1608Metric",
         pins={"1": "U0TX", "2": "LED_A"}, mpn="0603 (LED on GPIO21 / U0TX)", lcsc=LCSC_VERIFY),
    dict(ref="D4", sym="Device:LED", value="green", fp="LED_SMD:LED_0603_1608Metric",
         pins={"1": "GND", "2": "LED_A"}, mpn="0603 green LED", lcsc=LCSC_VERIFY),

    # ---- CAN -----------------------------------------------------------------
    dict(ref="U3", sym="Interface_CAN_LIN:SN65HVD230", value="SN65HVD230DR",
         fp="Package_SO:SOIC-8_3.9x4.9mm_P1.27mm",
         pins={"1": "CAN_TX", "2": "GND", "3": "+3V3", "4": "CAN_RX", "6": "CANL",
               "7": "CANH", "8": "GND"},
         mpn="SN65HVD230DR", lcsc="C12084"),
    dict(ref="C9", sym="Device:C", value="100nF", fp="Capacitor_SMD:C_0603_1608Metric",
         pins={"1": "+3V3", "2": "GND"}, mpn="X7R 0603", lcsc=LCSC_VERIFY),
    dict(ref="D5", sym="Power_Protection:NUP2105L", value="NUP2105L",
         fp="Package_TO_SOT_SMD:SOT-23", pins={"1": "CANH", "2": "CANL", "3": "GND"},
         mpn="NUP2105LT1G (CAN ESD)", lcsc=LCSC_VERIFY),
    dict(ref="JP1", sym="Jumper:SolderJumper_2_Open", value="TERM",
         fp="Jumper:SolderJumper-2_P1.3mm_Open_RoundedPad1.0x1.5mm",
         pins={"1": "CANH", "2": "TERM"}, mpn="bridge on the LAST node only", lcsc=""),
    dict(ref="R8", sym="Device:R", value="120R", fp="Resistor_SMD:R_0805_2012Metric",
         pins={"1": "TERM", "2": "CANL"}, mpn="0805 1%", lcsc=LCSC_VERIFY),

    # ---- Inclinometer --------------------------------------------------------
    dict(ref="U4", sym="GradeNode:SCL3300-D01", value="SCL3300-D01",
         fp="GradeNode:SCL3300-D01",
         pins={"1": "GND", "2": "A_EXTC", "3": "GND", "4": "+3V3", "5": "CS_SCL",
               "6": "MISO", "7": "MOSI", "8": "SCK", "9": "+3V3", "10": "D_EXTC",
               "11": "GND", "12": "GND"},
         mpn="Murata SCL3300-D01-10 (or -004 tape)", lcsc=LCSC_VERIFY),
    dict(ref="C10", sym="Device:C", value="100nF", fp="Capacitor_SMD:C_0603_1608Metric",
         pins={"1": "+3V3", "2": "GND"}, mpn="X7R 0603 (VDD)", lcsc=LCSC_VERIFY),
    dict(ref="C11", sym="Device:C", value="100nF", fp="Capacitor_SMD:C_0603_1608Metric",
         pins={"1": "+3V3", "2": "GND"}, mpn="X7R 0603 (DVIO)", lcsc=LCSC_VERIFY),
    dict(ref="C12", sym="Device:C", value="100nF", fp="Capacitor_SMD:C_0603_1608Metric",
         pins={"1": "A_EXTC", "2": "GND"}, mpn="X7R 0603 (A_EXTC)", lcsc=LCSC_VERIFY),
    dict(ref="C13", sym="Device:C", value="100nF", fp="Capacitor_SMD:C_0603_1608Metric",
         pins={"1": "D_EXTC", "2": "GND"}, mpn="X7R 0603 (D_EXTC)", lcsc=LCSC_VERIFY),
    dict(ref="R9", sym="Device:R", value="10k", fp="Resistor_SMD:R_0603_1608Metric",
         pins={"1": "+3V3", "2": "CS_SCL"}, mpn="0603", lcsc=LCSC_VERIFY),

    # ---- Optional gyro (cab board only) -------------------------------------
    dict(ref="U5", sym="GradeNode:ICM-42688-P", value="ICM-42688-P",
         fp="Package_LGA:LGA-14_3x2.5mm_P0.5mm_LayoutBorder3x4y",
         pins={"1": "MISO", "2": "GND", "3": "GND", "5": "+3V3", "6": "GND", "7": "GND",
               "8": "+3V3", "10": "GND", "11": "GND", "12": "CS_GYR", "13": "SCK", "14": "MOSI"},
         mpn="TDK ICM-42688-P (fit on cab node only)", lcsc=LCSC_VERIFY, dnp=True),
    dict(ref="C14", sym="Device:C", value="100nF", fp="Capacitor_SMD:C_0603_1608Metric",
         pins={"1": "+3V3", "2": "GND"}, mpn="X7R 0603", lcsc=LCSC_VERIFY, dnp=True),
    dict(ref="R10", sym="Device:R", value="10k", fp="Resistor_SMD:R_0603_1608Metric",
         pins={"1": "+3V3", "2": "CS_GYR"}, mpn="0603 (keeps gyro CS idle)", lcsc=LCSC_VERIFY),

    # ---- Boom swing sensor input (rev B) ---------------------------------------
    # 0-5 V sensor out -> /2 -> GPIO3. 10k in series also protects the pin from a
    # wiring fault to 12 V (< 1 mA into the clamp diode). Unplugged reads 0 V.
    dict(ref="R11", sym="Device:R", value="10k 1%", fp="Resistor_SMD:R_0603_1608Metric",
         pins={"1": "AIN", "2": "ANG"}, mpn="0603 1%", lcsc=LCSC_VERIFY),
    dict(ref="R12", sym="Device:R", value="10k 1%", fp="Resistor_SMD:R_0603_1608Metric",
         pins={"1": "ANG", "2": "GND"}, mpn="0603 1%", lcsc=LCSC_VERIFY),
    dict(ref="C15", sym="Device:C", value="100nF", fp="Capacitor_SMD:C_0603_1608Metric",
         pins={"1": "ANG", "2": "GND"}, mpn="X7R 0603 (ADC filter)", lcsc=LCSC_VERIFY),

    # ---- Mechanical ----------------------------------------------------------
    dict(ref="H1", sym="Mechanical:MountingHole", value="M2", fp="MountingHole:MountingHole_2.2mm_M2", pins={}, mpn="", lcsc=""),
    dict(ref="H2", sym="Mechanical:MountingHole", value="M2", fp="MountingHole:MountingHole_2.2mm_M2", pins={}, mpn="", lcsc=""),
    dict(ref="H3", sym="Mechanical:MountingHole", value="M2", fp="MountingHole:MountingHole_2.2mm_M2", pins={}, mpn="", lcsc=""),
]

POWER_NETS = {"VIN_RAW", "VIN_F", "VIN", "SW", "+3V3", "GND"}


def nets():
    out = {}
    for p in PARTS:
        for pin, n in p["pins"].items():
            out.setdefault(n, []).append((p["ref"], pin))
    return out


if __name__ == "__main__":
    for n, conns in sorted(nets().items()):
        print(f"{n:8s} {len(conns):2d}  " + " ".join(f"{r}.{p}" for r, p in conns))
