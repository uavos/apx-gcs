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
#include "SparklineItem.h"

#include <QSGGeometry>
#include <QSGGeometryNode>
#include <QSGVertexColorMaterial>

#include <algorithm>
#include <cmath>

namespace {

// root node: child 0 = area below the line (triangle strip),
// child 1 = feathered line (indexed triangles, 4 vertices across the line)
class SparklineNode : public QSGNode
{
public:
    SparklineNode()
    {
        auto *fg = new QSGGeometry(QSGGeometry::defaultAttributes_ColoredPoint2D(), 0);
        fg->setDrawingMode(QSGGeometry::DrawTriangleStrip);
        init(m_fill, fg);

        auto *lg = new QSGGeometry(QSGGeometry::defaultAttributes_ColoredPoint2D(),
                                   0,
                                   0,
                                   QSGGeometry::UnsignedShortType);
        lg->setDrawingMode(QSGGeometry::DrawTriangles);
        init(m_line, lg);
    }
    QSGGeometryNode *fill() { return &m_fill; }
    QSGGeometryNode *line() { return &m_line; }

    void clear()
    {
        m_fill.geometry()->allocate(0);
        m_line.geometry()->allocate(0, 0);
        markGeometryDirty();
    }
    void markGeometryDirty()
    {
        m_fill.markDirty(QSGNode::DirtyGeometry);
        m_line.markDirty(QSGNode::DirtyGeometry);
    }

private:
    void init(QSGGeometryNode &n, QSGGeometry *g)
    {
        n.setGeometry(g);
        n.setFlag(QSGNode::OwnsGeometry);
        n.setMaterial(new QSGVertexColorMaterial);
        n.setFlag(QSGNode::OwnsMaterial);
        n.setFlag(QSGNode::OwnedByParent, false); // member of this node
        appendChildNode(&n);
    }

    QSGGeometryNode m_fill;
    QSGGeometryNode m_line;
};

// vertex colors of QSGVertexColorMaterial are premultiplied
inline void setVertex(QSGGeometry::ColoredPoint2D &v, double x, double y, const QColor &c, double alpha)
{
    const double a = std::clamp(alpha * c.alphaF(), 0.0, 1.0);
    v.set(static_cast<float>(x),
          static_cast<float>(y),
          static_cast<uchar>(std::lround(c.red() * a)),
          static_cast<uchar>(std::lround(c.green() * a)),
          static_cast<uchar>(std::lround(c.blue() * a)),
          static_cast<uchar>(std::lround(255.0 * a)));
}

} // namespace

SparklineItem::SparklineItem(QQuickItem *parent)
    : QQuickItem(parent)
{
    setFlag(ItemHasContents, true);
    m_timer.setTimerType(Qt::CoarseTimer);
    connect(&m_timer, &QTimer::timeout, this, &SparklineItem::sample);

    m_clock.start();
    m_rateTimer.setTimerType(Qt::CoarseTimer);
    m_rateTimer.setInterval(250);
    connect(&m_rateTimer, &QTimer::timeout, this, &SparklineItem::updateRate);
}

void SparklineItem::componentComplete()
{
    QQuickItem::componentComplete();
    updateTimer();
    m_rateTimer.start();
}

// The history timer does not run faster than this [ms], so a window shorter than
// resolution * minInterval keeps fewer points: the points are always `step` apart.
static constexpr int minInterval = 20;

int SparklineItem::capacity() const
{
    const auto fastest = static_cast<qint64>(std::floor(m_window * 1000.0 / minInterval + 1e-6));
    return static_cast<int>(std::clamp<qint64>(fastest, 2, m_resolution));
}

void SparklineItem::updateTimer()
{
    if (!isComponentComplete())
        return;
    if (!m_running || m_window <= 0 || m_resolution < 2) {
        m_timer.stop();
        return;
    }
    const int interval = std::max(minInterval, static_cast<int>(std::lround(step() * 1000.0)));
    if (m_timer.isActive() && m_timer.interval() == interval)
        return;
    m_timer.start(interval);
}

void SparklineItem::setValue(double v)
{
    if (!std::isfinite(v))
        return; // keep the last valid value
    m_bucketSum += v;
    m_bucketCount++;
    if (v == m_value)
        return;

    // value changes for the rate: not more than 200 per window
    const qint64 now = m_clock.elapsed();
    const qint64 gap = std::max<qint64>(20, std::llround(m_rateWindow * 1000.0 / 200.0));
    if (m_changes.size() >= 2 && now - m_changes.last().time < gap)
        m_changes.last().value = v;
    else
        m_changes.append({now, v});

    m_value = v;
    emit valueChanged();
    emit deltaChanged();
    markDirty();
}

// one history bucket has passed
void SparklineItem::sample()
{
    if (!std::isfinite(m_value))
        return;
    const double v = m_bucketCount > 0 ? m_bucketSum / m_bucketCount : m_value;
    m_bucketSum = 0;
    m_bucketCount = 0;

    const auto size = m_samples.size();
    m_samples.append(v);
    while (m_samples.size() > capacity())
        m_samples.removeFirst();
    if (size != m_samples.size())
        emit countChanged();
    emit deltaChanged();
    markDirty();
}

void SparklineItem::clear()
{
    // the current value is kept: its binding may have been updated already
    m_bucketSum = 0;
    m_bucketCount = 0;
    const bool hadSamples = !m_samples.isEmpty();
    m_samples.clear();
    m_changes.clear(); // starts again from the value known at the next rate update
    if (m_timer.isActive())
        m_timer.start(); // restart the current bucket
    if (hadSamples)
        emit countChanged();
    emit deltaChanged();
    if (std::isfinite(m_rate)) {
        m_rate = qQNaN();
        emit rateChanged();
    }
    markDirty();
}

void SparklineItem::setRateWindow(double v)
{
    if (!(v > 0) || qFuzzyCompare(m_rateWindow, v))
        return;
    m_rateWindow = v;
    emit rateWindowChanged();
    updateRate();
}

// rate = (value now - value at the window start) / window. While less than the
// window is known the rate is taken over the known time, from one second of data.
void SparklineItem::updateRate()
{
    double rate = qQNaN();
    if (std::isfinite(m_value)) {
        const qint64 now = m_clock.elapsed();
        const qint64 window = std::max<qint64>(1, std::llround(m_rateWindow * 1000.0));
        if (m_changes.isEmpty())
            m_changes.append({now, m_value});
        // keep one change at or before the window start: the value held at that moment
        while (m_changes.size() >= 2 && m_changes[1].time <= now - window)
            m_changes.removeFirst();
        const Change &base = m_changes.first();
        const qint64 span = std::min(window, now - base.time);
        if (span >= std::min<qint64>(window, 1000))
            rate = (m_value - base.value) * 1000.0 / span;
    }
    if (rate == m_rate || (std::isnan(rate) && std::isnan(m_rate)))
        return;
    m_rate = rate;
    emit rateChanged();
}

QVariantMap SparklineItem::history() const
{
    QVariantList samples;
    samples.reserve(m_samples.size());
    for (const double v : m_samples)
        samples.append(v);
    // value changes of the rate window as pairs of age [ms] and value
    QVariantList changes;
    const qint64 now = m_clock.elapsed();
    for (const auto &c : m_changes) {
        changes.append(now - c.time);
        changes.append(c.value);
    }
    return {{"step", step()},
            {"samples", samples},
            {"rate", changes}};
}

void SparklineItem::setHistory(const QVariantMap &v)
{
    const double oldStep = v.value("step").toDouble();
    QList<double> samples;
    for (const auto &s : v.value("samples").toList()) {
        const double d = s.toDouble();
        if (std::isfinite(d))
            samples.append(d);
    }
    samples = resampled(samples, oldStep); // nothing without a valid step

    m_changes.clear();
    const QVariantList changes = v.value("rate").toList();
    const qint64 now = m_clock.elapsed();
    for (qsizetype i = 0; i + 1 < changes.size(); i += 2) {
        const double value = changes.at(i + 1).toDouble();
        if (std::isfinite(value))
            m_changes.append({now - changes.at(i).toLongLong(), value});
    }
    if (std::isfinite(m_value) && !m_changes.isEmpty() && m_changes.last().value != m_value)
        m_changes.append({now, m_value});
    updateRate();

    const auto size = m_samples.size();
    m_samples = samples;
    m_bucketSum = 0;
    m_bucketCount = 0;
    if (m_timer.isActive())
        m_timer.start(); // restart the current bucket
    if (size != m_samples.size())
        emit countChanged();
    emit deltaChanged();
    markDirty();
}

// The newest sample stays the newest, older ones are linearly interpolated at the
// new time step. History that does not fit into the window is dropped.
QList<double> SparklineItem::resampled(const QList<double> &samples, double oldStep) const
{
    const double newStep = step();
    const int size = capacity();
    if (samples.isEmpty() || !(oldStep > 0) || !(newStep > 0))
        return {};
    if (qFuzzyCompare(oldStep, newStep))
        return samples.size() > size ? samples.last(size) : samples;

    const qsizetype last = samples.size() - 1;
    const double age = last * oldStep; // of the oldest sample relative to the newest
    const qsizetype count = std::min<qsizetype>(size,
                                                static_cast<qsizetype>(std::floor(age / newStep)) + 1);
    QList<double> out(count);
    for (qsizetype j = 0; j < count; ++j) {
        const double pos = j * newStep / oldStep; // samples back from the newest
        const qsizetype i0 = std::min<qsizetype>(last, static_cast<qsizetype>(std::floor(pos)));
        const qsizetype i1 = std::min<qsizetype>(last, i0 + 1);
        const double k = pos - i0;
        out[count - 1 - j] = samples[last - i0] * (1.0 - k) + samples[last - i1] * k;
    }
    return out;
}

double SparklineItem::delta() const
{
    if (m_samples.isEmpty() || !std::isfinite(m_value))
        return qQNaN();
    return m_value - m_samples.first();
}

double SparklineItem::span() const
{
    return step() * m_samples.size();
}

void SparklineItem::setWindow(double v)
{
    if (!(v > 0))
        return;
    v = std::max(v, 2 * minInterval / 1000.0); // two history points at least
    if (qFuzzyCompare(m_window, v))
        return;
    const double oldStep = step();
    m_window = v;
    emit windowChanged();
    m_samples = resampled(m_samples, oldStep);
    emit countChanged();
    emit deltaChanged();
    updateTimer();
    markDirty();
}

void SparklineItem::setResolution(int v)
{
    v = std::clamp(v, 2, 4000);
    if (m_resolution == v)
        return;
    const double oldStep = step();
    m_resolution = v;
    emit resolutionChanged();
    m_samples = resampled(m_samples, oldStep);
    emit countChanged();
    emit deltaChanged();
    updateTimer();
    markDirty();
}

void SparklineItem::setRunning(bool v)
{
    if (m_running == v)
        return;
    m_running = v;
    emit runningChanged();
    updateTimer();
}

void SparklineItem::setMinimumSpan(double v)
{
    if (!(v >= 0) || qFuzzyCompare(m_minimumSpan + 1.0, v + 1.0))
        return;
    m_minimumSpan = v;
    emit minimumSpanChanged();
    markDirty();
}

void SparklineItem::setColor(const QColor &v)
{
    if (m_color == v)
        return;
    m_color = v;
    emit colorChanged();
    markDirty();
}

void SparklineItem::setLineWidth(double v)
{
    if (!(v > 0) || qFuzzyCompare(m_lineWidth, v))
        return;
    m_lineWidth = v;
    emit lineWidthChanged();
    markDirty();
}

void SparklineItem::setFillOpacity(double v)
{
    v = std::clamp(v, 0.0, 1.0);
    if (qFuzzyCompare(m_fillOpacity + 1.0, v + 1.0))
        return;
    m_fillOpacity = v;
    emit fillOpacityChanged();
    markDirty();
}

void SparklineItem::markDirty()
{
    m_dirty = true;
    update();
}

void SparklineItem::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size())
        markDirty();
}

QSGNode *SparklineItem::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *)
{
    auto *node = static_cast<SparklineNode *>(oldNode);
    if (!node) {
        node = new SparklineNode;
        m_dirty = true;
    }
    if (!m_dirty)
        return node;
    m_dirty = false;

    const double w = width();
    const double h = height();
    const int history = static_cast<int>(m_samples.size());
    if (!std::isfinite(m_value) || w <= 0 || h <= 0 || (history + 2) * 4 > 65535) {
        node->clear();
        return node;
    }

    // vertical scale
    double lo = m_value;
    double hi = m_value;
    for (const double v : std::as_const(m_samples)) {
        lo = std::min(lo, v);
        hi = std::max(hi, v);
    }
    double range = hi - lo;
    const double minRange = m_minimumSpan > 0 ? m_minimumSpan : 1.0;
    if (range < minRange) {
        // flat or noisy data stays in the middle
        const double mid = (lo + hi) / 2.0;
        lo = mid - minRange / 2.0;
        hi = mid + minRange / 2.0;
        range = minRange;
    }
    const double half = m_lineWidth / 2.0;
    const double pad = std::min(half + 1.0, h / 2.0); // the line is never cut by the item edges
    const double sy = (h - 2.0 * pad) / range;
    const int size = capacity();
    const double step = w / size;

    // the current value is at the right edge, the history goes to the left;
    // the line always starts at the left edge: a short history is extended by its oldest value
    QList<QPointF> pts;
    pts.reserve(history + 2);
    if (history < size) {
        const double oldest = history > 0 ? m_samples.first() : m_value;
        pts.append(QPointF(0, pad + (hi - oldest) * sy));
    }
    for (int i = 0; i < history; ++i)
        pts.append(QPointF(w - (history - i) * step, pad + (hi - m_samples[i]) * sy));
    pts.append(QPointF(w, pad + (hi - m_value) * sy));
    const int n = static_cast<int>(pts.size());

    // area below the line: opacity follows the height above the bottom edge
    QSGGeometry *fg = node->fill()->geometry();
    if (m_fillOpacity > 0) {
        fg->allocate(n * 2);
        auto *fv = fg->vertexDataAsColoredPoint2D();
        for (int i = 0; i < n; ++i) {
            const QPointF &p = pts[i];
            setVertex(fv[i * 2], p.x(), p.y(), m_color, m_fillOpacity * (h - p.y()) / h);
            setVertex(fv[i * 2 + 1], p.x(), h, m_color, 0);
        }
    } else {
        fg->allocate(0);
    }

    // line: a band of constant width along the path normals (limited miter joints),
    // one pixel at each side fades to transparent for antialiasing
    QSGGeometry *lg = node->line()->geometry();
    lg->allocate(n * 4, (n - 1) * 18);
    auto *lv = lg->vertexDataAsColoredPoint2D();
    const double inner = std::max(half - 0.5, 0.0);
    const double outer = half + 0.5;
    const double alpha = half >= 0.5 ? 1.0 : m_lineWidth; // thinner than a pixel: dim instead
    auto normal = [&](int a, int b) {
        const QPointF d = pts[b] - pts[a];
        const double len = std::hypot(d.x(), d.y());
        return len > 0 ? QPointF(-d.y() / len, d.x() / len) : QPointF(0, 1);
    };
    for (int i = 0; i < n; ++i) {
        QPointF nrm;
        double scale = 1.0;
        if (i == 0) {
            nrm = normal(0, 1);
        } else if (i == n - 1) {
            nrm = normal(n - 2, n - 1);
        } else {
            const QPointF n0 = normal(i - 1, i);
            const QPointF n1 = normal(i, i + 1);
            const QPointF m = n0 + n1;
            const double len = std::hypot(m.x(), m.y());
            if (len > 1e-6) {
                nrm = m / len;
                const double c = nrm.x() * n0.x() + nrm.y() * n0.y(); // cos of the half angle
                scale = 1.0 / std::max(c, 0.5);
            } else {
                nrm = n0;
            }
        }
        const QPointF &p = pts[i];
        const QPointF o = nrm * (outer * scale);
        const QPointF in = nrm * (inner * scale);
        setVertex(lv[i * 4], p.x() - o.x(), p.y() - o.y(), m_color, 0);
        setVertex(lv[i * 4 + 1], p.x() - in.x(), p.y() - in.y(), m_color, alpha);
        setVertex(lv[i * 4 + 2], p.x() + in.x(), p.y() + in.y(), m_color, alpha);
        setVertex(lv[i * 4 + 3], p.x() + o.x(), p.y() + o.y(), m_color, 0);
    }
    quint16 *idx = lg->indexDataAsUShort();
    for (int i = 0; i < n - 1; ++i) {
        for (int k = 0; k < 3; ++k) {
            const quint16 a = static_cast<quint16>(i * 4 + k);
            const quint16 b = a + 1;
            const quint16 c = a + 4;
            const quint16 d = a + 5;
            *idx++ = a;
            *idx++ = b;
            *idx++ = c;
            *idx++ = b;
            *idx++ = d;
            *idx++ = c;
        }
    }

    node->markGeometryDirty();
    return node;
}
