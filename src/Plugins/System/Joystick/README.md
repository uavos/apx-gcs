---
page: plugins
---

# Joystick interface

The plugin makes joystick controls (axes, buttons, hats) available to the UAV control logic.

Devices are accessed through operating system services, without external libraries:

- Linux: kernel `evdev` interface (`/dev/input/event*`), joysticks are recognized by the class assigned by `udev`, or by capabilities of the device when `udev` is not available;
- macOS: IOKit HID Manager.

Configurations saved by the versions which used SDL are kept. The exception is game controllers which SDL accessed through its own HIDAPI drivers (PS4, PS5, Switch and alike): their controls were numbered differently, so such controller has to be configured again.
