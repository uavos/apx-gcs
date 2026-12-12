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
#include "GeoTiledMappingManagerEngine.h"
#include "GeoPlugin.h"
#include "GeoTileFetcher.h"
#include "TileLoader.h"
#include "TileMaps.h"

#include <QtLocation/private/qgeocameracapabilities_p.h>
#include <QtLocation/private/qgeofiletilecache_p.h>
#include <QtLocation/private/qgeomaptype_p.h>
#include <QtLocation/private/qgeotiledmap_p.h>

#include <QDir>
#include <QStandardPaths>
#include <QtQml>

static QGeoMapType::MapStyle mapStyle(const TileMap &map)
{
    if (map.type == "hybrid")
        return QGeoMapType::HybridMap;
    if (map.type == "satellite")
        return QGeoMapType::SatelliteMapDay;
    if (map.type == "street" || map.type == "roadmap")
        return QGeoMapType::StreetMap;
    if (map.type == "terrain" || map.type == "topo")
        return QGeoMapType::TerrainMap;
    if (map.type == "dark")
        return QGeoMapType::GrayStreetMap;
    return QGeoMapType::CustomMap;
}

GeoTiledMap::GeoTiledMap(QGeoTiledMappingManagerEngine *engine, QObject *parent)
    : QGeoTiledMap(engine, parent)
{
    setPrefetchStyle(PrefetchTwoNeighbourLayers); //PrefetchTwoNeighbourLayers);//NoPrefetching);
}

GeoTiledMappingManagerEngine::GeoTiledMappingManagerEngine(const QVariantMap &parameters,
                                                           QGeoServiceProvider::Error *error,
                                                           QString *errorString)
    : QGeoTiledMappingManagerEngine()
{
    Q_UNUSED(parameters)

    //qmlRegisterUncreatableType<GeoTiledMap>("APX.Map", 1, 0, "GeoTiledMap", "Reference only");

    QGeoCameraCapabilities cameraCaps;
    cameraCaps.setMinimumZoomLevel(2.0);
    cameraCaps.setMaximumZoomLevel(MAX_MAP_ZOOM);
    cameraCaps.setSupportsBearing(true);
    cameraCaps.setSupportsTilting(true);
    cameraCaps.setSupportsRolling(true);
    cameraCaps.setOverzoomEnabled(true);
    cameraCaps.setMinimumFieldOfView(5);
    cameraCaps.setMaximumFieldOfView(75);
    cameraCaps.setMinimumTilt(0);
    cameraCaps.setMaximumTilt(85);
    setCameraCapabilities(cameraCaps);

    setTileSize(QSize(256, 256));
    setCacheHint(QAbstractGeoTileCache::MemoryCache);

    setTileFetcher(new GeoTileFetcher(this));

    updateMapTypes();

    if (auto loader = TileLoader::instance()) {
        // maps of other plugins are added as the plugins are loaded
        connect(loader, &TileLoader::mapsChanged, this, &GeoTiledMappingManagerEngine::updateMapTypes);

        // tiles drawn are asked anew when their source is another: a key given
        connect(loader, &TileLoader::tilesChanged, this, [this]() {
            setTileVersion(tileVersion() + 1);
        });
    }

    *error = QGeoServiceProvider::NoError;
    errorString->clear();
}

GeoTiledMappingManagerEngine::~GeoTiledMappingManagerEngine() {}

void GeoTiledMappingManagerEngine::updateMapTypes()
{
    // every map of the loader, a tile's map id is its index there
    const auto loader = TileLoader::instance();
    const auto &maps = loader ? loader->maps() : TileMaps::all();
    const auto cameraCaps = cameraCapabilities();
    const QByteArray pname("default");
    QList<QGeoMapType> mapTypes;
    for (int i = 0; i < maps.size(); ++i) {
        const auto &map = maps.at(i);
        if (map.hidden)
            continue;
        mapTypes << QGeoMapType(mapStyle(map), map.id(), map.title, false, map.night, i, pname, cameraCaps);
    }
    setSupportedMapTypes(mapTypes);
}

QGeoMap *GeoTiledMappingManagerEngine::createMap()
{
    return new GeoTiledMap(this);
}
