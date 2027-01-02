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
#pragma once

#include <QtCore>

// What of a map's tiles stays on disk: nothing, or the tiles looked at
enum class TileKeep {
    None,
    Cache,
};

struct TileMap
{
    enum Kind {
        Address,  // source is the address of a tile, with {z}, {x} and {y} in it
        Esri,     // source is an image service of Esri, or a style of its static tiles (arcgis/...)
        Google,   // source is a map type of the Google Map Tiles API
        External, // tiles are given by the plugin that added the map, see TileLoader::addProvider
        File,     // source is a PMTiles file the tiles are read from
    };

    QString provider; // name in the map settings
    QString type;     // name in the map settings
    QString title;
    Kind kind;
    QString source;
    QStringList over;    // Address: addresses drawn over the base, Esri: styles, Google: layer types
    QString attribution; // credit shown on the map, rich text
    int maxZoom;
    TileKeep keep;
    QString key; // name of the key the provider asks, empty when it asks none
    bool night;
    QPointer<QObject> owner{}; // External: the object of the plugin that gives the tiles
    bool hidden{};             // taken away: its index stays, it is listed and drawn no more
    int minZoom{};             // File: there are no tiles of the zooms below
    QString folder{};          // folder its tiles are kept in, where it is not named by the type
    bool local{};              // Address: of this computer, asked in Offline mode too

    QString id() const { return provider + '-' + type; }
    int layers() const { return kind == Address || kind == Esri ? 1 + over.size() : 1; }
    bool keeps() const { return keep != TileKeep::None; }
};

// a key of the user's own that a provider asks
struct TileKey
{
    QString name; // name in the maps
    QString title;
    QString descr;

    // the key is a secret of the application, see AppSecrets
    QString secret() const { return QStringLiteral("tiles/") + name; }
};

namespace TileMaps {

// maps the loader comes with; other plugins add theirs, see TileLoader::addProvider
const QList<TileMap> &all();

QStringList providers(const QList<TileMap> &maps);
QStringList types(const QList<TileMap> &maps, const QString &provider);

// index of the map, -1 when there is none
int find(const QList<TileMap> &maps, const QString &provider, const QString &type);

// keys the maps ask, one for all the maps of a provider
const QList<TileKey> &keys();

// Address of a tile, made of an address that has the tile in braces:
//   {z} {x} {y}        zoom, column and row
//   {-y}               row counted from the south (TMS)
//   {q}                quadkey
//   {s}                a, b or c; {switch:a,b,c} one of those listed
//   {bbox-epsg-3857}   bounds of the tile in metres (WMS)
// Written as {$z} and ${z} too, the names in any case; what is not known is left as it is.
QString address(const QString &pattern, int zoom, quint32 x, quint32 y);

// an address as the user gave it, made whole: a path is a file, no scheme is http
QString addressOf(const QString &text);
// what is wrong with an address of the user's, empty when tiles can be asked with it
QString addressError(const QString &pattern);
// an address of this computer: files, a server on it
bool addressLocal(const QString &pattern);

// name of a provider or of a map type, made of any text: a-z, 0-9 and dashes
QString name(const QString &text);

} // namespace TileMaps
