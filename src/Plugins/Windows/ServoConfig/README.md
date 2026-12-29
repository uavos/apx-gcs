---
page: plugins
---

# Servo Configurator

A tool to configure some specific servo drives.

## FrSky FBUS

The `FrSky FBUS` page finds, configures and tests FrSky Xact servos connected to the FBUS line of a node serial port.

The plugin is the bus master: it sends frames to the port and decodes servo replies, the node passes the data through.

### Node setup

- The serial port: `LAN` mode, 460800 baud, TX inversion and half-duplex enabled. The port ID is entered in the `Port` field.
- The FBUS protocol of the node must be switched off while the page is used, otherwise both will transmit to the same line.

### Usage

- **Find Servos** scans all physical IDs (takes 5 seconds). Servos are listed with their telemetry: current, voltage, temperature and status.
- **Read** gets settings of the selected servo.
- **Write** sends changed settings to the servo, saves them and reads the values back. When the physical ID is changed, the servo is addressed by the new ID afterwards.
- **Test** moves servos. All channels are sent while the bus is running: the selected channel (or all channels) follows the slider, other channels are in the middle position.
- **Start/Stop** switches sending of frames. The bus is started by any of the commands and stopped when another page is opened, the window is closed or another unit is selected.

| Setting | Values |
| ------- | ------ |
| Physical ID | 0..26, address of the servo on the bus |
| Application ID | 0..15, telemetry sensor ID is 6800 (hex) plus this value |
| Telemetry interval | 10..60000 ms |
| Range | 120°, 90°, 180° |
| Direction | clockwise, counterclockwise |
| Pulse | 1500 us, 760 us |
| Channel | 1..16, control channel of the servo |
| Center | -125..125 |
| Holding strength | 4..15 |
| Smoothing | 0..50 |
| Deadband | 0..90 |
