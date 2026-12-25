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

// Tiles kept on disk are held to a limit by when they were looked at last: the access time
// of a tile file, which the loader sets as a tile is shown from disk.
namespace TileCache {

struct Result
{
    qint64 size{};  // [bytes] of the folder, after the tiles were removed
    int files{};    // tiles found
    qint64 freed{}; // [bytes] removed
    int removed{};  // tiles removed
};

// Over the limit, the tiles looked at the longest ago are removed until there is room again.
// Runs in a worker thread, filesystem only. No limit when it is zero.
Result trim(const QString &folder, qint64 limit);

// A tile is being shown from its file, open for reading: marked as looked at now.
// Not more than once a day a file, and whatever the system does on reading
// (a disk may be mounted to keep no access times).
void looked(QFile &file);

} // namespace TileCache
