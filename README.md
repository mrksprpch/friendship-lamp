# Friendship Lamp

Two identical lamps, wherever they are. Touch your lamp and **both** lamps light
up in your colour. No own server needed: the lamps talk through a free MQTT
broker in the cloud, encrypted with TLS.

- ESP8266 (NodeMCU or Wemos/LOLIN D1 mini)
- WS2812B LED strip
- MPR121 capacitive touch sensor with a copper plate or wire as touch surface
- EMQX Cloud Serverless as MQTT broker (free tier)

## Features

- Send the current colour with a tap, or pick any colour by holding.
- Delivery feedback: a short flash when the other lamp received your colour,
  two red flashes when it did not.
- Shows when the other lamp comes online or goes offline.
- Smooth colour transitions, automatic current limiting, night dimming.
- Wi-Fi setup from a phone through a captive portal, so the second lamp can be
  set up at your friend's home.

## Usage

| Gesture | Effect |
|---|---|
| **Tap** | Send the colour your lamp is showing to the other lamp. If your lamp is off, it first lights up again in the colour it showed before. |
| **Hold** | Colours cycle, starting at the current one. **Release** to send the colour; both lamps show it. |
| **Double tap** | Switch both lamps off. |
| **Triple tap** | Switch your own lamp on in your own colour, or off if it already shows it. Local only. |
| **Triple tap, hold on the third** | Pick a new own colour and store it. Local only. |
| **Power up, wait for the white pulse, then hold** | Erase the Wi-Fi credentials and start the setup hotspot. |

| Light signal | Meaning |
|---|---|
| Rainbow spiral (5 s) | The other lamp came online. |
| Good bye: the current colour breathes twice, collapses into the middle and glows out (7 s) | The other lamp went offline. |
| One short flash in the sent colour | The other lamp received your colour. |
| Two red flashes | The other lamp did **not** receive it (offline, or no answer within 5 s). |
| Pulsing purple | Setup hotspot active. |
| Pulsing orange | No Wi-Fi or broker not reachable. |
| Pulsing red | Broker rejected the credentials or the certificate. |

A received colour always replaces the current one; the last one wins. After
power-up the lamp shows your own colour. Between 22:00 and 07:00 everything is
dimmed to 35 % (configurable). Messages sent while a lamp is offline are not
delivered later. The broker notices a lamp that lost power after about 8 s
(1.5 times `MQTT_KEEPALIVE_S`).

## Parts (per lamp)

| Part | Notes |
|---|---|
| NodeMCU (ESP-12E/F) or Wemos/LOLIN D1 mini | same firmware for both |
| WS2812B strip, 5 V, 60 LEDs/m | 30 LEDs by default, see `LED_COUNT` |
| MPR121 breakout board | I²C, 3.3 V |
| Copper plate, copper tape or a bare wire | touch surface |
| 330 Ω resistor | in the LED data line |
| 1000 µF / ≥ 10 V electrolytic capacitor | across 5 V/GND at the start of the strip |
| 5 V power supply, 1.5–2 A | or the NodeMCU's USB socket for small setups |

The original build uses an IKEA GRÖNÖ glass lamp as housing, with the LED strip
glued to a small aluminium or cardboard core inside. A sheet of baking paper
inside the glass makes the light more even.

## Wiring

```
5 V supply ──┬──────────────┬─────────────── WS2812B 5V
             │         [1000 µF]
GND ─────────┼──────┬───────┴─────────────── WS2812B GND
             │      │                330 Ω
      NodeMCU VIN  NodeMCU GND  D2 ──[███]── WS2812B DIN

MPR121:  3.3V → 3V3   GND → GND   SDA → D6   SCL → D5   ADD → GND   IRQ not connected
         electrode 0 → touch plate
```

- **Power:** a WS2812B draws up to 20 mA per colour channel. The firmware
  limits the total current to `MAX_MILLIAMPS` by dimming. If the LEDs are
  powered through the NodeMCU's USB socket and VIN pin instead of directly
  from the supply, keep `MAX_MILLIAMPS` at 400: the board's protection diode
  and traces allow no more.
- **Common ground:** NodeMCU, strip and supply must share GND.
- **3.3 V data signal:** usually works with a short data line. If the LEDs
  flicker, add a 74AHCT125 level shifter, or power the strip through a 1N4001
  diode (about 4.3 V), which makes 3.3 V a valid "high".
- **Pins:** D2, D5 and D6 do not interfere with booting.
- **Mounting direction:** if the first LED (data input) sits at the top of the
  lamp, set `LED_STRIP_REVERSED 1` in `config.h` so that animations run the
  right way.
- **Touch plate:** large plates work; the firmware calibrates the MPR121 at
  power-up. Do not touch the plate while plugging the lamp in.

## MQTT broker: EMQX Cloud Serverless

1. Sign up at <https://www.emqx.com/en/cloud> and open the console.
2. Create a **Serverless** deployment in a region near you. Keep the spending
   limit at 0, so it stays free. The free tier is far more than two lamps need.
3. Copy the **Address** from the deployment's **Overview** page. MQTT over TLS
   uses port 8883.
4. Under **Access Control → Authentication**, add a user with a long password.

A deployment without any connection for 30 days is stopped automatically; it
can be restarted in the console.

## Building and flashing

### 1. Credentials

Copy `friendship-lamp/secrets.example.h` to `friendship-lamp/secrets.h` and
fill in the broker address, user, password and a name for your lamp pair.
`secrets.h` is ignored by Git. Other settings (LED count, current limit, touch
thresholds, night mode) are in `friendship-lamp/config.h`.

Both lamps get exactly the same firmware. They tell each other apart by their
chip ID.

### 2a. arduino-cli (dependencies installed automatically)

The sketch contains build profiles in `sketch.yaml`. On the first build,
arduino-cli installs the ESP8266 platform and all libraries in the pinned
versions:

```sh
arduino-cli compile --profile nodemcuv2 friendship-lamp
arduino-cli upload  --profile nodemcuv2 -p COM3 friendship-lamp
```

Use `--profile d1_mini` for a Wemos/LOLIN D1 mini.

### 2b. PlatformIO (dependencies installed automatically)

```sh
pio run -e nodemcuv2 -t upload
pio device monitor
```

### 2c. Arduino IDE

The Arduino IDE does not install libraries by itself:

1. Add `https://arduino.esp8266.com/stable/package_esp8266com_index.json` under
   *File → Preferences → Additional boards manager URLs*.
2. Install **esp8266** 3.1.x in the boards manager.
3. Install these libraries in the library manager: **WiFiManager** (tzapu),
   **PubSubClient** (Nick O'Leary), **Adafruit NeoPixel**, **Adafruit MPR121**
   (accept **Adafruit BusIO** when asked).
4. Open `friendship-lamp/friendship-lamp.ino`, select **NodeMCU 1.0 (ESP-12E
   Module)** or **LOLIN(WEMOS) D1 R2 & mini** and upload.

### 3. Wi-Fi setup

1. Power up the lamp. Pulsing purple means the setup hotspot is active (this
   happens automatically while no Wi-Fi is stored).
2. Connect a phone to **FriendshipLamp-xxxx**. The setup page opens
   automatically, otherwise go to `http://192.168.4.1`.
3. Choose **Configure WiFi**, select the network, enter the password and save.
   The lamp restarts and connects.

The ESP8266 supports 2.4 GHz Wi-Fi only.

## API documentation

All functions are documented in Doxygen style. To generate HTML documentation
in `docs/html/`, run `doxygen` in the repository root.

## Troubleshooting

Open the serial monitor at **115200 baud**. Every line shows the uptime, the
level (ERR, WRN, INF, DBG) and the module:

```
[     4.210] INF wifi    connected to "MyWiFi", IP 192.168.1.23, signal -61 dBm
[     4.874] INF clock   time synchronised: 2026-12-18 19:51:07
[     6.102] INF mqtt    connected as flamp-1ac8e3, group "alice-and-bob"
[    20.517] INF gesture 1 tap(s)
[    20.518] INF mqtt    sent 1ac8e3,11204,8148
[    20.690] INF mqtt    delivered (acknowledged by 164fd3 after 172 ms)
```

Set `LOG_LEVEL` in `config.h` to `LOG_LEVEL_DEBUG` for more detail (touch
durations, calibration, raw MQTT messages).

- `state=4` or `state=5`: wrong user or password (lamp pulses red).
- `state=-2 tls=0`: broker not reachable. The following lines show whether DNS,
  the port or the TLS handshake fails. Check `MQTT_HOST` (lamp pulses orange).
- `tls=` between 33 and 63: certificate problem (lamp pulses red).
- `MPR121 not found` or `MPR121 does not answer`: check the I²C wiring and that
  ADD is connected to GND. The lamp tries again every 2 seconds.
- `MPR121 has stopped`: the touch sensor was reset, e.g. by a static discharge
  into the plate. The lamp restarts it with its previous calibration.
- Touch too sensitive or not sensitive enough: set `TOUCH_DEBUG 1` in
  `config.h` to print the sensor readings, then adjust `TOUCH_THRESHOLD`,
  `RELEASE_THRESHOLD` and `RELEASE_PERCENT`.

## Project layout

```
friendship-lamp/          Arduino sketch
  friendship-lamp.ino     setup/loop, lamp state and gestures
  config.h                settings
  secrets.example.h       template for secrets.h (credentials)
  ca_certs.h              trusted root certificates for TLS
  clock.*                 NTP time, night mode
  display.*               base light, effects, status signals
  gestures.*              taps and holds from touch input
  logger.*                serial log output
  leds.*                  LED frame buffer, current limit, dimming
  mqtt_link.*             MQTT protocol between the lamps
  touch.*                 MPR121 driver and calibration
  wifi_setup.*            Wi-Fi and setup hotspot
  sketch.yaml             arduino-cli build profiles
platformio.ini            PlatformIO configuration
Doxyfile                  Doxygen configuration
```

## License

Copyright 2026 Markus Propach

Licensed under the [Apache License 2.0](LICENSE).
