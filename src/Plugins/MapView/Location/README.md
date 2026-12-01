---
page: plugins
---

# Location Service

Geo map tiles loader, optimized for UAV applications. The map is chosen in the map view
settings (`Preferences` of the Mission Planner): `Tiles provider` and `Map type`.

## Providers

| Provider      | Map types                            | Key                | Kept on disk  |
| ------------- | ------------------------------------ | ------------------ | ------------- |
| `esri`        | hybrid, satellite, street, dark      | no                 | nothing       |
| `google`      | hybrid, satellite, roadmap, terrain  | Google API key     | nothing       |
| `opentopomap` | topo                                 | no                 | tiles looked at |
| `custom`      | map                                  | in the address     | as set        |

The default map is `esri` `hybrid`: Esri World Imagery with places and roads named over it.

Google maps are asked of the Google Map Tiles API with a key of your own: a Google Maps Platform
API key with the Map Tiles API enabled (it needs a billing account). The key is set in
`Google API key` and is sent to Google only. It is stored with the application preferences as
plain text.

The `custom` provider is a tile server of your own: `Tiles address` is an XYZ template like
`https://server/{z}/{x}/{y}.png`, `Attribution` is the credit shown on the map.

## Credits

The credit of the map is always shown at the bottom of the map view, as the terms of every
provider ask. A reason for no tiles is shown there too: a key not set, a server that refused.

## Tiles kept on disk

What may be kept is decided by the terms of each provider:

- Esri: nothing. Its terms allow offline maps through its own packages only and forbid
  collecting tiles.
- Google: nothing. Its terms forbid storing tiles or using them offline.
- OpenTopoMap: the tiles looked at are kept and shown with no connection. An area is not
  downloaded: its makers ask for no mass downloads.
- Custom: `Storage` says what the terms of your server allow: `none`, `cache` (tiles looked at)
  or `regions` (those, and `Download visible area`).

`Download visible area` is available for a map kept as `regions` only.
