# Other boards

[Back to the README](../README.md)

LilyGO T-Beam, Seeed XIAO ESP32-S3 + Wio-SX1262, Ebyte E22-400M22S.

## LilyGO T-Beam

Build `tbeam` for the SX1276 radio or `tbeam_sx1262` for the SX1262 (the radio module's
shield or LilyGO's label says which). Flash all T-Beams at once with
`.\upload_all.ps1 -Env tbeam`.

| Function | GPIO |
|----------|------|
| LoRa SCK / MISO / MOSI / CS / RST | 5 / 19 / 27 / 18 / 23 |
| LoRa DIO0 / DIO1 (SX1276) | 26 / 33 |
| LoRa DIO1 / BUSY (SX1262, TCXO 1.8 V) | 33 / 32 |
| GPS TX -> ESP32 / ESP32 -> GPS RX / PPS | 34 / 12 / 37 (built in) |
| OLED + PMU I2C SDA / SCL | 21 / 22 |
| LED | 4 |
| Slot timing pulse | 25 |

At boot it prints `boot: pmu AXP192` (or AXP2101). "PMU not found" means the radio and
GPS may be unpowered. No audio pins are assigned on the T-Beam yet, so voice is off.

**433 MHz T-Beams** (70cm, Part 97): build `tbeam_433` (SX1276/SX1278 radio) or
`tbeam_sx1262_433` (SX1262). Same pins; the build starts on `band 70cm` and refuses 915 and
33cm, since the board's RF filter only passes 433 MHz. On each node:

```
set mycall <CALL>    your own call sign: no transmitting on 70cm without it
set call <NETCALL>   net call sign, the same on every node of the net
set time gps         (built-in GPS with PPS) or keep bench + one benchmaster
set power 10         or what you need; 70cm is not limited to 15.247 power
```

70cm uses 10 channels (433.1-434.9 MHz, 200 kHz apart), CW/RTTY ID on 433.7 MHz, and no
adaptive hop set (too few channels). All nodes of a 70cm net, including an E22 board, must
be on 70cm. A 915 MHz T-Beam can't join it.

## Seeed XIAO ESP32-S3 + Wio-SX1262

Build `xiao_s3_wio`. The terminal is the XIAO's own USB port. Radio pins are fixed by the
kit (SCK 7, MISO 8, MOSI 9, NSS 41, RST 42, BUSY 40, DIO1 39, RX enable 38, DIO2 as the TX
switch, TCXO 1.8 V). GPS: GPS TX -> GPIO44 (D7), GPIO43 (D6) -> GPS RX, PPS -> GPIO1 (D0).
Slot pulse on GPIO2 (D1). An SSD1306 on the expansion board (SDA 5 / SCL 6) is used if fitted.

## Ebyte E22-400M22S on an ESP32 DevKitC

Build `e22_400m_esp32`. The E22-400M22S is a 410-493 MHz module, so this build is 70cm
Part 97 only: it starts on `band 70cm`, refuses the other bands, and won't transmit until
`set mycall` holds your call sign.

| E22 pin | ESP32 GPIO |
|---------|------------|
| SCK / MISO / MOSI / NSS | 18 / 19 / 23 / 5 |
| NRST / BUSY / DIO1 | 27 / 26 / 33 |
| RXEN / TXEN (RF switch, driven by the ESP32) | 14 / 13 |
| VCC / GND | 3.3 V (about 110 mA at 22 dBm) / GND |
| DIO2 | not connected |

GPS TX -> GPIO16, GPIO17 -> GPS RX, PPS -> GPIO4; slot pulse GPIO25; optional SSD1306 on
21/22. The firmware tries the module's TCXO at 1.8 V and falls back to a crystal.
Use a 70 cm antenna; never transmit without one.
