---
page: plugins
---

# Weather

Map view plugin: the weather forecast along the mission route of the current unit, one layer at a time, and the times of the mission waypoints computed with the forecast wind.

## Layers

The panel has a button for every layer and shows only what the chosen layer has to say. A click on its header folds it. It is one of the panels of the main window, as the charts are: it stands in their column at the right side, the map keeps clear of it, and it has a button in the task bar. The panel opens when the weather is switched on; the button hides it while the layer stays on the map.

- **Wind**: arrows along the route point where the wind at the planned altitude blows to, in the colour of its speed, with streaks running through them (not while the interface animations are off). The arrows are thinned out when zoomed out. Hover an arrow for its card, a click pins it: a dial with the wind against the course, the wind, its head or tail and cross parts and the ground speed. The panel: the colour scale, the wind range, the strongest head and cross wind, the route length and time with what the wind adds or saves, the wind on the ground at the start.
- **Clouds**: no marks on the map. The panel has a chart of the air along the route, the distance across and the altitude up, as the terrain elevation chart: the cloud cover in colour, the terrain, the planned altitude as a white line, the cloud base as dashes, the waypoints.
- **Temperature**: the same chart with the temperature in colour and the 0 °C level as dashes. Under it: the temperature range at the planned altitude, the lowest 0 °C level and the temperature on the ground at the start.
- **Precipitation**: a picture over the map as on a rain radar site, from blue to magenta and the denser the stronger, nothing where it is dry; a thin frame shows the area the forecast is loaded for. Over the wet places it falls: streaks for rain, flakes for snow, both for sleet (freezing rain), a lightning bolt for a thunderstorm, the faster the stronger the precipitation (still while the interface animations are off). The marks keep their size and their places on the map at any zoom. The panel: the colour scale, what falls on the route, how strong and with what probability, and the strongest inside the frame.

On the charts the values under the mouse are written below the chart: the distance, the altitude with its value, the value at the planned altitude, the cloud base or the 0 °C level. The pointed place of the route is marked on the map. When the aircraft is by the route (1.5 km), it is drawn on the chart at its altitude and the values are given for it while the mouse is away.

The departure time is set by the buttons in the panel, by the hour up to 36 hours ahead: every place of the route is taken at the time the aircraft gets there. The warnings belong to the layer: the wind stronger than the airspeed; in cloud, above the cloud base, icing; precipitation on the route.

## Waypoint times

The mission planner shows the distance and the time of a waypoint, of the leg and from the route start, when the waypoint is hovered or selected (one click). While the plugin is on, the times are computed with the `Airspeed` setting and the forecast wind along the whole route: on every route point the wind triangle gives the ground speed, the times add up from it. With no forecast the times are those of the airspeed in still air; with the plugin off the mission planner shows its own. The times are written as `hh:mm:ss`.

The plugin gives the times through the options `navTime` and `navTotalTime` of the waypoints (seconds), `WaypointItem.qml` of the MissionPlanner shows them when they are set.

## Data

- **Route**: the mission waypoints of the current unit with the start point (runway) when set, as the MissionPlanner draws them, sampled every 100 m plus a point on every waypoint. The altitude changes along a leg by a straight line from the altitude of the waypoint before to the altitude of the waypoint the leg goes to, as the Elevation map plugin draws the route and checks it against the terrain. Altitudes that are not AMSL are counted from the start height of the Elevation map plugin while it works (the runway, the home, zero when neither is known), so both plugins put the route at the same altitudes; without it, from the unit home altitude (`est.nav.ref.hmsl`), or from the forecast model terrain at the start when the unit has no home yet.
- **Forecast**: [Open-Meteo](https://open-meteo.com) hourly forecast for three days, no key, one request for places every 10 km along the route (up to 40). Wind at 10/80/120/180 m above the model terrain; wind, temperature and cloud cover at the 1000...500 hPa pressure levels with their geopotential heights; at the surface: temperature, dew point, pressure, cloud cover, precipitation with its probability, gusts, the 0 °C level and the weather code. It is refreshed every hour and when the route moves out of the loaded places; on a request error it is retried in a minute, the loaded forecast stays in use while its places are within 30 km of the route: a forecast loaded for another place is not shown for this one.
- **Values on the route** are interpolated in height, between the two nearest forecast places and between the hours.
- **Charts**: 96 columns along the route by 40 altitudes, from the lowest terrain (of the Elevation map too, when it is drawn) to 1000 m above the highest planned altitude and at least 2500 m above the ground.
- **Terrain on the charts**: while the Elevation map plugin works, it is the terrain of that plugin, drawn by the items of its own chart from its profiles of the paths to the waypoints, so both charts show the same ground. The path to the first waypoint (the takeoff) has no profile there, and without the plugin there is none at all: then the ground is the terrain of the forecast model, one height in every forecast place (10 km apart), which only hints at the relief. The chart of the weather goes from the start point, the chart of the elevation map from the first waypoint.
- **Precipitation picture**: a second request, only while the layer is shown, for a 7 x 7 grid of places over the route area with the margins around it (30 % of its extent, at least 15 km); hourly precipitation at the surface with the weather code (rain, snow, sleet or thunderstorm), taken at the departure time.
- **Cloud base** is an estimate: the height where the cloud cover of the pressure levels gets to 50 %, or the condensation level of the surface air (125 m per degree of the dew point spread) when the low cloud is under the lowest level. The route is `in cloud` where the cover at its altitude is 50 % or more, `above the cloud base` where it is not but the base is under it, `icing` where in cloud at 0...-20 °C.
- **Wind and speed**: the airspeed is the `Airspeed` setting (indicated), the true airspeed follows the air density at the altitude. Where the cross wind is stronger than the airspeed, or the ground speed is not positive, the leg is marked as not flyable.

Tools menu: `use` turns the plugin on and off, `Layer`, `Airspeed` and `Departure` are the settings above. The menu item description shows the route length, the wind range and the forecast time; request errors are shown as `Forecast: HTTP 429`.

The times in the panel are local. The forecast is a model, not an observation: the cloud base and the cloud at the altitude in particular are estimates between levels 250...1400 m apart, and the precipitation picture is as coarse as its grid.
