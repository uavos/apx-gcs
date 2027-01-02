/*
 * APX Autopilot project <http://docs.uavos.com>
 *
 * Copyright (c) 2003-2026, Aliaksei Stratsilatau <sa@uavos.com>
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
#include <cmath>

// The 3D map is drawn of the same tiles as the flat one: positions are kept in the plane
// of the web mercator projection, in metres at the equator, x to the east and y to the north.
// A scene is that plane around the point looked at, scaled to metres at its latitude,
// with heights above the sea as z.
namespace map3d {

constexpr double EarthRadius = 6378137.0;
constexpr double WorldSize = 2.0 * 3.14159265358979323846 * EarthRadius;
constexpr double LatMax = 85.05112878;

inline double mercX(double lon)
{
    return EarthRadius * qDegreesToRadians(lon);
}
inline double mercY(double lat)
{
    lat = qBound(-LatMax, lat, LatMax);
    return EarthRadius * std::log(std::tan(M_PI / 4 + qDegreesToRadians(lat) / 2));
}
inline double mercLon(double x)
{
    return qRadiansToDegrees(x / EarthRadius);
}
inline double mercLat(double y)
{
    return qRadiansToDegrees(2 * std::atan(std::exp(y / EarthRadius)) - M_PI / 2);
}
// metres on the ground of a metre of the plane
inline double mercScale(double y)
{
    return 1.0 / std::cosh(y / EarthRadius);
}

struct TileId
{
    int z{-1};
    int x{};
    int y{};

    TileId() = default;
    TileId(int z, int x, int y)
        : z(z)
        , x(x)
        , y(y)
    {}

    bool valid() const { return z >= 0; }
    bool operator==(const TileId &o) const { return z == o.z && x == o.x && y == o.y; }

    // as the tile is named by the tiles loader, without its map
    quint64 key() const { return ((quint64) z << 48) | ((quint64) x << 24) | (quint64) y; }

    double size() const { return std::ldexp(WorldSize, -z); }
    double west() const { return -WorldSize / 2 + x * size(); }
    double north() const { return WorldSize / 2 - y * size(); }

    TileId child(int i) const { return TileId(z + 1, x * 2 + (i & 1), y * 2 + (i >> 1)); }

    // the tile of the zoom that has the point
    static TileId at(int z, double mx, double my)
    {
        const int n = 1 << z;
        const double s = std::ldexp(WorldSize, -z);
        return TileId(z,
                      qBound(0, (int) std::floor((mx + WorldSize / 2) / s), n - 1),
                      qBound(0, (int) std::floor((WorldSize / 2 - my) / s), n - 1));
    }
};

} // namespace map3d
