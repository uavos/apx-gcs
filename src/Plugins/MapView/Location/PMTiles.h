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

// PMTiles version 3 archive: a map of tiles in one file, read only.
// https://github.com/protomaps/PMTiles/blob/main/spec/v3/spec.md
class PMTiles
{
public:
    explicit PMTiles(const QString &path);

    // reads the header, the root directory and the metadata
    bool open();
    QString error() const { return _error; }
    QString path() const { return _file.fileName(); }

    enum TileType {
        Unknown = 0,
        Mvt = 1,
        Png = 2,
        Jpeg = 3,
        Webp = 4,
        Avif = 5,
        Mlt = 6,
    };
    int tileType() const { return _tileType; }
    // images, a map view draws as they are; not vector tiles
    bool raster() const { return _tileType >= Png && _tileType <= Avif; }
    QString tileTypeName() const;

    int minZoom() const { return _minZoom; }
    int maxZoom() const { return _maxZoom; }

    // from the metadata of the archive, empty when it says none
    QString name() const { return _name; }
    QString attribution() const { return _attribution; }

    // a tile as the archive has it, empty where it has none
    QByteArray tile(int zoom, quint32 x, quint32 y);

    // position of a tile on the Hilbert curves of all zooms
    static quint64 tileId(int zoom, quint32 x, quint32 y);

private:
    QFile _file;
    QString _error;

    enum Compression {
        CompressionUnknown = 0,
        None = 1,
        Gzip = 2,
        Brotli = 3,
        Zstd = 4,
    };

    quint64 _leafOffset{};
    quint64 _tileOffset{};
    int _internalCompression{};
    int _tileCompression{};
    int _tileType{};
    int _minZoom{};
    int _maxZoom{};
    QString _name;
    QString _attribution;

    struct Entry
    {
        quint64 id;
        quint64 offset;
        quint32 length;
        quint32 run; // tiles the entry is for, 0 for a leaf directory
    };
    QList<Entry> _root;
    QCache<quint64, QList<Entry>> _leaves; // by offset

    QByteArray read(quint64 offset, quint64 length);
    // false where the compression is not one read here
    static bool decompress(int compression, const QByteArray &data, QByteArray *out);
    static bool directory(const QByteArray &data, QList<Entry> *entries);
};
