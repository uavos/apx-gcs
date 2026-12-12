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
#include "PMTiles.h"

#include <zlib.h>

#define PMTILES_HEADER_SIZE 127
#define PMTILES_DEPTH_MAX 4          // directories from the root to a tile
#define PMTILES_SECTION_MAX (64 << 20) // [bytes] a directory or a tile is never that large

PMTiles::PMTiles(const QString &path)
    : _file(path)
    , _leaves(32)
{}

QString PMTiles::tileTypeName() const
{
    switch (_tileType) {
    case Mvt:
        return "mvt";
    case Png:
        return "png";
    case Jpeg:
        return "jpeg";
    case Webp:
        return "webp";
    case Avif:
        return "avif";
    case Mlt:
        return "mlt";
    }
    return "unknown";
}

template<typename T>
static T field(const QByteArray &data, int offset)
{
    return qFromLittleEndian<T>(data.constData() + offset);
}

bool PMTiles::open()
{
    _error.clear();
    _root.clear();
    _leaves.clear();

    if (!_file.isOpen() && !_file.open(QIODevice::ReadOnly)) {
        _error = _file.errorString();
        return false;
    }

    const auto header = read(0, PMTILES_HEADER_SIZE);
    if (header.size() != PMTILES_HEADER_SIZE || !header.startsWith("PMTiles")) {
        _error = QObject::tr("Not a PMTiles file");
        return false;
    }
    if (quint8(header.at(7)) != 3) {
        _error = QObject::tr("PMTiles version %1 is not supported").arg(quint8(header.at(7)));
        return false;
    }

    const auto rootOffset = field<quint64>(header, 8);
    const auto rootLength = field<quint64>(header, 16);
    const auto metadataOffset = field<quint64>(header, 24);
    const auto metadataLength = field<quint64>(header, 32);
    _leafOffset = field<quint64>(header, 40);
    _tileOffset = field<quint64>(header, 56);
    _internalCompression = quint8(header.at(97));
    _tileCompression = quint8(header.at(98));
    _tileType = quint8(header.at(99));
    _minZoom = quint8(header.at(100));
    _maxZoom = quint8(header.at(101));

    QByteArray data;
    if (!decompress(_internalCompression, read(rootOffset, rootLength), &data)) {
        _error = QObject::tr("PMTiles compression is not supported");
        return false;
    }
    if (!directory(data, &_root)) {
        _error = QObject::tr("PMTiles directory is damaged");
        return false;
    }

    // what the archive says of itself: none is no reason for no map
    _name.clear();
    _attribution.clear();
    if (metadataLength > 0 && decompress(_internalCompression, read(metadataOffset, metadataLength), &data)) {
        const auto metadata = QJsonDocument::fromJson(data).object();
        _name = metadata.value("name").toString();
        _attribution = metadata.value("attribution").toString();
    }
    return true;
}

QByteArray PMTiles::read(quint64 offset, quint64 length)
{
    if (length == 0 || length > PMTILES_SECTION_MAX)
        return {};
    if (!_file.seek(qint64(offset)))
        return {};
    return _file.read(qint64(length));
}

bool PMTiles::decompress(int compression, const QByteArray &data, QByteArray *out)
{
    out->clear();
    switch (compression) {
    default:
        return false;
    case CompressionUnknown:
    case None:
        *out = data;
        return true;
    case Gzip:
        break;
    }
    if (data.isEmpty())
        return false;

    z_stream stream;
    memset(&stream, 0, sizeof(stream));
    // gzip or zlib, as the data says
    if (inflateInit2(&stream, 32 + MAX_WBITS) != Z_OK)
        return false;

    stream.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(data.constData()));
    stream.avail_in = uInt(data.size());

    char buffer[32768];
    int ret = Z_OK;
    while (ret == Z_OK) {
        stream.next_out = reinterpret_cast<Bytef *>(buffer);
        stream.avail_out = sizeof(buffer);
        ret = inflate(&stream, Z_NO_FLUSH);
        if (ret != Z_OK && ret != Z_STREAM_END)
            break;
        out->append(buffer, qsizetype(sizeof(buffer) - stream.avail_out));
        if (out->size() > PMTILES_SECTION_MAX) {
            ret = Z_DATA_ERROR;
            break;
        }
    }
    inflateEnd(&stream);
    if (ret != Z_STREAM_END) {
        out->clear();
        return false;
    }
    return true;
}

// variable-width integer, as of protobuf
static bool varint(const QByteArray &data, qsizetype *pos, quint64 *value)
{
    quint64 v = 0;
    for (int shift = 0; shift < 64; shift += 7) {
        if (*pos >= data.size())
            return false;
        const auto byte = quint8(data.at((*pos)++));
        v |= quint64(byte & 0x7F) << shift;
        if (!(byte & 0x80)) {
            *value = v;
            return true;
        }
    }
    return false;
}

bool PMTiles::directory(const QByteArray &data, QList<Entry> *entries)
{
    entries->clear();
    qsizetype pos = 0;
    quint64 count = 0;
    // an entry takes four bytes at the least: more entries than what is left is no directory
    if (!varint(data, &pos, &count) || count == 0 || count > quint64(data.size() - pos) / 4)
        return false;
    entries->resize(qsizetype(count));

    quint64 v = 0;
    quint64 id = 0;
    for (auto &entry : *entries) {
        if (!varint(data, &pos, &v))
            return false;
        id += v; // the difference to the one before
        entry.id = id;
    }
    for (auto &entry : *entries) {
        if (!varint(data, &pos, &v))
            return false;
        entry.run = quint32(v);
    }
    for (auto &entry : *entries) {
        if (!varint(data, &pos, &v))
            return false;
        entry.length = quint32(v);
    }
    for (qsizetype i = 0; i < entries->size(); ++i) {
        if (!varint(data, &pos, &v))
            return false;
        auto &entry = (*entries)[i];
        if (v == 0 && i > 0) {
            // right after the one before
            const auto &before = entries->at(i - 1);
            entry.offset = before.offset + before.length;
        } else {
            entry.offset = v - 1;
        }
    }
    return true;
}

quint64 PMTiles::tileId(int zoom, quint32 x, quint32 y)
{
    // tiles of the zooms before
    quint64 id = 0;
    for (int z = 0; z < zoom; ++z)
        id += (quint64(1) << z) * (quint64(1) << z);

    // position on the Hilbert curve of the zoom
    qint64 tx = x;
    qint64 ty = y;
    quint64 d = 0;
    for (qint64 s = (qint64(1) << zoom) / 2; s > 0; s /= 2) {
        const qint64 rx = (tx & s) > 0 ? 1 : 0;
        const qint64 ry = (ty & s) > 0 ? 1 : 0;
        d += quint64(s) * quint64(s) * quint64((3 * rx) ^ ry);
        if (ry == 0) {
            if (rx == 1) {
                tx = s - 1 - tx;
                ty = s - 1 - ty;
            }
            std::swap(tx, ty);
        }
    }
    return id + d;
}

QByteArray PMTiles::tile(int zoom, quint32 x, quint32 y)
{
    if (zoom < _minZoom || zoom > _maxZoom || zoom > 31)
        return {};
    if (x >= (quint32(1) << zoom) || y >= (quint32(1) << zoom))
        return {};

    const quint64 id = tileId(zoom, x, y);

    QList<Entry> entries = _root;
    for (int depth = 0; depth < PMTILES_DEPTH_MAX; ++depth) {
        // the last entry that starts at the tile or before it
        auto it = std::upper_bound(entries.constBegin(),
                                   entries.constEnd(),
                                   id,
                                   [](quint64 v, const Entry &entry) { return v < entry.id; });
        if (it == entries.constBegin())
            return {};
        const Entry entry = *(--it);

        if (entry.run > 0) {
            if (id >= entry.id + entry.run)
                return {};
            QByteArray data;
            if (!decompress(_tileCompression, read(_tileOffset + entry.offset, entry.length), &data))
                return {};
            return data;
        }

        // a leaf directory
        if (const auto leaf = _leaves.object(entry.offset)) {
            entries = *leaf;
            continue;
        }
        QByteArray data;
        auto leaf = new QList<Entry>;
        if (!decompress(_internalCompression, read(_leafOffset + entry.offset, entry.length), &data)
            || !directory(data, leaf)) {
            delete leaf;
            return {};
        }
        entries = *leaf;
        _leaves.insert(entry.offset, leaf);
    }
    return {};
}
