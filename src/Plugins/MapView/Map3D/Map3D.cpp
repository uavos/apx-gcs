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
#include "Map3D.h"
#include "Map3DView.h"

#include <App/App.h>
#include <App/AppDirs.h>
#include <Fleet/Fleet.h>
#include <Fleet/Unit.h>
#include <Mission/MissionGroup.h>
#include <Mission/Geo.h>
#include <Mission/Poi.h>
#include <Mission/Runway.h>
#include <Mission/Taxiway.h>
#include <Mission/UnitMission.h>
#include <Mission/Waypoint.h>

#include <QtQml>
#include <cmath>

namespace {
constexpr int TrackMax = 1500;     // points of a path flown
constexpr double TrackStep = 20;   // [m] between them, at first
constexpr double TrackJump = 5000; // [m] farther is another flight
} // namespace

Map3D::Map3D(Fact *parent)
    : Fact(parent, QString(PLUGIN_NAME).toLower(), tr("3D map"), tr("Map with the relief of the ground"), Group)
    , m_scene(new Map3DScene(this))
{
    setIcon("video-3d");
    // nothing to set: not listed with the tools
    setVisible(false);

    // Read a moment after it changes, and not later: a timer started is not started anew,
    // so an item that is dragged is drawn as it goes, not when it is let go
    m_rebuildTimer.setSingleShot(true);
    m_rebuildTimer.setInterval(16);
    connect(&m_rebuildTimer, &QTimer::timeout, this, &Map3D::rebuild);
    m_zonesTimer.setSingleShot(true);
    m_zonesTimer.setInterval(30);
    connect(&m_zonesTimer, &QTimer::timeout, this, &Map3D::rebuildZones);

    // the paths flown are written from now on, of the units there and of those to come
    auto fleet = Fleet::instance();
    for (int i = 0; i < fleet->size(); ++i)
        watchUnit(qobject_cast<Unit *>(fleet->child(i)));
    connect(fleet, &Fleet::unitRegistered, this, &Map3D::watchUnit);

    connect(fleet, &Fleet::currentChanged, this, &Map3D::bindUnit);
    bindUnit();

    qmlRegisterType<Map3DView>("Apx.Map3D", 1, 0, "Map3DView");

    loadQml("qrc:/" PLUGIN_NAME "/Map3DPlugin.qml");   // the view, in place of the flat map
    loadQml("qrc:/" PLUGIN_NAME "/Map3DControls.qml"); // its button over the map
}

void Map3D::setShow(bool v)
{
    if (m_show == v)
        return;
    m_show = v;
    emit showChanged();
    // the mission is read when it is looked at
    if (m_show) {
        m_rebuildTimer.start();
        m_zonesTimer.start();
    }
}

void Map3D::setFollow(bool v)
{
    if (m_follow == v)
        return;
    m_follow = v;
    emit followChanged();
}

QString Map3D::cachePath() const
{
    return AppDirs::storage().absoluteFilePath("terrain/terrarium");
}

// height of the home above the sea, as the unit tells it
static Fact *refFact(Unit *unit)
{
    if (!unit || !unit->f_mandala)
        return nullptr;
    return unit->f_mandala->fact(mandala::est::nav::ref::hmsl::uid);
}

void Map3D::bindUnit()
{
    if (m_watcher) {
        delete m_watcher;
        m_watcher = nullptr;
    }
    m_unit = Fleet::instance()->current();
    m_rebuildTimer.start();
    m_zonesTimer.start();
    watchUnit(m_unit);
    m_scene->setTrack(m_tracks.value(m_unit).points, !m_unit || !m_unit->isReplay());
    if (!m_unit || !m_unit->f_mission)
        return;

    m_watcher = new QObject(this);
    auto later = [this]() {
        if (!m_rebuildTimer.isActive())
            m_rebuildTimer.start();
    };
    auto zonesLater = [this]() {
        if (!m_zonesTimer.isActive())
            m_zonesTimer.start();
    };
    // an item chosen is told, see itemSelected()
    auto chosen = [this](MissionItem *item) {
        connect(item, &MissionItem::selectedChanged, m_watcher, [this, item]() {
            if (item->selected())
                emit itemSelected();
        });
    };
    auto mission = m_unit->f_mission;
    for (MissionGroup *group : {static_cast<MissionGroup *>(mission->f_wp),
                                static_cast<MissionGroup *>(mission->f_rw),
                                static_cast<MissionGroup *>(mission->f_tw),
                                static_cast<MissionGroup *>(mission->f_pi)}) {
        connect(group, &MissionGroup::distanceChanged, m_watcher, later);
        // items added or removed: those there now are watched
        // (queued: the watcher is not deleted from its own slot)
        connect(group, &Fact::sizeChanged, m_watcher, [this]() {
            QMetaObject::invokeMethod(this, &Map3D::bindUnit, Qt::QueuedConnection);
        });
        for (int i = 0; i < group->size(); ++i) {
            auto item = qobject_cast<MissionItem *>(group->child(i));
            if (!item)
                continue;
            connect(item, &MissionItem::geoPathChanged, m_watcher, later);
            connect(item, &MissionItem::coordinateChanged, m_watcher, later);
            connect(item, &MissionItem::selectedChanged, m_watcher, later);
            chosen(item);
            // put at another place of its group: the marks name the items by their places
            connect(item, &Fact::numChanged, m_watcher, later);
            if (auto wp = qobject_cast<Waypoint *>(item)) {
                connect(wp->f_altitude, &Fact::valueChanged, m_watcher, later);
                connect(wp->f_amsl, &Fact::valueChanged, m_watcher, later);
                connect(wp, &Waypoint::reachableChanged, m_watcher, later);
                connect(wp, &Waypoint::warningChanged, m_watcher, later);
                // the marks of the checks, see rebuild()
                connect(wp, &Fact::optsChanged, m_watcher, later);
            }
            // the label is its title: the radius and the direction of the loiter are told in it
            if (qobject_cast<Poi *>(item))
                connect(item, &Fact::titleChanged, m_watcher, later);
            if (auto rw = qobject_cast<Runway *>(item)) {
                connect(rw, &Runway::endPointChanged, m_watcher, later);
                connect(rw, &Runway::appPointChanged, m_watcher, later);
                connect(rw, &Runway::taChanged, m_watcher, later);
                connect(rw, &Fact::activeChanged, m_watcher, later);
            }
        }
    }
    if (auto ref = refFact(m_unit))
        connect(ref, &Fact::valueChanged, m_watcher, later);

    // the zones
    MissionGroup *zones = mission->f_geo;
    connect(zones, &Fact::sizeChanged, m_watcher, [this]() {
        QMetaObject::invokeMethod(this, &Map3D::bindUnit, Qt::QueuedConnection);
    });
    for (int i = 0; i < zones->size(); ++i) {
        auto geo = qobject_cast<Geo *>(zones->child(i));
        if (!geo)
            continue;
        connect(geo, &MissionItem::coordinateChanged, m_watcher, zonesLater);
        connect(geo, &MissionItem::selectedChanged, m_watcher, zonesLater);
        chosen(geo);
        connect(geo, &Fact::numChanged, m_watcher, zonesLater);
        connect(geo, &Fact::titleChanged, m_watcher, zonesLater);
        connect(geo, &Fact::optsChanged, m_watcher, zonesLater); // its colour
        connect(geo, &Geo::polygonChanged, m_watcher, zonesLater);
        connect(geo->f_p2, &MissionPoint::coordinateChanged, m_watcher, zonesLater);
        for (Fact *f : {geo->f_role, geo->f_shape, geo->f_top, geo->f_bottom, geo->f_radius})
            connect(f, &Fact::valueChanged, m_watcher, zonesLater);
    }
}

void Map3D::watchUnit(Unit *unit)
{
    if (!unit || m_tracks.contains(unit))
        return;
    m_tracks.insert(unit, {});
    connect(unit, &QObject::destroyed, this, [this, unit]() { m_tracks.remove(unit); });
    // queued: the latitude, the longitude and the height come one after another
    connect(
        unit, &Unit::coordinateChanged, this, [this, unit]() { trackUnit(unit); }, Qt::QueuedConnection);
    // straight up or down the place stays the same, and the unit tells nothing of it
    if (auto hmsl = unit->f_mandala ? unit->f_mandala->fact(mandala::est::nav::pos::hmsl::uid) : nullptr) {
        connect(
            hmsl, &Fact::valueChanged, this, [this, unit]() { trackUnit(unit); }, Qt::QueuedConnection);
    }
    connect(unit, &Unit::geoPathChanged, this, [this, unit]() { trackPath(unit); });
    trackPath(unit);
}

// the unit is at another place: one point more of its path, when it is far enough from the last
void Map3D::trackUnit(Unit *unit)
{
    auto it = m_tracks.find(unit);
    // gone meanwhile, or a record played: its path is known whole, see trackPath()
    if (it == m_tracks.end() || unit->isReplay())
        return;
    const QGeoCoordinate c = unit->coordinate();
    // a unit that does not know where it is tells zeros
    if (!c.isValid() || (c.latitude() == 0 && c.longitude() == 0))
        return;
    Map3DTrackPoint p;
    p.lat = c.latitude();
    p.lon = c.longitude();
    p.hmsl = qQNaN();
    if (unit->f_mandala) {
        if (auto f = unit->f_mandala->fact(mandala::est::nav::pos::hmsl::uid))
            p.hmsl = f->value().toFloat();
    }

    Track &t = it.value();
    if (t.step <= 0)
        t.step = TrackStep;
    bool whole = false;
    if (!t.points.isEmpty()) {
        const auto &last = t.points.constLast();
        double d = QGeoCoordinate(last.lat, last.lon).distanceTo(c);
        if (std::isfinite(p.hmsl) && std::isfinite(last.hmsl))
            d = std::hypot(d, double(p.hmsl - last.hmsl));
        if (d > TrackJump) {
            t.points.clear();
            t.step = TrackStep;
            whole = true;
        } else if (d < t.step) {
            return;
        }
    }
    t.points.append(p);
    if (t.points.size() > TrackMax) {
        // too long: every second point is left, and those to come are as rare
        QList<Map3DTrackPoint> half;
        half.reserve(t.points.size() / 2 + 1);
        for (int i = (t.points.size() - 1) % 2; i < t.points.size(); i += 2)
            half.append(t.points.at(i));
        t.points = half;
        t.step *= 2;
        whole = true;
    }
    if (unit != m_unit)
        return;
    if (whole)
        m_scene->setTrack(t.points, true);
    else
        m_scene->appendTrack(p);
}

// The path the unit keeps for the flat map is another one. Of a record played it is the
// whole flight, with its heights: shown as it is. Of a unit flying it has no heights:
// only watched to be forgotten when it is reset
void Map3D::trackPath(Unit *unit)
{
    auto it = m_tracks.find(unit);
    if (it == m_tracks.end())
        return;
    Track &t = it.value();
    const QGeoPath path = unit->geoPath();
    if (unit->isReplay()) {
        const QList<QGeoCoordinate> list = path.path();
        const int n = list.size();
        const int stride = qMax(1, (n + TrackMax - 1) / TrackMax);
        t.points.clear();
        t.points.reserve(n / stride + 2);
        for (int i = 0; i < n; i += stride) {
            // the last point is the end of the flight, whatever the stride is
            const auto &c = list.at(i + stride < n ? i : n - 1);
            t.points.append({c.latitude(), c.longitude(), float(c.altitude())});
        }
    } else if (path.isEmpty() && !t.points.isEmpty()) {
        t.points.clear();
        t.step = TrackStep;
    } else {
        return;
    }
    if (unit == m_unit)
        m_scene->setTrack(t.points, !unit->isReplay());
}

void Map3D::rebuild()
{
    // nothing is looked at: read when it is
    if (!show())
        return;

    QList<Map3DLeg> legs;
    QList<Map3DRunway> runways;
    QList<Map3DPoint> points;
    QList<Map3DTaxiway> taxiways;
    double ref = qQNaN();

    if (m_unit && m_unit->f_mission) {
        auto mission = m_unit->f_mission;
        if (auto f = refFact(m_unit))
            ref = f->value().toDouble();

        for (int i = 0; i < mission->f_wp->size(); ++i) {
            auto wp = qobject_cast<Waypoint *>(mission->f_wp->child(i));
            if (!wp)
                continue;
            Map3DLeg leg;
            leg.path = wp->geoPath().path();
            // the waypoint itself ends the path, whatever the path is
            if (leg.path.isEmpty() || leg.path.constLast() != wp->coordinate())
                leg.path.append(wp->coordinate());
            leg.altitude = wp->f_altitude->value().toDouble();
            leg.amsl = wp->f_amsl->value().toBool();
            leg.title = QString::number(wp->num() + 1);
            leg.kind = legs.isEmpty() ? 1 : !wp->reachable() ? 2 : wp->warning() ? 3 : 0;
            leg.index = i;
            leg.selected = wp->selected();
            // What the flat map reads of the options of a waypoint (WaypointItem.qml):
            // "alarm" and "pathColor" are set by the elevation map where the ground is too
            // close, "denyZone" and "denyPath" by the check of the zones not to fly in
            const QVariantMap opts = wp->opts();
            leg.alarm = opts.value("alarm").toBool() || opts.value("denyZone").toBool();
            if (opts.value("pathColor").isValid())
                leg.pathColor = QColor(opts.value("pathColor").toString());
            else if (opts.value("denyPath").toBool())
                leg.pathColor = QColor(Qt::red);
            legs.append(leg);
        }
        for (int i = 0; i < mission->f_rw->size(); ++i) {
            auto rw = qobject_cast<Runway *>(mission->f_rw->child(i));
            if (!rw)
                continue;
            Map3DRunway r;
            r.start = rw->coordinate();
            r.end = rw->endPoint();
            r.app = rw->appPoint();
            r.approach = rw->f_approach->value().toInt();
            r.taCenter = rw->taCenter();
            r.taRadius = rw->taRadius();
            r.taPath = rw->taPath().path();
            // as the flat map: named by its number, H is for no approach
            r.title = QString("%1%2").arg(r.approach > 0 ? "" : "H").arg(rw->num() + 1);
            r.index = i;
            r.selected = rw->selected();
            r.active = rw->active();
            // the way to the circle: of the runway landed on, the one chosen or the only one
            r.taPathShown = r.active || r.selected || mission->f_rw->size() == 1;
            runways.append(r);
        }
        for (int i = 0; i < mission->f_pi->size(); ++i) {
            auto poi = qobject_cast<Poi *>(mission->f_pi->child(i));
            if (!poi)
                continue;
            Map3DPoint p;
            p.coordinate = poi->coordinate();
            p.title = poi->title();
            p.index = i;
            p.selected = poi->selected();
            points.append(p);
        }
        for (int i = 0; i < mission->f_tw->size(); ++i) {
            auto tw = qobject_cast<Taxiway *>(mission->f_tw->child(i));
            if (!tw)
                continue;
            Map3DTaxiway t;
            t.coordinate = tw->coordinate();
            t.path = tw->geoPath().path();
            t.title = QString::number(tw->num() + 1);
            t.index = i;
            t.selected = tw->selected();
            taxiways.append(t);
        }
    }
    m_scene->set(legs, runways, points, taxiways, ref);
}

void Map3D::rebuildZones()
{
    if (!show())
        return;

    QList<Map3DZone> zones;
    if (m_unit && m_unit->f_mission) {
        MissionGroup *group = m_unit->f_mission->f_geo;
        for (int i = 0; i < group->size(); ++i) {
            auto geo = qobject_cast<Geo *>(group->child(i));
            if (!geo)
                continue;
            Map3DZone z;
            z.coordinate = geo->coordinate();
            switch ((xbus::mission::geo_s::shape_e) geo->f_shape->value().toInt()) {
            case xbus::mission::geo_s::CIRCLE:
                z.shape = Map3DZone::Circle;
                z.radius = std::abs(geo->f_radius->value().toDouble());
                break;
            case xbus::mission::geo_s::POLYGON:
                z.shape = Map3DZone::Polygon;
                z.points = geo->polygon().perimeter();
                break;
            case xbus::mission::geo_s::LINE:
                z.shape = Map3DZone::Line;
                z.points.append(geo->f_p2->coordinate());
                break;
            }
            z.top = geo->f_top->value().toDouble();
            z.bottom = geo->f_bottom->value().toDouble();
            z.color = QColor(geo->opts().value("color").toString());
            if (!z.color.isValid())
                z.color = QColor(0xE6, 0x51, 0x00);
            z.keepIn = geo->f_role->value().toInt() == xbus::mission::geo_s::SAFE;
            z.title = geo->title();
            z.index = i;
            z.selected = geo->selected();
            zones.append(z);
        }
    }
    m_scene->setZones(zones);
}

MissionGroup *Map3D::group(const QString &kind) const
{
    if (!m_unit || !m_unit->f_mission)
        return nullptr;
    auto mission = m_unit->f_mission;
    if (kind == "wp")
        return mission->f_wp;
    if (kind == "rw")
        return mission->f_rw;
    if (kind == "poi")
        return mission->f_pi;
    if (kind == "tw")
        return mission->f_tw;
    if (kind == "geo")
        return mission->f_geo;
    return nullptr;
}

MissionItem *Map3D::item(const QString &kind, int index) const
{
    // the handles of a runway are the runway
    const bool handle = kind == "rwe" || kind == "rwa";
    auto g = group(handle ? QStringLiteral("rw") : kind);
    if (!g || index < 0 || index >= g->size())
        return nullptr;
    return qobject_cast<MissionItem *>(g->child(index));
}

void Map3D::select(MissionItem *it)
{
    // through the mission: the flat map chooses the item too, and lets it go as it does
    m_unit->f_mission->setSelectedItem(it);
    if (!it->selected())
        it->setSelected(true);
}

void Map3D::itemClicked(const QString &kind, int index)
{
    auto it = item(kind, index);
    if (!it)
        return;
    if (it->selected())
        it->trigger();
    else
        select(it);
}

void Map3D::itemMoved(const QString &kind, int index, const QGeoCoordinate &coordinate)
{
    auto it = item(kind, index);
    if (!it || !coordinate.isValid())
        return;
    const QGeoCoordinate c(coordinate.latitude(), coordinate.longitude());
    auto rw = qobject_cast<Runway *>(it);
    if (rw && kind == "rwe")
        rw->setEndPoint(c); // turned and made longer
    else if (rw && kind == "rwa")
        rw->setAppPoint(c); // the approach made longer, the circle put to the side
    else
        it->setCoordinate(c);
}

void Map3D::deselectItems()
{
    for (const auto &kind : {QStringLiteral("wp"), QStringLiteral("rw"), QStringLiteral("poi"),
                             QStringLiteral("tw"), QStringLiteral("geo")}) {
        auto g = group(kind);
        if (!g)
            continue;
        for (int i = 0; i < g->size(); ++i) {
            if (auto it = qobject_cast<MissionItem *>(g->child(i)))
                it->setSelected(false);
        }
    }
}
