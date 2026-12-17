"""GradeCab rev A: the cab controller carrier board. Netlist for both schematic and PCB.

Plug-in modules (hand-soldered sockets):
  ESP32-DevKitC (38 pin) on 2 x 19 sockets  - the controller (firmware/src/controller)
  ArduSimple simpleRTK2B on Arduino Uno sockets - GNSS 1 (ZED-F9P, UART1 on D0/D1)
On the board:
  12 V in: PTC + 33 V TVS + reverse diode, TRACO TSR 1-2450 (36 V in, 5 V 1 A) for everything
  CAN: SN65HVD230 + ESD + fixed 120 R (the controller is one end of the bus), 12 V out to the nodes
  GNSS 2 port (e.g. UM982 dual antenna) on UART1, I2C (STEMMA QT / Qwiic) for the BNO085,
  boom swing sensor input (0-5 V) through a 10k/10k divider.

Edit this file, then run  tools/build.sh  to regenerate everything.
"""

# ---------------------------------------------------------------------------
# ESP32 pin map (keep in sync with firmware/platformio.ini env:controller)
#   GPIO26 CAN_TX   GPIO27 CAN_RX   GPIO16 RX2 <- F9P   GPIO17 TX2 -> F9P
#   GPIO32 RX1 <- GNSS 2   GPIO33 TX1 -> GNSS 2   GPIO21 SDA   GPIO22 SCL   GPIO34 swing ADC
# DevKitC pad numbers: left header J1 pins 1..19 = pads 1..19, right header J3 pins 1..19 = 20..38
# ---------------------------------------------------------------------------
DK = {"3V3": "1", "IO34": "5", "IO32": "7", "IO33": "8", "IO26": "10", "IO27": "11", "GND_L": "14",
      "5V": "19", "GND_R1": "20", "IO22": "22", "IO21": "25", "GND_R7": "26", "IO17": "30", "IO16": "31"}

LCSC_VERIFY = "verify"
HAND = ""   # through-hole parts you solder yourself (not in the JLC BOM/CPL)

PARTS = [
    # ---- Plug-in modules ------------------------------------------------------
    dict(ref="U2", sym="GradeCab:ESP32-DevKitC", value="ESP32-DevKitC",
         fp="GradeCab:DevKitC_38",
         pins={DK["3V3"]: "+3V3", DK["IO34"]: "SWING_ADC", DK["IO32"]: "G2_RX", DK["IO33"]: "G2_TX",
               DK["IO26"]: "CAN_TX", DK["IO27"]: "CAN_RX", DK["GND_L"]: "GND", DK["5V"]: "DK5V",
               DK["GND_R1"]: "GND", DK["IO22"]: "SCL", DK["IO21"]: "SDA", DK["GND_R7"]: "GND",
               DK["IO17"]: "G1_TX", DK["IO16"]: "G1_RX"},
         mpn="Espressif ESP32-DevKitC-32E (38 pin, WROOM). 2x 1x19 2.54 mm female headers", lcsc=HAND),
    dict(ref="A1", sym="MCU_Module:Arduino_UNO_R3", value="simpleRTK2B",
         fp="GradeCab:Arduino_Uno_Shield",
         pins={"2": "+3V3", "4": "A3V3", "5": "+5V", "6": "GND", "7": "GND", "8": "AVIN",
               "15": "G1_D0", "16": "G1_D1", "29": "GND"},
         mpn="ArduSimple simpleRTK2B. Female headers 1x10, 2x 1x8, 1x6 (Arduino R3 set)", lcsc=HAND),

    # ---- Power in --------------------------------------------------------------
    dict(ref="J1", sym="Connector:Screw_Terminal_01x02", value="12V IN",
         fp="TerminalBlock_Phoenix:TerminalBlock_Phoenix_MKDS-1,5-2-5.08_1x02_P5.08mm_Horizontal",
         pins={"1": "VIN_RAW", "2": "GND"}, mpn="Phoenix MKDS 1,5/2-5,08 (1715721) or any 5.08 mm 2-way", lcsc=HAND),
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
    dict(ref="U1", sym="Regulator_Switching:TSR_1-2450", value="TSR 1-2450",
         fp="Converter_DCDC:Converter_DCDC_TRACO_TSR-1_THT",
         pins={"1": "VIN", "2": "GND", "3": "+5V"},
         mpn="TRACO TSR 1-2450 (6.5-36 V in, 5 V 1 A)", lcsc=HAND),
    dict(ref="C3", sym="Device:C", value="22uF 10V", fp="Capacitor_SMD:C_0805_2012Metric",
         pins={"1": "+5V", "2": "GND"}, mpn="X5R 0805 10V", lcsc="C45783"),
    dict(ref="C4", sym="Device:C", value="100nF 50V", fp="Capacitor_SMD:C_0603_1608Metric",
         pins={"1": "+5V", "2": "GND"}, mpn="X7R 0603", lcsc="C14663"),
    dict(ref="D3", sym="Device:D_Schottky", value="PMEG6010CEH",
         fp="Diode_SMD:D_SOD-123F", pins={"1": "DK5V", "2": "+5V"},
         mpn="PMEG6010CEH: 5 V -> DevKit (lets the DevKit's USB be plugged in with 12 V on)", lcsc="C110797"),
    dict(ref="R9", sym="Device:R", value="1k", fp="Resistor_SMD:R_0603_1608Metric",
         pins={"1": "+5V", "2": "LED_A"}, mpn="0603", lcsc="C21190"),
    dict(ref="D4", sym="Device:LED", value="green", fp="LED_SMD:LED_0603_1608Metric",
         pins={"1": "GND", "2": "LED_A"}, mpn="0603 green LED (5 V on)", lcsc="C51933293"),
    dict(ref="JP1", sym="Jumper:SolderJumper_2_Open", value="5V>VIN",
         fp="Jumper:SolderJumper-2_P1.3mm_Open_RoundedPad1.0x1.5mm",
         pins={"1": "+5V", "2": "AVIN"}, mpn="bridge only if the shield needs power on Arduino VIN", lcsc=""),
    dict(ref="JP2", sym="Jumper:SolderJumper_2_Open", value="3V3",
         fp="Jumper:SolderJumper-2_P1.3mm_Open_RoundedPad1.0x1.5mm",
         pins={"1": "+3V3", "2": "A3V3"}, mpn="bridge only if the shield needs 3.3 V from the Arduino 3V3 pin", lcsc=""),

    # ---- CAN bus (controller = one end: 120 R fitted) --------------------------
    dict(ref="J2", sym="Connector:Screw_Terminal_01x04", value="CAN BUS",
         fp="TerminalBlock_Phoenix:TerminalBlock_Phoenix_MKDS-1,5-4-5.08_1x04_P5.08mm_Horizontal",
         pins={"1": "BUS12", "2": "GND", "3": "CANH", "4": "CANL"},
         mpn="Phoenix MKDS 1,5/4-5,08 (1715747). 1 = 12V out, 2 = GND, 3 = CANH, 4 = CANL", lcsc=HAND),
    dict(ref="F2", sym="Device:Polyfuse", value="PTC 750mA",
         fp="Fuse:Fuse_1206_3216Metric", pins={"1": "VIN", "2": "BUS12"},
         mpn="PTC 1206 0.75A hold: 12 V to the nodes", lcsc="C56390849"),
    dict(ref="U3", sym="Interface_CAN_LIN:SN65HVD230", value="SN65HVD230DR",
         fp="Package_SO:SOIC-8_3.9x4.9mm_P1.27mm",
         pins={"1": "CAN_TX", "2": "GND", "3": "+3V3", "4": "CAN_RX", "6": "CANL", "7": "CANH", "8": "GND"},
         mpn="SN65HVD230DR", lcsc="C12084"),
    dict(ref="C9", sym="Device:C", value="100nF 50V", fp="Capacitor_SMD:C_0603_1608Metric",
         pins={"1": "+3V3", "2": "GND"}, mpn="X7R 0603", lcsc="C14663"),
    dict(ref="D5", sym="Power_Protection:NUP2105L", value="NUP2105L",
         fp="Package_TO_SOT_SMD:SOT-23", pins={"1": "CANH", "2": "CANL", "3": "GND"},
         mpn="NUP2105LT1G (CAN ESD)", lcsc="C284104"),
    dict(ref="R8", sym="Device:R", value="120R", fp="Resistor_SMD:R_0805_2012Metric",
         pins={"1": "CANH", "2": "CANL"}, mpn="0805 1% (bus terminator, controller end)", lcsc="C17437"),

    # ---- GNSS 1: simpleRTK2B UART1 on Arduino D0/D1 (1k series: 5 V-safe) -------
    dict(ref="R1", sym="Device:R", value="1k", fp="Resistor_SMD:R_0603_1608Metric",
         pins={"1": "G1_D0", "2": "G1_RX"}, mpn="0603 (Arduino D0 -> ESP32 RX2 GPIO16)", lcsc="C21190"),
    dict(ref="R2", sym="Device:R", value="1k", fp="Resistor_SMD:R_0603_1608Metric",
         pins={"1": "G1_TX", "2": "G1_D1"}, mpn="0603 (ESP32 TX2 GPIO17 -> Arduino D1)", lcsc="C21190"),

    # ---- GNSS 2 port (UM982 etc.): 5 V, GND, TX, RX -----------------------------
    dict(ref="J4", sym="Connector:Screw_Terminal_01x04", value="GNSS2",
         fp="TerminalBlock_Phoenix:TerminalBlock_Phoenix_MKDS-1,5-4-5.08_1x04_P5.08mm_Horizontal",
         pins={"1": "+5V", "2": "GND", "3": "G2_OUT", "4": "G2_IN"},
         mpn="Phoenix MKDS 1,5/4-5,08 (1715747). 1 = 5V, 2 = GND, 3 = TX (to GNSS RX), 4 = RX (from GNSS TX)",
         lcsc=HAND),
    dict(ref="R3", sym="Device:R", value="1k", fp="Resistor_SMD:R_0603_1608Metric",
         pins={"1": "G2_IN", "2": "G2_RX"}, mpn="0603 (GNSS2 TX -> ESP32 GPIO32)", lcsc="C21190"),
    dict(ref="R4", sym="Device:R", value="1k", fp="Resistor_SMD:R_0603_1608Metric",
         pins={"1": "G2_TX", "2": "G2_OUT"}, mpn="0603 (ESP32 GPIO33 -> GNSS2 RX)", lcsc="C21190"),

    # ---- I2C: BNO085 (Adafruit, STEMMA QT cable) ---------------------------------
    dict(ref="J5", sym="Connector_Generic:Conn_01x04", value="QWIIC",
         fp="Connector_JST:JST_SH_SM04B-SRSS-TB_1x04-1MP_P1.00mm_Horizontal",
         pins={"1": "GND", "2": "+3V3", "3": "SDA", "4": "SCL"},
         mpn="JST SM04B-SRSS-TB: STEMMA QT / Qwiic (BNO085)", lcsc="C160404"),
    dict(ref="J6", sym="Connector_Generic:Conn_01x04", value="I2C",
         fp="Connector_PinHeader_2.54mm:PinHeader_1x04_P2.54mm_Vertical",
         pins={"1": "+3V3", "2": "GND", "3": "SCL", "4": "SDA"},
         mpn="2.54 mm header (any breakout: VIN GND SCL SDA)", lcsc=HAND),

    # ---- Boom swing sensor 0-5 V -> GPIO34 (ADC1) ---------------------------------
    dict(ref="J3", sym="Connector:Screw_Terminal_01x03", value="SWING",
         fp="TerminalBlock_Phoenix:TerminalBlock_Phoenix_MKDS-1,5-3-5.08_1x03_P5.08mm_Horizontal",
         pins={"1": "+5V", "2": "GND", "3": "SWING_IN"},
         mpn="Phoenix MKDS 1,5/3-5,08 (1715734). 1 = 5V, 2 = GND, 3 = signal 0-5 V", lcsc=HAND),
    dict(ref="R5", sym="Device:R", value="10k", fp="Resistor_SMD:R_0603_1608Metric",
         pins={"1": "SWING_IN", "2": "SWING_ADC"}, mpn="0603", lcsc="C25804"),
    dict(ref="R6", sym="Device:R", value="10k", fp="Resistor_SMD:R_0603_1608Metric",
         pins={"1": "SWING_ADC", "2": "GND"}, mpn="0603", lcsc="C25804"),
    dict(ref="C10", sym="Device:C", value="100nF 50V", fp="Capacitor_SMD:C_0603_1608Metric",
         pins={"1": "SWING_ADC", "2": "GND"}, mpn="X7R 0603", lcsc="C14663"),

    # ---- Mechanical ----------------------------------------------------------
    dict(ref="H1", sym="Mechanical:MountingHole", value="M3", fp="MountingHole:MountingHole_3.2mm_M3", pins={}, mpn="", lcsc=""),
    dict(ref="H2", sym="Mechanical:MountingHole", value="M3", fp="MountingHole:MountingHole_3.2mm_M3", pins={}, mpn="", lcsc=""),
    dict(ref="H3", sym="Mechanical:MountingHole", value="M3", fp="MountingHole:MountingHole_3.2mm_M3", pins={}, mpn="", lcsc=""),
    dict(ref="H4", sym="Mechanical:MountingHole", value="M3", fp="MountingHole:MountingHole_3.2mm_M3", pins={}, mpn="", lcsc=""),
]

# JLC Comment column = the MPN JLC's catalogue lists, so lines come up pre-matched.
JLC_MPN = {
    "C1": "CL31B225KBHNNNE", "C2": "CC0603KRX7R9BB104", "C3": "CL21A226MAQNNNE",
    "D1": "SMAJ33A", "D2": "PMEG6010CEH,115", "D3": "PMEG6010CEH,115", "D4": "GL0603UG01",
    "D5": "NUP2105L", "R1": "0603WAF1001T5E", "R5": "0603WAF1002T5E", "R8": "0805W8F1200T5E",
    "U3": "SN65HVD230DR", "J5": "SM04B-SRSS-TB(LF)(SN)",
}

POWER_NETS = {"VIN_RAW", "VIN_F", "VIN", "BUS12", "+5V", "DK5V", "+3V3", "GND"}
HV_NETS = {"VIN_RAW", "VIN_F", "VIN", "BUS12"}


def nets():
    out = {}
    for p in PARTS:
        for pin, n in p["pins"].items():
            out.setdefault(n, []).append((p["ref"], pin))
    return out


if __name__ == "__main__":
    for n, conns in sorted(nets().items()):
        print(f"{n:10s} {len(conns):2d}  " + " ".join(f"{r}.{p}" for r, p in conns))
