---
page: plugins
---

# Simulator

Plugin searches for [X-Plane](https://www.x-plane.com) flight simulator installation and performs the following actions:

* copies bundled aircraft models from GCS resources;
* copies XPL plugin to the simulator from GCS bundle;
* launches X-Plane simulator application;
* launches SIL node simulation utility (provided by the firmware package);

## Launcher

The XPL plugin can launch an aircraft from a catapult or a bungee, so a model needs no scripts of its own for that. A model gets a launcher when it has the file `apxsil.ini` next to its `.acf` file:

```ini
[launcher]
pitch  = 11     # deg, attitude on the launcher
height = 1.9    # m above the ground
push   = 10000  # N, forward along the fuselage
lift   = 600    # N, up, applied together with the push
time   = 0.5    # s, catapult: how long the push lasts
```

For a bungee set `stretch` instead of `time`: the push falls from `push` to zero over this distance in meters.

`hold` scales the forces that keep the aircraft on the launcher (default 1, enough for aircraft up to about 50 kg; raise it for heavier ones).

When a flight starts on the ground, the aircraft is held in the air at the given pitch and height. It is let go and pushed when the autopilot writes a value above zero to `uavos/launch`. The plugin provides two datarefs:

* `uavos/launch`: write 1 to launch; reads 1 while the aircraft is pushed;
* `uavos/on_catapult`: 1 while the aircraft is held on the launcher.

The aircraft gets back on the launcher when the flight is started again.
