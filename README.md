# WiFi Stats

A WiFi monitoring device for ESP8266 (NodeMCU v2) with an OLED display. Shows real-time RSSI graph, connection stats, ping latency, and network info.

## Features

- **RSSI graph** – Live signal strength history (80 samples, 2s interval)
- **Ping test** – Internet connectivity check every 10 seconds
- **Multiple display modes** – Switch with rotary encoder or button
- **WiFiManager** – No hardcoded credentials; configure via captive portal on each boot
- **Servo gauge** – 180° analog servo shows signal strength (RSSI); smooth movement with subtle wobble

## Hardware

| Component | Connection |
|-----------|------------|
| **OLED SH1106** (128×64, I2C) | SDA → D2 (GPIO4), SCL → D1 (GPIO5), Addr 0x3C |
| **Rotary encoder** | CLK → D5 (GPIO14), DT → D6 (GPIO12), SW → D7 (GPIO13) |
| **180° 9g servo** (analog) | Signal → D8 (GPIO15), **VCC & GND from external battery** (do not power from NodeMCU!) |

## Display Modes

| Mode | Content |
|------|---------|
| 0 | SSID, RSSI, Uptime, Ping |
| 1 | IP address, Gateway |
| 2 | Uptime, Ping, RSSI |

**Encoder:** Rotate to switch modes  
**Button:** Short press = next mode, Long press (2s) = disconnect & reconfigure WiFi

## Setup

1. Power on the device
2. Connect to **Server State** WiFi AP
3. Open **192.168.4.1** in browser
4. Enter your WiFi SSID and password

Credentials are reset on every boot – you must configure WiFi each time you power on.

## Build & Upload

```bash
pio run
pio run -t upload
```

## Dependencies

- [Adafruit SH110X](https://github.com/adafruit/Adafruit_SH110X)
- [Adafruit GFX Library](https://github.com/adafruit/Adafruit-GFX-Library)
- [WiFiManager](https://github.com/tzapu/WiFiManager)

## License

MIT
