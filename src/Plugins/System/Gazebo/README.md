---
page: plugins
---

# Gazebo

Starts and stops a [Gazebo](https://gazebosim.org) scene from the ground station.

A scene is a folder with a `start.sh` script, its worlds and models. The script starts Gazebo, moves the vehicles, runs the tracker and publishes the camera of the scene as `rtsp://127.0.0.1:8554/cam`, which the Video Streaming plugin can show. The plugin only runs the script and stops it; what flies in the scene is defined in the folder.

Options:

* `Scene folder` - the folder with `start.sh`;
* `Vehicle` - what carries the camera (`--vehicle`): `quad` flies by the physics of the scene, `turret` stands on the ground on two servos, `plane` (S1C) and `fw10` are flown by X-Plane and the SIL autopilot, which must be running;
* `System` - what is tested on the camera (`--system`): `tracking` is the NAVAI tracker following a target, `hen` drives the turret, `navai` is a flight along the terrain with the camera looking down, `none` is the scene only; `default` takes the one of the vehicle;
* `NAVAI folder` - where the tracker is, when it is not next to the scene folder;
* `No window` - do not open the Gazebo window (`--headless`);
* `Autopilot` - run the SIL autopilot (the `sim` application of the firmware package, the one the Simulator plugin uses) together with the scene (the quad only: the turret has no autopilot). The scene sends it the sensors of its vehicle, so the vehicle appears as a unit: map position, attitude, speed, altitude.

The output of the scene goes to the `gazebo.txt` log. The plugin is disabled when `gz` is not installed.

The autopilot only watches the scene: the vehicle is moved by the scene itself, the control outputs of the autopilot are not used yet. Do not run the Simulator plugin at the same time: it stops every running `sim` application when it starts.
