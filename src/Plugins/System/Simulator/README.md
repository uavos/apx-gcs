---
page: plugins
---

# Simulator

Plugin searches for [X-Plane](https://www.x-plane.com) flight simulator installation and performs the following actions:

* copies bundled aircraft models from GCS resources;
* copies XPL plugin to the simulator from GCS bundle;
* launches X-Plane simulator application;
* launches SIL node simulation utility (provided by the firmware package);

## Multiple SIL instances

The `SIL instances` option launches several SIL node instances to simulate a fleet (f.ex. for swarm testing). Instance `#i` listens on UDP ports `uplink 9225+100*i`, `sensors 9233+100*i` and sends controls to `9231+100*i`. Instance `#0` uses the default ports (X-Plane plugin compatible) and the user `HOME`; every other instance gets its own `HOME` at `Documents/UAVOS/Firmware/sim/units/<i>` so that node configs are kept separately. Console output of each instance goes to `sim.log` in the same folder.

Instances after the first are started with `-i <i>`, which the SIL node appends to its callsign and
uses as the unit UID (`SIM1`, `SIM2`, ...). Without it every instance reports the same identity and
the GCS treats them as one unit. Instance `#0` is started without the option and keeps the identity
it has now.

## Host sleep

While the simulation runs the plugin keeps the computer from idle sleep (macOS: a `caffeinate -i`
child, ended with the simulation or with the GCS). A sleeping host stops the SIL nodes and `apx-fdm`
for the whole sleep: on wake-up `apx-fdm` reports that it is hundreds of seconds behind real time
and resyncs, the GCS reports a telemetry stream latency of the same length for every unit, and the
autopilots see a sensors outage of that length, so the units drop out of the telemetry and come back
in a degraded state. The display may still sleep. On other systems nothing is done yet.

## Simulator type

Besides the detected X-Plane installations, the `Type` option offers `apx-fdm`: the built-in flight
dynamics ([`fdm`](apx-fdm/README.md)), one process for all instances (up to `10`). It is launched by
this plugin with the start point taken, in this order, from:

1. the first runway of the `LOCAL` mission, i.e. the mission edited in the GCS without a vehicle:
   its threshold, heading and `MSL`. The missions of the connected units are not looked at. With
   `MSL` set to `default` the unit home reference is used, and while that is unknown the altitude
   of the previous launch at the same runway is kept, so that the ground does not drop to the sea
   level;
2. the point of the previous launch, kept in the GCS preferences;
3. the `apx-fdm` default point.

The console says which one was used. The autopilot checks the takeoff against the mission stored
in the node, so upload the `LOCAL` mission to the node when they differ: the aircraft has to stand
on the runway the node knows. X-Plane is not needed and is not started. Stray `apx-fdm` apps are
killed on start, as the SIL nodes are: one left running from a manual session keeps the UDP ports
and serves its own start point, so the aircraft would appear somewhere else than the mission runway.

The `Model` option selects the aircraft, i.e. one of the `*.fdm` files bundled with the GCS
(`resources/fdm`) or placed by the user into `Documents/UAVOS/FDM`. The user file of
the same name replaces the bundled one, nothing is copied between the folders and the list follows
their contents while the GCS runs. The format and how to make a new model are described in
[`apx-fdm`](apx-fdm/README.md); the built-in model is used when no file is found.

An X-Plane type uses the default ports, i.e. it serves one instance, so `SIL instances` is limited
to `1` for it.

## Swarm

The `Swarm` option relays swarm bundles of the master instance to the other instances, so that a
swarm can be tested without a radio network. Set the master instance VCP `udp` port to the `BUS`
mode and point its destination to the `Master bus port` (`9236` by default). Every swarm bundle
(`cmd.nav.swarm`) decoded from that stream is sent as is to the uplink port of every instance, COBS
encoded, i.e. the same way the GCS uplink does it. The master gets its own bundle back and ignores
it, because a node acts on received bundles in the `slave` mode only.

Two setups are supported, and they can be mixed:

* one unit per computer, each with its own X-Plane: `Type` is an X-Plane installation, `SIL
instances` is `1` and `Peers` lists the other computers (the uplink port `9225` is used when the
address has no port). `Swarm` is enabled on the master computer only;
* all units on one computer: `Type` is `apx-fdm`, `SIL instances` is the number of units and
`Peers` is empty. The bundles go to `9225`, `9325`, `9425`, ... of the local instances.

NOTE: the SIL node must be built with the `swarm` module, otherwise the master publishes no bundles
and the others ignore them.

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
