---
page: plugins
---

# Joystick interface

The plugin makes joystick controls (axes, buttons, hats) available to the UAV control logic.

Devices are accessed through operating system services, without external libraries:

- Linux: kernel `evdev` interface (`/dev/input/event*`), joysticks are recognized by the class assigned by `udev`, or by capabilities of the device when `udev` is not available;
- macOS: IOKit HID Manager.

Configurations saved by the versions which used SDL are kept. The exception is game controllers which SDL accessed through its own HIDAPI drivers (PS4, PS5, Switch and alike): their controls were numbered differently, so such controller has to be configured again.

## Device disconnection

When a joystick is disconnected, its buttons and hats are released and every axis keeps its last command. An axis with the `Reset on disconnect` option (the checkbox next to the axis script) commands zero instead: use it for self-centering axes such as roll and pitch, and leave it off for throttle.

After the joystick is connected again, commands don't change until a stick is moved.
