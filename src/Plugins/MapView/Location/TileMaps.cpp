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
#include "TileMaps.h"

// Addresses, credits and what may be kept are each provider's own terms,
// as read for GCX (plugins/map/tiles) on 2026-11-30:
// - Esri: public tile addresses with no key; its terms allow offline maps
//   through its own packages only and forbid collecting tiles
// - Google: Map Tiles API with a key of the user's; its terms forbid
//   storing tiles or using them offline
// - OpenTopoMap: tiles looked at may be kept (CC-BY-SA),
//   its makers ask for no mass downloads

static QList<TileMap> maps()
{
    const QString esri = QStringLiteral("Powered by <a href=\"https://www.esri.com/\">Esri</a> — ");
    const QString esriNames = QStringLiteral(
        "HERE, Garmin, © OpenStreetMap contributors, GIS User Community");
    const QString esriImagery = QStringLiteral("Vantor, Earthstar Geographics");
    const QString google = QStringLiteral("Google Maps");
    return {
        {"esri",
         "hybrid",
         "Esri World Imagery with places and roads",
         TileMap::Esri,
         "World_Imagery",
         {"Reference/World_Boundaries_and_Places", "Reference/World_Transportation"},
         esri + esriNames + ", " + esriImagery,
         20,
         TileKeep::None,
         {},
         false},
        {"esri",
         "satellite",
         "Esri World Imagery",
         TileMap::Esri,
         "World_Imagery",
         {},
         esri + esriImagery + ", GIS User Community",
         20,
         TileKeep::None,
         {},
         false},
        {"esri",
         "street",
         "Esri World Street Map",
         TileMap::Esri,
         "World_Street_Map",
         {},
         esri + esriNames,
         19,
         TileKeep::None,
         {},
         false},
        {"esri",
         "dark",
         "Esri Dark Gray",
         TileMap::Esri,
         "Canvas/World_Dark_Gray_Base",
         {"Canvas/World_Dark_Gray_Reference"},
         esri + esriNames,
         16,
         TileKeep::None,
         {},
         true},
        {"google",
         "hybrid",
         "Google Satellite with roads and places",
         TileMap::Google,
         "satellite",
         {"layerRoadmap"},
         google,
         22,
         TileKeep::None,
         "google",
         false},
        {"google", "satellite", "Google Satellite", TileMap::Google, "satellite", {}, google, 22, TileKeep::None, "google", false},
        {"google", "roadmap", "Google Roadmap", TileMap::Google, "roadmap", {}, google, 22, TileKeep::None, "google", false},
        {"google",
         "terrain",
         "Google Terrain",
         TileMap::Google,
         "terrain",
         {"layerRoadmap"},
         google,
         22,
         TileKeep::None,
         "google",
         false},
        {"opentopomap",
         "topo",
         "OpenTopoMap",
         TileMap::Template,
         "https://{s}.tile.opentopomap.org/{z}/{x}/{y}.png",
         {},
         "Map data: © <a href=\"https://openstreetmap.org/copyright\">OpenStreetMap</a> "
         "contributors, SRTM | Map style: © <a href=\"https://opentopomap.org\">OpenTopoMap</a> "
         "(<a href=\"https://creativecommons.org/licenses/by-sa/3.0/\">CC-BY-SA</a>)",
         17,
         TileKeep::Cache,
         {},
         false},
        // address, credit and what is kept are the user's, see TileLoader::setCustomMap
        {TileMaps::custom, "map", "Custom tile server", TileMap::Template, {}, {}, {}, 20, TileKeep::None, {}, false},
    };
}

const QList<TileMap> &TileMaps::all()
{
    static const QList<TileMap> list = maps();
    return list;
}

QStringList TileMaps::providers()
{
    QStringList st;
    for (const auto &map : all()) {
        if (!st.contains(map.provider))
            st.append(map.provider);
    }
    return st;
}

QStringList TileMaps::types(const QString &provider)
{
    QStringList st;
    for (const auto &map : all()) {
        if (map.provider == provider)
            st.append(map.type);
    }
    return st;
}

int TileMaps::find(const QString &provider, const QString &type)
{
    const auto &list = all();
    for (int i = 0; i < list.size(); ++i) {
        if (list.at(i).provider == provider && list.at(i).type == type)
            return i;
    }
    return -1;
}

TileKeep TileMaps::keep(const QString &name)
{
    if (name == "cache")
        return TileKeep::Cache;
    if (name == "regions")
        return TileKeep::Regions;
    return TileKeep::None;
}
