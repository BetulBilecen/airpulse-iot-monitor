# MQTT Broker (Mosquitto)

The ESP32 node publishes sensor readings to a Mosquitto broker, and the web server subscribes to them.

## Topics

| Topic | Payload | Notes |
|---|---|---|
| `air-pulse/sensor/data` | JSON | Sent every 60 s |
| `air-pulse/sensor/status` | `online` / `offline` | Retained, uses MQTT Last Will |

## Running the broker

1. Copy `mosquitto.conf` to a folder of your choice.
2. Start Mosquitto with the config file:

   ```
   mosquitto.exe -c mosquitto.conf -v
   ```

3. Allow port 1883 in your firewall (Windows, run as administrator):

   ```
   netsh advfirewall firewall add rule name="Mosquitto" dir=in action=allow protocol=TCP localport=1883
   ```

4. Set `MQTT_SERVER` in `firmware/secrets.h` to your computer's local IP address (`ipconfig`).

## Notes

- Without a `listener` line, Mosquitto 2.x only accepts connections from the same machine.
- `allow_anonymous true` is for local development only. Enable authentication before exposing the broker to a network you do not control.