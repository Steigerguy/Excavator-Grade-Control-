"""GradeNode rev B: the netlist both the schematic and the PCB are generated from.

One board fits every link (boom, stick, guide link / bucket, tilt bucket, cab):
  ESP32-C3-MINI-1 + Murata SCL3300 inclinometer + SN65HVD230 CAN transceiver
  + 9-36 V buck (LMR16006X) + reverse/over-voltage protection
  + USB-C for programming / serial console (rev B; also powers the board on the bench).
  ICM-42688-P gyro footprint is DNP (fit it on the cab board only).

Edit this file, then run  tools/build.sh  to regenerate everything.
"""

# ---------------------------------------------------------------------------
# ESP32-C3 pin map (keep in sync with firmware/platformio.ini env:node_c3)
#   GPIO0  CAN_TX      GPIO1  CAN_RX     GPIO3  status LED
#   GPIO4  CS gyro     GPIO5  MISO       GPIO6  SCK      GPIO7  MOSI
#   GPIO10 CS SCL3300  GPIO18/19 native USB (programming)  GPIO20/21 UART0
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
         mpn="pads only, no header fitted - backup: USB-serial adapter or pogo", lcsc=""),

    # ---- USB-C: program / console. VBUS also runs the buck on the bench (no 12 V needed).
    # D6 + D2 keep USB 5 V and the 12 V supply apart. Full-speed USB, ESD on D+/D-.
    dict(ref="J3", sym="Connector:USB_C_Receptacle_USB2.0_16P", value="USB-C",
         fp="Connector_USB:USB_C_Receptacle_HRO_TYPE-C-31-M-12",
         pins={"A1": "GND", "A12": "GND", "B1": "GND", "B12": "GND", "S1": "GND",
               "A4": "VBUS", "A9": "VBUS", "B4": "VBUS", "B9": "VBUS",
               "A5": "CC1", "B5": "CC2", "A6": "USB_DP", "B6": "USB_DP",
               "A7": "USB_DM", "B7": "USB_DM"},
         mpn="HRO TYPE-C-31-M-12", lcsc="C165948"),
    dict(ref="R11", sym="Device:R", value="5.1k", fp="Resistor_SMD:R_0603_1608Metric",
         pins={"1": "CC1", "2": "GND"}, mpn="0603 1% (USB-C sink: host turns on 5 V)", lcsc="C23186"),
    dict(ref="R12", sym="Device:R", value="5.1k", fp="Resistor_SMD:R_0603_1608Metric",
         pins={"1": "CC2", "2": "GND"}, mpn="0603 1%", lcsc="C23186"),
    dict(ref="U6", sym="Power_Protection:USBLC6-2P6", value="USBLC6-2SC6",
         fp="Package_TO_SOT_SMD:SOT-23-6",
         pins={"1": "USB_DP", "6": "USB_DP", "3": "USB_DM", "4": "USB_DM", "2": "GND", "5": "VBUS"},
         mpn="USBLC6-2SC6 (USB ESD)", lcsc="C7519"),
    dict(ref="D6", sym="Device:D_Schottky", value="PMEG6010CEH",
         fp="Diode_SMD:D_SOD-123F", pins={"1": "VIN", "2": "VBUS"},
         mpn="PMEG6010CEH (USB 5 V -> buck)", lcsc="C110797"),

    # ---- Input protection --------------------------------------------------
    dict(ref="F1", sym="Device:Polyfuse", value="PTC 750mA",
         fp="Fuse:Fuse_1206_3216Metric", pins={"1": "VIN_RAW", "2": "VIN_F"},
         mpn="PTC 1206 0.75A hold / 1.5A trip, 30V", lcsc="C56390849"),
    dict(ref="D1", sym="Device:D_TVS", value="SMAJ33A",
         fp="Diode_SMD:D_SMA", pins={"1": "VIN_F", "2": "GND"},
         mpn="SMAJ33A (unidirectional, K=pad1)", lcsc="C7544678"),
    dict(ref="D2", sym="Device:D_Schottky", value="PMEG6010CEH",
         fp="Diode_SMD:D_SOD-123F", pins={"1": "VIN", "2": "VIN_F"},
         mpn="PMEG6010CEH 60V 1A (reverse polarity)", lcsc="C110797"),
    dict(ref="C1", sym="Device:C", value="2.2uF 50V", fp="Capacitor_SMD:C_1206_3216Metric",
         pins={"1": "VIN", "2": "GND"}, mpn="X7R 1206 50V", lcsc="C50254"),
    dict(ref="C2", sym="Device:C", value="100nF 50V", fp="Capacitor_SMD:C_0603_1608Metric",
         pins={"1": "VIN", "2": "GND"}, mpn="X7R 0603 50V", lcsc="C14663"),

    # ---- 9-36 V -> 3.3 V buck (LMR16006X, 700 kHz, non-synchronous) ----------
    dict(ref="U1", sym="Regulator_Switching:LMR16006YQ", value="LMR16006XDDCR",
         fp="Package_TO_SOT_SMD:TSOT-23-6",
         pins={"1": "CB", "2": "GND", "3": "FB", "4": "VIN", "5": "VIN", "6": "SW"},
         mpn="LMR16006XDDCR (X = 0.7 MHz)", lcsc="C87080"),
    dict(ref="C3", sym="Device:C", value="100nF 50V", fp="Capacitor_SMD:C_0603_1608Metric",
         pins={"1": "CB", "2": "SW"}, mpn="X7R 0603 25V", lcsc="C14663"),
    dict(ref="D3", sym="Device:D_Schottky", value="PMEG6010CEH",
         fp="Diode_SMD:D_SOD-123F", pins={"1": "SW", "2": "GND"},
         mpn="PMEG6010CEH 60V 1A (catch diode)", lcsc="C110797"),
    dict(ref="L1", sym="Device:L", value="22uH", fp="Inductor_SMD:L_Sunlord_SWPA4020S",
         pins={"1": "SW", "2": "+3V3"}, mpn="Sunlord SWPA4020S220MT (>=0.8A sat)", lcsc="C1847949"),
    dict(ref="C4", sym="Device:C", value="22uF 10V", fp="Capacitor_SMD:C_0805_2012Metric",
         pins={"1": "+3V3", "2": "GND"}, mpn="X5R 0805 10V", lcsc="C45783"),
    dict(ref="C5", sym="Device:C", value="22uF 10V", fp="Capacitor_SMD:C_0805_2012Metric",
         pins={"1": "+3V3", "2": "GND"}, mpn="X5R 0805 10V", lcsc="C45783"),
    dict(ref="R1", sym="Device:R", value="100k 1%", fp="Resistor_SMD:R_0603_1608Metric",
         pins={"1": "+3V3", "2": "FB"}, mpn="0603 1%", lcsc=LCSC_VERIFY),
    dict(ref="R2", sym="Device:R", value="30.1k 1%", fp="Resistor_SMD:R_0603_1608Metric",
         pins={"1": "FB", "2": "GND"}, mpn="0603 1%  (Vout = 0.765*(1+R1/R2) = 3.31 V)", lcsc="C54830558"),

    # ---- ESP32-C3 module ---------------------------------------------------
    dict(ref="U2", sym="GradeNode:ESP32-C3-MINI-1", value="ESP32-C3-MINI-1-N4",
         fp="GradeNode:ESP32-C3-MINI-1",
         pins={"3": "+3V3", "8": "EN", "12": "CAN_TX", "13": "CAN_RX", "5": "STRAP2",
               "6": "LED", "18": "CS_GYR", "19": "MISO", "20": "SCK", "21": "MOSI",
               "22": "STRAP8", "23": "BOOT", "16": "CS_SCL", "26": "USB_DM", "27": "USB_DP",
               "30": "U0RX", "31": "U0TX",
               **{str(n): "GND" for n in [1, 2, 11, 14] + list(range(36, 54))}},
         mpn="ESP32-C3-MINI-1-N4", lcsc="C2838502"),
    dict(ref="C6", sym="Device:C", value="10uF", fp="Capacitor_SMD:C_0805_2012Metric",
         pins={"1": "+3V3", "2": "GND"}, mpn="X5R 0805 10V", lcsc="C15850"),
    dict(ref="C7", sym="Device:C", value="100nF 50V", fp="Capacitor_SMD:C_0603_1608Metric",
         pins={"1": "+3V3", "2": "GND"}, mpn="X7R 0603", lcsc="C14663"),
    dict(ref="R3", sym="Device:R", value="10k", fp="Resistor_SMD:R_0603_1608Metric",
         pins={"1": "+3V3", "2": "EN"}, mpn="0603", lcsc="C25804"),
    dict(ref="C8", sym="Device:C", value="1uF", fp="Capacitor_SMD:C_0603_1608Metric",
         pins={"1": "EN", "2": "GND"}, mpn="X7R 0603 (EN power-up delay)", lcsc="C15849"),
    dict(ref="R4", sym="Device:R", value="10k", fp="Resistor_SMD:R_0603_1608Metric",
         pins={"1": "+3V3", "2": "BOOT"}, mpn="0603", lcsc="C25804"),
    dict(ref="R5", sym="Device:R", value="10k", fp="Resistor_SMD:R_0603_1608Metric",
         pins={"1": "+3V3", "2": "STRAP8"}, mpn="0603 (GPIO8 must be high at boot)", lcsc="C25804"),
    dict(ref="R6", sym="Device:R", value="10k", fp="Resistor_SMD:R_0603_1608Metric",
         pins={"1": "+3V3", "2": "STRAP2"}, mpn="0603 (GPIO2 must be high at boot)", lcsc="C25804"),
    dict(ref="R7", sym="Device:R", value="1k", fp="Resistor_SMD:R_0603_1608Metric",
         pins={"1": "LED", "2": "LED_A"}, mpn="0603", lcsc="C21190"),
    dict(ref="D4", sym="Device:LED", value="green", fp="LED_SMD:LED_0603_1608Metric",
         pins={"1": "GND", "2": "LED_A"}, mpn="0603 green LED", lcsc="C51933293"),

    # ---- CAN -----------------------------------------------------------------
    dict(ref="U3", sym="Interface_CAN_LIN:SN65HVD230", value="SN65HVD230DR",
         fp="Package_SO:SOIC-8_3.9x4.9mm_P1.27mm",
         pins={"1": "CAN_TX", "2": "GND", "3": "+3V3", "4": "CAN_RX", "6": "CANL",
               "7": "CANH", "8": "GND"},
         mpn="SN65HVD230DR", lcsc="C12084"),
    dict(ref="C9", sym="Device:C", value="100nF 50V", fp="Capacitor_SMD:C_0603_1608Metric",
         pins={"1": "+3V3", "2": "GND"}, mpn="X7R 0603", lcsc="C14663"),
    dict(ref="D5", sym="Power_Protection:NUP2105L", value="NUP2105L",
         fp="Package_TO_SOT_SMD:SOT-23", pins={"1": "CANH", "2": "CANL", "3": "GND"},
         mpn="NUP2105LT1G (CAN ESD)", lcsc="C284104"),
    dict(ref="JP1", sym="Jumper:SolderJumper_2_Open", value="TERM",
         fp="Jumper:SolderJumper-2_P1.3mm_Open_RoundedPad1.0x1.5mm",
         pins={"1": "CANH", "2": "TERM"}, mpn="bridge on the LAST node only", lcsc=""),
    dict(ref="R8", sym="Device:R", value="120R", fp="Resistor_SMD:R_0805_2012Metric",
         pins={"1": "TERM", "2": "CANL"}, mpn="0805 1%", lcsc="C17437"),

    # ---- Inclinometer --------------------------------------------------------
    dict(ref="U4", sym="GradeNode:SCL3300-D01", value="SCL3300-D01",
         fp="GradeNode:SCL3300-D01",
         pins={"1": "GND", "2": "A_EXTC", "3": "GND", "4": "+3V3", "5": "CS_SCL",
               "6": "MISO", "7": "MOSI", "8": "SCK", "9": "+3V3", "10": "D_EXTC",
               "11": "GND", "12": "GND"},
         mpn="Murata SCL3300-D01-10 (or -004 tape)", lcsc=LCSC_VERIFY),
    dict(ref="C10", sym="Device:C", value="100nF 50V", fp="Capacitor_SMD:C_0603_1608Metric",
         pins={"1": "+3V3", "2": "GND"}, mpn="X7R 0603 (VDD)", lcsc="C14663"),
    dict(ref="C11", sym="Device:C", value="100nF 50V", fp="Capacitor_SMD:C_0603_1608Metric",
         pins={"1": "+3V3", "2": "GND"}, mpn="X7R 0603 (DVIO)", lcsc="C14663"),
    dict(ref="C12", sym="Device:C", value="100nF 50V", fp="Capacitor_SMD:C_0603_1608Metric",
         pins={"1": "A_EXTC", "2": "GND"}, mpn="X7R 0603 (A_EXTC)", lcsc="C14663"),
    dict(ref="C13", sym="Device:C", value="100nF 50V", fp="Capacitor_SMD:C_0603_1608Metric",
         pins={"1": "D_EXTC", "2": "GND"}, mpn="X7R 0603 (D_EXTC)", lcsc="C14663"),
    dict(ref="R9", sym="Device:R", value="10k", fp="Resistor_SMD:R_0603_1608Metric",
         pins={"1": "+3V3", "2": "CS_SCL"}, mpn="0603", lcsc="C25804"),

    # ---- Optional gyro (cab board only) -------------------------------------
    dict(ref="U5", sym="GradeNode:ICM-42688-P", value="ICM-42688-P",
         fp="Package_LGA:LGA-14_3x2.5mm_P0.5mm_LayoutBorder3x4y",
         pins={"1": "MISO", "2": "GND", "3": "GND", "5": "+3V3", "6": "GND", "7": "GND",
               "8": "+3V3", "10": "GND", "11": "GND", "12": "CS_GYR", "13": "SCK", "14": "MOSI"},
         mpn="TDK ICM-42688-P (fit on cab node only)", lcsc=LCSC_VERIFY, dnp=True),
    dict(ref="C14", sym="Device:C", value="100nF 50V", fp="Capacitor_SMD:C_0603_1608Metric",
         pins={"1": "+3V3", "2": "GND"}, mpn="X7R 0603", lcsc="C14663", dnp=True),
    dict(ref="R10", sym="Device:R", value="10k", fp="Resistor_SMD:R_0603_1608Metric",
         pins={"1": "+3V3", "2": "CS_GYR"}, mpn="0603 (keeps gyro CS idle)", lcsc="C25804"),

    # ---- Mechanical ----------------------------------------------------------
    dict(ref="H1", sym="Mechanical:MountingHole", value="M2", fp="MountingHole:MountingHole_2.2mm_M2", pins={}, mpn="", lcsc=""),
    dict(ref="H2", sym="Mechanical:MountingHole", value="M2", fp="MountingHole:MountingHole_2.2mm_M2", pins={}, mpn="", lcsc=""),
    dict(ref="H3", sym="Mechanical:MountingHole", value="M2", fp="MountingHole:MountingHole_2.2mm_M2", pins={}, mpn="", lcsc=""),
    dict(ref="H4", sym="Mechanical:MountingHole", value="M2", fp="MountingHole:MountingHole_2.2mm_M2", pins={}, mpn="", lcsc=""),
]

# Manufacturer part numbers as JLCPCB's catalogue lists them (from its BOM match). The JLC BOM
# uses these as the Comment, so JLC doesn't ask to confirm "10k" vs "0603WAF1002T5E" on every line.
# R1: JLC's own match was an odd extended part; this MPN is the common UNI-ROYAL one (JLC basic library).
JLC_MPN = {
    "C1": "CL31B225KBHNNNE", "C2": "CC0603KRX7R9BB104", "C4": "CL21A226MAQNNNE",
    "C6": "CL21A106KAYNNNE", "C8": "CL10A105KB8NNNC", "D1": "SMAJ33A", "D2": "PMEG6010CEH,115",
    "D4": "GL0603UG01", "D5": "NUP2105L", "L1": "SRP4020TA-220M", "R1": "0603WAF1003T5E",
    "R2": "FRQ0603F3012TS", "R11": "0603WAF5101T5E", "U6": "USBLC6-2SC6", "J3": "TYPE-C-31-M-12",
    "D6": "PMEG6010CEH,115", "R3": "0603WAF1002T5E", "R7": "0603WAF1001T5E", "R8": "0805W8F1200T5E",
    "U1": "LMR16006XDDCR", "U2": "ESP32-C3-MINI-1-N4", "U3": "SN65HVD230DR", "U4": "SCL3300-D01",
    "U5": "ICM-42688-P",
}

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
