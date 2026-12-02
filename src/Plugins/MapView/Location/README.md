---
page: plugins
---

# Location Service

Geo map tiles loader, optimized for UAV applications. The map is chosen in the map view
settings (`Preferences` of the Mission Planner): `Tiles provider` and `Map type`.

## Providers

| Provider | Map types                           | Key            |
| -------- | ----------------------------------- | -------------- |
| `esri`   | hybrid, satellite, street, dark     | no             |
| `google` | hybrid, satellite, roadmap, terrain | Google API key |

The default map is `esri` `hybrid`: Esri World Imagery with places and roads named over it.

## Providers of other plugins

A plugin may add a provider of its own to the tiles loader (`addProvider`): its maps are
listed in `Tiles provider` with those above, chosen with no restart and drawn through the
loader, the tiles are the plugin's to give. Such a plugin may add its own entries to the
`Tile loader` menu; the visible area of the map is told to it.

## API keys

Google maps are asked of the Google Map Tiles API with a key of your own, given in `API keys`
of the map view settings: a Google Maps Platform API key with the Map Tiles API enabled (it
needs a billing account). Restrict the key to the Map Tiles API and set a daily quota in the
Google Cloud console. The key serves every Google map and is sent to Google only.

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

Nothing is kept on disk, and tiles are not downloaded by the area: the terms of Esri allow
offline maps through its own packages only and forbid collecting tiles, the terms of Google
forbid storing tiles or using them offline.
