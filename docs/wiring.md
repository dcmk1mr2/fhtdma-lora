# Wiring

[Back to the README](../README.md)

Pins for the Heltec V3, the GPS and the audio boards.

## Heltec V3 pin map (GPIO numbers, not header positions)

Heltec's pin map image shows where each GPIO sits on the two headers:
https://resource.heltec.cn/download/WiFi_LoRa_32_V3/Wi-Fi_LoRa32_V3.2_Pinmap.png

| GPIO | Used for              | Wire to                    |
|------|-----------------------|----------------------------|
| 1    | GPS in (ESP32 RX)     | GPS TX                     |
| -    | GPS RX                | leave unconnected          |
| 7    | GPS PPS               | GPS PPS                    |
| 4    | mic bit clock         | INMP441 SCK                |
| 5    | mic word select       | INMP441 WS                 |
| 2    | mic data              | INMP441 SD                 |
| 6    | audio out             | MAX98357A DIN              |
| 20   | PTT                   | switch to GND              |
| 19   | slot debug (optional) | scope probe                |

Don't wire anything to GPIO43/44 (USB serial: the header pins labeled U0TXD/U0RXD),
GPIO26 or 33-38 (flash), GPIO0, 3, 45 or 46 (boot strapping), or RST.

## Wiring the GPS

| GPS pin | Heltec V3 | LilyGO V2.1 | Heltec V2 | T-Beam | XIAO S3 | E22 + DevKitC |
|---------|-----------|-------------|-----------|--------|---------|---------------|
| TX      | GPIO1     | GPIO34      | GPIO23    | built in (34) | GPIO44 (D7) | GPIO16 |
| RX      | not wired | GPIO4       | GPIO17    | built in (12) | GPIO43 (D6) | GPIO17 |
| PPS     | GPIO7     | GPIO39      | GPIO39    | built in (37) | GPIO1 (D0) | GPIO4 |
| VCC/GND | 3.3 V/GND | 3.3 V/GND   | 3.3 V/GND | -      | 3.3 V/GND | 3.3 V/GND |

These avoid the pins used by each board's radio, OLED, USB and SD card.
If your GPS is wired differently, set the pins from the terminal and reboot, for example
`set gps 5 6 7` (rx = ESP32 pin wired to the GPS TX, tx = pin wired to the GPS RX, pps).
Use `none` for tx or pps if they aren't wired. Pins used by the LoRa radio, OLED, USB,
LED or audio are refused. `set` shows the current GPS pins.

## Wiring the audio (Heltec V3 only)

The mic and the MAX98357A amp share one I2S bus: same bit clock and word select,
separate data lines.

| Part                 | Pin                  | Heltec V3            |
|----------------------|----------------------|----------------------|
| INMP441 VDD / GND    | power                | 3V3 / GND            |
| INMP441 SCK          | I2S bit clock        | GPIO4                |
| INMP441 WS           | I2S word select      | GPIO5                |
| INMP441 SD           | data from mic        | GPIO2                |
| INMP441 L/R          | channel select       | GND (left channel)   |
| MAX98357A VIN / GND  | power                | 5V (louder) or 3V3 / GND |
| MAX98357A BCLK       | I2S bit clock        | GPIO4 (shared with mic SCK) |
| MAX98357A LRC        | I2S word select      | GPIO5 (shared with mic WS)  |
| MAX98357A DIN        | data to amp          | GPIO6                |
| MAX98357A SD, GAIN   | leave unconnected    | (on, 9 dB gain)      |
| Speaker              | 4-8 ohm              | amp + and - only, neither to GND |
| PTT switch           | to GND when pressed  | GPIO20 (internal pull-up, 20 ms debounce) |

I2S runs as master at 8 kHz with 32-bit slots, both directions on one port. The mic
sample is shifted right 14 bits to 16-bit PCM with the DC removed. Each output sample
goes in both slots, so the amp plays it whatever its SD pin selects. Amp gain: GAIN
unconnected = 9 dB, to GND = 12 dB, 100k to GND = 15 dB, to VIN = 6 dB, 100k to VIN = 3 dB. `audio gain <dB>` sets the
output level for the tone and loopback, -40 to +30 dB, default -12, saved in flash.

Without an amp board, set `AUDIO_OUT_I2S 0` in `include/config.h`: GPIO6 then puts out
8-bit sigma-delta at 312 kHz for a 1k/10nF RC low-pass into a small powered speaker.

Bench checks:

1. `audio meter on`, then talk: the level should rise from about -70 dBFS to -30 or
   higher. If it stays near -120 or never moves, try `audio mic right`.
2. `audio tone on`: a 1 kHz tone on the output. `audio tone off` to stop.
3. `audio loop ptt`: hold PTT and talk to hear yourself (keep the speaker away from
   the mic). `[PTT down]` / `[PTT up]` print on the terminal and PTT shows on the OLED.
