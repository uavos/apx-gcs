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

// Addresses and credits are each provider's own, as read for GCX (plugins/map/tiles):
// - Esri: public tile addresses with no key
// - Google: Map Tiles API with a key of the user's
//
// The tiles the user looked at are kept on disk for every map and shown from there after.
// Nothing is downloaded ahead of what is looked at.

static QList<TileMap> maps()
{
    const QString esri = QStringLiteral("Powered by <a href=\"https://www.esri.com/\">Esri</a> — ");
    const QString esriNames = QStringLiteral(
        "HERE, Garmin, © OpenStreetMap contributors, GIS User Community");
    const QString esriImagery = QStringLiteral("Vantor, Earthstar Geographics");
    // the copyright of the data in view is added, see TileLoader::mapAttribution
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
         TileKeep::Cache,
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
         TileKeep::Cache,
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
         TileKeep::Cache,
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
         TileKeep::Cache,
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
         TileKeep::Cache,
         "google",
         false},
        {"google", "satellite", "Google Satellite", TileMap::Google, "satellite", {}, google, 22, TileKeep::Cache, "google", false},
        {"google", "roadmap", "Google Roadmap", TileMap::Google, "roadmap", {}, google, 22, TileKeep::Cache, "google", false},
        {"google",
         "terrain",
         "Google Terrain",
         TileMap::Google,
         "terrain",
         {"layerRoadmap"},
         google,
         22,
         TileKeep::Cache,
         "google",
         false},
    };
}

const QList<TileMap> &TileMaps::all()
{
    static const QList<TileMap> list = maps();
    return list;
}

const QList<TileKey> &TileMaps::keys()
{
    static const QList<TileKey> list = {
        {"google",
         "Google API key",
         "Google Maps Platform key with the Map Tiles API enabled, from console.cloud.google.com"},
    };
    return list;
}

QStringList TileMaps::providers(const QList<TileMap> &maps)
{
    QStringList st;
    for (const auto &map : maps) {
        if (!map.hidden && !st.contains(map.provider))
            st.append(map.provider);
    }
    return st;
}

QStringList TileMaps::types(const QList<TileMap> &maps, const QString &provider)
{
    QStringList st;
    for (const auto &map : maps) {
        if (!map.hidden && map.provider == provider)
            st.append(map.type);
    }
    return st;
}

int TileMaps::find(const QList<TileMap> &maps, const QString &provider, const QString &type)
{
    for (int i = 0; i < maps.size(); ++i) {
        if (!maps.at(i).hidden && maps.at(i).provider == provider && maps.at(i).type == type)
            return i;
    }
    return -1;
}
