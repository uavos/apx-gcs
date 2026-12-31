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

#include <QHostAddress>
#include <QUrl>
#include <numeric>

// Addresses and credits are each provider's own, as read for GCX (plugins/map/tiles):
// - EOX: Sentinel-2 cloudless of 2016, CC BY 4.0, no key; the later years are CC BY-NC-SA
// - Esri: its servers for applications, with a key of the user's. The public addresses that
//   ask no key are licensed to holders of an ArcGIS subscription: never asked
// - Google: Map Tiles API with a key of the user's
//
// The first map is the one drawn where nothing else is chosen: it must ask no key.
//
// The tiles the user looked at are kept on disk for every map and shown from there after.
// Nothing is downloaded ahead of what is looked at.

static QList<TileMap> maps()
{
    // row before column
    const auto eox = [](const char *layer, const char *format = "jpg") {
        return QString("https://tiles.maps.eox.at/wmts/1.0.0/%1_3857/default/g/{z}/{y}/{x}.%2").arg(layer, format);
    };
    const QString eoxMaps = QStringLiteral("<a href=\"https://maps.eox.at\">EOX::Maps</a>");
    const QString eoxImagery = QStringLiteral(
        "<a href=\"https://cloudless.eox.at\">EOxCloudless</a> by EOX IT Services GmbH"
        " (Contains modified Copernicus Sentinel data 2016)");
    const QString osm = QStringLiteral(
        "Data © <a href=\"https://www.openstreetmap.org/copyright\">OpenStreetMap</a> contributors");
    const QString eoxOthers = QStringLiteral(" and <a href=\"https://maps.eox.at/#data\">others</a>");
    const QString eoxRendering = QStringLiteral(", Rendering © <a href=\"https://eox.at\">EOX</a>");
    const QString mapServer = QStringLiteral(
        " and <a href=\"https://github.com/mapserver/basemaps\">MapServer</a>");
    const QString nasa = QStringLiteral("© <a href=\"https://www.nasa.gov\">NASA</a>");
    const int eoxZoom = 14; // the imagery's own, 10 m a pixel, and the last of the names
    const QString esri = QStringLiteral("Powered by <a href=\"https://www.esri.com/\">Esri</a> — ");
    const QString esriNames = QStringLiteral(
        "TomTom, Garmin, FAO, NOAA, USGS, © OpenStreetMap contributors, GIS User Community");
    const QString esriImagery = QStringLiteral("Vantor, Earthstar Geographics");
    // the copyright of the data in view is added, see TileLoader::mapAttribution
    const QString google = QStringLiteral("Google Maps");
    return {
        {"eox",
         "hybrid",
         "Sentinel-2 cloudless 2016 with roads and places",
         TileMap::Address,
         eox("s2cloudless"),
         {eox("streets", "png"), eox("overlay_bright", "png")},
         eoxMaps + ": " + eoxImagery + ", " + osm + eoxRendering + mapServer,
         eoxZoom,
         TileKeep::Cache,
         {},
         false},
        {"eox",
         "satellite",
         "Sentinel-2 cloudless 2016",
         TileMap::Address,
         eox("s2cloudless"),
         {},
         eoxMaps + ": " + eoxImagery,
         eoxZoom,
         TileKeep::Cache,
         {},
         false},
        {"eox",
         "street",
         "OpenStreetMap by EOX",
         TileMap::Address,
         eox("osm"),
         {},
         eoxMaps + ": " + osm + eoxRendering + mapServer,
         eoxZoom,
         TileKeep::Cache,
         {},
         false},
        {"eox",
         "terrain",
         "Terrain by EOX",
         TileMap::Address,
         eox("terrain"),
         {eox("overlay_bright", "png")},
         eoxMaps + ": " + osm + eoxOthers + eoxRendering + mapServer,
         eoxZoom,
         TileKeep::Cache,
         {},
         false},
        {"eox",
         "light",
         "Terrain Light by EOX",
         TileMap::Address,
         eox("terrain-light"),
         {eox("overlay", "png")},
         eoxMaps + ": " + osm + eoxOthers + eoxRendering + mapServer,
         eoxZoom,
         TileKeep::Cache,
         {},
         false},
        {"eox",
         "bluemarble",
         "Blue Marble by NASA",
         TileMap::Address,
         eox("bluemarble"),
         {},
         eoxMaps + ": " + nasa,
         eoxZoom,
         TileKeep::Cache,
         {},
         false},
        {"eox",
         "blackmarble",
         "Black Marble by NASA, lights at night",
         TileMap::Address,
         eox("blackmarble"),
         {},
         eoxMaps + ": " + nasa,
         eoxZoom,
         TileKeep::Cache,
         {},
         true},
        {"esri",
         "hybrid",
         "Esri World Imagery with labels",
         TileMap::Esri,
         "World_Imagery",
         {"arcgis/imagery/labels"},
         esri + esriNames + ", " + esriImagery,
         20,
         TileKeep::Cache,
         "esri",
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
         "esri",
         false},
        {"esri",
         "street",
         "Esri Streets",
         TileMap::Esri,
         "arcgis/streets",
         {},
         esri + esriNames,
         22,
         TileKeep::Cache,
         "esri",
         false},
        {"esri",
         "dark",
         "Esri Dark Gray",
         TileMap::Esri,
         "arcgis/dark-gray",
         {},
         esri + esriNames,
         22,
         TileKeep::Cache,
         "esri",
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
        {"esri",
         "Esri API key",
         "ArcGIS Location Platform key with the Basemaps privileges, Static basemap tiles among them, "
         "from location.arcgis.com"},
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

// address of a tile

// what a name in braces stands for
enum class Part {
    None,
    Zoom,
    X,
    Y,
    YSouth,
    Quad,
    Server,
    Bounds,
};

static Part part(const QString &name)
{
    const auto s = name.trimmed().toLower();
    if (s == "z" || s == "zoom")
        return Part::Zoom;
    if (s == "x")
        return Part::X;
    if (s == "y")
        return Part::Y;
    if (s == "-y" || s == "invy" || s == "tms")
        return Part::YSouth;
    if (s == "q" || s == "quad" || s == "quadkey")
        return Part::Quad;
    if (s == "s" || s == "serverpart" || s.startsWith("switch:"))
        return Part::Server;
    if (s == "bbox" || s == "bbox-epsg-3857")
        return Part::Bounds;
    return Part::None;
}

static const QRegularExpression &braces()
{
    // {z}, {$z} and ${z}
    static const QRegularExpression re(QStringLiteral("\\$?\\{\\$?([^{}$]+)\\}"));
    return re;
}

// The servers of a part are those named in it, or a, b and c
static QStringList servers(const QString &name)
{
    const auto colon = name.indexOf(':');
    if (colon < 0)
        return {"a", "b", "c"};
    return name.mid(colon + 1).split(',', Qt::SkipEmptyParts);
}

QString TileMaps::addressOf(const QString &text)
{
    QString s = text.trimmed();
    if (s.isEmpty())
        return s;
    // A path is no address yet: '#', '?' and '%' in the names of its folders are of the
    // names, and are written as an address has them. The braces stay as they are
    if (QDir::isAbsolutePath(s)) {
        s = QString::fromLatin1(QUrl::fromLocalFile(QDir::fromNativeSeparators(s)).toEncoded());
        s.replace(QStringLiteral("%24"), QStringLiteral("$")); // of ${z}
    }
    // braces of an address copied as a link
    s.replace(QStringLiteral("%7B"), QStringLiteral("{"), Qt::CaseInsensitive);
    s.replace(QStringLiteral("%7D"), QStringLiteral("}"), Qt::CaseInsensitive);
    if (!s.contains("://"))
        s.prepend("http://");
    return s;
}

QString TileMaps::address(const QString &pattern, int zoom, quint32 x, quint32 y)
{
    QString out;
    qsizetype pos = 0;
    auto it = braces().globalMatch(pattern);
    while (it.hasNext()) {
        const auto match = it.next();
        const auto name = match.captured(1).trimmed();
        QString value;
        switch (part(name)) {
        case Part::None:
            continue;
        case Part::Zoom:
            value = QString::number(zoom);
            break;
        case Part::X:
            value = QString::number(x);
            break;
        case Part::Y:
            value = QString::number(y);
            break;
        case Part::YSouth:
            value = QString::number((quint32(1) << zoom) - 1 - y);
            break;
        case Part::Quad:
            for (int i = zoom; i > 0; --i) {
                const quint32 bit = quint32(1) << (i - 1);
                value += QChar('0' + ((x & bit) ? 1 : 0) + ((y & bit) ? 2 : 0));
            }
            break;
        case Part::Server: {
            // the same server for a tile every time: what is kept by the address stays good
            const auto list = servers(name);
            if (!list.isEmpty())
                value = list.at((x + y) % list.size()).trimmed();
        } break;
        case Part::Bounds: {
            // west, south, east, north of the tile in Web Mercator
            const double half = 20037508.342789244;
            const double span = 2 * half / double(quint64(1) << zoom);
            const double west = x * span - half;
            const double north = half - y * span;
            value = QString("%1,%2,%3,%4")
                        .arg(west, 0, 'f', 6)
                        .arg(north - span, 0, 'f', 6)
                        .arg(west + span, 0, 'f', 6)
                        .arg(north, 0, 'f', 6);
        } break;
        }
        out += QStringView(pattern).mid(pos, match.capturedStart() - pos);
        out += value;
        pos = match.capturedEnd();
    }
    out += QStringView(pattern).mid(pos);
    return out;
}

// An address of the pattern for every server it names: the tiles differ by the server they
// are asked of, and what is true of an address must be true of each of them
static QStringList samples(const QString &pattern)
{
    qsizetype count = 1;
    auto it = braces().globalMatch(pattern);
    while (it.hasNext()) {
        const auto name = it.next().captured(1).trimmed();
        if (part(name) != Part::Server)
            continue;
        const auto n = servers(name).size();
        if (n > 0)
            count = qMin<qsizetype>(std::lcm(count, n), 1024);
    }
    QStringList list;
    for (qsizetype i = 0; i < count; ++i)
        list.append(TileMaps::address(pattern, 12, quint32(i), 0));
    return list;
}

QString TileMaps::addressError(const QString &pattern)
{
    if (pattern.trimmed().isEmpty())
        return QObject::tr("address is not set");

    // the tile is told by its zoom, column and row, by its quadkey or by its bounds
    quint32 parts = 0;
    const auto has = [&parts](Part v) { return (parts & (1u << int(v))) != 0; };
    auto it = braces().globalMatch(pattern);
    while (it.hasNext())
        parts |= 1u << int(part(it.next().captured(1)));
    const bool row = has(Part::Y) || has(Part::YSouth);
    if (!(has(Part::Zoom) && has(Part::X) && row) && !has(Part::Quad) && !has(Part::Bounds))
        return QObject::tr("address has no {z}, {x} and {y} of a tile");

    // as a tile is asked: braces are no part of an address
    static const QStringList schemes{"http", "https", "file"};
    for (const auto &sample : samples(pattern)) {
        const QUrl url(sample);
        if (!url.isValid() || !schemes.contains(url.scheme()) || (url.host().isEmpty() && !url.isLocalFile()))
            return QObject::tr("address is not of a tile server");
    }
    return {};
}

bool TileMaps::addressLocal(const QString &pattern)
{
    // of this computer whatever server of the pattern a tile is asked of
    for (const auto &sample : samples(pattern)) {
        const QUrl url(sample);
        if (url.isLocalFile())
            continue;
        const auto host = url.host().toLower();
        if (host == "localhost")
            continue;
        const QHostAddress address(host);
        if (address.isNull() || !address.isLoopback())
            return false;
    }
    return true;
}

QString TileMaps::name(const QString &text)
{
    QString s = text.trimmed().toLower();
    static const QRegularExpression other("[^a-z0-9]+");
    s.replace(other, "-");
    while (s.startsWith('-'))
        s.remove(0, 1);
    while (s.endsWith('-'))
        s.chop(1);
    return s;
}
