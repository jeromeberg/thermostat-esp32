# thermostat-esp32

An open-source DIY smart thermostat built on an ESP32, with a web UI and Home Assistant integration.

The case is 3D printed and the project can be assembled for less than $25.

> [!WARNING]
> This is a hobby project. I decline any responsibility for potential damages to your boiler, electrical installation and/or injuries that could result from this project. Use at your own risk.

<table>
<tr>
<td><img src="./docs/assets/schedule.png" alt="Web UI" width="300px" /></td>
<td><img src="./docs/assets/ha.png" alt="Home Assistant" width="300px" /></td>
</tr>
</table>

## Features

- 4 modes: off, schedule (auto), manual (heat), away.
- Week schedule (2 presets, max 6 slots per day).
- Home Assistant integration via MQTT.
- Web UI.
- Settings and schedule kept after a reboot.
- Configurable: hysteresis, sensor offset...
- Easy setup via QR code (Wi-Fi AP).
- REST API.

## Use

### Setup

On first boot, the thermostat opens a Wi-Fi AP named `Thermostat` (password: `setup123`) and shows a QR code to join it.

1. Scan the QR code, or join the `Thermostat` network.
2. Open http://192.168.4.1 and enter your Wi-Fi name and password.
3. The thermostat restarts and joins your network.

### Controls

- **+ / -**: control target temperature. In schedule mode: overrides until next slot begins.
- **OK**: open the mode menu. Use +/- to select mode, OK to confirm.

### Web

The web UI is accessible at `http://<device>.local` on your local network.

Default: `http://thermostat.local`.

### Home Assistant

**Requirements**: Home Assistant, MQTT broker (e.g. Mosquitto).

Set up the broker in **Settings** > **Home Assistant (MQTT)** on the web UI.

It appears in Home Assistant as a climate entitity.

## Firmware

**Requirements**: [PlatformIO](https://platformio.org).

```sh
# build
pio run -d firmware

# upload to esp32
pio run -d firmware -t upload && pio run -d firmware -t uploadfs

# run tests
pio test -d firmware -e native
```

<details>
<summary>Build the web UI (optional)</summary>

### Web UI

The web UI is already built and distributed in `web/dist`.

**Requirements**: [Node.js](https://nodejs.org).

```sh
cd web
npm install

# dev server with a mock API, no esp32 needed
npm run dev

# build, then upload it to the esp32
npm run build
pio run -d ../firmware -t uploadfs
```
</details>

## Hardware

### Components

- ESP32
- 128x64 OLED display (SSD1306)
- DHT22 temperature sensor
- 3 buttons
- 3.3 V relay module

### Wiring

| Component   | GPIO |
|-------------|------|
| OLED SDA    | 21   |
| OLED SCL    | 22   |
| DHT22 DATA  | 27   |
| Button "OK" | 26   |
| Button "-"  | 25   |
| Button "+"  | 32   |
| Relay IN    | 33   |    

### Boiler

This thermostat is designed to replace conventional wired ON/OFF thermostats that use a dry contact (potential-free relay).

> [!CAUTION]
> Turn off your main power before doing any electrical work.

Connect the two wires of your old thermostat to the relay's **NO** and **COM** terminals. Polarity doesn't matter.

| Contact | Description     | Connection     |
|---------|-----------------|----------------|
| NO      | Normally open   | Boiler wire    |
| COM     | Common          | Boiler wire    |
| NC      | Normally closed | Not connected  |

When heating is needed, the relay closes NO and COM and the boiler starts. If the ESP32 is off or rebooting, the relay stays open and the boiler stays off.
