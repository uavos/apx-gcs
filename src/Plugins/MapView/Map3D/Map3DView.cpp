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
#include "Map3DView.h"
#include "Map3DRenderer.h"

#include <QQuickWindow>
#include <queue>

using namespace map3d;

namespace {

constexpr double TanY = 0.41421356237; // half of the view is 22.5 deg up and down
constexpr double FovY = 45;

constexpr double DistanceMin = 20;
constexpr double DistanceMax = 6000e3;
constexpr double TiltMax = 85;

constexpr int MaxLeaves = 280;     // tiles drawn
constexpr double TexelSize = 1.5;  // [px] of the screen a point of the map may take

// The model of the aircraft is 2.2 wide. Drawn as big as an aircraft is, and from afar
// not smaller on the screen than can be made out: a mark, not a thing among the hills
constexpr double AircraftScale = 1.5;
constexpr double AircraftSpan = 2.2;
constexpr double AircraftMinPx = 26;

// behind the aircraft, when it is followed so
constexpr double ChaseDistance = 30;
constexpr double ChaseTilt = 72;

const QColor ColorOutline(0, 0, 0, 215);
const QColor ColorDrop(255, 255, 255, 235);
const QColor ColorRunway(255, 255, 255);
const QColor ColorRunwayActive(0x37, 0x79, 0xC5); // under the runway to land on
const QColor ColorRunwayAxis(0, 0, 0, 150);
const QColor ColorTaPath(0xFF, 0x8C, 0x00);
const QColor ColorTaPathActive(0x1E, 0x50, 0xC8);
const QColor ColorTaxiway(0x37, 0x64, 0x79); // as the flat map
// a zone with no top is drawn so high over the ground, fading
constexpr double ZoneOpenHeight = 600;
constexpr int ZoneCircleSteps = 64;
const QColor ColorLegs[] = {
    QColor(0, 255, 255),  // as planned
    QColor(0, 200, 0),    // the first
    QColor(255, 76, 0),   // not reachable
    QColor(255, 200, 0),  // with a warning
};

struct LineBuilder
{
    QByteArray data;

    void segment(const QVector3D &a, const QVector3D &b, const QColor &c, float width, float dash)
    {
        const float color[4] = {c.redF(), c.greenF(), c.blueF(), c.alphaF()};
        const int at = data.size();
        data.resize(at + 6 * Map3DView::LineVertexSize);
        float *p = reinterpret_cast<float *>(data.data() + at);
        auto vertex = [&](const QVector3D &pos, const QVector3D &other, float side, float dir) {
            *p++ = pos.x(), *p++ = pos.y(), *p++ = pos.z();
            *p++ = other.x(), *p++ = other.y(), *p++ = other.z();
            *p++ = side, *p++ = dir, *p++ = width, *p++ = dash;
            *p++ = color[0], *p++ = color[1], *p++ = color[2], *p++ = color[3];
        };
        vertex(a, b, -1, 1);
        vertex(a, b, 1, 1);
        vertex(b, a, -1, -1);
        vertex(b, a, -1, -1);
        vertex(a, b, 1, 1);
        vertex(b, a, 1, -1);
    }
    // a line with a dark edge, that is seen over any ground
    void polyline(const QList<QVector3D> &points, const QColor &color, float width, float edge, float dash = 0)
    {
        if (edge > 0) {
            QColor c = ColorOutline;
            c.setAlphaF(c.alphaF() * color.alphaF());
            for (int i = 1; i < points.size(); ++i)
                segment(points.at(i - 1), points.at(i), c, width + edge * 2, dash);
        }
        for (int i = 1; i < points.size(); ++i)
            segment(points.at(i - 1), points.at(i), color, width, dash);
    }
};

struct MeshBuilder
{
    QByteArray data;

    void triangle(const QVector3D &a, const QVector3D &b, const QVector3D &c, const QVector3D &n, const QColor &col)
    {
        const int at = data.size();
        data.resize(at + 3 * Map3DView::MeshVertexSize);
        float *p = reinterpret_cast<float *>(data.data() + at);
        for (const auto &v : {a, b, c}) {
            *p++ = v.x(), *p++ = v.y(), *p++ = v.z();
            *p++ = n.x(), *p++ = n.y(), *p++ = n.z();
            *p++ = col.redF(), *p++ = col.greenF(), *p++ = col.blueF(), *p++ = col.alphaF();
        }
    }
    // a wall: a and b below, of one colour, c over b and d over a, of another
    void wall(const QVector3D &a, const QVector3D &b, const QVector3D &c, const QVector3D &d,
              const QVector3D &n, const QColor &low, const QColor &high)
    {
        const int at = data.size();
        data.resize(at + 6 * Map3DView::MeshVertexSize);
        float *p = reinterpret_cast<float *>(data.data() + at);
        auto vertex = [&](const QVector3D &v, const QColor &col) {
            *p++ = v.x(), *p++ = v.y(), *p++ = v.z();
            *p++ = n.x(), *p++ = n.y(), *p++ = n.z();
            *p++ = col.redF(), *p++ = col.greenF(), *p++ = col.blueF(), *p++ = col.alphaF();
        };
        vertex(a, low), vertex(b, low), vertex(c, high);
        vertex(a, low), vertex(c, high), vertex(d, high);
    }
    // a face that looks away from a point
    void face(const QVector3D &a, const QVector3D &b, const QVector3D &c, const QVector3D &from, const QColor &col)
    {
        QVector3D n = QVector3D::normal(a, b, c);
        if (QVector3D::dotProduct(n, (a + b + c) / 3 - from) < 0)
            n = -n;
        triangle(a, b, c, n, col);
    }
    void quad(const QVector3D &a, const QVector3D &b, const QVector3D &c, const QVector3D &d, const QVector3D &from, const QColor &col)
    {
        face(a, b, c, from, col);
        face(a, c, d, from, col);
    }
};

// A polygon cut into triangles, ear by ear: three indices of its points for each.
// One that crosses itself is cut as far as it goes
QList<int> triangulate(const QList<QPointF> &p)
{
    QList<int> out;
    const int n = p.size();
    if (n < 3)
        return out;
    double area = 0;
    for (int i = 0; i < n; ++i) {
        const auto &a = p.at(i), &b = p.at((i + 1) % n);
        area += a.x() * b.y() - b.x() * a.y();
    }
    const double sign = area >= 0 ? 1 : -1;
    auto cross = [&](int a, int b, int c) {
        return ((p.at(b).x() - p.at(a).x()) * (p.at(c).y() - p.at(a).y())
                - (p.at(b).y() - p.at(a).y()) * (p.at(c).x() - p.at(a).x()))
               * sign;
    };
    QList<int> idx(n);
    for (int i = 0; i < n; ++i)
        idx[i] = i;
    while (idx.size() > 3) {
        bool cut = false;
        const int m = idx.size();
        for (int i = 0; i < m && !cut; ++i) {
            const int a = idx.at((i + m - 1) % m), b = idx.at(i), c = idx.at((i + 1) % m);
            if (cross(a, b, c) < 0)
                continue; // the corner looks inwards
            bool inside = false;
            for (int k : std::as_const(idx)) {
                if (k == a || k == b || k == c)
                    continue;
                if (cross(a, b, k) > 0 && cross(b, c, k) > 0 && cross(c, a, k) > 0) {
                    inside = true;
                    break;
                }
            }
            if (inside)
                continue;
            out << a << b << c;
            idx.removeAt(i);
            cut = true;
        }
        if (!cut)
            return out;
    }
    out << idx.at(0) << idx.at(1) << idx.at(2);
    return out;
}

// The aircraft: x to the right wing, y to the nose, z up; about 2 units long and wide
QByteArray aircraftMesh()
{
    MeshBuilder m;
    const QColor body(236, 238, 242);
    const QColor wing(250, 250, 250);
    const QColor mark(255, 122, 0);
    const QColor nose(60, 66, 74);

    // body: a nose cone, a middle and a tail cone around the axis
    const QVector3D tip(0, 1.15f, 0);
    const QVector3D tail(0, -1.05f, 0.06f);
    const float ya = 0.62f, yb = -0.25f, r = 0.15f;
    const QVector3D ra[4] = {{r, ya, 0}, {0, ya, r}, {-r, ya, 0}, {0, ya, -r * 0.8f}};
    const QVector3D rb[4] = {{r, yb, 0}, {0, yb, r}, {-r, yb, 0}, {0, yb, -r * 0.8f}};
    for (int i = 0; i < 4; ++i) {
        const int j = (i + 1) % 4;
        m.face(tip, ra[i], ra[j], QVector3D(0, ya, 0), nose);
        m.quad(ra[i], ra[j], rb[j], rb[i], QVector3D(0, (ya + yb) / 2, 0), body);
        m.face(tail, rb[i], rb[j], QVector3D(0, yb, 0), body);
    }

    // wings, with the tips marked; a thin body each, seen from above and from below
    for (float s : {-1.f, 1.f}) {
        for (float t : {-1.f, 1.f}) {
            const float z = 0.03f + t * 0.012f;
            const QVector3D from(0, 0, 0.03f - t * 10);
            const QVector3D a(s * 0.10f, 0.42f, z), b(s * 0.10f, -0.12f, z);
            const QVector3D c(s * 0.85f, -0.10f, z + 0.05f), d(s * 0.85f, 0.22f, z + 0.05f);
            const QVector3D e(s * 1.10f, -0.09f, z + 0.07f), f(s * 1.10f, 0.13f, z + 0.07f);
            m.quad(a, b, c, d, from, wing);
            m.quad(d, c, e, f, from, mark);
            // tail plane
            const QVector3D ta(s * 0.04f, -0.72f, z + 0.03f), tb(s * 0.04f, -1.02f, z + 0.03f);
            const QVector3D tc(s * 0.42f, -1.02f, z + 0.03f), td(s * 0.42f, -0.88f, z + 0.03f);
            m.quad(ta, tb, tc, td, from, wing);
        }
        // fin
        const QVector3D from(-s * 10, 0, 0);
        const float x = s * 0.012f;
        m.quad(QVector3D(x, -0.62f, 0.08f), QVector3D(x, -1.04f, 0.08f),
               QVector3D(x, -1.08f, 0.48f), QVector3D(x, -0.92f, 0.48f), from, mark);
    }
    return m.data;
}

struct Frustum
{
    QVector4D planes[6];

    explicit Frustum(const QMatrix4x4 &m)
    {
        const QVector4D r0 = m.row(0), r1 = m.row(1), r2 = m.row(2), r3 = m.row(3);
        planes[0] = r3 + r0;
        planes[1] = r3 - r0;
        planes[2] = r3 + r1;
        planes[3] = r3 - r1;
        planes[4] = r3 + r2;
        planes[5] = r3 - r2;
    }
    // some of the box may be in the view
    bool sees(const QVector3D &lo, const QVector3D &hi) const
    {
        for (const auto &p : planes) {
            const float x = p.x() >= 0 ? hi.x() : lo.x();
            const float y = p.y() >= 0 ? hi.y() : lo.y();
            const float z = p.z() >= 0 ? hi.z() : lo.z();
            if (p.x() * x + p.y() * y + p.z() * z + p.w() < 0)
                return false;
        }
        return true;
    }
};

double boxDistance(const QVector3D &p, const QVector3D &lo, const QVector3D &hi)
{
    const double dx = qMax(qMax(lo.x() - p.x(), p.x() - hi.x()), 0.f);
    const double dy = qMax(qMax(lo.y() - p.y(), p.y() - hi.y()), 0.f);
    const double dz = qMax(qMax(lo.z() - p.z(), p.z() - hi.z()), 0.f);
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

double wrap360(double v)
{
    v = std::fmod(v, 360.0);
    return v < 0 ? v + 360 : v;
}

} // namespace

Map3DView::Map3DView(QQuickItem *parent)
    : QQuickRhiItem(parent)
    , m_terrain(new Map3DTerrain(this))
{
    setAcceptedMouseButtons(Qt::AllButtons);
    setSampleCount(4);

    m_clock.start();

    m_animTimer.setSingleShot(true);
    m_animTimer.setInterval(15);
    connect(&m_animTimer, &QTimer::timeout, this, &Map3DView::refresh);

    // the mission is drawn anew as the ground under it gets known
    m_routeTimer.setSingleShot(true);
    m_routeTimer.setInterval(300);
    connect(&m_routeTimer, &QTimer::timeout, this, [this]() {
        rebuildRoute();
        rebuildZones();
    });

    m_settleTimer.setSingleShot(true);
    m_settleTimer.setInterval(250);
    connect(&m_settleTimer, &QTimer::timeout, this, [this]() {
        m_settle = true;
        refresh();
    });
    connect(this, &Map3DView::cameraChanged, &m_settleTimer, qOverload<>(&QTimer::start));

    connect(m_terrain, &Map3DTerrain::tileReady, this, &Map3DView::refresh);
    connect(m_terrain, &Map3DTerrain::loadingChanged, this, &Map3DView::loadingChanged);
    connect(m_terrain, &Map3DTerrain::heightsChanged, this, [this]() {
        if (!m_routeTimer.isActive())
            m_routeTimer.start();
        m_settleTimer.start();
        m_unitDirty = true;
        m_unitHeights = true;
        m_layersDirty = !m_layerLines.isEmpty();
        m_layersHeights = m_layersDirty;
        refresh();
    });

    auto &aircraft = m_frame.mesh[Map3DFrame::Aircraft];
    aircraft.vertices = aircraftMesh();
    aircraft.revision = 1;
    aircraft.flat = true;
    m_frame.mesh[Map3DFrame::Models].flat = true;
}

QQuickRhiItemRenderer *Map3DView::createRenderer()
{
    return new Map3DRenderer;
}

void Map3DView::refresh()
{
    polish();
    update();
}

void Map3DView::reload()
{
    m_terrain->clear();
    refresh();
}

void Map3DView::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickRhiItem::geometryChange(newGeometry, oldGeometry);
    refresh();
}

void Map3DView::itemChange(ItemChange change, const ItemChangeData &value)
{
    QQuickRhiItem::itemChange(change, value);
    if (change == ItemVisibleHasChanged || change == ItemSceneChange || change == ItemDevicePixelRatioHasChanged)
        refresh();
}

// ---- settings

void Map3DView::setTileLoader(QObject *v)
{
    if (m_terrain->loader() == v)
        return;
    m_terrain->setLoader(v);
    emit tileLoaderChanged();
    refresh();
}

void Map3DView::setScene(QObject *v)
{
    auto scene = qobject_cast<Map3DScene *>(v);
    if (m_scene == scene)
        return;
    if (m_scene)
        m_scene->disconnect(this);
    m_scene = scene;
    if (m_scene) {
        connect(m_scene, &Map3DScene::changed, this, &Map3DView::rebuildRoute);
        connect(m_scene, &Map3DScene::zonesChanged, this, &Map3DView::rebuildZones);
        connect(m_scene, &Map3DScene::trackChanged, this, &Map3DView::readTrack);
    }
    emit sceneChanged();
    rebuildRoute();
    rebuildZones();
    readTrack(false);
}

void Map3DView::setCachePath(const QString &v)
{
    if (m_cachePath == v)
        return;
    m_cachePath = v;
    m_terrain->setCachePath(v);
    emit cachePathChanged();
}

void Map3DView::setOffline(bool v)
{
    if (m_offline == v)
        return;
    m_offline = v;
    m_terrain->setOffline(v);
    emit offlineChanged();
}

void Map3DView::setRelief(bool v)
{
    if (m_terrain->relief() == v)
        return;
    m_terrain->setRelief(v);
    m_targetValid = false;
    emit reliefChanged();
    refresh();
}

void Map3DView::setExaggeration(double v)
{
    v = qBound(1.0, v, 5.0);
    if (m_exaggeration == v)
        return;
    m_exaggeration = v;
    emit exaggerationChanged();
    refresh();
}

// ---- camera

QGeoCoordinate Map3DView::center() const
{
    return QGeoCoordinate(mercLat(m_ty), mercLon(m_tx));
}

void Map3DView::clampCamera()
{
    const double half = WorldSize / 2;
    m_tx = qBound(-half, m_tx, half);
    m_ty = qBound(-half * 0.98, m_ty, half * 0.98);
    m_distance = qBound(DistanceMin, m_distance, DistanceMax);
    m_tilt = qBound(0.0, m_tilt, TiltMax);
    m_bearing = wrap360(m_bearing);
}

void Map3DView::setCenter(const QGeoCoordinate &v)
{
    if (!v.isValid())
        return;
    m_tx = mercX(v.longitude());
    m_ty = mercY(v.latitude());
    m_targetValid = false;
    clampCamera();
    emit cameraChanged();
    refresh();
}

void Map3DView::setDistance(double v)
{
    if (!std::isfinite(v) || m_distance == v)
        return;
    m_followCome = false;
    m_distance = v;
    clampCamera();
    emit cameraChanged();
    refresh();
}

void Map3DView::setBearing(double v)
{
    if (!std::isfinite(v) || m_bearing == v)
        return;
    m_bearing = v;
    clampCamera();
    emit cameraChanged();
    refresh();
}

void Map3DView::setTilt(double v)
{
    if (!std::isfinite(v) || m_tilt == v)
        return;
    m_followCome = false;
    m_tilt = v;
    clampCamera();
    emit cameraChanged();
    refresh();
}

void Map3DView::setFollow(int v)
{
    v = qBound(0, v, 2);
    if (m_follow == v)
        return;
    m_follow = v;
    m_followTurn = 0;
    m_followCome = m_follow == 2;
    if (!m_follow)
        m_targetValid = true; // goes on from the height of the aircraft
    emit followChanged();
    refresh();
}

// the flat map shows 156543 m in a pixel at the equator at zoom 0, and half of it with every zoom
static double metersPerPixel(double lat, double zoom)
{
    return 156543.03392 * std::cos(qDegreesToRadians(lat)) / std::pow(2.0, zoom);
}

void Map3DView::setView(const QGeoCoordinate &center, double zoomLevel, double bearing)
{
    if (!center.isValid())
        return;
    m_tx = mercX(center.longitude());
    m_ty = mercY(center.latitude());
    m_targetValid = false;
    const double h = height() > 1 ? height() : 600;
    m_distance = metersPerPixel(center.latitude(), zoomLevel) * h / (2 * TanY);
    m_bearing = bearing;
    clampCamera();
    emit cameraChanged();
    refresh();
}

double Map3DView::zoomLevel() const
{
    const double h = height() > 1 ? height() : 600;
    const double mpp = m_distance * 2 * TanY / h;
    return std::log2(metersPerPixel(mercLat(m_ty), 0) / mpp);
}

// ---- aircraft

void Map3DView::setUnitCoordinate(const QGeoCoordinate &v)
{
    if (m_unitCoordinate == v)
        return;
    m_unitCoordinate = v;
    placeUnit();
    emit unitChanged();
}

void Map3DView::setUnitHmsl(double v)
{
    if (m_unitHmsl == v)
        return;
    m_unitHmsl = v;
    placeUnit();
    emit unitChanged();
}

void Map3DView::setUnitRoll(double v)
{
    if (m_unitRoll == v)
        return;
    m_unitRoll = v;
    emit unitChanged();
    refresh();
}

void Map3DView::setUnitPitch(double v)
{
    if (m_unitPitch == v)
        return;
    m_unitPitch = v;
    emit unitChanged();
    refresh();
}

void Map3DView::setUnitYaw(double v)
{
    if (m_unitYaw == v)
        return;
    m_unitYaw = v;
    emit unitChanged();
    refresh();
}

void Map3DView::setUnitVisible(bool v)
{
    if (m_unitVisible == v)
        return;
    m_unitVisible = v;
    placeUnit();
    emit unitChanged();
}

void Map3DView::setTrackColor(const QColor &v)
{
    if (!v.isValid() || m_trackColor == v)
        return;
    m_trackColor = v;
    m_unitDirty = true;
    emit trackChanged();
    refresh();
}

void Map3DView::setTrack(bool v)
{
    if (m_track == v)
        return;
    m_track = v;
    m_unitDirty = true;
    emit trackChanged();
    refresh();
}

// the path of the scene, in the plane; the ground under it is found when it is drawn
void Map3DView::readTrack(bool appended)
{
    const QList<Map3DTrackPoint> none;
    const auto &track = m_scene ? m_scene->track : none;
    auto point = [](const Map3DTrackPoint &p) {
        return TrackPoint{mercX(p.lon), mercY(p.lat), p.hmsl, (float) qQNaN()};
    };
    if (appended && track.size() == m_trackPoints.size() + 1) {
        m_trackPoints.append(point(track.constLast()));
    } else {
        m_trackPoints.clear();
        m_trackPoints.reserve(track.size() + 16);
        for (const auto &p : track)
            m_trackPoints.append(point(p));
    }
    m_unitDirty = true;
    refresh();
}

// the aircraft is not drawn under the ground, whatever its height is told to be
double Map3DView::unitHeight()
{
    double h = std::isfinite(m_unitHmsl) ? m_unitHmsl : 0;
    float g;
    if (m_terrain->height(m_unitX, m_unitY, &g, true))
        h = qMax<double>(h, g + 0.5);
    return h;
}

void Map3DView::placeUnit()
{
    m_unitDirty = true;
    refresh();
    if (!m_unitVisible || !m_unitCoordinate.isValid())
        return;
    m_unitX = mercX(m_unitCoordinate.longitude());
    m_unitY = mercY(m_unitCoordinate.latitude());
}

double Map3DView::unitScale(const QVector3D &pos) const
{
    const double px = (pos - m_eye).length() * 2 * TanY / qMax(1.0, height()); // [m] in a pixel there
    return qMax(AircraftScale, AircraftMinPx * px / AircraftSpan);
}

QVector4D Map3DView::unitMark()
{
    if (!m_unitVisible || !m_unitCoordinate.isValid())
        return QVector4D(0, 0, -1, 1);
    const double h = unitHeight();
    const QVector3D at = project(m_unitCoordinate.latitude(), m_unitCoordinate.longitude(), h);
    const QVector3D pos((m_unitX - m_frameTx) * m_scale, (m_unitY - m_frameTy) * m_scale, h * m_frame.heightScale);
    return QVector4D(at.x(), at.y(), at.z(), unitScale(pos) / AircraftScale);
}

// the path flown with its shadow and a curtain down to the ground, the height of the aircraft
void Map3DView::rebuildUnit()
{
    m_unitDirty = false;
    // heights loaded since: the ground of every point is looked up again, a finer one may be
    // known now. What is not known any more stays as it was
    const bool heights = m_unitHeights;
    m_unitHeights = false;
    LineBuilder lines;
    MeshBuilder curtain;

    if (m_unitVisible && m_unitCoordinate.isValid()) {
        const float h = unitHeight();
        float g;
        const bool known = m_terrain->height(m_unitX, m_unitY, &g);
        // the path ends at the aircraft, when it is the path of its flight now
        const bool live = !m_scene || m_scene->trackLive;

        struct P
        {
            QVector3D top;
            float ground;
        };
        QList<P> pts;
        pts.reserve(m_trackPoints.size() + 1);
        for (auto &p : m_trackPoints) {
            // the ground may get known after the point was flown over
            float pg;
            const bool unknown = std::isnan(p.ground);
            if ((unknown || heights) && m_terrain->height(p.x, p.y, &pg, unknown))
                p.ground = pg;
            // not under the ground, as the aircraft; on it when the height was not told
            float ph = p.h;
            if (!std::isnan(p.ground))
                ph = std::isnan(ph) ? p.ground + 0.5f : qMax(ph, p.ground + 0.5f);
            if (std::isnan(ph))
                continue;
            pts.append({QVector3D(p.x - m_unitX, p.y - m_unitY, ph), p.ground});
        }
        if (live)
            pts.append({QVector3D(0, 0, h), known ? g : (float) qQNaN()});

        if (m_track && pts.size() > 1) {
            // A thin line, as the path of the flat map. What hangs from it down to the
            // ground is hardly seen: it only tells where the ground under the path is
            QColor veil = m_trackColor;
            veil.setAlphaF(0.07f);
            const QColor shadow(0, 0, 0, 90);
            QList<QVector3D> line;
            for (int i = 0; i < pts.size(); ++i) {
                line.append(pts.at(i).top);
                if (i == 0)
                    continue;
                const auto &a = pts.at(i - 1);
                const auto &b = pts.at(i);
                if (std::isnan(a.ground) || std::isnan(b.ground))
                    continue;
                const QVector3D ag(a.top.x(), a.top.y(), a.ground + 1);
                const QVector3D bg(b.top.x(), b.top.y(), b.ground + 1);
                const QVector3D n(0, 0, 1);
                curtain.triangle(a.top, b.top, bg, n, veil);
                curtain.triangle(a.top, bg, ag, n, veil);
                lines.segment(ag, bg, shadow, 1.5f, 0);
            }
            lines.polyline(line, m_trackColor, 1.5f, 0);
        }
        // how high the aircraft is
        if (known && h > g + 2)
            lines.polyline({QVector3D(0, 0, g), QVector3D(0, 0, h)}, ColorDrop, 1.5f, 1, 7);
    }

    auto &l = m_frame.lines[Map3DFrame::Unit];
    l.vertices = lines.data;
    ++l.revision;
    auto &m = m_frame.mesh[Map3DFrame::Curtain];
    m.vertices = curtain.data;
    ++m.revision;
}

// ---- lines of other plugins

void Map3DView::setLine(const QString &name, const QVariantList &path, const QColor &color, double width)
{
    Line line;
    line.color = color;
    line.width = width;
    line.points.reserve(path.size());
    for (const auto &v : path) {
        const auto c = v.value<QGeoCoordinate>();
        if (!c.isValid())
            continue;
        line.points.append({mercX(c.longitude()), mercY(c.latitude()), (float) c.altitude(), (float) qQNaN()});
    }
    if (line.points.size() < 2) {
        removeLine(name);
        return;
    }
    m_layerLines.insert(name, line);
    m_layersDirty = true;
    refresh();
}

void Map3DView::removeLine(const QString &name)
{
    if (!m_layerLines.remove(name))
        return;
    m_layersDirty = true;
    refresh();
}

void Map3DView::setShape(const QString &name, const QVariantList &parts)
{
    MeshBuilder mesh;
    for (const auto &v : parts) {
        const auto part = v.toMap();
        const auto points = part.value("points").toList();
        const auto f = part.value("from").toList();
        const QVector3D from(f.value(0).toFloat(), f.value(1).toFloat(), f.value(2).toFloat());
        const float k = qBound(0.f, part.value("shade", 1).toFloat(), 1.f);
        const QColor color = QColor::fromRgbF(k, k, k);
        for (qsizetype i = 0; i + 9 <= points.size(); i += 9) {
            QVector3D p[3];
            for (int j = 0; j < 3; ++j)
                p[j] = QVector3D(points.at(i + j * 3).toFloat(), points.at(i + j * 3 + 1).toFloat(), points.at(i + j * 3 + 2).toFloat());
            mesh.face(p[0], p[1], p[2], from, color);
        }
    }
    if (mesh.data.isEmpty()) {
        if (!m_shapes.remove(name))
            return;
    } else {
        m_shapes.insert(name, mesh.data);
    }
    refresh();
}

void Map3DView::setModels(const QString &name, const QVariantList &list)
{
    QList<Model> models;
    models.reserve(list.size());
    for (const auto &v : list) {
        const auto m = v.toMap();
        const double lat = m.value("lat", qQNaN()).toDouble(), lon = m.value("lon", qQNaN()).toDouble();
        const double h = m.value("hmsl", qQNaN()).toDouble();
        if (std::isnan(lat) || std::isnan(lon) || std::isnan(h))
            continue;
        QColor color = m.value("color").value<QColor>();
        if (!color.isValid())
            color = Qt::white;
        const double scale = m.value("scale", 1).toDouble();
        models.append({m.value("shape").toString(), mercX(lon), mercY(lat), float(h),
                       float(m.value("yaw").toDouble()), float(scale > 0 ? scale : 1), color});
    }
    if (models.isEmpty()) {
        if (!m_models.remove(name))
            return;
    } else {
        m_models.insert(name, models);
    }
    refresh();
}

// The bodies are put together for every frame: each is as large as its distance asks.
// Those out of the picture are left out
void Map3DView::buildModels(double k, double ex)
{
    auto &mesh = m_frame.mesh[Map3DFrame::Models];
    QByteArray data;
    const int floats = MeshVertexSize / sizeof(float);
    for (const auto &models : std::as_const(m_models)) {
        for (const auto &model : models) {
            // a shape not given yet is drawn when it is
            const auto shape = m_shapes.constFind(model.shape);
            if (shape == m_shapes.constEnd())
                continue;
            const int count = shape->size() / MeshVertexSize;
            const float *src = reinterpret_cast<const float *>(shape->constData());
            const QVector3D pos((model.x - m_tx) * k, (model.y - m_ty) * k, model.h * ex);
            const QVector4D clip = m_frame.viewProjFlat * QVector4D(pos, 1);
            const float margin = clip.w() * 1.2f;
            if (clip.w() <= 0 || std::abs(clip.x()) > margin || std::abs(clip.y()) > margin)
                continue;
            const float size = unitScale(pos) * model.scale;
            const float c = std::cos(qDegreesToRadians(model.yaw)), s = std::sin(qDegreesToRadians(model.yaw));
            const float r = model.color.redF(), g = model.color.greenF(), b = model.color.blueF();
            const int at = data.size();
            data.resize(at + shape->size());
            float *p = reinterpret_cast<float *>(data.data() + at);
            const float *v = src;
            for (int i = 0; i < count; ++i, v += floats, p += floats) {
                // turned by the yaw: the nose to the north at zero, clockwise
                p[0] = pos.x() + size * (v[0] * c + v[1] * s);
                p[1] = pos.y() + size * (v[1] * c - v[0] * s);
                p[2] = pos.z() + size * v[2];
                p[3] = v[3] * c + v[4] * s;
                p[4] = v[4] * c - v[3] * s;
                p[5] = v[5];
                p[6] = v[6] * r, p[7] = v[7] * g, p[8] = v[8] * b, p[9] = v[9];
            }
        }
    }
    if (data.isEmpty() && mesh.vertices.isEmpty())
        return;
    mesh.vertices = data;
    mesh.visible = !data.isEmpty();
    ++mesh.revision;
}

void Map3DView::rebuildLayers()
{
    m_layersDirty = false;
    // as for the path flown, see rebuildUnit()
    const bool heights = m_layersHeights;
    m_layersHeights = false;
    LineBuilder lines;
    bool first = true;
    for (auto &line : m_layerLines) {
        if (first) {
            first = false;
            m_layersX = line.points.constFirst().x;
            m_layersY = line.points.constFirst().y;
        }
        QList<QVector3D> pts;
        pts.reserve(line.points.size());
        for (auto &p : line.points) {
            // the ground may get known after the line was given
            float g;
            const bool unknown = std::isnan(p.ground);
            if ((unknown || heights) && m_terrain->height(p.x, p.y, &g, unknown))
                p.ground = g;
            float h = p.h;
            if (!std::isnan(p.ground))
                h = std::isnan(h) ? p.ground + 0.5f : qMax(h, p.ground + 0.5f);
            if (std::isnan(h))
                continue;
            pts.append(QVector3D(p.x - m_layersX, p.y - m_layersY, h));
        }
        lines.polyline(pts, line.color, line.width, 1);
    }
    auto &l = m_frame.lines[Map3DFrame::Layers];
    l.vertices = lines.data;
    ++l.revision;
}

// ---- mission

void Map3DView::rebuildRoute()
{
    LineBuilder under, over;
    QVariantList labels;

    bool anchored = false;
    auto point = [&](const QGeoCoordinate &c, double h) {
        const double mx = mercX(c.longitude()), my = mercY(c.latitude());
        if (!anchored) {
            m_routeX = mx;
            m_routeY = my;
            anchored = true;
        }
        return QVector3D(mx - m_routeX, my - m_routeY, h);
    };
    auto ground = [this](const QGeoCoordinate &c, double *h) {
        float g = 0;
        const bool ok = m_terrain->height(mercX(c.longitude()), mercY(c.latitude()), &g, true);
        *h = g;
        return ok;
    };
    auto label = [&labels](const QGeoCoordinate &c, double h, const QString &title, const QString &kind, int index, bool selected) {
        QVariantMap m;
        m["lat"] = c.latitude();
        m["lon"] = c.longitude();
        m["hmsl"] = h;
        m["title"] = title;
        m["kind"] = kind;
        m["index"] = index;
        m["selected"] = selected;
        labels.append(m);
    };

    if (m_scene) {
        // The height of the home: as the aircraft tells it. When it does not,
        // the mission is put on the ground where it starts
        double ref = m_scene->refHmsl;
        if (!std::isfinite(ref) || ref == 0) {
            ref = 0;
            if (!m_scene->runways.isEmpty())
                ground(m_scene->runways.first().start, &ref);
            else if (!m_scene->legs.isEmpty() && !m_scene->legs.first().path.isEmpty())
                ground(m_scene->legs.first().path.first(), &ref);
        }
        // a line laid on the ground from one place to another, in pieces
        auto laid = [&](const QGeoCoordinate &a, const QGeoCoordinate &b, double lift) {
            const double len = a.distanceTo(b);
            const double az = a.azimuthTo(b);
            const int n = qBound(1, int(len / 100), 40);
            QList<QVector3D> pts;
            for (int i = 0; i <= n; ++i) {
                const auto c = i == 0 ? a : i == n ? b : a.atDistanceAndAzimuth(len * i / n, az);
                double g;
                if (!ground(c, &g))
                    g = ref;
                pts.append(point(c, g + lift));
            }
            return pts;
        };

        for (const auto &rw : std::as_const(m_scene->runways)) {
            if (!rw.start.isValid() || !rw.end.isValid())
                continue;
            // as the flat map draws it: white with a dark axis, blue around the one to land on
            const auto pts = laid(rw.start, rw.end, 1.5);
            if (rw.active)
                under.polyline(pts, ColorRunwayActive, 11, 0);
            over.polyline(pts, ColorRunway, 5, 1.5f);
            over.polyline(pts, ColorRunwayAxis, 1.5f, 0);
            label(rw.start, pts.first().z(), rw.title, "rw", rw.index, rw.selected);

            // the approach with its handle, the end of the runway with its own: dragged, they
            // make the approach longer and turn the runway
            if (rw.app.isValid()) {
                QList<QVector3D> app{pts.first()};
                if (rw.approach > 0) {
                    app = laid(rw.app, rw.start, 1.5);
                    over.polyline(app, ColorRunway, 1.5f, 1);
                }
                label(rw.app, app.first().z(), QString(), "rwa", rw.index, rw.selected);
                auto m = labels.takeLast().toMap();
                m["approach"] = rw.approach;
                labels.append(m);
            }
            label(rw.end, pts.last().z(), rw.title, "rwe", rw.index, rw.selected);

            // the circle flown before the approach
            if (rw.taCenter.isValid() && rw.taRadius > 0 && (rw.approach > 0 || rw.selected)) {
                constexpr int n = 72;
                QList<QVector3D> ring;
                for (int i = 0; i <= n; ++i) {
                    const auto c = rw.taCenter.atDistanceAndAzimuth(rw.taRadius, 360.0 * (i % n) / n);
                    double g;
                    if (!ground(c, &g))
                        g = ref;
                    ring.append(point(c, g + 1.5));
                }
                over.polyline(ring, ColorRunway, rw.active ? 2.5f : 1.5f, 1);
            }
        }

        double prev = qQNaN();
        for (const auto &leg : std::as_const(m_scene->legs)) {
            if (leg.path.isEmpty())
                continue;
            const auto &wp = leg.path.constLast();
            const double end = leg.amsl ? leg.altitude : ref + leg.altitude;
            // the first leg climbs from the ground
            double start = prev;
            if (!std::isfinite(start)) {
                if (leg.path.size() < 2 || !ground(leg.path.constFirst(), &start))
                    start = end;
            }
            prev = end;

            // heights along the path, by the distance flown
            QList<double> dist;
            double total = 0;
            for (int i = 0; i < leg.path.size(); ++i) {
                if (i > 0)
                    total += leg.path.at(i - 1).distanceTo(leg.path.at(i));
                dist.append(total);
            }
            QList<QVector3D> pts;
            for (int i = 0; i < leg.path.size(); ++i) {
                const double f = total > 0 ? dist.at(i) / total : 1;
                pts.append(point(leg.path.at(i), start + (end - start) * f));
            }
            over.polyline(pts, leg.pathColor.isValid() ? leg.pathColor : ColorLegs[qBound(0, leg.kind, 3)], 4, 1.5f);

            // how high the waypoint is over the ground
            double g;
            if (ground(wp, &g) && end > g + 2)
                under.polyline({point(wp, g), point(wp, end)}, ColorDrop, 1.5f, 1, 7);
            label(wp, end, leg.title, "wp", leg.index, leg.selected);
            if (leg.alarm) {
                auto m = labels.takeLast().toMap();
                m["alarm"] = true;
                labels.append(m);
            }
        }

        // The way from the last waypoint to the circle of a runway: at the altitude
        // of the waypoint, dashed as it is only estimated
        for (const auto &rw : std::as_const(m_scene->runways)) {
            if (!rw.taPathShown || rw.taPath.size() < 2)
                continue;
            const auto &to = rw.taPath.constLast();
            double g;
            if (!ground(to, &g))
                g = ref;
            const double h = std::isfinite(prev) ? qMax(prev, g) : g + 1.5;
            QList<QVector3D> pts;
            for (const auto &c : rw.taPath)
                pts.append(point(c, h));
            over.polyline(pts, rw.active ? ColorTaPathActive : ColorTaPath, 3, 1, 12);
            if (h > g + 2)
                under.polyline({point(to, g), point(to, h)}, ColorDrop, 1.5f, 1, 7);
        }

        for (const auto &p : std::as_const(m_scene->points)) {
            if (!p.coordinate.isValid())
                continue;
            double g;
            if (!ground(p.coordinate, &g))
                g = ref;
            label(p.coordinate, g, p.title, "poi", p.index, p.selected);
        }

        // the ways on the ground, from one point to the next
        for (const auto &tw : std::as_const(m_scene->taxiways)) {
            if (!tw.coordinate.isValid())
                continue;
            for (int i = 1; i < tw.path.size(); ++i) {
                const auto pts = laid(tw.path.at(i - 1), tw.path.at(i), 1.2);
                under.polyline(pts, ColorTaxiway, tw.selected ? 4.5f : 3, 1.5f);
            }
            double g;
            if (!ground(tw.coordinate, &g))
                g = ref;
            label(tw.coordinate, g + 1.2, tw.title, "tw", tw.index, tw.selected);
        }
    }

    auto &l = m_frame.lines[Map3DFrame::Route];
    l.vertices = under.data + over.data;
    ++l.revision;
    m_routeLabels = labels;
    publishLabels();
    refresh();
}

void Map3DView::publishLabels()
{
    // the zones first: the marks of the others are found by their numbers, and stay there
    // when the zones are fewer or more
    const QVariantList labels = m_routeLabels + m_zoneLabels;
    if (labels == m_labels)
        return;
    m_labels = labels;
    emit labelsChanged();
}

// The zones: bodies that are seen through, from the bottom of a zone (the ground when it has
// none) to its top. One with no top fades into the air
void Map3DView::rebuildZones()
{
    LineBuilder lines;
    MeshBuilder mesh;
    QVariantList labels;

    bool anchored = false;
    auto plane = [&](const QGeoCoordinate &c) {
        const double mx = mercX(c.longitude()), my = mercY(c.latitude());
        if (!anchored) {
            m_zonesX = mx;
            m_zonesY = my;
            anchored = true;
        }
        return QPointF(mx - m_zonesX, my - m_zonesY);
    };
    auto ground = [this](const QGeoCoordinate &c, double *h) {
        float g = 0;
        const bool ok = m_terrain->height(mercX(c.longitude()), mercY(c.latitude()), &g, true);
        *h = g;
        return ok;
    };

    const QList<Map3DZone> none;
    for (const auto &z : m_scene ? m_scene->zones : none) {
        if (!z.coordinate.isValid())
            continue;

        // the edge of the zone, in pieces short enough to lie on the ground;
        // the corners are remembered: the top is cut by them
        QList<QGeoCoordinate> rim;
        QList<int> corners;
        bool closed = true;
        auto edge = [&](const QGeoCoordinate &a, const QGeoCoordinate &b) {
            const double len = a.distanceTo(b);
            const double az = a.azimuthTo(b);
            const int n = qBound(1, int(len / 250), 24);
            corners.append(rim.size());
            for (int i = 0; i < n; ++i)
                rim.append(i == 0 ? a : a.atDistanceAndAzimuth(len * i / n, az));
        };
        if (z.shape == Map3DZone::Circle) {
            if (z.radius <= 0)
                continue;
            for (int i = 0; i < ZoneCircleSteps; ++i) {
                corners.append(rim.size());
                rim.append(z.coordinate.atDistanceAndAzimuth(z.radius, 360.0 * i / ZoneCircleSteps));
            }
        } else if (z.shape == Map3DZone::Polygon) {
            if (z.points.size() < 3)
                continue;
            for (int i = 0; i < z.points.size(); ++i)
                edge(z.points.at(i), z.points.at((i + 1) % z.points.size()));
        } else {
            if (z.points.isEmpty() || !z.points.first().isValid())
                continue;
            edge(z.coordinate, z.points.first());
            corners.append(rim.size());
            rim.append(z.points.first());
            closed = false;
        }

        double base = 0;
        ground(z.coordinate, &base);
        QList<QPointF> at;
        QList<double> low;
        double highest = base;
        for (const auto &c : std::as_const(rim)) {
            double g;
            if (!ground(c, &g))
                g = base;
            highest = qMax(highest, g);
            at.append(plane(c));
            low.append(z.bottom > 0 ? z.bottom : g);
        }
        const bool open = z.top <= 0;
        const double top = open ? qMax(highest, z.bottom) + ZoneOpenHeight : z.top;

        // a zone to stay in is all around: hardly seen, not to hide what is in it
        const float strength = (z.selected ? 0.5f : 0.34f) * (z.keepIn ? 0.45f : 1.f);
        QColor colLow = z.color, colHigh = z.color, colCap = z.color;
        colLow.setAlphaF(strength);
        colHigh.setAlphaF(open ? 0 : strength * 0.45f);
        colCap.setAlphaF(strength * 0.55f);
        QColor colLine = z.color.lighter(125);
        colLine.setAlphaF(z.selected ? 1 : 0.85f);

        // walls, each looking out of the zone
        const int n = rim.size();
        double area = 0;
        for (int i = 0; i < n; ++i) {
            const auto &a = at.at(i), &b = at.at((i + 1) % n);
            area += a.x() * b.y() - b.x() * a.y();
        }
        const float out = area >= 0 ? 1 : -1;
        QList<QVector3D> ringLow, ringTop;
        for (int i = 0; i < n; ++i) {
            ringLow.append(QVector3D(at.at(i).x(), at.at(i).y(), low.at(i) + 1.5));
            ringTop.append(QVector3D(at.at(i).x(), at.at(i).y(), qMax(top, low.at(i) + 1)));
        }
        for (int i = 0; i < (closed ? n : n - 1); ++i) {
            const int j = (i + 1) % n;
            const QVector3D a(at.at(i).x(), at.at(i).y(), low.at(i));
            const QVector3D b(at.at(j).x(), at.at(j).y(), low.at(j));
            QVector3D nrm(b.y() - a.y(), a.x() - b.x(), 0);
            nrm.normalize();
            nrm *= out;
            mesh.wall(a, b, ringTop.at(j), ringTop.at(i), nrm, colLow, colHigh);
        }
        if (closed) {
            ringLow.append(ringLow.first());
            ringTop.append(ringTop.first());
        }

        // the top and the bottom, when the zone has them
        if (closed && (!open || z.bottom > 0)) {
            QList<QPointF> poly;
            for (int i : std::as_const(corners))
                poly.append(at.at(i));
            const QList<int> tri = triangulate(poly);
            auto cap = [&](double h, const QVector3D &nrm) {
                for (int i = 0; i + 2 < tri.size(); i += 3) {
                    const auto &a = poly.at(tri.at(i)), &b = poly.at(tri.at(i + 1)), &c = poly.at(tri.at(i + 2));
                    mesh.triangle(QVector3D(a.x(), a.y(), h), QVector3D(b.x(), b.y(), h),
                                  QVector3D(c.x(), c.y(), h), nrm, colCap);
                }
            };
            if (!open)
                cap(top, QVector3D(0, 0, 1));
            if (z.bottom > 0)
                cap(z.bottom, QVector3D(0, 0, 1));
        }

        // edges: around the bottom and the top, and up the corners
        lines.polyline(ringLow, colLine, z.selected ? 3.5f : 2.5f, 1);
        if (!open) {
            lines.polyline(ringTop, colLine, z.selected ? 2.5f : 1.8f, 0);
            QColor colUp = colLine;
            colUp.setAlphaF(0.5f);
            // of a circle every eighth part of it
            const int step = z.shape == Map3DZone::Circle ? ZoneCircleSteps / 8 : 1;
            for (int k = 0; k < corners.size(); k += step) {
                const int i = corners.at(k);
                lines.segment(ringLow.at(i), ringTop.at(i), colUp, 1.2f, 0);
            }
        }

        QVariantMap m;
        m["lat"] = z.coordinate.latitude();
        m["lon"] = z.coordinate.longitude();
        m["hmsl"] = z.bottom > 0 ? qMax(z.bottom, base) : base;
        m["title"] = z.title;
        m["kind"] = QStringLiteral("geo");
        m["index"] = z.index;
        m["selected"] = z.selected;
        m["color"] = z.color;
        labels.append(m);
    }

    auto &l = m_frame.lines[Map3DFrame::Zones];
    l.vertices = lines.data;
    ++l.revision;
    auto &b = m_frame.mesh[Map3DFrame::ZoneBodies];
    b.vertices = mesh.data;
    ++b.revision;
    m_zoneLabels = labels;
    publishLabels();
    refresh();
}

QGeoCoordinate Map3DView::coordinateAt(double x, double y)
{
    double mx, my, h;
    if (!pick(QPointF(x, y), &mx, &my, &h))
        return QGeoCoordinate();
    return QGeoCoordinate(mercLat(my), mercLon(mx), h / m_frame.heightScale);
}

QGeoCoordinate Map3DView::coordinateAtLevel(double x, double y, double hmsl)
{
    double mx, my;
    if (m_farPlane <= 0 || !pickLevel(QPointF(x, y), hmsl * m_frame.heightScale, &mx, &my))
        return QGeoCoordinate();
    return QGeoCoordinate(mercLat(my), mercLon(mx));
}

QGeoRectangle Map3DView::visibleArea()
{
    if (m_farPlane <= 0 || width() < 2 || height() < 2)
        return QGeoRectangle();
    // The ground under a grid of points of the view. Toward the horizon it has no end:
    // what is told is what is looked at, not farther from its middle than a few distances
    // of the camera
    const double reach = m_distance * 8 / m_scale;
    const double half = WorldSize / 2;
    double west = half, east = -half, south = half, north = -half;
    constexpr int N = 4;
    for (int j = 0; j <= N; ++j) {
        for (int i = 0; i <= N; ++i) {
            const QPointF pos(width() * i / N, height() * j / N);
            double mx, my, h;
            if (!pick(pos, &mx, &my, &h)) {
                // the sky: the ground is that way, far
                const QVector3D d = ray(pos);
                const double len = std::hypot(d.x(), d.y());
                if (len < 1e-6)
                    continue;
                mx = m_frameTx + d.x() / len * reach;
                my = m_frameTy + d.y() / len * reach;
            }
            const double dx = mx - m_frameTx, dy = my - m_frameTy;
            const double r = std::hypot(dx, dy);
            if (r > reach) {
                mx = m_frameTx + dx / r * reach;
                my = m_frameTy + dy / r * reach;
            }
            west = qMin(west, mx);
            east = qMax(east, mx);
            south = qMin(south, my);
            north = qMax(north, my);
        }
    }
    if (west > east || south > north)
        return QGeoRectangle();
    west = qMax(west, -half);
    east = qMin(east, half);
    return QGeoRectangle(QGeoCoordinate(mercLat(north), mercLon(west)),
                         QGeoCoordinate(mercLat(south), mercLon(east)));
}

double Map3DView::groundHeight(double lat, double lon)
{
    float g;
    if (!m_terrain->height(mercX(lon), mercY(lat), &g, true))
        return qQNaN();
    return g;
}

// ---- frame

void Map3DView::updatePolish()
{
    if (width() < 2 || height() < 2 || !isVisible() || !window())
        return;
    prepare();
}

void Map3DView::prepare()
{
    const qint64 now = m_clock.elapsed();
    const double dt = qBound(0.0, (now - m_frameTime) / 1000.0, 0.2);
    m_frameTime = now;
    bool moving = false;

    m_terrain->frameBegin();

    // the point looked at
    const bool following = m_follow && m_unitVisible && m_unitCoordinate.isValid();
    const double wasTx = m_tx, wasTy = m_ty, wasBearing = m_bearing, wasTilt = m_tilt, wasDistance = m_distance;
    if (following) {
        m_tx = m_unitX;
        m_ty = m_unitY;
        m_targetH = unitHeight();
        m_targetValid = true;
        if (m_follow == 2) {
            // from behind: turned as the aircraft is, without haste
            const double course = wrap360(m_unitYaw + m_followTurn);
            double d = wrap360(course - m_bearing);
            if (d > 180)
                d -= 360;
            if (std::abs(d) < 0.1) {
                m_bearing = course;
            } else {
                m_bearing = wrap360(m_bearing + d * qMin(1.0, dt * 3));
                moving = true;
            }
            // and, when just switched on, close to it and low
            if (m_followCome) {
                const double f = qMin(1.0, dt * 4);
                const double dd = std::log(ChaseDistance / m_distance);
                const double dtilt = ChaseTilt - m_tilt;
                if (std::abs(dd) < 0.01 && std::abs(dtilt) < 0.1 && std::abs(d) < 0.5) {
                    m_distance = ChaseDistance;
                    m_tilt = ChaseTilt;
                    m_followCome = false;
                } else {
                    m_distance *= std::exp(dd * f);
                    m_tilt += dtilt * f;
                    moving = true;
                }
            }
        }
    } else {
        float g;
        if (!m_targetValid && m_terrain->height(m_tx, m_ty, &g, true)) {
            // a new place: looked at on its ground
            m_targetH = g;
            m_targetValid = true;
        } else if (m_settle && m_drag == None) {
            settle();
        }
    }
    m_settle = false;

    const double k = mercScale(m_ty);
    const double ex = m_exaggeration;
    const double aspect = width() / height();

    // camera
    const double br = qDegreesToRadians(m_bearing), tr = qDegreesToRadians(m_tilt);
    const QVector3D target(0, 0, m_targetH * ex);
    const QVector3D back(-std::sin(br) * std::sin(tr), -std::cos(br) * std::sin(tr), std::cos(tr));
    const QVector3D upward(std::sin(br) * std::cos(tr), std::cos(br) * std::cos(tr), std::sin(tr));
    QVector3D eye = target + back * m_distance;
    // not under the ground
    float ge;
    m_eyeLifted = false;
    if (m_terrain->height(m_tx + eye.x() / k, m_ty + eye.y() / k, &ge)) {
        const float low = ge * ex + qMax(2.0, m_distance * 0.02);
        if (eye.z() < low) {
            eye.setZ(low);
            m_eyeLifted = true;
        }
    }
    const double range = (eye - target).length();
    const double nearPlane = qBound(0.5, range * 0.02, 2000.0);
    const double farPlane = qBound(60e3, range * 40, 9000e3);

    QMatrix4x4 view;
    view.lookAt(eye, target, upward);
    QMatrix4x4 proj;
    proj.perspective(FovY, aspect, nearPlane, farPlane);
    QMatrix4x4 heights;
    heights.scale(1, 1, ex);

    const QVector3D forward = (target - eye).normalized();
    const QVector3D right = QVector3D::crossProduct(forward, upward).normalized();
    const QVector3D up = QVector3D::crossProduct(right, forward);

    m_frame.viewProjFlat = proj * view;
    m_frame.viewProj = m_frame.viewProjFlat * heights;
    m_frame.forward = forward;
    m_frame.right = right * (TanY * aspect);
    m_frame.up = up * TanY;
    m_frame.nearPlane = nearPlane;
    m_frame.fog = 2.0 / farPlane;
    m_frame.heightScale = ex;
    m_eye = eye;
    m_farPlane = farPlane;
    m_scale = k;

    // The ground: tiles as fine as the screen shows them. From a few tiles that have all
    // that is seen, the tile that looks the coarsest is replaced with its four parts,
    // while that makes a difference and there are not too many
    struct Node
    {
        TilePtr tile;
        float x, y, size;
        int child[4];
        bool split;
        int bare; // tiles without a picture in a row, up from this one
    };
    QList<Node> nodes;
    nodes.reserve(MaxLeaves * 2);
    std::priority_queue<std::pair<double, int>> queue;
    const Frustum frustum(m_frame.viewProjFlat);
    const double pxAngle = 2 * TanY / (height() * window()->effectiveDevicePixelRatio());

    auto add = [&](const TileId &id, float hmin, float hmax, int bare) {
        const double s = id.size() * k;
        const double x0 = (id.west() - m_tx) * k;
        const double y1 = (id.north() - m_ty) * k;
        QVector3D lo(x0, y1 - s, hmin * ex), hi(x0 + s, y1, hmax * ex);
        if (!frustum.sees(lo, hi))
            return -1;
        Node n;
        // the coarser are loaded first, of the same the closer
        n.tile = m_terrain->tile(id, id.z * 1e8 + boxDistance(eye, lo, hi));
        if (n.tile->ready) {
            lo.setZ(n.tile->hmin * ex);
            hi.setZ(n.tile->hmax * ex);
        }
        n.x = x0;
        n.y = y1;
        n.size = s;
        n.split = false;
        // zooms the map does not start at yet are not counted: its pictures are closer
        // (a picture taken of a tile above is not one of its own)
        const bool own = n.tile->ready && n.tile->picture && n.tile->pictureUp == 0;
        n.bare = own || id.z < m_terrain->minZoom() ? 0 : bare + 1;
        std::fill(std::begin(n.child), std::end(n.child), -1);
        const double dist = qMax(boxDistance(eye, lo, hi), nearPlane);
        const double texel = (s / 256) / (dist * pxAngle);
        nodes.append(n);
        queue.push({texel, (int) nodes.size() - 1});
        return (int) nodes.size() - 1;
    };

    // Heights a tile may have, before its own are known. The heights of the tile it is
    // a part of are not the bounds of them: a closer look has hills the coarser one has
    // not. They are taken wider by what a slope may add between two samples of that tile,
    // so a hill is not lost, and no wider, or every tile around would be taken as seen
    constexpr float HeightMin = -500, HeightMax = 9000;
    auto partHeights = [&](const Node &n, float *hmin, float *hmax) {
        const float pad = n.size / 16; // [m] two cells of the grid of the tile
        *hmin = qMax(HeightMin, n.tile->hmin - pad);
        *hmax = qMin(HeightMax, n.tile->hmax + pad);
    };

    // The few tiles that have all that is seen. Moved away, the view takes coarser ones
    // to start from, and those may not be loaded yet: nothing of the ground would be
    // drawn until they are. The closer ones, that were drawn till now, are started from
    // meanwhile; the coarser are asked by having been looked at
    QList<int> roots;
    {
        const int z0 = qBound(0,
                              (int) std::floor(std::log2(WorldSize * k / (2 * farPlane))),
                              (int) Map3DTerrain::MaxZoom);
        const double ex0 = m_tx + eye.x() / k, ey0 = m_ty + eye.y() / k;
        // the part of them that is loaded, of a zoom
        auto start = [&](int z) {
            nodes.clear();
            roots.clear();
            queue = {};
            int ready = 0;
            const TileId a = TileId::at(z, ex0 - farPlane / k, ey0 + farPlane / k);
            const TileId b = TileId::at(z, ex0 + farPlane / k, ey0 - farPlane / k);
            for (int y = a.y; y <= b.y; ++y) {
                for (int x = a.x; x <= b.x; ++x) {
                    const int i = add(TileId(z, x, y), HeightMin, HeightMax, 0);
                    if (i < 0)
                        continue;
                    roots.append(i);
                    ready += nodes.at(i).tile->ready;
                }
            }
            return roots.isEmpty() ? 1.0 : (double) ready / roots.size();
        };
        // the coarsest zoom that is all there, or else the one that has the most
        int best = z0;
        double most = -1;
        int last = z0;
        for (int z = z0; z <= qMin(z0 + 3, (int) Map3DTerrain::MaxZoom) && most < 1; ++z) {
            const double part = start(z);
            last = z;
            if (part > most) {
                most = part;
                best = z;
            }
        }
        if (best != last)
            start(best);
    }
    int leaves = roots.size();
    while (!queue.empty()) {
        const auto [texel, i] = queue.top();
        queue.pop();
        if (texel <= TexelSize)
            break;
        // parts are asked when the tile is there: drawn in its place when all of them are
        const TilePtr tile = nodes.at(i).tile;
        if (!tile->ready || tile->id.z >= Map3DTerrain::MaxZoom)
            continue;
        // Where the map gives no pictures a few zooms down, it has none closer. Offline
        // it may: the pictures kept on disk are of the zooms that were looked at, and the
        // close ones are found past as many zooms as a picture is enlarged over
        if (nodes.at(i).bare > (m_terrain->offline() ? Map3DTerrain::PictureUpMax : 3))
            continue;
        if (leaves + 3 > MaxLeaves)
            break;
        --leaves;
        float hmin, hmax;
        partHeights(nodes.at(i), &hmin, &hmax);
        for (int c = 0; c < 4; ++c) {
            const int ci = add(tile->id.child(c), hmin, hmax, nodes.at(i).bare);
            nodes[i].child[c] = ci;
            if (ci >= 0)
                ++leaves;
        }
        nodes[i].split = true;
    }

    m_frame.tiles.clear();
    // A tile that is split is drawn by its parts. A part that is not there yet, or has no
    // picture or no heights while the tile has them, is not waited for by the others: the
    // tile itself is drawn in its place, that quarter of it alone. A tile that comes into
    // the view as it is turned or moved closer takes a frame or more to load, and with
    // the tile drawn whole in place of all its parts the ground around it went coarse
    // for those frames, and back
    std::function<void(int)> draw = [&](int i) {
        const Node &n = nodes.at(i);
        if (!n.split) {
            if (n.tile->ready)
                m_frame.tiles.append({n.tile, n.x, n.y, n.size, 0xF});
            return;
        }
        quint8 own = 0;
        for (int q = 0; q < 4; ++q) {
            const int c = n.child[q];
            if (c < 0)
                continue; // not seen
            const auto &part = nodes.at(c).tile;
            if (part->ready && (part->picture || !n.tile->picture) && (!part->flat || n.tile->flat))
                draw(c);
            else
                own |= 1 << q;
        }
        if (own)
            m_frame.tiles.append({n.tile, n.x, n.y, n.size, own});
    };
    for (int i : std::as_const(roots))
        draw(i);

    m_terrain->frameEnd();
    m_dropped.append(m_terrain->takeDropped());

    // mission and aircraft
    if (m_unitDirty)
        rebuildUnit();
    if (m_layersDirty)
        rebuildLayers();

    auto place = [&](double mx, double my) {
        QMatrix4x4 m;
        m.translate((mx - m_tx) * k, (my - m_ty) * k, 0);
        m.scale(k, k, 1);
        return m;
    };
    m_frame.lines[Map3DFrame::Route].model = place(m_routeX, m_routeY);
    m_frame.lines[Map3DFrame::Unit].model = place(m_unitX, m_unitY);
    m_frame.lines[Map3DFrame::Zones].model = place(m_zonesX, m_zonesY);
    m_frame.lines[Map3DFrame::Layers].model = place(m_layersX, m_layersY);
    auto &zones = m_frame.mesh[Map3DFrame::ZoneBodies];
    zones.model = place(m_zonesX, m_zonesY);
    zones.visible = !zones.vertices.isEmpty();
    auto &curtain = m_frame.mesh[Map3DFrame::Curtain];
    curtain.model = place(m_unitX, m_unitY);
    curtain.visible = !curtain.vertices.isEmpty();

    auto &aircraft = m_frame.mesh[Map3DFrame::Aircraft];
    aircraft.visible = m_unitVisible && m_unitCoordinate.isValid();
    if (aircraft.visible) {
        const QVector3D pos((m_unitX - m_tx) * k, (m_unitY - m_ty) * k, unitHeight() * ex);
        const double size = unitScale(pos);
        QMatrix4x4 m;
        m.translate(pos);
        m.rotate(-m_unitYaw, 0, 0, 1);
        m.rotate(m_unitPitch, 1, 0, 0);
        m.rotate(m_unitRoll, 0, 1, 0);
        m.scale(size);
        aircraft.model = m;
    }
    buildModels(k, ex);

    if (m_frame.viewProj != m_lastViewProj || m_tx != m_frameTx || m_ty != m_frameTy) {
        m_lastViewProj = m_frame.viewProj;
        m_frameTx = m_tx;
        m_frameTy = m_ty;
        ++m_revision;
        emit revisionChanged();
    }
    m_frameDistance = m_distance;
    m_frameTargetH = m_targetH;

    if (moving)
        m_animTimer.start();

    // the camera led by the aircraft: what shows where it looks is told, as when it is moved
    // by hand
    if (following
        && (wasTx != m_tx || wasTy != m_ty || wasBearing != m_bearing || wasTilt != m_tilt
            || wasDistance != m_distance))
        emit cameraChanged();
}

void Map3DView::settle()
{
    // of the frame drawn last, when nothing was changed since
    if (!m_targetValid || m_farPlane <= 0 || m_tx != m_frameTx || m_ty != m_frameTy
        || m_distance != m_frameDistance || m_targetH != m_frameTargetH)
        return;
    // The camera was lifted off the ground: it is not where the distance and the tilt put
    // it, and the point looked at taken from there would move the picture, again and again
    if (m_eyeLifted)
        return;
    double mx, my, h;
    if (!pick(QPointF(width() / 2, height() / 2), &mx, &my, &h))
        return;
    const QVector3D p((mx - m_frameTx) * m_scale, (my - m_frameTy) * m_scale, h);
    const double d = (p - m_eye).length();
    if (d < DistanceMin || d > DistanceMax)
        return;
    // there already: nothing is told, or the view would settle anew for ever
    const double eps = qMax(0.01, d * 1e-3);
    if (std::abs(mx - m_tx) * m_scale < eps && std::abs(my - m_ty) * m_scale < eps
        && std::abs(h - m_targetH * m_frame.heightScale) < eps && std::abs(d - m_distance) < eps)
        return;
    m_tx = mx;
    m_ty = my;
    m_targetH = h / m_frame.heightScale;
    m_distance = d;
    emit cameraChanged();
}

QVector3D Map3DView::project(double lat, double lon, double hmsl) const
{
    const QVector4D p((mercX(lon) - m_frameTx) * m_scale, (mercY(lat) - m_frameTy) * m_scale, hmsl, 1);
    const QVector4D c = m_lastViewProj * p;
    if (c.w() < m_frame.nearPlane)
        return QVector3D(0, 0, -1);
    return QVector3D((c.x() / c.w() * 0.5f + 0.5f) * width(), (0.5f - c.y() / c.w() * 0.5f) * height(), c.w());
}

// ---- mouse

QVector3D Map3DView::ray(const QPointF &pos) const
{
    const float nx = 2 * pos.x() / width() - 1;
    const float ny = 1 - 2 * pos.y() / height();
    return (m_frame.forward + m_frame.right * nx + m_frame.up * ny).normalized();
}

bool Map3DView::pickLevel(const QPointF &pos, double h, double *mx, double *my) const
{
    const QVector3D d = ray(pos);
    // along the level: never there. Up is as good as down, the level may be above the
    // camera, as a waypoint is. What is behind the camera is told by the distance
    if (std::abs(d.z()) < 1e-3f)
        return false;
    const double t = (h - m_eye.z()) / d.z();
    if (t <= 0 || t > m_farPlane)
        return false;
    *mx = m_frameTx + (m_eye.x() + d.x() * t) / m_scale;
    *my = m_frameTy + (m_eye.y() + d.y() * t) / m_scale;
    return true;
}

bool Map3DView::pick(const QPointF &pos, double *mx, double *my, double *h)
{
    if (m_farPlane <= 0)
        return false;
    const QVector3D d = ray(pos);
    const double ex = m_frame.heightScale;
    double level = 0;
    // how high the ray is over the ground, at a distance along it
    auto above = [&](double t) {
        const QVector3D p = m_eye + d * t;
        float g;
        level = m_targetH * ex;
        if (m_terrain->height(m_frameTx + p.x() / m_scale, m_frameTy + p.y() / m_scale, &g))
            level = g * ex;
        return p.z() - level;
    };
    const double t0 = m_frame.nearPlane;
    if (above(t0) > 0) {
        // steps grow with the distance, the crossing is then closed in on
        constexpr int steps = 96;
        double before = t0;
        for (int i = 1; i <= steps; ++i) {
            const double t = t0 * std::pow(m_farPlane / t0, (double) i / steps);
            if (above(t) > 0) {
                before = t;
                continue;
            }
            double a = before, b = t;
            for (int j = 0; j < 12; ++j) {
                const double m = (a + b) / 2;
                if (above(m) > 0)
                    a = m;
                else
                    b = m;
            }
            above(b);
            const QVector3D p = m_eye + d * b;
            *mx = m_frameTx + p.x() / m_scale;
            *my = m_frameTy + p.y() / m_scale;
            *h = level;
            return true;
        }
        return false;
    }
    *h = m_targetH * ex;
    return pickLevel(pos, *h, mx, my);
}

void Map3DView::mousePressEvent(QMouseEvent *event)
{
    m_dragPos = m_pressPos = event->position();
    m_pressButton = event->button();
    m_dragged = false;
    const bool turn = event->button() != Qt::LeftButton
                      || (event->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier));
    m_drag = turn ? Rotate : Pan;
    if (m_drag == Pan)
        m_grabbed = pick(m_dragPos, &m_grabX, &m_grabY, &m_grabH);
    forceActiveFocus();
    event->accept();
}

void Map3DView::mouseMoveEvent(QMouseEvent *event)
{
    const QPointF pos = event->position();
    event->accept();
    // a click is not a drag: the view stays until the cursor is moved for sure
    if (!m_dragged) {
        if ((pos - m_pressPos).manhattanLength() < 6)
            return;
        m_dragged = true;
        m_dragPos = pos;
    }
    const QPointF d = pos - m_dragPos;
    m_dragPos = pos;
    if (m_drag == Pan) {
        // the point of the ground taken stays under the cursor
        double x, y;
        if (m_grabbed && pickLevel(pos, m_grabH, &x, &y)) {
            if (m_follow)
                setFollow(0);
            m_tx = m_frameTx + (m_grabX - x);
            m_ty = m_frameTy + (m_grabY - y);
            clampCamera();
            emit cameraChanged();
            refresh();
        }
    } else if (m_drag == Rotate) {
        // behind the aircraft: looked from another side of it, and goes on so
        m_followCome = false;
        if (m_follow == 2) {
            m_followTurn = wrap360(m_followTurn + d.x() * 0.3);
            if (m_followTurn > 180)
                m_followTurn -= 360;
        }
        m_bearing += d.x() * 0.3;
        m_tilt -= d.y() * 0.3;
        clampCamera();
        emit cameraChanged();
        refresh();
    }
}

void Map3DView::mouseReleaseEvent(QMouseEvent *event)
{
    const bool click = m_drag != None && !m_dragged && event->button() == m_pressButton;
    m_drag = None;
    event->accept();
    if (!click)
        return;
    // told with the place on the ground, as the flat map tells its clicks
    // (not valid over the sky: something drawn there may still be clicked)
    const QGeoCoordinate c = coordinateAt(m_pressPos.x(), m_pressPos.y());
    const QGeoCoordinate flat = c.isValid() ? QGeoCoordinate(c.latitude(), c.longitude()) : QGeoCoordinate();
    if (m_pressButton == Qt::LeftButton)
        emit clicked(flat, m_pressPos);
    else if (m_pressButton == Qt::RightButton)
        emit menuRequested(flat, m_pressPos);
}

void Map3DView::mouseUngrabEvent()
{
    m_drag = None;
}

void Map3DView::wheelEvent(QWheelEvent *event)
{
    const double f = std::pow(0.9985, event->angleDelta().y());
    m_followCome = false;
    m_distance = qBound(DistanceMin, m_distance * f, DistanceMax);
    // closer to what is under the cursor, not to the middle of the view
    double x, y, h;
    if (!m_follow && pick(event->position(), &x, &y, &h)) {
        const double s = m_distance / m_frameDistance;
        const double ex = m_frame.heightScale;
        m_tx = x + (m_frameTx - x) * s;
        m_ty = y + (m_frameTy - y) * s;
        m_targetH = (h + (m_frameTargetH * ex - h) * s) / ex;
    }
    clampCamera();
    emit cameraChanged();
    refresh();
    event->accept();
}
