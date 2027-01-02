# 3D map

The map with the relief of the ground: the tiles of the map chosen for the flat map are laid over
the heights of the terrain, with the mission and the aircraft above it. The view takes the place of
the flat map and is switched with the `3D` button in the bottom right corner of the main view.
A panel that opens in that corner (a chart, the elevation profile) comes under the button.

## What is drawn

- **Ground**: the same map as the flat one (provider and type of the map settings), lit as a
  shaded relief, fading to haze far away.
- **Mission**: legs between waypoints at their altitudes, in the colours of the flat map (the
  first leg green, not reachable red, with a warning yellow). A dashed line drops from every
  waypoint to the ground under it. Waypoints, runways and points of interest are marked with the
  squares of the flat map, of its size. What the checks of the mission mark is shown as on the
  flat map: where the elevation map finds the ground too close, or a zone not to fly in is
  crossed, the waypoint is framed red and the path to it is red.
- **Runways**: as on the flat map, laid on the ground: the runway (blue around the one to land
  on), its approach, the circle flown before it and the dashed way to that circle from the last
  waypoint, drawn at the altitude of that waypoint. The white marks are the end of the runway
  and the start of its approach.
- **Aircraft**: the unit chosen, at its height above the sea, turned by its attitude. Close, it
  is as big as an aircraft is. From afar it is kept just big enough to be made out, in a ring:
  a mark of where it is, not a thing of the size of the hills.
- **Track**: the path flown, a thin line of the colour the flat map draws it with, its shadow on
  the ground and a hardly seen curtain down to it. It is written by the plugin from the start
  of the program, for every unit, whether the view is shown or not: the view opened later shows
  the whole of it. A path that gets too long is made coarser, not shorter. It is forgotten when
  the path of the unit is reset. Of a telemetry record played, the whole flight is shown.

Altitudes of waypoints that are not above the sea are counted from the height of the home the
unit reports. Until it is known, the mission is put on the ground where it starts.

## Camera

The camera looks at a point of the ground, from a distance, turned and tilted around it.

| Action | Result |
| --- | --- |
| click | as a click on the flat map there, see below |
| drag with the left button | move over the ground, the point taken stays under the cursor |
| drag with the right button, or with `Ctrl` or `Shift` | turn and tilt |
| wheel | closer and farther, to what is under the cursor |
| two fingers | closer and farther, turn |

While the 3D map is shown, a button with an aircraft is there to the left of `3D`: it brings the
camera close behind the aircraft and keeps it there, turned as the aircraft flies. The wheel
moves it closer and farther, the right button looks from another side and above, and the camera
stays so around the aircraft. Dragging the view away with the left button, or the button itself,
ends it.

## Mission editing

A click on the ground is a click on the flat map at that place, so the tools of the map work as
they do there: with a tool to add a waypoint, a runway or a point chosen, a click adds it; the
right button opens the menu of the map.

A click on the mark of a mission item chooses it, one more opens it. The item chosen is moved by
dragging its mark, as on the flat map: a waypoint moves at its altitude, a runway or a point
moves over the ground. Dragged, the end of a runway turns it and makes it longer, the start of
the approach makes the approach longer and puts the circle to the other side. A drag that starts
on the mark of an item not chosen moves the view.

The view opens on what the flat map shows, and the flat map is left on what the view shows.

## Data

- Pictures of the ground are asked of the tiles loader (the Location plugin), so they are the
  tiles the flat map keeps on disk and work with its offline mode.
- Heights are the open [Terrain Tiles](https://registry.opendata.aws/terrain-tiles/) (Mapzen,
  "terrarium" format) from AWS, about 30 m a sample at best. No key is asked. They are kept in
  `Storage/terrain` as they come, and are not loaded in the offline mode of the tiles loader.
  Where there are no heights the ground is drawn flat.

## Layers of other plugins

What another plugin draws on the flat map it draws over the 3D map itself, the 3D map gives the
place. As the flat map is known to plugins as `ui.map`, the 3D map is known as `ui.map3d`: an
item over the view that stays while the view comes and goes. A plugin puts a layer into it,
an `AppPlugin` with `uiComponent: "map3d"` and `ui.map3d` as its parent, and places its marks
with:

- `ui.map3d.view`: the view while the 3D map is shown (its `center`, `bearing`, `distance`), or null;
- `ui.map3d.revision`: another every time the picture moves, the marks are placed again;
- `ui.map3d.project(lat, lon, hmsl)`: the place of a point on the item, `z > 0` when it is in
  front of the camera;
- `ui.map3d.groundHeight(lat, lon)`: the height of the ground, NaN while it is not loaded;
- `ui.map3d.setLine(name, path, color, width)`: a line in the scene, drawn as the lines of the
  mission are (hidden behind the ground, kept above it): a path of coordinates with altitudes
  above the sea. A line of the same name is replaced, an empty path removes it; the lines are
  kept while the view comes and goes;
- `ui.map3d.setShape(name, parts)`: a shape for the bodies of the plugin. The 3D map knows
  nothing of what a plugin shows: the plugin gives the shapes, in triangles. A shape is a list
  of parts, each `{points, from, shade}`: `points` are the corners of the triangles, three
  numbers each (x to the right, y ahead, z up, the whole shape about 2 units across), `from`
  is a point inside the part (its sides look away from it, for the light), `shade` is how
  light the part is in the colour of its body, 0..1;
- `ui.map3d.setModels(name, list)`: the bodies in the scene, a list of
  `{shape, lat, lon, hmsl, yaw, color, scale}`. A body of scale 1 is as large on the screen as
  the aircraft of the unit, at any distance; the bodies are lit as it is and are hidden behind
  the ground. A list of the same name is replaced, an empty one removes it;
- `ui.map3d.deselectItems()`: no item of the mission is left chosen, for a plugin that has a
  choice of its own;
- `ui.map3d.itemSelected()`: a signal, an item of the mission is chosen (by its mark or
  anywhere else): the plugin drops its own choice.

The Traffic plugin draws its aircraft so, and the path of the one chosen
(`TrafficMap3DLayer.qml`).

## Implementation

The view is a `QQuickRhiItem`: it draws with the graphics API Qt Quick itself uses (OpenGL,
Vulkan, Metal or Direct3D), with shaders of its own (`shaders/`). No Qt Quick 3D is needed.
The software renderer of Qt Quick draws nothing of it.

- `Map3DTerrain`: tiles of the ground, their loading and the heights.
- `Map3DView`: the camera, the choice of tiles as fine as the screen shows them, the mission
  and the track as lines.
- `Map3DRenderer`: drawing.
- `Map3D`: the plugin, reads the mission of the unit chosen and writes the paths flown. It has
  no settings and is not listed with the tools.
- The button is put into the main view with `ui.main.add(item, GroundControl.Layout.Corner)`:
  a row over the panels of `MainLayout.qml`.
