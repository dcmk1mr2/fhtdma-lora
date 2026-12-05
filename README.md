# FH-TDMA LoRa node firmware

Firmware for a frequency-hopped TDMA LoRa network: US 902-928 MHz under FCC Part 15.247,
or the 33 cm and 70 cm amateur bands under Part 97. Time comes from GPS (PPS) or, on a
bench, from one board acting as time master. Current version: **0.23.1**.

| Board | Radio | PlatformIO env |
|-------|-------|----------------|
| Heltec WiFi LoRa 32 V3 / V3.2 (ESP32-S3) | SX1262 | `heltec_v3` (default; only board with audio/voice) |
| LilyGO T3 LoRa32 V2.1_1.6 | SX1276 | `lora32_v21` |
| LilyGO T-Beam v1.0/1.1/1.2 (built-in GPS) | SX1276 or SX1262 | `tbeam`, `tbeam_sx1262` (433 MHz: `tbeam_433`, `tbeam_sx1262_433`) |
| Seeed XIAO ESP32-S3 + Wio-SX1262 | SX1262 | `xiao_s3_wio` |
| Ebyte E22-400M22S on an ESP32 DevKitC | SX1262, 410-493 MHz | `e22_400m_esp32` (70 cm Part 97 only) |
| Heltec WiFi LoRa 32 V2 | SX1276 | `heltec_v2` |

All boards use the same packet format and settings, so they can share a net (on the same
band). Hardware testing so far is on Heltec V3.2 boards (up to 6 nodes): static and managed
slots, bench time, CW/RTTY station ID and voice (voice quality still poor, waiting on better
audio hardware). The other boards' builds are compile-checked only.
Design doc: https://claude.ai/artifact/E8x5DL42hH3cXBXfDEWVhU

**Contents:** Quick start · How it works · Build and flash · Wiring (Heltec V3 pins, GPS,
audio) · Using the net (voice, position reports, texts, busy channels and blocks, power,
power save) · Other boards (T-Beam, XIAO, E22) · Amateur bands and Part 97 (orthogonal
nets, capacity) · Terminal commands · Bench test · GPS time · Code layout · Version history

## Quick start

1. **Flash** every board with its env (`.\upload_all.bat`, or `-Env tbeam` etc. for other
   boards; see Build and flash).
2. **Per node**, one board at a time (PuTTY or `pio device monitor`):
   `set mycall <CALL>`, a call sign unique on the net. On the amateur bands nothing
   transmits without it.
3. **Same on every node**, easiest with `send_all.bat` or a settings file
   (`send_all.bat -File net.txt`):
   - `set call <NETCALL>`: the net call seeds the hop sequence.
   - `set band 915|33cm|70cm`, then `reboot`.
   - Time: `set time gps` on boards with PPS. On a bench, keep `bench` and make exactly
     one board `set time benchmaster`.
   - `set power <dBm>`, the maximum. Adaptive power keeps it lower when it can.
   - Only if you use them: `set sf`, `set group` / `set netmode static`, `set block ...`.
4. **Check:** after about 30 s `status` shows "synced" and a net role, and `who` lists the
   net. Then `text` sends messages, `pos` shows positions, `scan` shows busy channels.
5. **Optional per node:** `set pos <lat> <lon>` (no GPS), `set powersave on` (trackers),
   `set voice off` (no audio hardware).

An example `net.txt` for `send_all.bat -File` (one command per line, `#` starts a comment):

```
# net settings for the bench
set call W6MRR
set band 33cm
set time bench
set power 2
903.0-903.6      # a bare frequency or range is sent as "set block ..."
```

## How it works

- **TDMA:** slot T = 140 ms, guard G = 5 ms (TX starts 2.5 ms into the slot), N slots per
  frame (default 8, up to 256). Text packets are 48 bytes (95.5 ms at SF7/125 kHz, 42
  characters each; longer texts up to 200 characters go as several); voice packets are up
  to 70 bytes (126 ms).
- **Hopping:** every slot on a new channel, in an order seeded by the net call sign
  (`set call`, same on every node). 127 channels on 902.3-927.5 MHz; on 70 cm, 10
  channels on 433.1-434.9 MHz. Worst-case dwell is 378 ms per 20 s on one channel (Part
  15 limit 400 ms).
- **Call signs:** each node has its own call sign (`set mycall`, up to 8 characters),
  shown on every received line, message and the OLED. Packets carry a 1-byte node ID.
- **Slots:** in managed mode (default) a net manager hands out slots; in static mode a
  node's slot is its `set id`.
- **Time:** `set time gps` (PPS), or on a bench one `benchmaster` and the rest `bench`.
  A master that hears a master with a lower ID steps down to `bench`.
- **Voice (Heltec V3):** Codec2 push-to-talk at 3200, 2400 (default), 1600 or 1200 bit/s.
  The talker gets every slot while PTT is held.
- **Bands:** `set band 915` (Part 15, default), `33cm` or `70cm` (Part 97: needs
  `set mycall`; identifies by CW and RTTY on a fixed frequency).
- **Position reports:** each node sends its GPS position (or a fixed one) in its own slot,
  more often when it moves or climbs; `pos` lists everyone's position, distance and bearing.
- **Texts:** acknowledged by the nodes that hear them and resent if nobody does; `@CALL`
  addresses one node; up to 200 characters.
- **Channels:** every node measures idle channels (`scan`) and holds a packet if its slot's
  channel is busy. The manager leaves busy and hand-blocked channels (`set block`) out of
  the hop set for the whole net.
- **Power:** adaptive TX power (just enough for the farthest node), an optional faster
  spreading factor for close nets (`set sf`), and `set powersave` for trackers.

### How a net forms (managed mode)

1. A node that's synced and hopping **listens** for a manager beacon (`set listen`, default 20 s).
2. If it hears none, it waits a random 1-5 frames and **starts the net as manager**
   with N = `set n` (default 8). Its beacon goes in frame position 0 of every frame.
3. Other nodes hear the beacon and **join**: they send a JOIN with their ID and call sign in
   a random free slot. The manager gives each a short address and one slot, and
   acknowledges in its beacon. The slot map rides in the beacon, 4 entries at a time.
4. When there are no free slots, the manager **doubles N**, announced 3 frames ahead.
5. Idle members send a small keepalive every 10 frames. A node silent for 30 frames
   loses its slot.
6. The manager names the 3 longest-joined nodes as **deputies**. If beacons stop,
   deputy 1 takes over after 3 frames (deputy 2 after 6, deputy 3 after 9) with the
   same slot map, so nobody has to rejoin.
7. If two managers hear each other, the one with the **lower ID** keeps the role and
   the other rejoins. So that they do hear each other, a manager skips about 1 beacon
   in 8 to listen and repeats its beacon in its own slot every 2nd frame. A deputy that
   took over only because it lost the manager for a moment hands the net back and stays
   a member.
8. **Call signs:** `set mycall` (up to 8 characters, default N-XXXX; `set name` still
   works). The manager refuses a duplicate and sends the directory in free slots. Messages show the sender's call sign,
   and `who` lists the net.

`set netmode static` gives fixed slots instead (slot = `set id`, no manager).

## Build and flash

Install PlatformIO (VS Code extension or `pip install platformio`), then:

```
pio run -e heltec_v3 -t upload    # build and flash (pick your board's env)
pio device monitor                # open the terminal at 115200 baud
```

**Flash every board at once (Windows):** plug all boards in, close any serial
monitors, and double-click `upload_all.bat` (or run `.\upload_all.ps1`). It builds
once, finds every CP210x/CH9102 board and uploads to each. If PowerShell blocks
`.ps1` scripts, use `.\upload_all.bat` with the same options. Use `-Ports COM3,COM5` to pick
ports, or `-Env tbeam` (etc.) for another board type. Mixed boards: one run per type,
with `-Ports`.

**Open a terminal on every board (Windows):** double-click `putty_all.bat`. It opens a
PuTTY window at 115200 8N1 for each COM port it finds. Edit the `PUTTY` line if putty.exe
isn't in `C:\Program Files\PuTTY`.

**Send commands to every board (Windows):** `.\send_all.bat <command>` from PowerShell or
a Command Prompt in this folder, e.g. `.\send_all.bat set netmode managed` or
`.\send_all.bat status`. It finds the boards like `upload_all` does, types the command into
each one's terminal and prints each reply. `-Ports COM3,COM5` picks the ports yourself.
Close PuTTY first (an open port shows as busy). Settings save on each board as usual;
per-board settings such as `set mycall` still need one board at a time.

**Commands from a text file:** `.\send_all.bat -File net.txt` sends every line of the file
to every board, in order (one serial session per board). Blank lines and anything after `#`
are skipped. A line that is only a frequency or a range (`927.5`, `903.0-903.6`) is sent as
`set block <line>`, so a plain list of known transmitters works as a blocklist file. With one
board, pasting the same lines into its PuTTY window works too.

If an upload stalls at "Connecting...", hold the PRG/BOOT button until it starts.
On Windows the boards need the CP210x USB driver.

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

## Voice (Heltec V3)

Hold PTT and talk. The talker gets the floor: it sends a voice packet in every slot
except the net manager's beacon slot (and the bench sync slots in bench time mode).
Everyone else stays off the air while voice is heard and plays it through the
MAX98357A. When PTT is released the talker flushes what's queued and normal traffic
resumes. If someone is already talking, PTT prints "Channel busy" and waits. A talker
that holds PTT for more than 3 minutes (a stuck button) gives up the floor until PTT is
released. If a talker vanishes mid-transmission, listeners free the floor after 0.4 s.

| Codec2 | Frame          | Per slot (140 ms)         | Notes |
|--------|----------------|---------------------------|-------|
| 3200   | 8 bytes, 20 ms | up to 8 frames, 64 bytes  | best quality; 160 ms of audio per slot, so it can skip about 1 slot in 8 |
| 2400   | 6 bytes, 20 ms | up to 10 frames, 60 bytes | default |
| 1600   | 8 bytes, 40 ms | up to 8 frames, 64 bytes  | |
| 1200   | 6 bytes, 40 ms | up to 10 frames, 60 bytes | lower quality |

At 3200, managed mode with a very small net (N = 4) skips every 4th slot for the beacon,
which is more than 3200 can make up; use 2400 there or let N grow.

Codec mode and frame count ride in the packet header's flags byte, so listeners
follow whatever the talker sends. Playback starts with about 210 ms buffered, so
mouth-to-ear delay is roughly 300-400 ms. The net manager doesn't free silent nodes'
slots while voice is active. Voice needs hop on and time sync (bench or gps).

Commands: `set voice on|off`, `set codec 3200|2400|1600|1200`, and `status` shows voice
counters (packets, lost, encode/decode time). `audio gain` sets playback volume.

Codec2 comes from https://github.com/meshtastic/ESP32_Codec2 (pinned in platformio.ini,
heltec_v3 env only). It downloads on the first build.

## Position reports

Every node with a GPS fix (or a fixed position from `set pos`) sends a position report
(packet type 9) in its own slot:

- at least every `set posint` seconds (default 120, 10-3600, 0 = off),
- sooner when it has moved 250 m, climbed or descended 150 m, or turned 30 degrees while
  going faster than 3 m/s (so a balloon or a car reports more often than a parked node),
- but not more than once per 15 s.

A report holds latitude, longitude, altitude, GPS time, speed, course, climb rate,
satellites, HDOP, a battery field (0 for now), the ESP32-S3 chip temperature and the call
sign (37 bytes, fits a 48-byte text-size packet). It counts as the keepalive in managed
mode and as LoRa station ID. Nodes on 0.13 and older ignore it.

```
pos                       my position, then every report heard: distance, bearing, age, RSSI
who                       now has a distance column (managed mode)
set posint <s>            report interval (0 = off)
set posecho line|csv|off  print received reports as a line (default), a $POS CSV line, or not
set pos <lat> <lon> [alt] fixed position for a node without GPS (decimal degrees, metres)
set pos gps               use the GPS again
```

A received report prints like:

```
[POS W6MRR-2] 37.33180 -122.03120 alt 25 m, 0 km/h 000, climb +0.0 m/s, 1.2 km at 045 deg
```

and with `set posecho csv`:

```
$POS,call,addr,unix_time,lat,lon,alt_m,speed_kmh,course,climb_ms,sats,hdop,batt_mV,temp_C,rssi,snr,dist_km,bearing
```

## Text messages and acknowledgements

`text` enters text mode; each line you type (up to 200 characters) goes out in your next
own slot. Every node that hears it answers with an acknowledgement (packet type 10) in its
own slot, and after about two frames the terminal shows who heard it:

```
[me] net check, anyone on?
[heard by 3: KD2ABC, W6MRR-2, K6ATV] "net check, anyon..."
```

Start a line with `@CALL ` to address one node, for example `@KD2ABC meet at 5`. Everyone
still sees it, but only KD2ABC acknowledges it:

```
[delivered to KD2ABC] "@KD2ABC meet at..."
[not acknowledged by KD2ABC after 3 tries] "@KD2ABC meet at..."
```

If nobody acknowledges a text (for a directed one: if the addressee doesn't), it is sent
again with the same sequence number, up to `set retries` more times (0-5, default 2).
Receivers show a repeated text once but acknowledge every copy, in case their first
acknowledgement was lost. Up to 13 acknowledgements share one packet, and they go before
position reports and keepalives in the slot. Up to 4 texts can wait for acknowledgement
at a time; `status` shows how many are waiting.

A line longer than 42 characters goes as up to 5 packets ("fragments") with the same
sequence number. The first goes in your own slot. In a managed net the manager hears it
and grants you the free positions of the next frame (byte 40 of its beacon names the one
node that may use them), so a 200-character text usually arrives within about two frames
instead of five. While a grant is active, nobody else sends JOIN or directory packets in
those positions, so there are no collisions; several long texts at once take turns frame by
frame. In static mode each fragment waits for your own slot (one per frame). The receiver
puts the fragments back together, shows the whole text once, and acknowledges it once;
if a fragment is lost the sender resends the whole text.

Nodes on 0.14 and older don't send acknowledgements and show a resent text twice, so for
acknowledgements every node in the net should run 0.15 or later. Mixed nets still pass text.
For long texts every node should run 0.16: a 0.15 node shows only the first 42 characters,
0.14 and older show each fragment as its own line. Short texts are unchanged.

## Busy channels: survey and listen before talk

While hopping, every node measures each slot's channel three times (30, 75 and 120 ms into
the slot). Slots where it transmitted or heard its own net don't count; the rest show what
else is on the band: repeaters, other LoRa systems, other nets of ours. A packet from another
LoRa net marks its slot busy whatever its level. `scan` shows the result:

```
Channel survey: 18234 quiet slots measured on 127 channels, busy = above -90 dBm or another LoRa net heard
map 0         10        20        30  ...
    ......-....#.......+.........................
  ch      MHz   slots  busy%  other-net  avg dBm  peak dBm
  11  904.500     144   38.2          0    -84.1     -61.0
```

`scan all` lists every channel, `scan reset` starts over. Map: `.` under 1% busy, `-` under
5%, `+` under 20%, `#` 20% or more.

Listen before talk: about 1.5 ms into each slot it may send in, a node reads the channel
once more. If it is above `set lbt` (default -90 dBm), it stays quiet and keeps the packet
for its next slot (`scan` and `stats` count these). The manager's beacon, bench sync beacons,
voice and station ID are sent regardless, so the net's timing doesn't depend on a quiet band.
`set lbt off` disables it, `set survey off` stops the measuring.

### Adaptive hop set (0.19, managed nets)

The manager looks at its survey every minute and skips channels that were busy in at least
`set hopbusy` percent of quiet slots (default 20%, at least 30 slots measured). The skipped
set rides in every beacon (21 extra bytes) and takes effect a few frames later at an epoch
boundary, so all members switch together; `scan` and `status` show it. Skipped channels get
a fresh look after 30 minutes. The bench acquisition channel (`set ch`) is never skipped,
and 70 cm (10 frequencies) never adapts. `set hopadapt off` keeps all 127 channels.

How it stays inside Part 15.247:

- At most 31 channels are skipped, so at least 96 stay (the rule needs 50).
- Allowed channels keep their own slots. A skipped channel's slot goes to an allowed
  channel. Substitutes rotate so every allowed channel is used equally on average (within
  0.3% in the host test). Each channel gets at most one extra slot in any three epochs, and
  only where it doesn't already have 3 slots in a 20 s window. So no channel is used more
  than 3 times in 20 s: 3 x 126 ms = 378 ms, under the 400 ms dwell limit even with voice.
  `test/host/test_hopseq.cpp` checks this over a million slots.
- A slot with no safe substitute stays silent. So does every skipped slot in the first two
  epochs (about 36 s) after a change. That is about 0.02% of slots in steady state.

### Blocking known transmitters (0.23)

To keep the net off the frequency of a known transmitter (a repeater, a pager, a link),
block it by hand:

```
set block 927.5            the channel(s) a 125 kHz signal at 927.5 MHz would overlap
set block 903.0-903.6      every channel overlapping that range
set unblock 903.4          put one back
set block clear            none blocked
set                        lists the blocked frequencies
```

To load a list, put one frequency or range per line in a text file and send it to every
board (see Build and flash):

```
# blocks.txt: known transmitters near the bench
927.5            # pager
903.0-903.6      # repeater link
915.8
```

`.\send_all.bat -File blocks.txt` (start with a `set block clear` line to replace the old list).

Or with a PowerShell loop, one `send_all` run per line:

```
Get-Content blocks.txt | ForEach-Object { .\send_all.ps1 "set block $_" }
```

This needs a file of bare frequencies or ranges only (no comments, blank lines or other
commands). Use `send_all.ps1` here: `send_all.bat` waits for a key press after every line.
`-File` is quicker, since it opens each board once for the whole list.

Blocks are saved. The manager leaves them out of the hop set, first, then adds busy
channels from the survey up to the same limit of 31 in all (at least 96 channels stay, the
915 rule needs 50). If the count doesn't split into three equal lanes, one or two more
channels are left out with them. Blocks spread to the whole net in the beacon like the
busy-channel set and take effect a few frames later; a member's own `set block` only counts
if it becomes manager, so set the same blocks on the manager and its deputies. In static
mode (no manager) every node applies its own blocks: set the same on all of them. Blocks
work with `set hopadapt off` too. The bench acquisition channel (`set ch`) can't be blocked.

- **70cm:** blocking a frequency leaves out every logical channel on it; at most 2 of the 10
  frequencies can be blocked. See the 70cm example below.

#### 70cm (433 MHz) example: San Francisco Bay Area

The 10 hop channels are 433.1, 433.3 ... 434.9 MHz, each about 125 kHz wide. The NCPA
Northern California 70cm band plan
(https://ncpa.n0ary.org/assets/bandplan/overall_70_cm_band_plan.pdf) lists digital channels
at 433.05, 433.15 and 433.25 (100 kHz), 433.33 (60 kHz), 20 kHz channels from 433.37 to
433.59, and 434.85 and 434.95 (100 kHz). These overlap four of our channels:

| Hop channel | Overlaps |
|-------------|----------|
| 433.1 | 433.05, 433.15 |
| 433.3 | 433.25, 433.33 |
| 433.5 | 20 kHz channels 433.45-433.55 |
| 434.9 | 434.85, 434.95 |

433.7 MHz (the CW/RTTY ID frequency, also a hop channel) falls in a gap in that plan,
110 kHz above the 433.59 channel. Only 2 of the 10 frequencies can be blocked, so pick the
two that matter most locally. Run the net for a while and see which of the four `scan`
shows busy:

```
# blocks-bay70.txt: Bay Area 70cm, the two busiest of the four (check scan first)
set block clear
433.1
434.9
```

The other two stay in the hop set and get listen before talk: a node holds its packet when
the channel is busy. If that isn't enough, coordinate with NARCC (the Northern California
frequency coordinator) before regular use, or move the whole plan with `CH70_BASE_MHZ` in
`include/config.h` (all nodes must match). A plan with narrower or fewer channels would need
a firmware change. Band plans differ by region, so check your own coordinator's plan; the
listing above is what that PDF showed in December 2026 and may change.
- **Orthogonal mode:** a blocked frequency is converted to this net's hop-code channel, and
  its slots stay silent instead of moving to another channel, so a net never lands on
  another net's channel. Each net loses about 1 slot in 127 per blocked channel. Set the
  same blocks on every net of the group: each net then avoids the transmitter.

Since allowed channels keep their slots, a node that hasn't heard the set yet still meets
the net in most slots and picks the set up from the next beacon. **Every node in a net
should run 0.19 once a hop set is active.** Older nodes still hop over all 127 channels and
miss the slots that moved (up to a quarter of them).

## Adaptive TX power

The spreading factor stays SF7: at SF8 a 48-byte packet takes about 175 ms and doesn't fit
a 140 ms slot, and 250 kHz bandwidth would break the 50-channel rule of Part 15.247. So the
"adaptive data rate" part that fits is power. Every node tells the power it sends with
(in keepalives, position reports, test pings, acknowledgements and the manager's beacon).
From that and the signal it receives, each node estimates the path loss to every node of
its net and sends with just enough power for the farthest one to receive it at sensitivity
(-123 dBm at SF7) plus `set apcmargin` (default 15 dB). It never exceeds `set power`, goes
up at once when a far node shows up, and comes down 2 dB per 30 s. Nodes not heard for 10
minutes are forgotten; with nobody to measure it uses `set power`. On the amateur bands this
is also the "minimum power necessary" of 97.313. `status` shows the power in use and which
node sets it. CW/RTTY station ID always goes at `set power`.

Nodes older than 0.18 don't report their power, so they are left out of the estimate. In a
net that still has older nodes far away, use `set apc off` (or reflash them).

### Faster spreading factor for close nets (0.20)

`set sf 6` or `set sf 5` makes every packet shorter on air. The 140 ms slot plan stays the
same, so the gain is less airtime, less dwell and less battery, not more throughput:

| SF | 48-byte text | 70-byte voice | sensitivity | range vs SF7 |
|----|--------------|---------------|-------------|--------------|
| 7 (default) | 92 ms | 126 ms | -123 dBm | |
| 6 | 55 ms | 73 ms | about -120 dBm | about 70% |
| 5 | 31 ms | 42 ms | about -117 dBm | about 50% |

Every node of a net must use the same SF, since a node on another SF hears nothing. So
set it on each node, like the net call. SF6 and SF5 work on SX1262 boards only (Heltec V3,
T-Beam SX1262, XIAO Wio, E22). The SX1276 needs a fixed-length header mode for SF6, so
SX1276 boards stay on SF7 and can't join such a net. `status` shows the margin each SF
would have to the farthest node at full power:

```
Speed:     margin at full power to the farthest node: SF7 +18 dB (now) SF6 +15 dB SF5 +12 dB
```

Aim for at least 15 dB before switching. Adaptive power uses the sensitivity of the SF in use.

## Power save for balloon and tracker nodes (0.21)

`set powersave on` is for a node that mostly sends position reports and rarely talks:

- **Radio:** in slots where it has nothing to send, the radio goes to standby instead of
  listening (SX1262 about 0.6 mA instead of about 5 mA, SX1276 1.6 instead of about 11 mA).
  It still listens to the manager's beacon (position 0) and bench sync slots, so it stays
  in time and in the net. It also hears every slot of one frame in 8 (positions, the
  directory, power reports) and every slot for two frames after it sends a text, for the
  acknowledgements. A manager, or a node still joining, always listens. `status` shows the
  share of slots slept (about three quarters in a net of 8).
- **CPU:** 80 MHz instead of 240, and the main loop pauses 4 ms per pass so the idle task can
  run. The CPU change only applies with `set voice off`, since Codec2 needs the speed.
- **Display:** the OLED is switched off.

Position reports, adaptive power and the station ID work as usual. What it does not do yet
is sleep the ESP32 between slots (light sleep) or put the GPS into its own power-save mode.
Both need current measurements on the real board before they are safe to turn on. Texts
sent to a sleeping node still arrive if they are retried in a frame it listens to. For a
node you talk to often, leave power save off.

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

## Amateur bands (Part 97)

`set band 33cm` or `set band 70cm`, then `reboot`. All nodes in a net must use the same band.
`set band 915` returns to Part 15.

| Band | Rules | Channels |
|------|-------|----------|
| 915 (default) | FCC Part 15.247 frequency hopping, no licence | 127 × 200 kHz, 902.3-927.5 MHz |
| 33cm | Part 97 amateur, licence needed | same 127 channels |
| 70cm | Part 97 amateur, licence needed | 10 × 200 kHz, 433.1-434.9 MHz (logical channel k uses k mod 10) |

**Station ID.** Each node's `mycall` is its station ID. On a ham band the radio refuses to
transmit until `mycall` holds something that looks like a call sign (e.g. W6MRR, KD2ABC-7;
the default `N-XXXX` doesn't count).

By default (`set stationid both`) the node identifies in the clear on a **fixed, predictable
frequency**: `DE <mycall>` in CW at 20 wpm, then in RTTY (45 baud, 170 Hz shift, ITA2,
readable with fldigi or any RTTY decoder on an SDR). It does this every 9 minutes while it
keeps transmitting, and 20 s after its last transmission. A node in a net transmits keepalives
and beacons, so expect an ID about every 9 minutes per node.

| Setting | ID |
|---------|----|
| `set stationid both` (default) | CW, then RTTY |
| `set stationid cw` | CW only (about 4-6 s) |
| `set stationid fsk` | RTTY only (about 3 s) |
| `set stationid lora` | call sign in a LoRa ALIVE packet only (no fixed-frequency ID) |

The ID frequency is the fixed channel unless you set one: **914.9 MHz on 33cm and 433.7 MHz
on 70cm** by default (channel 63), or `set idfreq <MHz>` (inside the band; `set idfreq default`
to go back). `status` shows the ID mode, frequency and how many IDs went out. The ID takes
the node off the slot schedule for up to about 10 s. A net manager first flags it in its beacon
so its deputies wait instead of taking over. The ID is never sent on the 915 band (Part 15).

The call sign also rides in LoRa packets: 8 bytes of ASCII in ALIVE packets (header byte 0
type 7) and in bytes 8-15 of test packets (LoRa SF7, 125 kHz, CR 4/5, explicit header, CRC
on, sync word 0x12).

**Things the firmware doesn't check, so you should:**
- **Hardware:** 70cm needs the 433/470 MHz version of the board and a 70 cm antenna. A
  915 MHz board's RF filter and matching block most of a 433 MHz signal.
- **Power:** the SX1262 tops out around 22 dBm (160 mW), well under the 10 W PEP
  spread-spectrum limit (97.313(j)).
- **70cm sharing:** amateurs are secondary to federal radar in 420-450 MHz. Near some
  military radar sites (PAVE PAWS and others listed in 97.313(f)) power is capped at 50 W
  EIRP, and 420-430 MHz is closed north of Line A. The 433-435 MHz plan used here stays
  clear of the 432-433 weak-signal and 435-438 satellite segments, but check your local
  band plan and coordinator; some areas use 433-435 MHz for links or ATV.
- **Voice:** a talker holding PTT for more than 10 minutes would go 10 minutes without an
  ID; release PTT at least that often.
- **No encryption** is used, as Part 97 requires.

### Independent and orthogonal nets under Part 97

Part 97 doesn't say how separate nets coordinate their hopping, so both are allowed on
33cm and 70cm: independent nets (each net's hop sequence seeded from its own net call, the
firmware default) and orthogonal nets (nets sharing one seed, offset 12 channels apart so
they never share a channel). Orthogonal mode is set with `set group` and `set netnum` (0.22, below). The spread spectrum rules (47 CFR 97.305 for which bands
allow SS, 97.311 for the conditions) are what apply. As we read them:

- **Public documentation:** the technical characteristics, including how the hop sequence
  is generated, must be documented publicly. This README, `src/hopseq.h` and the design doc
  do that (SHA-256 of the net call, SipHash, a Fisher-Yates shuffle per 127-slot epoch, the
  adaptive skip mask sent in the beacon) once the repository or a copy of them is public.
- **Power:** at most 10 W PEP. These boards top out at 22 dBm (160 mW); adaptive power
  (`set apc on`, the default) keeps each node at the least power that reaches its net.
- **Station ID:** every station identifies with its own call sign (97.119): `set mycall`,
  plus the CW/RTTY ID on a fixed frequency every 9 minutes and at the end.
- **No encryption** (97.113): packets are plain and the format is documented.
- **No harmful interference:** SS stations must not cause it and must accept it.

Band cautions:

- **70cm:** the 10 channels at 433.1-434.9 MHz sit near satellite and weak-signal segments
  in some band plans. Check your local band plan or frequency coordinator, and move the plan
  (`CH70_BASE_MHZ` in `include/config.h`) if needed.
- **33cm:** amateurs are secondary to federal radiolocation and to ISM devices in 902-928
  MHz, and Part 15 users (including other nets of this firmware on `band 915`) share it.

Check the current rule text at ecfr.gov (47 CFR Part 97) before relying on this summary.

### Orthogonal nets: `set group` and `set netnum` (0.22)

Up to 10 nets in one area can hop from one shared group call and never land on the same
channel: net k uses the group's channel plus 12 x k (nets at least 12 channels apart).
On every node of each net:

```
set call <NETCALL>     still each net's own call: keeps the nets' packets apart
set group <GROUPCALL>  the same on every node of every net in the group
set netnum <0-9>       the same on every node of one net, different for each net
set group off          back to independent hopping from the net call
```

All nets of a group must share one time source (GPS, or one bench master heard by all),
otherwise their slots drift apart and the channel offset no longer protects them. Orthogonal
mode works on 915 and 33cm (127 channels). On 70cm (10 channels) the group is ignored. The
adaptive hop set is off in orthogonal mode, since a substitute channel could land on another
net's channel; listen before talk and the channel survey still work. `status` shows the group.

### How many nodes and nets

Part 97 sets no limit on the number of nodes or nets. The limits come from the firmware
and the band:

- **Per net:** up to 255 nodes. Each node gets one slot per frame, and a frame is N x 140 ms,
  so 100 nodes means a 14 s frame (each node can send every 14 s) and 255 nodes a 36 s frame.
- **Orthogonal nets (915 / 33cm):** up to 10 nets per area with no collisions between them,
  so about 1,000 nodes at 100 per net, or about 2,500 at the 255 maximum.
- **Independent nets:** no fixed limit. Two independent nets land on the same channel in
  about 1 slot in 127, so each extra net nearby adds a little loss. With 10 busy nets in
  range, a packet collides about 7% of the time (1 - (126/127)^9); with light traffic it is
  far less, since an empty slot can't collide.
- **70cm:** only 10 channels, so only a few nets per area, and no orthogonal mode.

## Terminal commands

`help` on a node prints a shorter version. Defaults in brackets. `set name` is an old alias for `set mycall`.

```
-- Looking --
help                 command list
status               firmware, net, power, band, radio, time, hopping, texts, voice
set                  all current settings
who                  nodes on the net: call sign, address, slot, role, last heard, distance
stats [reset]        per-node packet counts, loss, RSSI, time error; packets by type
gps                  GPS time, fix, satellites, PPS
pos                  my position and every position report heard
scan [all|reset]     channel survey: busy channels, other LoRa nets, hop set, blocks
pinscan              find which GPIO a signal (e.g. GPS TX) is wired to
reboot

-- Talking --
text                 text mode: up to 200 chars per line, @CALL for one node; exit leaves
test on|off          ping in every own slot (hop on) or every interval (hop off)
set retries <0-5>    resend an unacknowledged text up to n times [2]
set voice on|off     PTT sends Codec2 voice [on]
set codec <rate>     Codec2 3200, 2400, 1600 or 1200 [2400]

-- This node --
set mycall <CALL>    own call sign, 1-8 characters, unique on the net (needed on ham bands)
set id <0..N-1>      static mode only: node ID = slot, unique per node
set pos <lat> <lon> [alt]  fixed position for a node without GPS; set pos gps to undo
set posint <s>       position report at least every s seconds, 10-3600, 0 = off [120]
set posecho <how>    received reports print as line | csv | off [line]
set gps <rx> [tx] [pps]  GPS pins on the ESP32 (reboot to apply)
set powersave on|off tracker: radio sleeps in unneeded slots, CPU 80 MHz, OLED off [off]

-- Same on every node of a net --
set call <CALL>      net call sign: seeds the hops, keeps nets apart
set band <band>      915 (Part 15) | 33cm | 70cm (Part 97), reboot to apply [915]
set time <mode>      bench | benchmaster (one per bench) | gps | local (ham bands) [bench]
set netmode <mode>   managed | static [managed]
set n <2-256>        starting N if this node starts the net (static mode: N for all) [8]
set listen <s>       how long to listen for a manager before starting a net [20]
set hop on|off       TDMA + hopping, needs bench or gps time [on]
set sf 7|6|5         spreading factor; 6/5 SX1262 boards only, shorter range [7]
set group <CALL>|off orthogonal nets: shared group call seeds the hops [off]
set netnum <0-9>     orthogonal nets: this net's number in the group [0]

-- Channels (manager decides for a managed net) --
set block <MHz>[-<MHz>]    leave a known transmitter's channels out of the hop set
set unblock <MHz>[-<MHz>]  put them back; set block clear removes all
set hopadapt on|off  skip channels the survey finds busy [on]
set hopbusy <pct>    busy in this % of quiet slots counts as busy, 5-90 [20]
set lbt <dBm>|off    listen before talk: hold a packet if the channel is above this [-90]
set survey on|off    measure idle channels for scan [on]
set ch <0-126>       fixed channel (hop off, ham bands) and bench acquisition channel [63]

-- Power and ID --
set power <dBm>      maximum TX power: 2..17 (SX1276/78) or -9..22 (SX1262) [2]
set apc on|off       adaptive TX power, never above set power [on]
set apcmargin <dB>   adaptive power: margin above sensitivity, 5-40 [15]
set stationid <how>  ham bands: both (CW + RTTY) | cw | fsk | lora [both]
set idfreq <MHz>     CW/RTTY ID frequency, or default (the fixed channel)
set interval <ms>    test ping interval when hop is off

-- Audio (Heltec V3) --
audio                mic level, PTT state, audio test status
audio loop on|off|ptt  mic to speaker: always, off, or only while PTT is held
audio loop codec     while PTT is held: mic -> Codec2 -> speaker, no radio
audio micgain <dB>   mic gain -10..30 dB [12]; aim for speech peaks near -12 dBFS
audio gain <dB>      output level -40..30 dB [-12]
audio tone on|off    1 kHz test tone on the audio output
audio meter on|off   print the mic level twice a second
audio mic left|right I2S channel for the mic (L/R to GND = left)
```

Settings are saved to flash when changed. Numbers must be whole numbers in range
(`set ch 5x` is refused rather than read as 5). Changing `call`, `netmode`, `time`
or `hop` makes the node rejoin the net. `set mycall` on the manager renames it in place;
on a member it rejoins so the manager can check the name. `set n` and `set id` only
cause a rejoin in static mode.

## Bench test with the net manager (before GPS boards arrive)

1. Flash every board. Keep `set call` the same on all, one board `set time benchmaster`
   and the rest `set time bench`.
2. Give each board its own call sign: `set mycall KD2ABC`, `set mycall W6MRR-2`, ...
3. Reset all boards. Within about 25 s one of them prints "starting the net as manager",
   and the others print "Net: joining" and then "Net: member".
4. `who` on any board lists the net with names, addresses, slots, manager and deputies.
   `status` shows this node's role, address, N and slot position.
5. `text` on any board: messages show up as `[KD2ABC] hello` on the others.
6. `test on` everywhere, then `stats`: loss should be near 0.
7. Failover: unplug the manager. Within about 3 frames (3 s at N = 8), deputy 1 prints
   "taking over as manager" and traffic carries on. About 30 frames later the old
   manager's slot is freed. Plug it back in and it rejoins as a member.
8. Growth: with N = 4 (`set n 4` on the board that will start the net), a fourth
   member makes the manager grow N to 8.

The bench time master and the net manager don't have to be the same board.

**Bench sync slots:** in bench time mode the master sends its time beacon every
32nd slot (4.48 s) on that slot's hop channel, and once per 127-slot epoch (17.8 s)
in the slot whose hop channel is the fixed channel (`set ch`, default 63), where
unsynced nodes listen. So a new node syncs within about 18 s, and the beacons follow
the hop schedule like everything else (equal channel use, Part 15.247). The master
skips about 1 sync beacon in 8 to listen for a second master. Keep exactly one
`benchmaster`; bench nodes warn if they hear two. GPS mode has no sync slots and hops on
every slot.

**915 band: no fixed-channel transmit.** With `hop off` or `time local` a node only
listens on the 915 band, since a single channel isn't a hopping system under Part
15.247. Fixed-channel tests still work on 33cm and 70cm. New nodes start in `time bench`.

**Scope check (optional):** each board pulses a spare GPIO at every slot start
(high while retuning, at least 100 us). Heltec V3: GPIO19, LilyGO V2.1: GPIO12,
Heltec V2: GPIO13, T-Beam: GPIO25, XIAO: GPIO2, E22 DevKitC: GPIO25.
On two boards the pulses should line up within about 1 ms.

Keep power at 2 dBm and boards a metre or more apart so receivers don't saturate.

## GPS time

`set time gps` pairs each PPS edge with the NMEA time sentence that follows it,
giving UTC in microseconds. `gps` shows whether data, a fix and PPS pulses are
coming in. The design doc mentions UBX NAV-TIMEGPS; NMEA is used for now because
it works with the NEO-6M default config.

## Code layout

```
include/config.h   pins, radio parameters, channel plan
src/main.cpp       setup and main loop
src/settings.*     config saved in flash (NVS), net tag
src/timebase.*     network time: local, bench beacon, GPS PPS
src/gps.*          NMEA parsing, PPS interrupt, gps command
src/radio.*        radio task: TDMA slot scheduler, retune, TX queue, RX timestamps
src/hopseq.*       call-sign hop sequence (SHA-256 key, SipHash, Fisher-Yates)
src/packet.*       packet header encode/decode
src/app.*          text, test mode, beacons, per-node stats
src/terminal.*     serial terminal
src/display.*      OLED status screen
src/audio.*        INMP441 I2S mic, MAX98357A I2S out (or sigma-delta), PTT, audio tests
src/voice.*        Codec2 push-to-talk: encode, floor control, jitter buffer, decode
src/net.*          net manager: listen, join, slot map, N growth, call signs, failover
src/pmu.*          T-Beam power chip (AXP192/AXP2101): powers the radio and GPS
src/pos.*          position reports: when to send, encode/decode, pos command, distances
src/apc.*          adaptive TX power: path loss per node, power for the farthest one
src/msg.*          text acknowledgements, retries, duplicate filter, @CALL addressing, long texts
test/host/         host test for the hop sequence:
                   g++ -std=c++17 -I. -I../../src test_hopseq.cpp ../../src/hopseq.cpp -lcrypto
test/host/test_msg.cpp  text ACK/retry logic (build line at the top of the file)
test/host/test_apc.cpp  adaptive power logic
test/host/sim/     12-node simulation of the net manager (join, growth, duplicate
                   names, failover, two nets merging, long-text slot grants); see sim_main.cpp for the build
```

## Version history

**0.23.1:** `send_all.bat -File <file>` sends every line of a text file to every board (bare
frequencies become `set block`). README: quick start, contents, grouped command reference,
blocklist file example. No firmware behaviour change.

**0.23.0:** `set block <MHz>[-<MHz>]`, `set unblock`, `set block clear`: hand blocklist for known
transmitters. The manager leaves blocked channels out of the hop set before busy ones (31 in all
at most) and sends the set in the beacon; static nodes apply their own. Works on 70cm (2 of 10
frequencies) and in orthogonal mode (blocked slots stay silent). Nets using blocks need 0.23 on
every node.

**0.22.1:** README: node and net capacity (per net, orthogonal, independent, 70cm). No code change.

**0.22.0:** orthogonal nets from the terminal: `set group <CALL>|off` and `set netnum 0-9`.
Nets of one group hop from the group call, 12 channels apart, and never share a channel
(915 and 33cm; ignored on 70cm). Adaptive hop set is off in this mode. Default is off
(independent hopping), so 0.22 works with 0.21; all nodes of an orthogonal net need 0.22.

**0.21.3:** README: Part 97 notes for independent and orthogonal nets (spread spectrum
conditions, power, ID, encryption, band cautions). No firmware behaviour change.

**0.21.2:** `set power` accepts the SX1262's full range, -9 to +22 dBm (was 2 to 22), and
adaptive power can go that low too. SX1276/78 boards stay at 2 to 17 dBm (PA_BOOST output).

**0.21.1:** build envs `tbeam_433` and `tbeam_sx1262_433` for 433 MHz T-Beams (band locked
to 70cm, like `e22_400m_esp32`). No firmware behaviour change.

**0.21.0:** `set powersave on` for balloon and tracker nodes. The radio stands by in slots
that don't matter (it keeps beacons, sync, one full frame in 8, and the ACK window after a
text), the CPU runs at 80 MHz when voice is off, and the OLED is off. `status` shows the
share of slots slept. Works with 0.20 nodes.

**0.20.0:** `set sf 7|6|5`, a net-wide speed option for nets with strong links (SX1262 boards).
Shorter airtime in the same slot plan. `status` shows the margin each SF would have to the
farthest node. Default stays SF7, so 0.20 nodes work with 0.19; a net on SF6/SF5 needs every
node set the same.

**0.19.0:** adaptive hop set. The net manager skips channels its survey finds busy (up to 31,
with the count chosen so the rest split into 3 equal lanes) and sends the set in every
beacon (version, start slot, 16-byte mask). Skipped slots move to allowed channels without
breaking the 400 ms / 20 s dwell limit or equal use (see "Adaptive hop set"). `set hopadapt`,
`set hopbusy`. All nodes in a net should run 0.19 once a hop set is active.

**0.18.0:** adaptive TX power. Nodes report their TX power (ALIVE byte 8, POS byte 37, TEST
bytes 16-17, a trailing ACK byte, beacon byte 41); each node sends with just enough power for
its farthest node plus `set apcmargin` (default 15 dB), never above `set power`. SF stays 7
(slower SFs don't fit the 140 ms slot). `set apc off` restores fixed power. Works with 0.17,
but older nodes don't report power and are left out of the estimate.

**0.17.0:** idle-time channel survey and listen before talk. Every node measures each hop
channel in slots where its net is quiet and notes packets from other LoRa nets; `scan` shows
busy channels. Before sending in its own slot a node checks the channel and holds the packet
for its next slot if it is above `set lbt` (default -90 dBm). Hop pattern unchanged; works
with 0.16 nodes.

**0.16.0:** long texts, up to 200 characters, sent as up to 5 fragments (TEXT header flags =
index << 4 | count) with one sequence number and acknowledged once when complete. The manager
grants the sender the free positions of the next frames (new beacon byte 40), so a long text
takes about two frames, not five; JOIN and directory packets stay out of granted positions.
Short texts are sent exactly as before. Mixed nets work, but nodes older than 0.16 don't
reassemble long texts (0.15 shows the first fragment only); reflash all nodes to use them.

**0.15.0:** text acknowledgement and retry. Receivers answer each text with an ACK
(packet type 10, up to 13 per packet) in their own slot; the sender shows who heard it and
resends an unacknowledged text up to `set retries` times (default 2) with the same sequence
number, which receivers show only once. `@CALL text` is directed: only that node
acknowledges. Talks to 0.14 and 0.13 (they ignore ACKs and may show a resent text twice);
reflash every node to get acknowledgements from all of them.

**0.14.0:** position reports (packet type 9): GPS or fixed position, sent at least every
`set posint` seconds and sooner when moving, climbing or turning; `pos` command, distance in
`who`, `set posecho line|csv|off`, `set pos <lat> <lon> [alt]` for nodes without GPS. A report
also serves as keepalive and LoRa ID. Talks to 0.13.x (older nodes ignore the reports).

**0.13.0:** Part 97 station ID by CW (20 wpm) and RTTY (45 baud, 170 Hz shift) on a fixed,
settable frequency: `set stationid both|cw|fsk|lora` (default both) and `set idfreq <MHz>`
(default: the fixed channel, 914.9 MHz on 33cm, 433.7 MHz on 70cm). Sent every 9 minutes
while transmitting and 20 s after the last transmission, on the amateur bands only. Managers
announce the ID in their beacon so deputies don't take over while they're off the air. The
watchdog is 15 s and bench nodes keep sync for 25 s without a beacon, to ride out an ID.
Talks to 0.12.x.

**0.12.1:** follow-ups from a second (ChatGPT) review.
- Clock discipline: small sync errors (under 1 ms) are slewed in over 0.5 s instead of
  stepped, so network time never jumps; once locked, up to 2 readings in a row that are
  off by more than 1 ms are ignored as glitches before the clock steps. `status` shows the
  sync quality (acquiring, locked, holdover, lost, reference) and the number of steps.
  New host test `test/host/test_timebase.cpp`: 23 ppm crystal, PPS jitter, a 100 s PPS gap
  (126 us error at the end) and a glitch reading.
- Managed mode: a deputy that took over because it briefly lost the manager hands the net
  back and stays a member when it hears that manager again (no rejoin). Three new
  simulator scenarios: 20% packet loss, manager lost while N is growing, and a member
  returning after its slot was freed. All 10 scenarios pass over 60 random seeds.
- Voice: 3-minute time-out timer for a stuck PTT.
- Limits, for the record: up to 256 slots per frame (N), up to 254 node addresses, and the
  manager's directory holds 256 entries (it was 64 before 0.12.0).

**0.12.0:** fixes from Walter K6ATV's code review. All nodes must run 0.12.0 (bench sync moved).
- Managed mode: fixes the "several managers" bug. Managers whose beacons land in the same
  slot could never hear each other (the host simulator now models half duplex and
  reproduces it). A manager now skips about 1 beacon in 8 to listen, repeats its beacon in
  its own slot every 2nd frame, and a new net starts at a random S0 and position. Members
  stay with their manager unless the other one has a lower ID, and only take their own
  manager's directory. A full net grows N before it runs out of free slots (new nodes
  couldn't ask to join).
- Received beacons with N outside 2-256 are dropped (could overrun the slot map).
- Part 15.247: bench sync beacons follow the hop schedule; no fixed-channel transmit on
  915 (`hop off` or `time local` are receive only there); new nodes default to `time bench`.
- Part 97: station ID on its own timer (20 s after the last transmission, and every 9
  minutes during long text or voice), and `mycall` must look like a call sign.
- Timing: the clock learns the crystal's rate error, so GPS mode keeps slot timing through
  PPS gaps of up to 2 minutes (was 3 s); `status` shows it in ppm. A small backward time
  correction no longer repeats a slot. GPS time pairs PPS only with RMC sentences (no
  one-day jump at midnight UTC).
- Robustness: task watchdog (8 s) on the radio task and main loop; the hop key change is
  handed safely to the radio task; an overrunning TX is stopped before retuning; directory
  holds 256 entries.

**0.11.0:** more boards: Seeed XIAO ESP32-S3 + Wio-SX1262 (`xiao_s3_wio`) and an Ebyte E22-400M22S wired to an ESP32 DevKitC (`e22_400m_esp32`, 70cm Part 97 only). The LilyGO TTGO LoRa32 V2.1 was already supported (`lora32_v21`).

**0.10.0:** LilyGO T-Beam support: `tbeam` (SX1276, the usual 915 MHz T-Beam) and `tbeam_sx1262` builds, with the built-in GPS and PPS on their default pins. The firmware switches on the T-Beam's power chip (AXP192 on v1.0/1.1, AXP2101 on v1.2) so the radio and GPS get power. `upload_all` also finds boards with WCH CH9102/CH340 USB chips.

**0.9.0:** band setting with Part 97 amateur modes: `set band 915|33cm|70cm`, then `reboot`. 70cm hops over 10 channels, 433.1-434.9 MHz. On 33cm and 70cm the node refuses to transmit until `set mycall` holds your call sign, and it identifies by sending its call sign as plain ASCII (see Amateur bands below).

**0.8.0:** each node has its own call sign: `set mycall KD2ABC-7` (1-8 characters, replaces `set name`, which still works). Received lines, messages, voice, `stats`, `status` and the OLED show the sender's call sign. In static mode a node sends its call every 10 frames (and inside test packets) so the others learn it; in managed mode it goes through JOIN and the directory as names did. The net call (`set call`) still seeds the hop sequence and must match on all nodes. Packets still carry the 1-byte ID, so 0.8.0 talks to 0.7.x (older nodes show as `id N`).

**0.7.3:** two bench masters can now find each other: a master skips about 1 beacon in 8 (never two in a row) to listen, so the 0.7.2 lower-ID rule can kick in; bench nodes warn when they hear beacons from two different masters.

**0.7.2:** only one bench master: a bench master that hears another master with a lower ID switches itself to `time bench` (saved) and prints a notice; the lower ID keeps going and prints a warning. The `status` airtime label now shows the real largest packet (70 bytes).

**0.7.1:** slot timing pulse on GPIO19: the radio releases the S3's native USB pads (GPIO19/20) at startup, not only when audio starts, and the pulse is at least 100 us wide.

**0.7.0:** slot time T is now 140 ms (was 120) and voice packets can carry 64 bytes (70-byte packets, 126 ms on air), so Codec2 3200 works over the air: 8 frames (160 ms of audio) per 140 ms slot. Text messages are still 42 characters. **All nodes must run 0.7.0**, because older firmware uses 120 ms slots and won't line up.

**0.6.4:** `set codec 3200` for the `audio loop codec` test only (too fast for a slot; PTT on air refuses it).

**0.6.3:** voice quality checks: `audio micgain <dB>` (default +12 dB, saved) and `audio loop codec`, which runs the mic through Codec2 encode and decode locally with no radio while PTT is held.

**0.6.2:** PTT on GPIO20: release the S3 native-USB pad so the button press reaches the GPIO input.

**0.6.1:** audio task stack raised to 64 KB (Codec2 overflowed 24 KB); `audio` shows unused stack.

**0.6.0: Codec2 push-to-talk voice.** Hold PTT and talk; every node in the net plays
it. See "Voice" below. Host-tested with the real Codec2 library, not yet on hardware.

**0.5.1:** `audio gain` goes down to -40 dB, applies to the test tone too, and is saved (default -12 dB).

**0.5.0:** MAX98357A I2S amp output. The amp shares the mic's BCLK (GPIO4) and LRC (GPIO5); DIN on GPIO6. New `audio gain`. `audio mic left|right` no longer restarts the driver.

**0.4.8:** `stats` adds a per-type tx/rx count (text, test, time beacon, net beacon, join, dir, alive) to debug the net manager on the bench.

**0.4.7:** new `pinscan` command: watches the free GPIOs for 3 s and names the one the GPS TX is on. Many pinout cards online show the Heltec V2 (ESP32) labels, which don't match the V3.

**0.4.6:** Heltec V3 GPS input moved to GPIO1; GPS RX is left unwired. Slot debug moved to GPIO19.

**0.4.5:** the `gps` command names the GPS pins actually in use (it still said GPIO34/39 from the LilyGO board).

**0.4.4:** all external pins moved onto the GPIOs Heltec recommends for the V3 (1, 2, 4, 5, 6, 7, 19, 20, 47, 48). Audio out GPIO26 -> GPIO6, PTT GPIO33 -> GPIO20, mic WS back to GPIO5, slot debug -> GPIO1. GPIO26 and 33-38 are flash/SubSPI lines and are now refused by `set gps`.

**0.4.3:** `set gps` refuses GPIO43/44 (USB serial, the terminal) and the boot strapping pins; saved GPS pins on those revert to the defaults at boot. Slot debug output moved from GPIO6 to GPIO38 so GPIO5/6/7 are free for the GPS.

**0.4.2:** startup prints a boot trace (`boot: settings`, `boot: gps`, ...) so a hang shows where it stopped. Hold PRG through reset for safe mode, which skips GPS and audio setup.

**0.4.1:** mic WS moved from GPIO5 to GPIO34 so GPIO5 is free for the GPS, and GPS pins can be set with `set gps`.

**0.4.0:** guard time G = 5 ms, default net call **SF-HAB**, and an audio front end on
Heltec V3 (INMP441 mic, audio out on GPIO26, PTT on GPIO33). Audio is local only for
now: loopback, test tone and level meter to check the hardware. Codec2 voice over the
radio is the next step. A board that already has a call saved keeps it until you type
`set call SF-HAB`.

**Step 3 (0.3.0): net manager.** Steps 1 and 2 ran on a 3-node Heltec V3.2 bench (step 2: 0% loss with hopping, timing within 0.5 ms).
