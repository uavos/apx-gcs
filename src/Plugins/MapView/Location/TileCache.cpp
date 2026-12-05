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
#include "TileCache.h"

#define TILE_CACHE_ROOM 80          // [%] of the limit left when tiles are removed
#define TILE_CACHE_LOOKED_AGE 86400 // [s] a tile looked at more often than that is not marked again

TileCache::Result TileCache::trim(const QString &folder, qint64 limit)
{
    struct Tile
    {
        QString path;
        qint64 size;
        qint64 looked;
    };
    QList<Tile> tiles;
    Result result;

    QDirIterator it(folder, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        const auto info = it.fileInfo();
        const auto looked = info.lastRead();
        tiles.append({info.filePath(), info.size(), looked.isValid() ? looked.toSecsSinceEpoch() : 0});
        result.size += info.size();
    }
    result.files = tiles.size();

    if (limit <= 0 || result.size <= limit)
        return result;

    // those nobody looked at for the longest time go first
    std::sort(tiles.begin(), tiles.end(), [](const Tile &a, const Tile &b) {
        return a.looked < b.looked;
    });
    const qint64 room = limit / 100 * TILE_CACHE_ROOM;
    for (const auto &tile : std::as_const(tiles)) {
        if (result.size <= room)
            break;
        if (!QFile::remove(tile.path))
            continue;
        result.size -= tile.size;
        result.freed += tile.size;
        result.removed++;
    }
    return result;
}

void TileCache::looked(QFile &file)
{
    const auto now = QDateTime::currentDateTime();
    const auto before = file.fileTime(QFileDevice::FileAccessTime);
    if (before.isValid() && before.secsTo(now) < TILE_CACHE_LOOKED_AGE)
        return;
    file.setFileTime(now, QFileDevice::FileAccessTime);
}
