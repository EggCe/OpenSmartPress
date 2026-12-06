"""Steuerplatine Wägezelle: Bauteile, Netze und Platzierung (eine Quelle für Schaltplan und Platine).

Jedes Bauteil: Referenz, Symbol (Bibliothek:Name), Wert, Footprint, Pin -> Netz, Platzierung auf der Platine
(x, y in mm, Drehung in Grad, Seite oben), Block (Gruppierung im Schaltplan) und optional LCSC-Nummer.
Pins ohne Eintrag bekommen im Schaltplan ein No-Connect-Kreuz.

Platine 126 x 55 mm, 2 Lagen. Koordinaten: Ursprung oben links, y nach unten (wie in KiCad).

v1.1: feste Schraubklemmen KF301-5.0 (2- und 3-polige Blöcke, aneinandergesteckt: J21–J23 = Klemme J2, J31/J32 =
Klemme J3) statt steckbarer 3,81-mm-Klemmen; Power-LED blau, LED 5VA (blau), fünf Status-LEDs (lila) an GP8, GP9,
GP12–GP14 rechts neben dem Pico.
"""

BREITE, HOEHE = 126.0, 55.0  # rechts 6 mm Rand für die Befestigungslöcher neben dem Pico
TITEL = 'Eckl C. OpenSmartPress v1.1'  # Bestückungsdruck

R0603 = 'Resistor_SMD:R_0603_1608Metric'
C0603 = 'Capacitor_SMD:C_0603_1608Metric'
C0805 = 'Capacitor_SMD:C_0805_2012Metric'
C1206 = 'Capacitor_SMD:C_1206_3216Metric'
C1210 = 'Capacitor_SMD:C_1210_3225Metric'
# Feste Schraubklemmen KF301-5.0 (Cixi Kefa, 5,0 mm, 16 A, 0,5–1,5 mm²): eigener Footprint (platine_erzeugen.py,
# Bibliothek Waegezelle), Drahteinführung auf +y, Pin 4,0 mm hinter der Einführungsseite. Blöcke lassen sich
# aneinanderstecken; der Courtyard endet deshalb an der Blockkante.
KF301 = 'Waegezelle:KF301-5.0_1x{n:02d}_P5.00mm'
KF301_STIFT = 4.0  # mm von der Drahteinführung (Platinenkante) bis zur Pinreihe

G = 'GND'
TEILE = []


def teil(ref, sym, wert, fp, pins, pos, block, lcsc='', **extra):
    TEILE.append(dict(ref=ref, sym=sym, wert=wert, fp=fp, pins=pins, pos=pos, block=block, lcsc=lcsc, **extra))


def R(ref, wert, a, b, pos, block, fp=R0603):
    teil(ref, 'Device:R', wert, fp, {1: a, 2: b}, pos, block)


def C(ref, wert, a, b, pos, block, fp=C0603):
    teil(ref, 'Device:C', wert, fp, {1: a, 2: b}, pos, block)


# ---------------------------------------------------------------- Versorgung 24 V -> 6,5 V -> 5 V
B = 'Versorgung'
teil('J1', 'Connector:Barrel_Jack_Switch', '24V DC 5.5x2.1', 'Connector_BarrelJack:BarrelJack_Horizontal',
     {1: 'VIN_ROH', 2: G, 3: G}, (13.5, 38.0, 0), B)  # Hohlbuchse, Mitte = +24 V, Öffnung zum linken Rand
teil('F1', 'Device:Fuse', '1A 63V', 'Fuse:Fuse_1206_3216Metric', {1: 'VIN_ROH', 2: 'VIN_SICH'}, (18.0, 33.0, 0), B)
teil('D1', 'Device:D_Schottky', 'SS210', 'Diode_SMD:D_SMA', {2: 'VIN_SICH', 1: '+24V'}, (24.0, 33.0, 180), B)
teil('D2', 'Device:D_TVS', 'SMBJ33CA', 'Diode_SMD:D_SMB', {1: '+24V', 2: G}, (22.5, 38.5, 0), B)
teil('C1', 'Device:C_Polarized', '100uF 50V', 'Capacitor_SMD:CP_Elec_8x10.5', {1: '+24V', 2: G}, (20.0, 47.8, 270), B)
C('C2', '4.7uF 50V', '+24V', G, (32.5, 49.8, 0), B, fp=C1210)
C('C3', '100nF 50V', '+24V', G, (36.2, 44.0, 270), B)  # HF-Eingangskondensator direkt an VIN
R('R1', '100k', '+24V', 'BUCK_EN', (36.0, 48.0, 90), B)
R('R2', '20k', 'BUCK_EN', G, (36.0, 51.0, 90), B)
teil('U1', 'Regulator_Switching:LMR16006YQ', 'LMR16006XDDCR', 'Package_TO_SOT_SMD:SOT-23-6',
     {1: 'BUCK_CB', 2: G, 3: 'BUCK_FB', 4: 'BUCK_EN', 5: '+24V', 6: 'BUCK_SW'}, (33.0, 44.0, 0), B)
C('C4', '100nF', 'BUCK_CB', 'BUCK_SW', (33.0, 40.6, 0), B)
teil('D3', 'Device:D_Schottky', 'SS210', 'Diode_SMD:D_SMA', {1: 'BUCK_SW', 2: G}, (39.0, 44.0, 270), B)  # Kathode oben am SW-Knoten
teil('L1', 'Device:L', '22uH 1.4A', 'Inductor_SMD:L_Changjiang_FNR5040S', {1: 'BUCK_SW', 2: '+6V5'},
     (43.8, 41.5, 0), B)
R('R3', '75k 1%', '+6V5', 'BUCK_FB', (28.5, 44.0, 90), B)
R('R4', '10k 1%', 'BUCK_FB', G, (28.5, 47.5, 90), B)
C('C5', '22uF 16V', '+6V5', G, (46.5, 47.5, 90), B, fp=C1206)
C('C6', '22uF 16V', '+6V5', G, (49.5, 47.5, 90), B, fp=C1206)
teil('U2', 'Regulator_Linear:AMS1117-5.0', 'AMS1117-5.0', 'Package_TO_SOT_SMD:SOT-223-3_TabPin2',
     {1: G, 2: '+5V', 3: '+6V5'}, (55.3, 43.0, 0), B)
C('C7', '10uF 16V', '+6V5', G, (49.8, 39.0, 90), B, fp=C0805)
C('C8', '22uF 16V', '+5V', G, (53.0, 49.5, 90), B, fp=C1206)
teil('D4', 'Device:D_Schottky', 'B5819W', 'Diode_SMD:D_SOD-123', {2: '+5V', 1: 'VSYS'}, (94.0, 42.0, 90), B)
R('R5', '2.2k', '+5V', 'LED_PWR', (39.0, 36.0, 0), B)  # blau, Uf 3,1 V: (5 - 3,1) V / 2,2k = 0,9 mA
teil('D5', 'Device:LED', 'blau', 'LED_SMD:LED_0603_1608Metric', {2: 'LED_PWR', 1: G}, (42.5, 36.0, 180), B)
R('R33', '2.2k', '+5VA', 'LED_5VA', (39.0, 33.5, 0), B)  # 5VA vorhanden (0,9 mA Gleichlast am LT3042)
teil('D6', 'Device:LED', 'blau', 'LED_SMD:LED_0603_1608Metric', {2: 'LED_5VA', 1: G}, (42.5, 33.5, 180), B)

# ---------------------------------------------------------------- Analog: LT3042, REF5025, ADS1256
B = 'Analog'
teil('FB1', 'Device:FerriteBead_Small', '600R@100MHz', 'Inductor_SMD:L_0805_2012Metric',
     {1: '+6V5', 2: '+6V5_A'}, (22.0, 22.0, 90), B)
C('C9', '10uF 16V', '+6V5_A', G, (25.0, 18.0, 90), B, fp=C0805)
teil('U6', 'Regulator_Linear:LT3042xMSE', 'LT3042EMSE', 'Package_SO:MSOP-10-1EP_3x3mm_P0.5mm_EP1.68x1.88mm',
     {1: '+6V5_A', 2: '+6V5_A', 3: '+6V5_A', 5: G, 6: 'LT_PGFB', 7: 'LT_SET', 8: G, 9: '+5VA', 10: '+5VA', 11: G},
     (31.0, 16.0, 0), B)
R('R6', '49.9k 0.1%', 'LT_SET', G, (30.0, 22.0, 0), B)
C('C10', '4.7uF 16V', 'LT_SET', G, (30.0, 24.5, 0), B, fp=C0805)
R('R7', '140k 1%', '+5VA', 'LT_PGFB', (35.5, 21.0, 90), B)
R('R8', '10k 1%', 'LT_PGFB', G, (35.5, 24.5, 90), B)
C('C11', '10uF 16V', '+5VA', G, (37.0, 16.0, 90), B, fp=C0805)
# Klemme J3 Wägezelle = J31 (Pins 1–3) + J32 (Pins 4–5), Einführung zur Oberkante
teil('J31', 'Connector:Screw_Terminal_01x03', 'Waegezelle 1-3', KF301.format(n=3),
     {1: '+5VA', 2: G, 3: 'ZELLE_P'}, (62.0, KF301_STIFT, 180), B)
teil('J32', 'Connector:Screw_Terminal_01x02', 'Waegezelle 4-5', KF301.format(n=2),
     {1: 'ZELLE_N', 2: G}, (47.0, KF301_STIFT, 180), B)
C('C12', '100nF', '+5VA', G, (44.0, 12.5, 0), B)
R('R9', '100R', 'ZELLE_P', 'AIN0', (60.0, 13.5, 0), B)
R('R10', '100R', 'ZELLE_N', 'AIN1', (60.0, 17.5, 0), B)
C('C13', '10nF C0G', 'AIN0', 'AIN1', (68.0, 15.5, 90), B)
C('C14', '1nF C0G', 'AIN0', G, (64.5, 12.0, 90), B)
C('C15', '1nF C0G', 'AIN1', G, (64.5, 19.0, 90), B)
teil('U5', 'Reference_Voltage:REF5025ID', 'REF5025AIDR', 'Package_SO:SOIC-8_3.9x4.9mm_P1.27mm',
     {2: '+5VA', 4: G, 5: 'REF_NR', 6: 'VREF'}, (69.0, 27.0, 0), B)
C('C16', '1uF', 'REF_NR', G, (73.5, 31.0, 90), B)
C('C17', '1uF', '+5VA', G, (64.5, 27.0, 90), B)
C('C18', '10uF 16V', 'VREF', G, (72.0, 21.5, 90), B, fp=C0805)
C('C19', '100nF', 'VREF', G, (74.0, 15.0, 90), B)
teil('U4', 'Waegezelle:ADS1256', 'ADS1256IDBR', 'Package_SO:SSOP-28_5.3x10.2mm_P0.65mm',
     {1: '+5VA', 2: G, 3: G, 4: 'VREF', 6: 'AIN0', 7: 'AIN1', 14: 'ADS_PDWN', 15: 'ADS_RESET', 16: '+3V3', 17: G,
      18: 'XTAL2', 19: 'XTAL1', 20: 'SPI_CS', 21: 'ADS_DRDY', 22: 'ADS_DOUT', 23: 'ADS_DIN', 24: 'ADS_SCLK',
      25: 'ADS_D0', 26: 'ADS_D1', 27: 'ADS_D2', 28: 'ADS_D3'}, (80.0, 15.0, 0), B)
C('C20', '10uF 16V', '+5VA', G, (72.0, 7.0, 90), B, fp=C0805)
C('C21', '100nF', '+5VA', G, (75.0, 7.0, 90), B)
C('C22', '1uF', '+3V3', G, (86.0, 24.0, 90), B)
C('C23', '100nF', '+3V3', G, (84.0, 21.5, 0), B)
teil('Y1', 'Device:Crystal', '8MHz 12pF', 'Crystal:Crystal_SMD_HC49-SD',
     {1: 'XTAL1', 2: 'XTAL2'}, (91.0, 26.5, 270), B)  # 8 MHz (Datenblatt: 2–10 MHz), Firmware ADS_TAKT_HZ
C('C24', '15pF C0G', 'XTAL1', G, (94.8, 22.25, 90), B)
C('C25', '15pF C0G', 'XTAL2', G, (94.8, 30.75, 90), B)
R('R11', '10k', '+3V3', 'ADS_RESET', (80.0, 23.5, 0), B)
R('R12', '100k', '+3V3', 'ADS_PDWN', (76.0, 23.5, 180), B)
R('R13', '100k', 'ADS_D0', G, (87.0, 3.0, 0), B)
R('R14', '100k', 'ADS_D1', G, (87.0, 5.0, 0), B)
R('R15', '100k', 'ADS_D2', G, (87.0, 7.0, 0), B)
R('R16', '100k', 'ADS_D3', G, (87.0, 9.0, 0), B)
R('R17', '33R', 'SPI_SCLK', 'ADS_SCLK', (92.0, 11.0, 0), B)
R('R18', '33R', 'SPI_MOSI', 'ADS_DIN', (92.0, 13.0, 0), B)
R('R19', '33R', 'ADS_DOUT', 'SPI_MISO', (92.0, 15.0, 0), B)

# ---------------------------------------------------------------- Pico W / Pico 2 W
B = 'Pico'
teil('U3', 'MCU_Module:RaspberryPi_Pico_W', 'Pico W / Pico 2 W', 'Module:RaspberryPi_Pico_Common_THT',
     {3: G, 4: 'MOT_PUL', 5: 'MOT_DIR', 6: 'MOT_ENA', 7: 'MOT_ALM', 8: G, 9: 'TASTE_START', 10: 'TASTE_STOPP',
      11: 'LED_WLAN', 12: 'LED_MOTOR', 13: G, 14: 'GP10', 15: 'GP11', 16: 'LED_ALARM', 17: 'LED_SENSOR', 18: G,
      19: 'LED_PRESSE', 21: 'SPI_MISO', 22: 'SPI_CS', 23: G, 24: 'SPI_SCLK', 25: 'SPI_MOSI',
      26: 'ADS_DRDY', 27: 'ADS_PDWN', 28: G, 31: 'GP26', 32: 'GP27', 33: 'AGND_PICO', 36: '+3V3', 38: G, 39: 'VSYS'},
     (116.5, 53.6, 180), B, auf_platine=False)
# Der Pico steckt auf zwei Buchsenleisten (von JLCPCB bestückt): J6 = Pico-Pins 1–20, J7 = Pico-Pins 21–40.
# Sperrfläche der Antenne und Umriss kommen aus dem Pico-Footprint (PICO_FP, PICO_POS).
PICO_FP, PICO_POS = 'Module:RaspberryPi_Pico_Common_THT', (116.5, 53.6, 180)
_pico = TEILE[-1]['pins']
teil('J6', 'Connector:Conn_01x20_Socket', 'Buchse 1x20 (Pico)', 'Connector_PinSocket_2.54mm:PinSocket_1x20_P2.54mm_Vertical',
     {i: _pico[i] for i in range(1, 21) if i in _pico}, (116.5, 53.6, 180), B)
teil('J7', 'Connector:Conn_01x20_Socket', 'Buchse 1x20 (Pico)', 'Connector_PinSocket_2.54mm:PinSocket_1x20_P2.54mm_Vertical',
     {i - 20: _pico[i] for i in range(21, 41) if i in _pico}, (116.5 - 17.78, 53.6 - 19 * 2.54, 0), B)
R('R32', '0R', 'AGND_PICO', G, (94.8, 36.0, 90), B)  # Pico-AGND an GND (ADC des Pico ungenutzt)
teil('J5', 'Connector_Generic:Conn_01x06', 'Erweiterung', 'Connector_PinHeader_2.54mm:PinHeader_1x06_P2.54mm_Vertical',
     {1: '+3V3', 2: 'GP10', 3: 'GP11', 4: 'GP26', 5: 'GP27', 6: G}, (84.0, 27.5, 0), B)

# ---------------------------------------------------------------- Motor (HB808C, gemeinsame Anode 5 V)
B = 'Motor'
for i, (sig, x) in enumerate((('PUL', 65.0), ('DIR', 72.0), ('ENA', 79.0))):
    q = f'Q{i + 1}'
    teil(q, 'Transistor_FET:AO3400A', 'AO3400A', 'Package_TO_SOT_SMD:SOT-23',
         {1: f'{q}_G', 2: G, 3: f'MOT_{sig}_N'}, (x, 42.5, 0), B)
    R(f'R{20 + i}', '100R', f'MOT_{sig}', f'{q}_G', (x - 1.0, 38.0, 0), B)
    R(f'R{23 + i}', '100k', f'{q}_G', G, (x - 3.0, 42.5, 90), B)
# Klemme J2 HB808C = J21 (Pins 1–3) + J22 (4–6) + J23 (7–8), Einführung zur Unterkante
_y2 = HOEHE - KF301_STIFT
teil('J21', 'Connector:Screw_Terminal_01x03', 'HB808C 1-3', KF301.format(n=3),
     {1: '+5V', 2: 'MOT_PUL_N', 3: '+5V'}, (57.5, _y2, 0), B)
teil('J22', 'Connector:Screw_Terminal_01x03', 'HB808C 4-6', KF301.format(n=3),
     {1: 'MOT_DIR_N', 2: '+5V', 3: 'MOT_ENA_N'}, (72.5, _y2, 0), B)
teil('J23', 'Connector:Screw_Terminal_01x02', 'HB808C 7-8', KF301.format(n=2),
     {1: 'ALM_EIN', 2: G}, (87.5, _y2, 0), B)
R('R26', '1k', 'ALM_EIN', 'MOT_ALM', (89.8, 39.5, 0), B)
R('R27', '10k', '+3V3', 'MOT_ALM', (88.5, 42.5, 90), B)
C('C27', '10nF', 'MOT_ALM', G, (91.0, 42.5, 90), B)

# ---------------------------------------------------------------- Taster START / STOPP
B = 'Taster'
teil('J4', 'Connector:Screw_Terminal_01x03', 'START STOPP GND', KF301.format(n=3),
     {1: 'TASTER_START_EXT', 2: 'TASTER_STOPP_EXT', 3: G}, (22.5, KF301_STIFT, 180), B)
R('R28', '1k', 'TASTER_START_EXT', 'TASTE_START', (12.0, 12.5, 90), B)
R('R29', '1k', 'TASTER_STOPP_EXT', 'TASTE_STOPP', (15.5, 12.5, 90), B)
R('R30', '10k', '+3V3', 'TASTE_START', (12.0, 17.0, 90), B)
R('R31', '10k', '+3V3', 'TASTE_STOPP', (15.5, 17.0, 90), B)
C('C28', '100nF', 'TASTE_START', G, (9.0, 17.0, 90), B)
C('C29', '100nF', 'TASTE_STOPP', G, (18.5, 17.0, 90), B)

# ---------------------------------------------------------------- Status-LEDs (lila) rechts neben dem Pico
# Anode an +5V_LED (über R39 0R von +5V, eigenes dünnes Netz), Kathode über 1k an den GPIO: Pin low = LED an.
# Pin high (3,3 V) lässt nur 1,7 V für LED + Widerstand, unter der Flussspannung (2,6–3,1 V) -> aus.
# (5 - 2,9) V / 1k = 2,1 mA. GP8/9/12/13/14 sind 5-V-tolerant (keine ADC-Pins).
B = 'Status'
R('R39', '0R', '+5V', '+5V_LED', (94.0, 46.0, 0), B)
STATUS_LEDS = [  # (Netz am Pico, Beschriftung, y)
    ('LED_PRESSE', 'PRESSE', 10.5), ('LED_SENSOR', 'SENSOR', 17.0), ('LED_ALARM', 'ALARM', 23.5),
    ('LED_MOTOR', 'MOTOR', 30.0), ('LED_WLAN', 'WLAN', 36.5)]
for _i, (_netz, _text, _y) in enumerate(STATUS_LEDS):
    R(f'R{34 + _i}', '1k', _netz, _netz + '_K', (120.6, _y, 0), B)
    teil(f'D{7 + _i}', 'Device:LED', 'lila', 'LED_SMD:LED_0603_1608Metric', {1: _netz + '_K', 2: '+5V_LED'},
         (123.6, _y, 0), B)

# Beschriftungen auf dem Bestückungsdruck: (Text, x, y, Höhe, Drehung)
SIEBDRUCK = [(t, 122.1, y + 1.7, 0.8, 0) for _, t, y in STATUS_LEDS] + [
    ('5V', 45.3, 36.0, 0.8, 0), ('5VA', 45.6, 33.5, 0.8, 0),
    ('J2 HB808C', 75.0, 45.6, 1.0, 0), ('J3 WAEGEZELLE', 52.0, 9.9, 1.0, 0), ('J4 TASTER', 17.5, 9.9, 1.0, 0)]
for _x, _t in zip(range(0, 40, 5), ('1 5V', '2 PUL', '3 5V', '4 DIR', '5 5V', '6 ENA', '7 ALM', '8 GND')):
    SIEBDRUCK.append((_t, 57.5 + _x, 46.8, 0.7, 0))
for _x, _t in zip(range(0, 25, 5), ('1 E+', '2 E-', '3 S+', '4 S-', '5 SCH')):
    SIEBDRUCK.append((_t, 62.0 - _x, 8.6, 0.7, 0))
for _x, _t in zip(range(0, 15, 5), ('START', 'STOPP', 'GND')):
    SIEBDRUCK.append((_t, 22.5 - _x, 8.6, 0.7, 0))

# ---------------------------------------------------------------- Mechanik
B = 'Mechanik'
# vier M3-Löcher in den Ecken, 3,5 mm vom Rand: Lochbild 119 x 48 mm
for i, (x, y) in enumerate(((3.5, 3.5), (3.5, 51.5), (122.5, 3.5), (122.5, 51.5))):
    teil(f'H{i + 1}', 'Mechanical:MountingHole', 'M3', 'MountingHole:MountingHole_3.2mm_M3', {}, (x, y, 0), B)

# ---------------------------------------------------------------- Messpunkte und Passmarken
B = 'Mechanik'
for i, (netz, x) in enumerate((('+24V', 40.0), ('+6V5', 43.0), ('+5V', 46.0), ('+5VA', 49.0), ('+3V3', 52.0),
                               ('VREF', 55.0), (G, 58.0))):
    teil(f'TP{i + 1}', 'Connector:TestPoint', netz, 'TestPoint:TestPoint_Pad_D1.5mm', {1: netz}, (x, 25.5, 0), B,
         beschriftung=netz.lstrip('+'))
for i, (x, y) in enumerate(((31.5, 2.5), (3.5, 28.0), (107.5, 45.0))):  # FID3 unter dem Pico (vor dem Einstecken sichtbar)
    teil(f'FID{i + 1}', 'Mechanical:Fiducial', 'Fiducial', 'Fiducial:Fiducial_1mm_Mask2mm', {}, (x, y, 0), B)

# Von Hand vorgegebene (gesperrte) Leiterbahnen auf F.Cu, die Freerouting stehen lässt: Netz, Breite, Punkte.
# Punkt = (Referenz, Pad) oder (x, y) in mm; optional 4. Eintrag False = nicht sperren. Schaltregler-Schleife C3 -> VIN -> SW -> D3 -> GND -> C3 so klein wie möglich.
VORROUTEN = [
    ('BUCK_SW', 0.8, [('U1', '6'), (35.2, 42.0), ('D3', '1'), ('L1', '1')]),
    ('BUCK_SW', 0.5, [('C4', '2'), (35.2, 42.0)]),
    ('+24V', 0.6, [('U1', '5'), (35.0, 44.0), ('C3', '1')], False),  # nicht gesperrt: Freerouting verbindet
                                                                      # gesperrte Stücke sonst nicht weiter
    ('GND', 0.8, [('C3', '2'), ('D3', '2')]),
    ('GND', 0.25, [('C19', '2'), (74.0, 12.075), ('U4', '3')]),  # VREF-Kondensator direkt an VREFN (Pin 3)
    ('GND', 0.4, [('C12', '2'), (46.0, 12.5)]),
]

# Vorgegebene Vias: (Netz, x, y). +24V-Zugang zur eingeschlossenen VIN-Insel (C3/U1) von der Unterseite.
VIAS = [('+24V', 35.3, 43.9),
        ('GND', 26.5, 37.7), ('GND', 26.5, 39.3),  # TVS D2: Masse direkt am Pad
        ('GND', 46.0, 12.5)]                         # C12 (Brückenspeisung) an die GND-Fläche unten

# Netze ohne treibenden Leistungsausgang (für die ERC): PWR_FLAG
PWR_FLAGS = ['+24V', '+6V5', '+6V5_A', 'VSYS']

# Leiterbahnbreiten (Netzklassen in der .kicad_pro)
NETZKLASSEN = {
    'Leistung': dict(breite=0.8, abstand=0.25, netze=['VIN_ROH', 'VIN_SICH', '+24V', 'BUCK_SW', '+6V5', '+5V', 'VSYS']),
    'Versorgung': dict(breite=0.4, abstand=0.2, netze=['+6V5_A', '+5VA', '+3V3', 'VREF', 'GND']),
}

# ---------------------------------------------------------------- LCSC-Nummern (JLCPCB-Bestückung)
# Geprüft gegen die LCSC-Produktdaten (wmsc.lcsc.com) am 2026-11-24, Lagerbestand bei LCSC nachgesehen;
# Teile ohne Bestand ersetzt (10k, 100 nF, 1 µF, 10 nF, Elko, Spule).
# Alles wird von JLCPCB bestückt (Standard-PCBA, THT inklusive); nur der Pico (U3) wird in die Buchsen gesteckt.
LCSC = {
    'F1': ('C19193043', 'PTC 0.5A 33V'),           # 1206L050/33NR (rückstellbar)
    'D1': ('C14996', None), 'D3': ('C14996', None),  # SS210, B
    'D2': ('C3719737', None),                       # SMBJ33CA
    'C1': ('C129420', None),                        # CK1H101M-CRF10, 100 µF 50 V, 8x10,5 SMD
    'C2': ('C47783', None),                         # CL32B475KBJNNNE 4,7 µF 50 V X7R 1210
    'C3': ('C3834556', None), 'C4': ('C3834556', '100nF 50V'),
    'R1': ('C25803', None), 'R2': ('C4184', None),
    'U1': ('C87080', None),                         # LMR16006XDDCR
    'L1': ('C2879700', '22uH 1.4A'),                # CYN5040-22UH, 5x5 (Footprint FNR5040S)
    'R3': ('C23242', None), 'R4': ('C5139509', None),
    'C5': ('C12891', '22uF 25V'), 'C6': ('C12891', '22uF 25V'), 'C8': ('C12891', '22uF 25V'),
    'U2': ('C6187', None), 'C7': ('C15850', '10uF 25V'), 'D4': ('C8598', None),
    'R5': ('C4190', None), 'D5': ('C2288', None),     # 2,2k; KT-0603B blau 469 nm, Uf 3,1 V
    'R33': ('C4190', None), 'D6': ('C2288', None),
    'R34': ('C21190', None), 'R35': ('C21190', None), 'R36': ('C21190', None), 'R37': ('C21190', None),
    'R38': ('C21190', None), 'R39': ('C21189', None),
    'D7': ('C51933300', None), 'D8': ('C51933300', None), 'D9': ('C51933300', None), 'D10': ('C51933300', None),
    'D11': ('C51933300', None),                     # GL0603PU01 lila, Uf 2,6–3,1 V, 5 mA
    'FB1': ('C1017', None),                         # GZ2012D601TF 0805, B
    'C9': ('C15850', '10uF 25V'), 'U6': ('C461518', None), 'R6': ('C491136', None),
    'C10': ('C1779', '4.7uF 25V'), 'R7': ('C22875', None), 'R8': ('C5139509', None),
    'C11': ('C15850', '10uF 25V'), 'C12': ('C3834556', '100nF 50V'),
    'R9': ('C22775', None), 'R10': ('C22775', None),
    'C13': ('C76599', None), 'C14': ('C340644', None), 'C15': ('C340644', None),
    'U5': ('C11341', None), 'C16': ('C5137604', '1uF 25V'), 'C17': ('C5137604', '1uF 25V'),
    'C18': ('C15850', '10uF 25V'), 'C19': ('C3834556', '100nF 50V'),
    'U4': ('C28186', None),
    'C20': ('C15850', '10uF 25V'), 'C21': ('C3834556', '100nF 50V'), 'C22': ('C5137604', '1uF 25V'),
    'C23': ('C3834556', '100nF 50V'), 'C24': ('C1644', None), 'C25': ('C1644', None),  # 15 pF C0G für 12 pF Last
    'R11': ('C5139509', None), 'R12': ('C25803', None),
    'R13': ('C25803', None), 'R14': ('C25803', None), 'R15': ('C25803', None), 'R16': ('C25803', None),
    'R17': ('C23140', None), 'R18': ('C23140', None), 'R19': ('C23140', None),
    'Q1': ('C20917', None), 'Q2': ('C20917', None), 'Q3': ('C20917', None),
    'R20': ('C22775', None), 'R21': ('C22775', None), 'R22': ('C22775', None),
    'R23': ('C25803', None), 'R24': ('C25803', None), 'R25': ('C25803', None),
    'R26': ('C21190', None), 'R27': ('C5139509', None), 'C27': ('C1589', '10nF 50V'),
    'R28': ('C21190', None), 'R29': ('C21190', None), 'R30': ('C5139509', None), 'R31': ('C5139509', None),
    'C28': ('C3834556', '100nF 50V'), 'C29': ('C3834556', '100nF 50V'),
    'R32': ('C21189', None),
    # THT und Quarz
    'J1': ('C720557', None),                        # DC-005-A200 Hohlbuchse 5,5x2,1 (Stift 2,0), 30 V 3 A
    # feste Schraubklemmen KF301-5.0 (Cixi Kefa), 300 V / 16 A, AWG 22–14
    'J21': ('C474882', None), 'J22': ('C474882', None), 'J31': ('C474882', None), 'J4': ('C474882', None),  # 3P
    'J23': ('C474881', None), 'J32': ('C474881', None),                                                     # 2P
    'J5': ('C7509518', None),                       # DS1023-1x6SF11 Stiftleiste
    'J6': ('C25503124', None), 'J7': ('C25503124', None),  # 2541FV-20P-B Buchsenleiste 1x20
    'Y1': ('C479151', None),                        # 49SAT08000122080, 8 MHz 12 pF HC-49S-SMD (7,68 MHz gibt es
                                                    # bei LCSC nicht; ADS1256 erlaubt 2–10 MHz, TI nennt selbst 8 MHz)
}

# Lose mitbestellte Teile (nicht bestückt, keine CPL-Zeile): je Platine (LCSC, Stück, Teil, passend zu).
# v1.1: keine – die Schraubklemmen sind fest eingelötet.
LOSE_TEILE = []

for _t in TEILE:
    if _t['ref'] in LCSC:
        _nr, _wert = LCSC[_t['ref']]
        _t['lcsc'] = _nr
        if _wert:
            _t['wert'] = _wert
