# thermostat-esp32

An open-source DIY smart thermostat designed to replace conventional wired ON/OFF thermostats, fully compatible with Home Assistant and built with an ESP32.

The case is 3D printed and the project can be assembled for less than $20.


> [!WARNING]
> This is a hobby project. I decline any responsibility for potential damages to your boiler, electrical installation and/or injuries that could result from this project. Use at your own risk.

## Features

- 4 modes: off, schedule, manual, away.
- Week schedule.
- Settings and schedule kept after a reboot.
- Web UI.
- Hysteresis.
- Easy setup via QR code.
- REST API.

### Upcoming

- [ ] Relay control.
- [ ] Home Assistant integration via MQTT.
- [ ] Add status message (e.g. "override until --:--") on display.
- [ ] History (export, view).
- [ ] Text configuration (import and export).
- [ ] Improve documentation: screenshots, better instructions.
- [ ] Add 3d files to print case.

## Use

### Setup

On first boot, the thermostat opens a Wi-Fi AP named `Thermostat` (password: `setup123`) and shows a QR code to join it.

1. Scan the QR code, or join the `Thermostat` network.
2. Open http://192.168.4.1 and enter your Wi-Fi name and password.
3. The thermostat restarts and joins your network.

### Controls

- **+ / -**: control target temperature. In schedule mode: overrides until next slot begins.
- **OK**: open the mode menu.

### Web

The web UI is accessible at `http://<device>.local` on your local network.

Default: `http://thermostat.local`.

## Firmware

**Requirements**: [PlatformIO](https://platformio.org).

```sh
# build
pio run -d firmware

# upload to esp32 (firmware and web ui)
pio run -d firmware -t upload
pio run -d firmware -t uploadfs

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

| Contact | Description    |
|---------|----------------|
| NO      | Normally open  |
| COM     | Common         |
| NC      | Normally closed |
