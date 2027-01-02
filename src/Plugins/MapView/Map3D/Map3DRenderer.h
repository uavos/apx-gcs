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

#include "Map3DView.h"

#include <QQuickRhiItem>
#include <rhi/qrhi.h>

#include <memory>

// Draws a frame of the 3D map: the sky, the ground in tiles, lines, coloured bodies
class Map3DRenderer : public QQuickRhiItemRenderer
{
public:
    Map3DRenderer();
    ~Map3DRenderer() override;

protected:
    void initialize(QRhiCommandBuffer *cb) override;
    void synchronize(QQuickRhiItem *item) override;
    void render(QRhiCommandBuffer *cb) override;

private:
    QRhi *m_rhi{};
    int m_samples{};
    QVector<quint32> m_passFormat;

    Map3DFrame m_frame;

    // shared by the tiles
    std::unique_ptr<QRhiBuffer> m_indices;
    std::unique_ptr<QRhiSampler> m_sampler;
    std::unique_ptr<QRhiBuffer> m_layoutUbuf;
    std::unique_ptr<QRhiTexture> m_layoutTexture;
    std::unique_ptr<QRhiShaderResourceBindings> m_terrainLayout;
    std::unique_ptr<QRhiGraphicsPipeline> m_terrainPipeline;
    bool m_staticReady{};

    struct Tile
    {
        std::unique_ptr<QRhiBuffer> vertices;
        std::unique_ptr<QRhiBuffer> ubuf;
        std::unique_ptr<QRhiTexture> texture;
        std::unique_ptr<QRhiShaderResourceBindings> srb;
        quint32 serial{};
    };
    QHash<quint64, Tile *> m_tiles;
    struct Upload
    {
        quint64 key;
        quint32 serial;
        QByteArray vertices;
        QList<QImage> mips;
    };
    QList<Upload> m_uploads;

    // sky
    std::unique_ptr<QRhiBuffer> m_skyVertices;
    std::unique_ptr<QRhiBuffer> m_skyUbuf;
    std::unique_ptr<QRhiShaderResourceBindings> m_skySrb;
    std::unique_ptr<QRhiGraphicsPipeline> m_skyPipeline;

    // lines: drawn faint where the ground hides them, then as they are where it does not
    struct Lines
    {
        std::unique_ptr<QRhiBuffer> vertices;
        std::unique_ptr<QRhiBuffer> ubuf[2];
        std::unique_ptr<QRhiShaderResourceBindings> srb[2];
        quint32 revision{};
        bool dirty{};
        int count{};
    };
    Lines m_lines[Map3DFrame::LinesCount];
    std::unique_ptr<QRhiGraphicsPipeline> m_linePipeline[2];

    struct Mesh
    {
        std::unique_ptr<QRhiBuffer> vertices;
        std::unique_ptr<QRhiBuffer> ubuf;
        std::unique_ptr<QRhiShaderResourceBindings> srb;
        quint32 revision{};
        bool dirty{};
        int count{};
    };
    Mesh m_mesh[Map3DFrame::MeshCount];
    std::unique_ptr<QRhiGraphicsPipeline> m_meshPipeline[2]; // solid, see-through

    void releaseAll();
    void createStatic();
    void createPipelines();
    bool updateBuffer(std::unique_ptr<QRhiBuffer> &buffer, const QByteArray &data, QRhiResourceUpdateBatch *u);
};
