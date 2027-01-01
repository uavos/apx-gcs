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
#include "Map3DRenderer.h"

#include <QFile>

namespace {

// light of the hills: from the north-west, as maps are shaded
const QVector3D SunDir = QVector3D(-0.55f, 0.55f, 0.63f).normalized();
constexpr float Ambient = 0.62f;
// the haze far away and the sky over it
const QVector3D ColorHorizon(0.76f, 0.84f, 0.92f);
const QVector3D ColorZenith(0.20f, 0.42f, 0.74f);
// lines behind the ground
constexpr float HiddenOpacity = 0.3f;

constexpr int TerrainUbufSize = 64 + 4 * 16;
constexpr int SkyUbufSize = 64 + 5 * 16;
constexpr int LineUbufSize = 64 + 16;
constexpr int MeshUbufSize = 2 * 64 + 16;

QShader shader(const QString &name)
{
    QFile f(QStringLiteral(":/Map3D/shaders/") + name + QStringLiteral(".qsb"));
    if (!f.open(QIODevice::ReadOnly)) {
        qWarning() << "Map3D: no shader" << name;
        return {};
    }
    return QShader::fromSerialized(f.readAll());
}

void put(char *dst, const QMatrix4x4 &m)
{
    memcpy(dst, m.constData(), 64);
}
void put(char *dst, float a, float b, float c, float d)
{
    const float v[4] = {a, b, c, d};
    memcpy(dst, v, 16);
}
void put(char *dst, const QVector3D &v, float w = 0)
{
    put(dst, v.x(), v.y(), v.z(), w);
}

} // namespace

Map3DRenderer::Map3DRenderer() = default;

Map3DRenderer::~Map3DRenderer()
{
    releaseAll();
}

void Map3DRenderer::releaseAll()
{
    qDeleteAll(m_tiles);
    m_tiles.clear();
    m_uploads.clear();

    m_terrainPipeline.reset();
    m_skyPipeline.reset();
    for (auto &p : m_linePipeline)
        p.reset();
    for (auto &p : m_meshPipeline)
        p.reset();

    m_terrainLayout.reset();
    m_layoutUbuf.reset();
    m_layoutTexture.reset();
    m_sampler.reset();
    m_indices.reset();
    m_skySrb.reset();
    m_skyUbuf.reset();
    m_skyVertices.reset();
    for (auto &l : m_lines)
        l = Lines();
    for (auto &m : m_mesh)
        m = Mesh();
    m_staticReady = false;
    m_passFormat.clear();
}

void Map3DRenderer::initialize(QRhiCommandBuffer *cb)
{
    Q_UNUSED(cb)
    if (m_rhi != rhi()) {
        releaseAll();
        m_rhi = rhi();
    }
    if (!m_indices)
        createStatic();

    // pipelines are of the target they draw to
    const auto format = renderTarget()->renderPassDescriptor()->serializedFormat();
    const int samples = renderTarget()->sampleCount();
    if (!m_terrainPipeline || format != m_passFormat || samples != m_samples) {
        m_passFormat = format;
        m_samples = samples;
        createPipelines();
    }
}

void Map3DRenderer::createStatic()
{
    const auto stages = QRhiShaderResourceBinding::VertexStage | QRhiShaderResourceBinding::FragmentStage;

    m_indices.reset(m_rhi->newBuffer(QRhiBuffer::Immutable,
                                     QRhiBuffer::IndexBuffer,
                                     Map3DTerrain::IndexCount * sizeof(quint16)));
    m_indices->create();

    m_sampler.reset(m_rhi->newSampler(QRhiSampler::Linear,
                                      QRhiSampler::Linear,
                                      QRhiSampler::Linear,
                                      QRhiSampler::ClampToEdge,
                                      QRhiSampler::ClampToEdge));
    m_sampler->create();

    // what the pipeline of the tiles is made for: every tile has the same of its own
    m_layoutUbuf.reset(m_rhi->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, TerrainUbufSize));
    m_layoutUbuf->create();
    m_layoutTexture.reset(m_rhi->newTexture(QRhiTexture::RGBA8, QSize(1, 1)));
    m_layoutTexture->create();
    m_terrainLayout.reset(m_rhi->newShaderResourceBindings());
    m_terrainLayout->setBindings({
        QRhiShaderResourceBinding::uniformBuffer(0, stages, m_layoutUbuf.get()),
        QRhiShaderResourceBinding::sampledTexture(1,
                                                  QRhiShaderResourceBinding::FragmentStage,
                                                  m_layoutTexture.get(),
                                                  m_sampler.get()),
    });
    m_terrainLayout->create();

    m_skyVertices.reset(m_rhi->newBuffer(QRhiBuffer::Immutable, QRhiBuffer::VertexBuffer, 6 * sizeof(float)));
    m_skyVertices->create();
    m_skyUbuf.reset(m_rhi->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, SkyUbufSize));
    m_skyUbuf->create();
    m_skySrb.reset(m_rhi->newShaderResourceBindings());
    m_skySrb->setBindings({QRhiShaderResourceBinding::uniformBuffer(0, stages, m_skyUbuf.get())});
    m_skySrb->create();

    for (auto &l : m_lines) {
        for (int i = 0; i < 2; ++i) {
            l.ubuf[i].reset(m_rhi->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, LineUbufSize));
            l.ubuf[i]->create();
            l.srb[i].reset(m_rhi->newShaderResourceBindings());
            l.srb[i]->setBindings({QRhiShaderResourceBinding::uniformBuffer(0, stages, l.ubuf[i].get())});
            l.srb[i]->create();
        }
    }
    for (auto &m : m_mesh) {
        m.ubuf.reset(m_rhi->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, MeshUbufSize));
        m.ubuf->create();
        m.srb.reset(m_rhi->newShaderResourceBindings());
        m.srb->setBindings({QRhiShaderResourceBinding::uniformBuffer(0, stages, m.ubuf.get())});
        m.srb->create();
    }
    m_staticReady = false;
}

void Map3DRenderer::createPipelines()
{
    auto pass = renderTarget()->renderPassDescriptor();

    auto make = [&](const char *vert, const char *frag, const QRhiVertexInputLayout &layout, QRhiShaderResourceBindings *srb) {
        auto p = m_rhi->newGraphicsPipeline();
        p->setShaderStages({
            {QRhiShaderStage::Vertex, shader(QString::fromLatin1(vert))},
            {QRhiShaderStage::Fragment, shader(QString::fromLatin1(frag))},
        });
        p->setVertexInputLayout(layout);
        p->setShaderResourceBindings(srb);
        p->setRenderPassDescriptor(pass);
        p->setSampleCount(m_samples);
        p->setCullMode(QRhiGraphicsPipeline::None);
        return p;
    };
    QRhiGraphicsPipeline::TargetBlend blend;
    blend.enable = true;
    blend.srcColor = QRhiGraphicsPipeline::SrcAlpha;
    blend.dstColor = QRhiGraphicsPipeline::OneMinusSrcAlpha;
    // the view stays opaque
    blend.srcAlpha = QRhiGraphicsPipeline::Zero;
    blend.dstAlpha = QRhiGraphicsPipeline::One;

    // ground
    {
        QRhiVertexInputLayout layout;
        layout.setBindings({{Map3DTerrain::VertexSize}});
        layout.setAttributes({
            {0, 0, QRhiVertexInputAttribute::Float3, 0},
            {0, 1, QRhiVertexInputAttribute::Float2, 3 * sizeof(float)},
        });
        m_terrainPipeline.reset(make("terrain.vert", "terrain.frag", layout, m_terrainLayout.get()));
        m_terrainPipeline->setDepthTest(true);
        m_terrainPipeline->setDepthWrite(true);
        m_terrainPipeline->create();
    }
    // sky
    {
        QRhiVertexInputLayout layout;
        layout.setBindings({{2 * sizeof(float)}});
        layout.setAttributes({{0, 0, QRhiVertexInputAttribute::Float2, 0}});
        m_skyPipeline.reset(make("sky.vert", "sky.frag", layout, m_skySrb.get()));
        m_skyPipeline->create();
    }
    // lines
    {
        QRhiVertexInputLayout layout;
        layout.setBindings({{Map3DView::LineVertexSize}});
        layout.setAttributes({
            {0, 0, QRhiVertexInputAttribute::Float3, 0},
            {0, 1, QRhiVertexInputAttribute::Float3, 3 * sizeof(float)},
            {0, 2, QRhiVertexInputAttribute::Float4, 6 * sizeof(float)},
            {0, 3, QRhiVertexInputAttribute::Float4, 10 * sizeof(float)},
        });
        for (int i = 0; i < 2; ++i) {
            auto &p = m_linePipeline[i];
            p.reset(make("line.vert", "line.frag", layout, m_lines[0].srb[i].get()));
            p->setTargetBlends({blend});
            if (i == 1) {
                p->setDepthTest(true);
                p->setDepthOp(QRhiGraphicsPipeline::LessOrEqual);
                // a line laid on the ground is over it
                p->setDepthBias(-4);
                p->setSlopeScaledDepthBias(-1);
            }
            p->create();
        }
    }
    // bodies
    {
        QRhiVertexInputLayout layout;
        layout.setBindings({{Map3DView::MeshVertexSize}});
        layout.setAttributes({
            {0, 0, QRhiVertexInputAttribute::Float3, 0},
            {0, 1, QRhiVertexInputAttribute::Float3, 3 * sizeof(float)},
            {0, 2, QRhiVertexInputAttribute::Float4, 6 * sizeof(float)},
        });
        for (int i = 0; i < 2; ++i) {
            auto &p = m_meshPipeline[i];
            p.reset(make("mesh.vert", "mesh.frag", layout, m_mesh[0].srb.get()));
            p->setDepthTest(true);
            p->setDepthWrite(i == 0);
            if (i == 1)
                p->setTargetBlends({blend});
            p->create();
        }
    }
}

void Map3DRenderer::synchronize(QQuickRhiItem *item)
{
    auto view = static_cast<Map3DView *>(item);

    // tiles that are no more
    for (auto key : std::as_const(view->m_dropped))
        delete m_tiles.take(key);
    view->m_dropped.clear();

    m_frame = view->m_frame;

    // tiles not drawn before: their data is taken over, the picture is kept here only
    bool lost = false;
    for (auto it = m_frame.tiles.begin(); it != m_frame.tiles.end();) {
        const auto &tile = it->tile;
        const quint64 key = tile->id.key();
        const Tile *have = m_tiles.value(key);
        if (have && have->serial == tile->serial) {
            ++it;
            continue;
        }
        bool queued = false;
        for (const auto &u : std::as_const(m_uploads))
            queued |= u.key == key && u.serial == tile->serial;
        if (queued) {
            ++it;
            continue;
        }
        if (tile->mips.isEmpty()) {
            // given to a renderer that is no more
            lost = true;
            it = m_frame.tiles.erase(it);
            continue;
        }
        m_uploads.append({key, tile->serial, tile->vertices, tile->mips});
        tile->mips.clear();
        ++it;
    }
    if (lost)
        QMetaObject::invokeMethod(view, "reload", Qt::QueuedConnection);

    for (int i = 0; i < Map3DFrame::LinesCount; ++i) {
        auto &l = m_lines[i];
        if (l.revision != m_frame.lines[i].revision || !l.vertices) {
            l.revision = m_frame.lines[i].revision;
            l.dirty = true;
        }
    }
    for (int i = 0; i < Map3DFrame::MeshCount; ++i) {
        auto &m = m_mesh[i];
        if (m.revision != m_frame.mesh[i].revision || !m.vertices) {
            m.revision = m_frame.mesh[i].revision;
            m.dirty = true;
        }
    }
}

// the buffer is made anew when the data does not fit
bool Map3DRenderer::updateBuffer(std::unique_ptr<QRhiBuffer> &buffer, const QByteArray &data, QRhiResourceUpdateBatch *u)
{
    if (data.isEmpty())
        return false;
    if (!buffer || buffer->size() < (quint32) data.size()) {
        // with room to grow
        const quint32 size = qMax<quint32>(4096, data.size() + data.size() / 2);
        if (!buffer) {
            buffer.reset(m_rhi->newBuffer(QRhiBuffer::Static, QRhiBuffer::VertexBuffer, size));
        } else {
            buffer->setSize(size);
        }
        if (!buffer->create())
            return false;
    }
    u->uploadStaticBuffer(buffer.get(), 0, data.size(), data.constData());
    return true;
}

void Map3DRenderer::render(QRhiCommandBuffer *cb)
{
    QRhiResourceUpdateBatch *u = m_rhi->nextResourceUpdateBatch();
    const auto stages = QRhiShaderResourceBinding::VertexStage | QRhiShaderResourceBinding::FragmentStage;
    const QMatrix4x4 corr = m_rhi->clipSpaceCorrMatrix();
    const QSize px = renderTarget()->pixelSize();

    if (!m_staticReady) {
        m_staticReady = true;
        u->uploadStaticBuffer(m_indices.get(), Map3DTerrain::indices().constData());
        // a triangle over all of the view
        const float sky[] = {-1, -1, 3, -1, -1, 3};
        u->uploadStaticBuffer(m_skyVertices.get(), sky);
    }

    // tiles new to this renderer
    for (auto &up : m_uploads) {
        if (up.mips.isEmpty() || up.vertices.isEmpty())
            continue;
        Tile *t = m_tiles.value(up.key);
        if (!t) {
            t = new Tile;
            m_tiles.insert(up.key, t);
            // not immutable: a tile loaded anew is put into the same buffer
            t->vertices.reset(m_rhi->newBuffer(QRhiBuffer::Static, QRhiBuffer::VertexBuffer, up.vertices.size()));
            t->vertices->create();
            t->ubuf.reset(m_rhi->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, TerrainUbufSize));
            t->ubuf->create();
        } else {
            // loaded anew: the same grid size, another picture maybe
            t->srb.reset();
            t->texture.reset();
        }
        const QSize size = up.mips.first().size();
        t->texture.reset(m_rhi->newTexture(QRhiTexture::RGBA8,
                                           size,
                                           1,
                                           up.mips.size() > 1 ? QRhiTexture::MipMapped : QRhiTexture::Flags()));
        t->texture->create();
        t->srb.reset(m_rhi->newShaderResourceBindings());
        t->srb->setBindings({
            QRhiShaderResourceBinding::uniformBuffer(0, stages, t->ubuf.get()),
            QRhiShaderResourceBinding::sampledTexture(1,
                                                      QRhiShaderResourceBinding::FragmentStage,
                                                      t->texture.get(),
                                                      m_sampler.get()),
        });
        t->srb->create();
        t->serial = up.serial;

        u->uploadStaticBuffer(t->vertices.get(), up.vertices.constData());
        QList<QRhiTextureUploadEntry> entries;
        for (int level = 0; level < up.mips.size(); ++level)
            entries.append(QRhiTextureUploadEntry(0, level, QRhiTextureSubresourceUploadDescription(up.mips.at(level))));
        QRhiTextureUploadDescription desc;
        desc.setEntries(entries.cbegin(), entries.cend());
        u->uploadTexture(t->texture.get(), desc);
    }
    m_uploads.clear();

    // sky
    {
        char data[SkyUbufSize];
        put(data, corr);
        put(data + 64, m_frame.right);
        put(data + 80, m_frame.up);
        put(data + 96, m_frame.forward);
        put(data + 112, ColorHorizon);
        put(data + 128, ColorZenith);
        u->updateDynamicBuffer(m_skyUbuf.get(), 0, SkyUbufSize, data);
    }

    // ground
    const QMatrix4x4 viewProj = corr * m_frame.viewProj;
    QList<QPair<Tile *, int>> tiles;
    for (const auto &ft : std::as_const(m_frame.tiles)) {
        Tile *t = m_tiles.value(ft.tile->id.key());
        if (!t || !t->srb)
            continue;
        char data[TerrainUbufSize];
        put(data, viewProj);
        put(data + 64, ft.x, ft.y, ft.size, m_frame.heightScale);
        put(data + 80, SunDir, Ambient);
        put(data + 96, ColorHorizon, m_frame.fog);
        put(data + 112, ft.parts & 1, (ft.parts >> 1) & 1, (ft.parts >> 2) & 1, (ft.parts >> 3) & 1);
        u->updateDynamicBuffer(t->ubuf.get(), 0, TerrainUbufSize, data);
        tiles.append({t, 0});
    }

    // lines
    for (int i = 0; i < Map3DFrame::LinesCount; ++i) {
        auto &l = m_lines[i];
        const auto &fl = m_frame.lines[i];
        if (l.dirty) {
            l.dirty = false;
            l.count = updateBuffer(l.vertices, fl.vertices, u) ? fl.vertices.size() / Map3DView::LineVertexSize : 0;
        }
        const QMatrix4x4 mvp = viewProj * fl.model;
        for (int pass = 0; pass < 2; ++pass) {
            char data[LineUbufSize];
            put(data, mvp);
            put(data + 64, px.width() / 2.f, px.height() / 2.f, m_frame.nearPlane, pass == 0 ? HiddenOpacity : 1.f);
            u->updateDynamicBuffer(l.ubuf[pass].get(), 0, LineUbufSize, data);
        }
    }

    // bodies
    const QMatrix4x4 viewProjFlat = corr * m_frame.viewProjFlat;
    for (int i = 0; i < Map3DFrame::MeshCount; ++i) {
        auto &m = m_mesh[i];
        const auto &fm = m_frame.mesh[i];
        if (m.dirty) {
            m.dirty = false;
            m.count = updateBuffer(m.vertices, fm.vertices, u) ? fm.vertices.size() / Map3DView::MeshVertexSize : 0;
        }
        char data[MeshUbufSize];
        put(data, (fm.flat ? viewProjFlat : viewProj) * fm.model);
        put(data + 64, fm.model);
        // the curtain is of one colour, whatever side the sun is on; the walls of a zone
        // differ a little by it, to be seen as a body
        put(data + 128, SunDir, i == Map3DFrame::Curtain ? 1.f : i == Map3DFrame::ZoneBodies ? 0.8f : 0.68f);
        u->updateDynamicBuffer(m.ubuf.get(), 0, MeshUbufSize, data);
    }

    cb->beginPass(renderTarget(),
                  QColor::fromRgbF(ColorHorizon.x(), ColorHorizon.y(), ColorHorizon.z()),
                  {1.0f, 0},
                  u);
    cb->setViewport({0, 0, (float) px.width(), (float) px.height()});

    cb->setGraphicsPipeline(m_skyPipeline.get());
    cb->setShaderResources(m_skySrb.get());
    {
        const QRhiCommandBuffer::VertexInput in(m_skyVertices.get(), 0);
        cb->setVertexInput(0, 1, &in);
        cb->draw(3);
    }

    if (!tiles.isEmpty()) {
        cb->setGraphicsPipeline(m_terrainPipeline.get());
        for (const auto &t : std::as_const(tiles)) {
            cb->setShaderResources(t.first->srb.get());
            const QRhiCommandBuffer::VertexInput in(t.first->vertices.get(), 0);
            cb->setVertexInput(0, 1, &in, m_indices.get(), 0, QRhiCommandBuffer::IndexUInt16);
            cb->drawIndexed(Map3DTerrain::IndexCount);
        }
    }

    // the zones and the curtain under the path flown, before the lines over them
    auto drawMesh = [&](int i, int pipeline) {
        const auto &m = m_mesh[i];
        if (!m_frame.mesh[i].visible || m.count == 0)
            return;
        cb->setGraphicsPipeline(m_meshPipeline[pipeline].get());
        cb->setShaderResources(m.srb.get());
        const QRhiCommandBuffer::VertexInput in(m.vertices.get(), 0);
        cb->setVertexInput(0, 1, &in);
        cb->draw(m.count);
    };
    drawMesh(Map3DFrame::ZoneBodies, 1);
    drawMesh(Map3DFrame::Curtain, 1);

    for (int pass = 0; pass < 2; ++pass) {
        bool set = false;
        for (const auto &l : m_lines) {
            if (l.count == 0)
                continue;
            if (!set) {
                cb->setGraphicsPipeline(m_linePipeline[pass].get());
                set = true;
            }
            cb->setShaderResources(l.srb[pass].get());
            const QRhiCommandBuffer::VertexInput in(l.vertices.get(), 0);
            cb->setVertexInput(0, 1, &in);
            cb->draw(l.count);
        }
    }

    drawMesh(Map3DFrame::Models, 0);
    drawMesh(Map3DFrame::Aircraft, 0);

    cb->endPass();
}
