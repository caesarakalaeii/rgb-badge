"""
PDB (controller/power board) design: every part, its LCSC number and its pin
nets. gen_schematic.py draws the schematic from this; test_pdb.py checks the
schematic's netlist against it and against docs/pdb-spec.md.

Pins are keyed by symbol pin name (all pins of that name) or number; None
marks a no-connect. Two-pin parts list their nets as (pin 1, pin 2).
"""
from dataclasses import dataclass, field

SHEETS = [
    ("usb_pd", "USB-C PD input"),
    ("buck5v", "5 V LED rail"),
    ("rail3v3", "3.3 V rail"),
    ("mcu", "ESP32-S3"),
    ("periph", "Peripherals and connectors"),
]
NOTES = {}


@dataclass
class Part:
    ref: str
    sym: str  # source "Lib:Name" (build_lib.py copies it into pdb.kicad_sym)
    fp: str  # source "Lib:Name" footprint
    value: str
    sheet: str
    pins: dict
    fields: dict = field(default_factory=dict)

    @property
    def symbol(self):
        return self.sym.split(":")[1]

    @property
    def footprint(self):
        return self.fp.split(":")[1] if self.fp else ""


PARTS = []
_sheet = None


def sheet(name, *notes):
    global _sheet
    _sheet = name
    if notes:
        NOTES[name] = notes


def add(ref, sym, fp, value, pins, lcsc, mpn=None, mfr=None, **extra):
    fields = {"LCSC": lcsc, **({"MPN": mpn} if mpn else {}), **({"Manufacturer": mfr} if mfr else {}), **extra}
    if isinstance(pins, tuple):
        pins = {str(i + 1): n for i, n in enumerate(pins)}
    PARTS.append(Part(ref, sym, fp, value, _sheet, pins, fields))


def flag(*nets):
    """PWR_FLAG: tells ERC these rails are driven (they come out of inductors and switches)."""
    for net in nets:
        n = sum(p.ref.startswith("#FLG") for p in PARTS) + 1
        PARTS.append(Part(f"#FLG{n:02d}", "power:PWR_FLAG", "", "PWR_FLAG", _sheet, {"1": net}))


METRIC = {"0402": "1005", "0603": "1608", "0805": "2012", "1206": "3216", "1210": "3225", "2512": "6332"}
# JLC basic passives (checked with jlc_stock.py): (value, size) -> LCSC
RES = {("0", "0402"): "C17168", ("200", "0402"): "C25087", ("6.2k", "0402"): "C25915",
       ("43.2k", "0402"): "C25894", ("12.4k", "0402"): "C11692",
       ("88.7k", "0402"): "C25922", ("12.7k", "0402"): "C25853", ("29.4k", "0402"): "C26973", ("73.2k", "0402"): "C26986", ("5.1k", "1206"): "C26033", ("22", "0402"): "C25092", ("100", "0402"): "C25076",
       ("1k", "0402"): "C11702", ("2.2k", "0402"): "C25879", ("4.7k", "0402"): "C25900",
       ("5.1k", "0402"): "C25905", ("10k", "0402"): "C25744", ("22k", "0402"): "C25768",
       ("100k", "0402"): "C25741"}
CAP = {("1nF", "0402"): "C1523", ("10nF", "0402"): "C15195", ("100nF", "0402"): "C1525",
       ("1uF", "0402"): "C52923", ("2.2uF", "0402"): "C12530", ("4.7uF", "0603"): "C19666",
       ("10uF", "0603"): "C19702", ("22uF", "0805"): "C45783",
       ("100nF 50V", "0603"): "C14663", ("1uF 50V", "0805"): "C28323", ("220nF 50V", "0603"): "C64705",
       ("4.7uF 50V", "1206"): "C51205", ("100nF 50V", "0402"): "C131394", ("10nF 50V", "0402"): "C60133",
       ("1uF 50V", "0603"): "C15849", ("4.7uF 16V", "0805"): "C277499", ("2.2uF 10V", "0603"): "C513691",
       ("470nF", "0603"): "C326058", ("220nF", "0603"): "C106857", ("6.8nF", "0402"): "C93654",
       ("220pF", "0402"): "C107001", ("10uF 50V", "1210"): "C432929", ("47uF 10V", "1210"): "C84494"}


def R(ref, value, a, b, size="0402", lcsc=None):
    add(ref, "Device:R", f"Resistor_SMD:R_{size}_{METRIC[size]}Metric", value, (a, b), lcsc or RES[(value, size)])


def C(ref, value, a, b, size="0402", lcsc=None):
    add(ref, "Device:C", f"Capacitor_SMD:C_{size}_{METRIC[size]}Metric", value, (a, b), lcsc or CAP[(value, size)])


# ---------------------------------------------------------------- ESP32-S3
sheet("mcu", "ESP32-S3-WROOM-1-N16R8: GPIO budget per docs/pdb-spec.md section 3.",
      "GPIO8 is the LCD_CAM WR clock the i80 driver needs; it stays unrouted. GPIO35-37 belong to the octal PSRAM.",
      "Straps: GPIO0 high (normal boot, button 1 = BOOT), GPIO45 low (3.3 V flash, LED rail off), GPIO46 low.")
add("U1", "RF_Module:ESP32-S3-WROOM-1", "Espressif:ESP32-S3-WROOM-1", "ESP32-S3-WROOM-1-N16R8", {
    "GND": "GND", "3V3": "+3V3", "EN": "ESP_EN",
    "IO0": "BTN1", "IO1": "SDA", "IO2": "SCL", "IO3": "IRQ",
    "IO4": "DATA1", "IO5": "DATA2", "IO6": "DATA3", "IO7": "DATA4", "IO8": None,
    "IO9": "MIC_BCLK", "IO10": "MIC_WS", "IO14": "MIC_SD",
    "IO11": "SD_CMD", "IO12": "SD_CLK", "IO13": "SD_D0",
    "IO15": "DATA5", "IO16": "DATA6", "IO17": "DATA7", "IO18": "DATA8",
    "USB_D-": "USB_DN", "USB_D+": "USB_DP", "IO21": "EXP_IO_B",
    "IO35": None, "IO36": None, "IO37": None,
    "IO38": "EXP_IO_A", "IO39": "EXP_SCK", "IO40": "EXP_MOSI", "IO41": "EXP_MISO", "IO42": "EXP_CS",
    "TXD0": "EXP_TX", "RXD0": "EXP_RX", "IO45": "BUCK_EN", "IO46": "EXP_IO_C",
    "IO47": "BTN2", "IO48": "BTN3"}, "C2913202", "ESP32-S3-WROOM-1-N16R8", "Espressif")
C("C1", "22uF", "+3V3", "GND", "0805")
C("C2", "100nF", "+3V3", "GND")
R("R1", "10k", "+3V3", "ESP_EN")
C("C3", "1uF", "ESP_EN", "GND")
R("R2", "10k", "+3V3", "BTN1")
R("R3", "10k", "BUCK_EN", "GND")
R("R4", "2.2k", "+3V3", "SDA")
R("R5", "2.2k", "+3V3", "SCL")
R("R6", "10k", "+3V3", "IRQ")


# ------------------------------------------------- peripherals and connectors
sheet("periph", "Matrix connectors as built on the matrix board (docs/pdb-spec.md section 1): straight-through cables.",
      "J2: JST VH 10-pin, pin 1 GND, alternating GND / 5V. J1: CLIK-Mate 8-pin, pin n = DATA(9-n), no ground pin.",
      "I2C 7-bit addresses: INA226 0x41, TMP102 0x48 (U6, at the buck) and 0x49 (U7, away from it), AP33772S 0x52,",
      "LSM6DS3TR-C IMU 0x6A. IRQ: shared, active low (PD via Q3, INA226, both TMP102, IMU INT1 via R22). The IMU drives",
      "INT1 push-pull until the firmware sets PP_OD = 1 and H_LACTIVE = 1; R22 limits any contention before that.",
      "microSD runs 1-bit; D1-D3 pulled up.")
add("J2", "Connector_Generic:Conn_01x10", "Connector_JST:JST_VH_B10PS-VH_1x10_P3.96mm_Horizontal",
    "B10PS-VH", {str(n): "GND" if n % 2 else "+5V" for n in range(1, 11)}, "C158035", "B10PS-VH(LF)(SN)", "JST")
add("J1", "Connector_Generic_MountingPin:Conn_01x08_MountingPin",
    "Connector_Molex:Molex_CLIK-Mate_502443-0870_1x08-1MP_P2.00mm_Vertical", "502443-0870",
    {**{str(n): f"DATA{9 - n}" for n in range(1, 9)}, "MP": None}, "C587927", "5024430870", "Molex")


# ------------------------------------------------------------- USB-C PD input
sheet("usb_pd", "PD 3.1 EPR sink to 28 V x 5 A (AP33772S, I2C 0x52). VBUS: connector side, VBUS_S: after the 5 mOhm sense",
      "shunt, VIN: after the back-to-back VBUS switch (closes on the first contract, 5 V by default; the LM5143 stays off",
      "until the MCU enables it). Ceramic only before the switch: 6 uF, under the 10 uF Type-C limit.",
      "INT is a 5 V push-pull active-high output: Q3 turns it into the shared open-drain, active-low IRQ.",
      "D1 standoff 28 V, breakdown >= 31.1 V: the AP33772S ISENP/VOUT pins (31 V abs max) rely on their own margin.")
add("J3", "Connector:USB_C_Receptacle_USB2.0_16P", "Connector_USB:USB_C_Receptacle_GCT_USB4105-xx-A_16P_TopMnt_Horizontal",
    "USB4105-GF-A", {"GND": "GND", "SH": "GND", "VBUS": "VBUS", "CC1": "CC1", "CC2": "CC2", "D-": "USB_DN",
                     "D+": "USB_DP", "SBU1": None, "SBU2": None}, "C3020560", "USB4105-GF-A", "GCT")
add("D1", "Device:D_Zener", "Diode_SMD:D_SMB", "SMBJ28A", ("VBUS", "GND"), "C91924", "SMBJ28A-13-F", "Diodes")
C("C4", "100nF 50V", "VBUS", "GND", "0603")
add("D2", "Device:D_Dual_CommonAnode_KKA", "Package_TO_SOT_SMD:SOT-23", "PESD36VS2UT", ("CC1", "CC2", "GND"),
    "C85381", "PESD36VS2UT", "Nexperia")  # the ,215 reel listing: C3706373 has no footprint in JLC's preview
R("R7", "5.1k", "CC1", "GND", "1206")
R("R8", "5.1k", "CC2", "GND", "1206")
add("U3", "Power_Protection:USBLC6-2SC6", "Package_TO_SOT_SMD:SOT-23-6", "USBLC6-2SC6",
    {"I/O1": "USB_DN", "I/O2": "USB_DP", "VBUS": "+3V3", "GND": "GND"}, "C7519", "USBLC6-2SC6", "ST")
add("R9", "Device:R", "Resistor_SMD:R_1206_3216Metric", "5m", ("VBUS", "VBUS_S"), "C316225")
add("U2", "Interface_USB:AP33772SDKZ-xx-FA02", "Package_DFN_QFN:Texas_RTW_WQFN-24-1EP_4x4mm_P0.5mm_EP2.7x2.7mm",
    "AP33772SDKZ-13-FA02", {"ISENP": "VBUS", "VCC": "VBUS_S", "CC1": "CC1", "CC2": "CC2", "DN": None, "DP": None,
                            "VSEL": None, "OTP": "PD_NTC", "IFB": "PD_IFB", "V5V": "PD_V5V", "V18": "PD_V18",
                            "GND": "GND", "PWR_EN": "PD_PWR_EN", "VOUT": "PD_VOUT", "SCL": "SCL", "SDA": "SDA",
                            "INT": "PD_INT", "GPIO": None, "FLIP": None, "LED": None, "NC": None},
    "C50341643", "AP33772SDKZ-13-FA02", "Diodes")
C("C5", "1uF 50V", "VBUS_S", "GND", "0805")
C("C6", "1uF", "PD_V5V", "GND")
C("C7", "100nF", "PD_V18", "GND")
C("C8", "100nF", "PD_IFB", "GND")
add("RT1", "Device:Thermistor_NTC", "Resistor_SMD:R_0402_1005Metric", "10k B3380", ("PD_NTC", "GND"), "C77131",
    "NCP15XH103F03RC", "Murata")
R("R10", "6.2k", "PD_PWR_EN", "VBUS_GATE")
R("R11", "200", "VIN", "PD_VOUT")
for ref, drain in (("Q1", "VBUS_S"), ("Q2", "VIN")):
    add(ref, "Transistor_FET:Q_NMOS_SSSGD_AvalancheRated", "Package_TO_SOT_SMD:TDSON-8-1", "BSC0702LS",
        {"S": "VBUS_SRC", "G": "VBUS_GATE", "D": drain}, "C501503", "BSC0702LS", "Infineon")
add("D3", "Device:D_Zener", "Diode_SMD:D_SOD-123", "BZT52C15", ("VBUS_GATE", "VBUS_SRC"), "C2104")
add("Q3", "Transistor_FET:2N7002", "Package_TO_SOT_SMD:SOT-23", "2N7002", {"G": "PD_INT", "S": "GND", "D": "IRQ"},
    "C8545")
R("R12", "100k", "PD_INT", "GND")
flag("VBUS", "VBUS_S", "GND")

# ------------------------------------------------------------------ 5 V LED rail
sheet("buck5v", "2-phase interleaved buck, VIN (9-28 V) to 5.0 V, 26 A peak (LM5143, 248 kHz, 3.3 uH per phase, inductor DCR",
      "sensing: R1 12.7k / R2 29.4k / 100 nF matches L/DCR = 0.89 ms, ~28 A per-phase limit = short-circuit protection).",
      "MODE = VDDA: interleaved, FB2 = AGND: primary. COMP1/COMP2 and SS1/SS2 tied. DEMB = AGND: diode emulation at light load.",
      "Off at boot: BUCK_EN (GPIO45) is pulled low; the firmware enables it after a >= 9 V contract. Soft start 6.3 ms.",
      "Loop (12.4k / 6.8 nF / 220 pF) assumes the 2x 330 uF POSCAPs: scale RCOMP with the local output capacitance.",
      "Power good is not wired (no GPIO left); the INA226 reports the rail.")
add("U10", "custom:LM5143", "Package_DFN_QFN:VQFN-40-1EP_6x6mm_P0.5mm_EP3.5x3.5mm", "LM5143QRHARQ1", {
    "VIN": "VIN", "EN1": "BUCK_EN", "EN2": "BUCK_EN", "RT": "BUCK_RT", "DITH": "BUCK_VDDA", "MODE": "BUCK_VDDA",
    "DEMB": "GND", "SYNCOUT": None, "RES": "BUCK_RES", "SS1": "BUCK_SS", "SS2": "BUCK_SS", "COMP1": "BUCK_COMP",
    "COMP2": "BUCK_COMP", "FB1": "BUCK_FB", "FB2": "GND", "VDDA": "BUCK_VDDA", "AGND": "GND", "EP": "GND",
    "VCC": "BUCK_VCC", "VCCX": "V5_BUCK",
    "HB1": "BUCK_HB1", "HO1": "BUCK_HO1", "HOL1": "BUCK_G1H", "SW1": "BUCK_SW1", "LO1": "BUCK_G1L",
    "LOL1": "BUCK_G1L", "PGND1": "GND", "CS1": "BUCK_CS1", "VOUT1": "V5_BUCK", "PG1": None,
    "HB2": "BUCK_HB2", "HO2": "BUCK_HO2", "HOL2": "BUCK_G2H", "SW2": "BUCK_SW2", "LO2": "BUCK_G2L",
    "LOL2": "BUCK_G2L", "PGND2": "GND", "CS2": "BUCK_CS2", "VOUT2": "V5_BUCK", "PG2": None},
    "C5219258", "LM5143QRHARQ1", "TI")
C("C24", "1uF 50V", "VIN", "GND", "0603")
C("C25", "4.7uF 16V", "BUCK_VCC", "GND", "0805")
C("C26", "4.7uF 16V", "BUCK_VCC", "GND", "0805")
C("C27", "2.2uF 10V", "V5_BUCK", "GND", "0603")
C("C28", "470nF", "BUCK_VDDA", "GND", "0603")
C("C29", "470nF", "BUCK_RES", "GND", "0603")
C("C30", "220nF", "BUCK_SS", "GND", "0603")
R("R23", "88.7k", "BUCK_RT", "GND")
R("R24", "73.2k", "V5_BUCK", "BUCK_FB")
R("R25", "10k", "BUCK_FB", "GND")
R("R26", "12.4k", "BUCK_COMP", "BUCK_COMPZ")
C("C31", "6.8nF", "BUCK_COMPZ", "GND")
C("C32", "220pF", "BUCK_COMP", "GND")
n = {1: {"q": ("Q4", "Q6"), "l": "L2", "d": "D4", "r": ("R27", "R28", "R29"), "c": ("C33", "C34", "C35", "C36")},
     2: {"q": ("Q5", "Q7"), "l": "L3", "d": "D5", "r": ("R30", "R31", "R32"), "c": ("C37", "C38", "C39", "C40")}}
for ph, x in n.items():
    sw, hs, ls = f"BUCK_SW{ph}", f"BUCK_G{ph}H", f"BUCK_G{ph}L"
    add(x["q"][0], "Transistor_FET:Q_NMOS_SSSGD_AvalancheRated", "Package_TO_SOT_SMD:TDSON-8-1", "BSC059N04LS6",
        {"D": "VIN", "G": hs, "S": sw}, "C534356", "BSC059N04LS6", "Infineon")
    add(x["q"][1], "Transistor_FET:Q_NMOS_SSSGD_AvalancheRated", "Package_TO_SOT_SMD:TDSON-8-1", "BSC014N04LSI",
        {"D": sw, "G": ls, "S": "GND"}, "C2934854", "BSC014N04LSI", "Infineon")
    R(x["r"][0], "0", f"BUCK_HO{ph}", hs)  # gate slew knob
    add(x["d"], "Device:D_Schottky", "Diode_SMD:D_SOD-123F", "PMEG6010CEH", (f"BUCK_HB{ph}", "BUCK_VCC"),
        "C5311567", "PMEG6010CEH-QX", "Nexperia")
    C(x["c"][0], "100nF 50V", f"BUCK_HB{ph}", sw, "0603")
    add(x["l"], "Device:L", "custom:L_Coilank_APS1010", "3.3uH", (sw, "V5_BUCK"), "C49261252", "APS1010M3R3F",
        "COILANK")
    R(x["r"][1], "12.7k", sw, f"BUCK_CS{ph}")
    R(x["r"][2], "29.4k", f"BUCK_CS{ph}", "V5_BUCK")
    C(x["c"][1], "100nF 50V", f"BUCK_CS{ph}", "V5_BUCK")
    C(x["c"][2], "100nF 50V", "VIN", "GND")
    C(x["c"][3], "10nF 50V", "VIN", "GND")
for i in range(6):
    C(f"C{41 + i}", "10uF 50V", "VIN", "GND", "1210")
add("C47", "Device:C_Polarized", "Capacitor_SMD:CP_Elec_6.3x7.7", "33uF 50V", ("VIN", "GND"), "C48971039",
    "MA50V33M6X8", "jieerrui")
for i in range(6):
    C(f"C{48 + i}", "47uF 10V", "V5_BUCK", "GND", "1210")
for ref in ("C54", "C55"):
    add(ref, "Device:C_Polarized", "Capacitor_Tantalum_SMD:CP_EIA-7343-20_Kemet-V", "330uF 6.3V",
        ("V5_BUCK", "GND"), "C134173", "6TPE330MIL", "Panasonic")
flag("VIN", "V5_BUCK")

# ------------------------------------------------------------------ 3.3 V rail
sheet("rail3v3", "Always-on 3.3 V from VBUS (LMR36520, 4.2-65 V in, 2 A, 400 kHz): runs whenever USB-C is plugged in,",
      "from 5 V up to 28 V, independent of the LED rail. 65 V rating: survives the VBUS TVS clamp.")
add("U4", "Regulator_Switching:LMR36510ADDA", "Package_SO:HTSOP-8-1EP_3.9x4.9mm_P1.27mm_EP2.4x3.2mm",
    "LMR36520ADDAR", {"VIN": "VBUS", "EN": "VBUS", "VCC": "BUCK3_VCC", "PGND": "GND", "PAD": "GND",
                      "BOOT": "BUCK3_BOOT", "SW": "BUCK3_SW", "FB": "BUCK3_FB", "PG": None},
    "C2879422", "LMR36520ADDAR", "TI")
C("C9", "4.7uF 50V", "VBUS", "GND", "1206")
C("C10", "220nF 50V", "VBUS", "GND", "0603")
C("C11", "100nF", "BUCK3_BOOT", "BUCK3_SW")
C("C12", "1uF", "BUCK3_VCC", "GND")
add("L1", "Device:L", "Inductor_SMD:L_Changjiang_FXL0630", "6.8uH", ("BUCK3_SW", "+3V3"), "C167221", "FXL0630-6R8-M")
for ref in ("C13", "C14", "C15"):
    C(ref, "22uF", "+3V3", "GND", "0805")
R("R13", "100k", "+3V3", "BUCK3_FB")
R("R14", "43.2k", "BUCK3_FB", "GND")
flag("+3V3")
sheet("periph")
add("J6", "Connector_Generic:Conn_02x08_Odd_Even", "Connector_PinHeader_2.54mm:PinHeader_2x08_P2.54mm_Vertical",
    "Expansion", {"1": "+3V3", "2": "+5V", "3": "GND", "4": "GND", "5": "EXP_SCK", "6": "EXP_MOSI", "7": "EXP_MISO",
                  "8": "EXP_CS", "9": "EXP_IO_A", "10": "EXP_IO_B", "11": "EXP_IO_C", "12": "SDA", "13": "SCL",
                  "14": "EXP_TX", "15": "EXP_RX", "16": "GND"}, "C68234", Function="expansion")
add("J5", "Connector_Generic_MountingPin:Conn_01x04_MountingPin",
    "Connector_JST:JST_SH_SM04B-SRSS-TB_1x04-1MP_P1.00mm_Horizontal", "Qwiic",
    {"1": "GND", "2": "+3V3", "3": "SDA", "4": "SCL", "MP": None}, "C160404", "SM04B-SRSS-TB(LF)(SN)", "JST",
    Function="qwiic")
for ref, net in (("SW1", "BTN1"), ("SW2", "BTN2"), ("SW3", "BTN3")):
    add(ref, "Switch:SW_Push", "Button_Switch_SMD:SW_Push_1P1T-MP_NO_Horizontal_Alps_SKRTLAE010", "SKRTLAE010",
        ("GND", net), "C110293", "SKRTLAE010", "Alps")
add("J4", "Connector:Micro_SD_Card_Det_Hirose_DM3AT", "Connector_Card:microSD_HC_Hirose_DM3AT-SF-PEJM5",
    "DM3AT-SF-PEJM5", {"DAT2": "SD_D2", "DAT3/CD": "SD_D3", "CMD": "SD_CMD", "VDD": "+3V3", "CLK": "SD_CLK",
                       "VSS": "GND", "DAT0": "SD_D0", "DAT1": "SD_D1", "SHIELD": "GND",
                       "DET_A": None, "DET_B": None}, "C114218",
    "DM3AT-SF-PEJM5", "Hirose")
for ref, net in (("R15", "SD_CMD"), ("R16", "SD_D0"), ("R17", "SD_D1"), ("R18", "SD_D2"), ("R19", "SD_D3")):
    R(ref, "10k", "+3V3", net)
C("C16", "10uF", "+3V3", "GND", "0603")
C("C17", "100nF", "+3V3", "GND")
add("U8", "Sensor_Audio:ICS-43434", "Sensor_Audio:InvenSense_ICS-43434-6_3.5x2.65mm", "ICS-43434",
    {"LR": "GND", "VDD": "+3V3", "GND": "GND", "WS": "MIC_WS", "SCK": "MIC_BCLK", "SD": "MIC_SD"}, "C5656610",
    "ICS-43434", "TDK")
C("C18", "100nF", "+3V3", "GND")
R("R20", "100k", "MIC_SD", "GND")
for ref, addr, cap in (("U6", "GND", "C19"), ("U7", "+3V3", "C20")):
    add(ref, "Sensor_Temperature:TMP102xxDRL", "Package_TO_SOT_SMD:SOT-563", "TMP102AIDRLR",
        {"SDA": "SDA", "SCL": "SCL", "ADD0": addr, "V+": "+3V3", "GND": "GND", "ALERT": "IRQ"}, "C99269",
        "TMP102AIDRLR", "TI")
    C(cap, "10nF", "+3V3", "GND")
add("U5", "Sensor_Energy:INA226", "Package_SO:MSOP-10_3x3mm_P0.5mm", "INA226AIDGSR",
    {"Vbus": "+5V", "Vin+": "V5_BUCK", "Vin-": "+5V", "VS": "+3V3", "GND": "GND", "A1": "GND", "A0": "+3V3",
     "SDA": "SDA", "SCL": "SCL", "~{Alert}": "IRQ"}, "C49851", "INA226AIDGSR", "TI")
C("C21", "100nF", "+3V3", "GND")
add("R21", "Device:R", "custom:R_Shunt_Vishay_WSLP3921", "1m", ("V5_BUCK", "+5V"), "C844088",
    "WSLP39211L000FEA", "Vishay")
flag("+5V")
add("U9", "Sensor_Motion:LSM6DS3", "Package_LGA:LGA-14_3x2.5mm_P0.5mm_LayoutBorder3x4y", "LSM6DS3TR-C",
    {"SDO/SA0": "GND", "SDX": "GND", "SCX": "GND", "SDA": "SDA", "SCL": "SCL", "CS": "+3V3", "VDDIO": "+3V3",
     "VDD": "+3V3", "GND": "GND", "NC": None, "INT1": "IMU_INT", "INT2": None}, "C967633", "LSM6DS3TR-C", "ST")
C("C22", "100nF", "+3V3", "GND")
C("C23", "100nF", "+3V3", "GND")
R("R22", "1k", "IMU_INT", "IRQ")  # INT1 is push-pull until firmware sets it open-drain, active low
