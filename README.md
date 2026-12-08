# 🌬️ Air Pulse

**Air Pulse** is an IoT (Internet of Things) system that monitors indoor air quality in real time over the local network. It runs entirely on the local network, without any cloud server or internet connection (internet access is only needed once, to install the packages).

> ⚠️ **Warning:** This is a demo project. The sensors are not calibrated, and the system has not been tested with real natural gas or in any other hazardous gas environment. Do not rely on it for safety; it is not a substitute for a certified gas detector.

---

## ⚙️ How It Works

The system works in four stages, with the hardware and software layers talking to each other:

1. **Data collection:** The ESP32 microcontroller takes readings from the gas, temperature and humidity sensors every minute, filters them, and calculates the deviation from the clean-air reference captured at start-up.
2. **Data transfer (MQTT):** The readings are converted to JSON and published through a **Mosquitto MQTT broker** on the local network.
3. **Storage and processing:** A **Node.js** server listens to the incoming MQTT messages and stores them in a **SQLite** database so that past data can be analysed.
4. **Live visualisation:** The server pushes every new reading to the web dashboard through **Socket.IO**. Users watch the charts update live without refreshing the page.

```mermaid
flowchart LR
  A["ESP32 + MQ-3 / MQ-4 / MQ-135 + BME680"] -- MQTT --> B["Mosquitto broker"]
  B --> C["Node.js server"]
  C --> D[("SQLite")]
  C -- Socket.IO --> E["Web dashboard"]
```

---

## ✨ Features

- **Live web dashboard:** Current sensor values, history charts and a time range filter (1 hour, 24 hours, 7 days, all).
- **Multiple gas and environment indicators:** Household chemicals / alcohol, natural gas / methane and general air quality, plus temperature, humidity and BME680 gas resistance.
- **Deviation from baseline:** The current change is shown as a percentage (%) relative to the clean-air baseline measured when the device starts.
- **Device status tracking:** The online / offline state of the device is monitored in real time through MQTT retained messages and the Last Will mechanism.
- **Automatic fan control:** The fan connected to the ESP32 switches on automatically when air quality or temperature exceeds a set threshold.
- **Data export:** Stored readings can be downloaded as CSV or JSON with one click.
- **Secure, offline use:** A login-protected interface and locally served libraries let the dashboard work fully without internet access.

---

## 📂 Repository Structure

| Folder | Contents |
|---|---|
| `firmware/` | ESP32 (Arduino) source code and the `secrets.example.h` template |
| `mqtt/` | Mosquitto configuration file and setup notes |
| `server/` | Node.js server (Express, Socket.IO, SQLite) and the web dashboard under `views/` |

---

## 🔌 Hardware

Main components used in the system:

- **Microcontroller:** ESP32 development board
- **Gas sensors (analog):** MQ-3, MQ-4 and MQ-135
- **Environment sensor (I2C):** BME680 (temperature, humidity, gas resistance)
- **Actuator (optional):** Ventilation fan connected to a digital pin

Pins used in the code: GPIO 34 for MQ-3, GPIO 35 for MQ-4, GPIO 32 for MQ-135 and GPIO 23 for the fan. The BME680 uses the default I2C pins.

---

## 🚀 Getting Started

### 1. MQTT broker

Install Mosquitto and start it with the configuration in the `mqtt/` folder:

```bash
mosquitto -c mqtt/mosquitto.conf -v
```

Allow TCP port 1883 in your firewall so the ESP32 can reach the broker. See [`mqtt/README.md`](mqtt/README.md) for details.

### 2. Server (Node.js 20.6+)

```bash
cd server
npm install
```

Copy `.env.example` to `.env` and fill it in:

| Variable | Description |
|---|---|
| `SESSION_SECRET` | Long random string used to sign session cookies |
| `WEB_USER`, `WEB_PASS` | Dashboard login credentials |
| `MQTT_URL` | Broker address, for example `mqtt://localhost:1883` |
| `MQTT_USER`, `MQTT_PASS` | Broker credentials (leave empty if not used) |
| `PORT` | Web server port (default 3000) |

The server will not start if `SESSION_SECRET`, `WEB_USER` or `WEB_PASS` is missing. Then start it:

```bash
npm start
```

Open `http://localhost:3000` in your browser and log in.

### 3. Firmware

Install the ESP32 board package in the Arduino IDE, along with these libraries: **ArduinoJson** (v6), **PubSubClient**, **Adafruit BME680** and **Adafruit Unified Sensor**.

Copy `firmware/secrets.example.h` to `firmware/secrets.h`. Enter your 2.4 GHz Wi-Fi credentials and, for `MQTT_SERVER`, the **local IP address** of the computer running the broker. The ESP32 is a separate device, so `localhost` does not work there.

Upload the code and check the Serial Monitor (115200 baud) for the `BAĞLANDI!` message.

---

## 📡 MQTT Topics

| Topic | Payload | Notes |
|---|---|---|
| `air-pulse/sensor/data` | JSON | Published every 60 seconds |
| `air-pulse/sensor/status` | `online` / `offline` | Retained. `offline` is sent by the broker through the Last Will mechanism |

Example data message:

```json
{
  "device_id": "air-pulse-01",
  "oturum_id": 4,
  "saniye_t": 351,
  "gonderim_sayaci": 6,
  "mq3": 1053, "mq4": 2193, "mq135": 1856,
  "mq3_filtered": 1056, "mq4_filtered": 2163, "mq135_filtered": 1853,
  "mq3_delta": -0.052, "mq4_delta": -0.050, "mq135_delta": -0.017, "gas_delta": 0.21,
  "temperature": 24.5, "humidity": 48.2, "gas_resistance": 120.5,
  "fan": false
}
```

`*_filtered` values are a moving average of the last 10 readings. `*_delta` values are ratios against the baseline measured at start-up (`0.10` means 10 % above the baseline); the dashboard shows them as percentages. `oturum_id` is a session counter that increases every time the device restarts.

---

## 🧪 Sensors

| Sensor | What it responds to | Label on the dashboard |
|---|---|---|
| MQ-3 | Alcohol vapour: cologne, disinfectant, glass cleaner, perfume | Chemicals / alcohol |
| MQ-4 | Methane and natural gas | Natural gas |
| MQ-135 | General air pollution: smoke, cooking fumes, VOCs, ammonia, stale air | Air quality |
| BME680 | Temperature, humidity and gas resistance (lower resistance = more gas or odour) | Temperature, humidity, gas resistance |

### ⚠️ Limitations

- MQ-series sensors are not selective and are not calibrated here. Treat the values as indicators, not exact measurements. The MQ-135 does not give a real CO₂ reading.
- The natural gas channel is an early warning indicator and is **not a substitute for a certified gas detector**.
- The sensors need a warm-up period after power-on. Start the device in clean air, because the baseline is captured at start-up.

---

## 🔒 Security Notes

- The `allow_anonymous true` setting in the Mosquitto configuration is meant for a trusted local network only. Enable authentication before exposing the broker to any other network.
- Never commit `server/.env` or `firmware/secrets.h`. Both should be listed in `.gitignore`.
- The dashboard uses plain HTTP. Put it behind a reverse proxy with HTTPS before making it reachable from the internet.

---

## 📄 License

Released under the [MIT License](LICENSE).
