---
page: plugins
---

# Location Service

Geo map tiles loader, optimized for UAV applications. The map is chosen in the map view
settings (`Preferences` of the Mission Planner): `Tiles provider` and `Map type`.

## Providers

| Provider | Map types                                                             | Key            |
| -------- | --------------------------------------------------------------------- | -------------- |
| `eox`    | hybrid, satellite, street, terrain, light, bluemarble, blackmarble    | no             |
| `esri`   | hybrid, satellite, street, dark     | Esri API key   |
| `google` | hybrid, satellite, roadmap, terrain | Google API key |

The default map is `eox` `hybrid`: Sentinel-2 cloudless 2016 by EOX with roads and places over it,
free to use with its credit shown. It is 10 m a pixel (zoom 14), shown enlarged at the zooms past
that. For detailed imagery choose Esri or Google and give a key of your own.
It is drawn too while the provider chosen is not there (its plugin is not loaded, the drive with
its file is not connected): the choice is kept, and drawn again once the provider is back.

## Providers of other plugins

A plugin may add a provider of its own to the tiles loader (`addProvider`): its maps are
listed in `Tiles provider` with those above, chosen with no restart and drawn through the
loader, the tiles are the plugin's to give. Such a plugin may add its own entries to the
`Tile loader` menu, listed in the tools once there are any; the visible area of the map is
told to it.

## API keys

Esri and Google maps are drawn only with a key of your own, given in `API keys` of the map view
settings. The terms of the provider are those of the owner of the key: check that they allow your
use.

Esri: an ArcGIS Location Platform API key with the Basemaps privileges, Static basemap tiles among
them, from [location.arcgis.com](https://location.arcgis.com/credentials/). The key serves every
Esri map and is sent to Esri only.

Google: a Google Maps Platform API key with the Map Tiles API enabled (it needs a billing account). Restrict the key to the Map Tiles API and set a daily quota in the
Google Cloud console. The key serves every Google map and is sent to Google only.

Keys are kept in the keychain of the system only: Keychain on macOS, the Secret Service (GNOME
Keyring, KWallet) on Linux. They are never written to a file or kept with the application
preferences, and the settings show only the end of a key. Where the system has no keychain,
a key is known until the application exits and has to be entered again.

The keychain is read when a map that asks a key is chosen, or when `API keys` is opened:
a locked keychain asks to unlock it then.

## Credits

The credit of the map is always shown, as the terms of every provider ask: a strip at the bottom
of the map, under the controls of the map view. A reason for no tiles is shown there too: a key
not set, a server that refused. For the maps of Google it is `Google Maps` and the copyright of
the data in view, asked of Google as the view changes.

## Tiles kept on disk

The tiles looked at are kept on disk, for the maps of the loader and for those of other
plugins alike, where the loader always kept them:
`Storage/maps/<provider>/<ProviderType>/<version>/<zoom>/<tile>.jpg`, for example
`Storage/maps/google/GoogleHybrid`. A tile kept is shown from there and not asked again,
with no connection, in `Offline mode` and with no key too. Tiles kept by the versions before
are shown as they are. Nothing is downloaded ahead of what is looked at.

A tile of EOX, Esri and Google is fresh for as long as the server said when it was fetched (a week
for EOX). One out of date is shown as it is kept, with no connection and in `Offline mode`
too, and is fetched anew in the background where there is a connection: the next time it is
looked at it is the new one.

The time a tile is fresh until is kept as the modification time of its file, there is no list
apart: a tile fetched now has a modification time ahead of now, a week for EOX. A tile kept by
the versions before has the time it was downloaded there, so it is out of date and is fetched
anew once when looked at with a connection.

5 GB is kept for a provider, each provider apart. Over it, the tiles nobody looked at for the
longest time are removed until there is room again. What tells is the access time of a tile
file, set as the tile is shown from disk; the time a tile was downloaded is not looked at.

## PMTiles

`PMTiles` of the map view settings adds maps kept in [PMTiles](https://github.com/protomaps/PMTiles)
files: `Add file` picks a file, and the map is listed in `Tiles provider` under the name of the
file, with the map type `map`. Its tiles are read from the file, with no connection too, and
are not kept anywhere else. `Remove` in the entry of a file takes the map away, the file stays.

Files of raster tiles are read (PNG, JPEG; WebP and AVIF where the system reads them);
vector tiles are not drawn. Past the deepest zoom of a file the map shows it enlarged.

`Add folder` picks a folder of PMTiles files and shows them all as one map, as if they were
one file: the folder is listed in `Tiles provider` under its name, with the map type `map`.
A tile is taken of the first file that has it, by the names of the files, so where files
overlap the first by name is seen. The map is as deep as the deepest of the files; where only
a file of less zoom covers a place, it is shown enlarged there.

A file put to the folder later is added to the map, one taken from there is taken from the
map, and a file written over is read again, all with no restart. The entry of the folder lists
its files with what each one is, or why it is no map; `Remove` there takes the map away, the
folder and its files stay.

## Tile servers

`Tile servers` of the map view settings adds maps of any tile server by its address: of a
server of your own, of one in the local network, of a folder of tiles on disk. `Add server`
asks for:

| Field           | What it is                                                              |
| --------------- | ----------------------------------------------------------------------- |
| `Name`          | name of the map in `Tiles provider`, its map type is `map`              |
| `Address`       | address of a tile, with the tile in braces                              |
| `Names address` | address of the tiles drawn over the map: names and roads; may be empty  |
| `Max zoom`      | deepest zoom the server has, the map is shown enlarged past it          |
| `Credit`        | credit of the map, shown on it                                          |

What may be in braces in an address:

| In braces                | Stands for                                         |
| ------------------------ | -------------------------------------------------- |
| `{z}` `{x}` `{y}`        | zoom, column and row of the tile                   |
| `{-y}`                   | row counted from the south (TMS)                   |
| `{q}`                    | quadkey of the tile                                |
| `{s}`                    | `a`, `b` or `c`                                    |
| `{switch:a,b,c}`         | one of those listed                                |
| `{bbox-epsg-3857}`       | bounds of the tile in metres, for a WMS server     |

`{$z}` and `${z}` are read as `{z}`, and so the other names. For example:

- `https://tile.example.com/{z}/{x}/{y}.png`
- `http://localhost:8080/styles/basic/{z}/{x}/{y}.jpg`
- `/home/user/tiles/{z}/{x}/{y}.png`: tiles in a folder on disk
- `http://localhost:8080/wms?SERVICE=WMS&VERSION=1.1.1&REQUEST=GetMap&LAYERS=map&SRS=EPSG:3857&FORMAT=image/png&WIDTH=256&HEIGHT=256&BBOX={bbox-epsg-3857}`

An address with no `http://` in front is asked by http, a path is a folder on disk. Tiles are
images (PNG, JPEG; WebP and AVIF where the system reads them). The address, the zoom and the
credit of a server are edited in its entry and taken at once; `Remove` there takes the map away.

The tiles of a server are kept on disk as those of the other maps, apart for every address:
those of an address edited or removed are deleted. Tiles in a folder on disk and those of a
server on this computer (`localhost`) are not kept once more, and are asked in `Offline mode`
too.

The terms of a server are yours to keep: check that they allow your use before you add it, and
give the credit they ask for. An address is kept with the application preferences as it is
written, a key in it too.
