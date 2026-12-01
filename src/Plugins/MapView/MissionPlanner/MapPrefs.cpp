/*
 * APX Autopilot project <http://docs.uavos.com>
 *
 * Copyright (c) 2003-2020, Aliaksei Stratsilatau <sa@uavos.com>
 * All rights reserved
 *
 * This file is part of APX Ground Control.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this program. If not, see <http://www.gnu.org/licenses/>.
 */
#include "MapPrefs.h"

MapPrefs::MapPrefs(Fact *parent)
    : Fact(parent, "prefs", tr("Preferences"), tr("Map view settings"), Action | IconOnly, "wrench")
{
    // providers and their map types are those of the tiles loader, set by the map view
    f_provider = new Fact(this,
                          "provider",
                          tr("Tiles provider"),
                          tr("Source of the map tiles"),
                          Text | PersistentValue,
                          "earth-box");
    f_provider->setDefaultValue("esri");
    f_provider->setEnumStrings(QStringList() << "esri"
                                             << "google"
                                             << "opentopomap"
                                             << "custom");

    f_type = new Fact(this,
                      "maptype",
                      tr("Map type"),
                      tr("Map of the provider"),
                      Text | PersistentValue,
                      "terrain");
    f_type->setDefaultValue("hybrid");

    f_google = new Fact(this,
                        "google",
                        tr("Google API key"),
                        tr("Google Maps Platform key with the Map Tiles API enabled"),
                        Text | PersistentValue,
                        "key");

    f_custom = new Fact(this,
                        "custom",
                        tr("Custom provider"),
                        tr("Tile server of your own"),
                        Group,
                        "server");

    f_custom_url = new Fact(f_custom,
                            "url",
                            tr("Tiles address"),
                            "https://server/{z}/{x}/{y}.png",
                            Text | PersistentValue,
                            "link");

    f_custom_attribution = new Fact(f_custom,
                                    "attribution",
                                    tr("Attribution"),
                                    tr("Credit shown on the map"),
                                    Text | PersistentValue,
                                    "copyright");

    // by the terms of the server: nothing, tiles looked at, or those and a downloaded area
    f_custom_keep = new Fact(f_custom,
                             "keep",
                             tr("Storage"),
                             tr("Tiles the server terms allow to keep on disk"),
                             Enum | PersistentValue,
                             "database");
    f_custom_keep->setEnumStrings(QStringList() << "none"
                                                << "cache"
                                                << "regions");
    f_custom_keep->setDefaultValue("none");
}
