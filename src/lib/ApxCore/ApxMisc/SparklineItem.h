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

#include <QColor>
#include <QElapsedTimer>
#include <QList>
#include <QQuickItem>
#include <QTimer>
#include <QVariantMap>

/**
 * Small history chart of one value drawn directly with the Qt Quick scene graph.
 *
 * The item keeps the history itself: the time window is split into `resolution`
 * buckets, every bucket stores the mean of the values received during it (or the
 * last known value when nothing came). The current value is always the right end
 * of the line. The line always spans the whole width: while the history is shorter
 * than the window its oldest value is extended to the left edge.
 *
 * Geometry is rebuilt on the render thread only when the data changes and is
 * drawn by the GPU as two vertex-colored meshes (gradient fill and a feathered
 * line), so a dozen of charts over the map cost next to nothing.
 */
class SparklineItem : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(double value READ value WRITE setValue NOTIFY valueChanged)
    // history length [s]
    Q_PROPERTY(double window READ window WRITE setWindow NOTIFY windowChanged)
    // number of history points kept for the window. A short window keeps fewer:
    // the history is not sampled more often than every 20 ms.
    Q_PROPERTY(int resolution READ resolution WRITE setResolution NOTIFY resolutionChanged)
    // collect the history (the current value is still tracked when false)
    Q_PROPERTY(bool running READ running WRITE setRunning NOTIFY runningChanged)
    // smallest value range of the vertical scale: keeps sensor noise flat
    Q_PROPERTY(double minimumSpan READ minimumSpan WRITE setMinimumSpan NOTIFY minimumSpanChanged)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)
    Q_PROPERTY(double lineWidth READ lineWidth WRITE setLineWidth NOTIFY lineWidthChanged)
    // opacity of the area below the line at the top of the item, fades to the bottom
    Q_PROPERTY(double fillOpacity READ fillOpacity WRITE setFillOpacity NOTIFY fillOpacityChanged)

    // number of collected history points
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    // current value minus the oldest value of the history, NaN without history
    Q_PROPERTY(double delta READ delta NOTIFY deltaChanged)
    // time covered by the collected history [s]
    Q_PROPERTY(double span READ span NOTIFY countChanged)

    // the rate of change is measured over this time [s]
    Q_PROPERTY(double rateWindow READ rateWindow WRITE setRateWindow NOTIFY rateWindowChanged)
    // change of the value per second over the rate window, NaN until a second of data is known.
    // Independent of the chart window and resolution, refreshed a few times per second.
    Q_PROPERTY(double rate READ rate NOTIFY rateChanged)

public:
    explicit SparklineItem(QQuickItem *parent = nullptr);

    double value() const { return m_value; }
    void setValue(double v);
    double window() const { return m_window; }
    void setWindow(double v);
    int resolution() const { return m_resolution; }
    void setResolution(int v);
    bool running() const { return m_running; }
    void setRunning(bool v);
    double minimumSpan() const { return m_minimumSpan; }
    void setMinimumSpan(double v);
    QColor color() const { return m_color; }
    void setColor(const QColor &v);
    double lineWidth() const { return m_lineWidth; }
    void setLineWidth(double v);
    double fillOpacity() const { return m_fillOpacity; }
    void setFillOpacity(double v);

    double rateWindow() const { return m_rateWindow; }
    void setRateWindow(double v);
    double rate() const { return m_rate; }

    int count() const { return static_cast<int>(m_samples.size()); }
    double delta() const;
    double span() const;

    // forget the history (not the current value), i.e. when another unit is selected
    Q_INVOKABLE void clear();

    // collected history to move it into another item: {step, samples, rate}
    Q_INVOKABLE QVariantMap history() const;
    // take the history of another item, resampled to the window and resolution of this one
    Q_INVOKABLE void setHistory(const QVariantMap &v);

signals:
    void valueChanged();
    void windowChanged();
    void resolutionChanged();
    void runningChanged();
    void minimumSpanChanged();
    void colorChanged();
    void lineWidthChanged();
    void fillOpacityChanged();
    void countChanged();
    void deltaChanged();
    void rateWindowChanged();
    void rateChanged();

protected:
    QSGNode *updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *data) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void componentComplete() override;

private slots:
    void sample();
    void updateRate();

private:
    void updateTimer();
    // history points kept for the window: the resolution limited by the sampling rate
    int capacity() const;
    // time between the history points [s]
    double step() const { return m_window / capacity(); }
    void markDirty();
    // history sampled every `oldStep` seconds converted to the current window and resolution
    QList<double> resampled(const QList<double> &samples, double oldStep) const;

    QList<double> m_samples; // history, oldest first, one value per bucket
    double m_value{qQNaN()}; // current value, NaN until the first valid one
    double m_bucketSum{0};
    int m_bucketCount{0};

    double m_window{60};
    int m_resolution{120};
    bool m_running{true};
    double m_minimumSpan{0};
    QColor m_color{0x5b, 0x9b, 0xf8};
    double m_lineWidth{1.5};
    double m_fillOpacity{0.35};

    // value changes of the last rate window, oldest first. The first one may be older
    // than the window: it is the value at the window start.
    struct Change
    {
        qint64 time; // [ms] of m_clock
        double value;
    };
    QList<Change> m_changes;
    QElapsedTimer m_clock;
    QTimer m_rateTimer;
    double m_rateWindow{10};
    double m_rate{qQNaN()};

    QTimer m_timer;
    bool m_dirty{true};
};
