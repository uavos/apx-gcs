---
page: plugins
---

# Location Service

Geo map tiles loader, optimized for UAV applications. The map is chosen in the map view
settings (`Preferences` of the Mission Planner): `Tiles provider` and `Map type`.

## Providers

| Provider      | Map types                            | Key                   | Kept on disk    |
| ------------- | ------------------------------------ | --------------------- | --------------- |
| `esri`        | hybrid, satellite, street, dark      | no                    | nothing         |
| `google`      | hybrid, satellite, roadmap, terrain  | Google API key        | nothing         |
| `mapbox`      | satellite                            | Mapbox access token   | nothing         |
| `maptiler`    | satellite, hybrid                    | MapTiler API key      | nothing         |
| `opentopomap` | topo                                 | no                    | tiles looked at |
| `custom`      | map                                  | in the address        | as set          |

The default map is `esri` `hybrid`: Esri World Imagery with places and roads named over it.

The `custom` provider is a tile server of your own: `Tiles address` is an XYZ template like
`https://server/{z}/{x}/{y}.png`, `Attribution` is the credit shown on the map.

## API keys

Some providers ask a key of your own, given in `API keys` of the map view settings. One key
serves every map of its provider. A key is sent to its provider only.

- Google: a Google Maps Platform API key with the Map Tiles API enabled (it needs a billing
  account). Restrict the key to the Map Tiles API and set a daily quota in the Google Cloud
  console.
- Mapbox: an access token.
- MapTiler: a MapTiler Cloud key.

Keys are kept in the keychain of the system: Keychain on macOS, the Secret Service (GNOME
Keyring, KWallet) on Linux. Where the system has none, they are kept in the file `secrets.ini`
of the application configuration folder, readable by the user only. Keys are never kept with
the application preferences, and the settings show only the end of a key.

The keychain is read when a map that asks a key is chosen, or when `API keys` is opened:
a locked keychain asks to unlock it then.

## Credits

The credit of the map is always shown at the bottom of the map view, as the terms of every
provider ask. A reason for no tiles is shown there too: a key not set, a server that refused.

## Tiles kept on disk

What may be kept is decided by the terms of each provider:

- Esri: nothing. Its terms allow offline maps through its own packages only and forbid
  collecting tiles.
- Google: nothing. Its terms forbid storing tiles or using them offline.
- Mapbox, MapTiler: nothing.
- OpenTopoMap: the tiles looked at are kept and shown with no connection. An area is not
  downloaded: its makers ask for no mass downloads.
- Custom: `Storage` says what the terms of your server allow: `none`, `cache` (tiles looked at)
  or `regions` (those, and `Download visible area`).

`Download visible area` is available for a map kept as `regions` only.
