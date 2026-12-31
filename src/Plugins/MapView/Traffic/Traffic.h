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

#include "TrafficModels.h"

#include <App/AppDirs.h>
#include <Fact/Fact.h>
#include <QtConcurrent>
#include <QtCore>
#include <QtNetwork>
#include <QtPositioning>

// ADS-B traffic (readsb style API) and airspaces (OpenAIP) around the current unit
class Traffic : public Fact
{
    Q_OBJECT

    Q_PROPERTY(QAbstractListModel *aircraft READ aircraft CONSTANT)
    Q_PROPERTY(QAbstractItemModel *aircraftSorted READ aircraftSorted CONSTANT) // threats first
    Q_PROPERTY(QAbstractListModel *airspaces READ airspaces CONSTANT)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    // no internet: the network is unreachable or the requests fail at the network layer
    Q_PROPERTY(bool offline READ offline NOTIFY offlineChanged)
    Q_PROPERTY(QStringList countries READ countries CONSTANT)
    // hex of the aircraft with the info panel pinned on the map (click), empty is none
    Q_PROPERTY(QString selected READ selected WRITE setSelected NOTIFY selectedChanged)
    // hex of the aircraft highlighted by a click in the list or on the radar (a white frame
    // on the map, the radar and the list, no info panel), empty is none
    Q_PROPERTY(QString highlighted READ highlighted WRITE setHighlighted NOTIFY highlightedChanged)
    // the path of the chosen aircraft (the selected one, or else the highlighted) since it
    // was first seen: a list of QGeoCoordinate with altitudes [m], up to the place it is at
    Q_PROPERTY(QVariantList track READ track NOTIFY trackChanged)
    // the unit state the alerts were computed with (updated with every reply):
    // the origin is the unit (not the map center), its altitude in m (NaN when unknown)
    // and the altitude kind: "PA" pressure altitude from sns.baro.mbar, "HMSL" from GNSS, "" none
    Q_PROPERTY(bool unitOrigin READ unitOrigin NOTIFY unitStateChanged)
    Q_PROPERTY(double unitAltM READ unitAltM NOTIFY unitStateChanged)
    Q_PROPERTY(QString unitAltSrc READ unitAltSrc NOTIFY unitStateChanged)
    // the unit is in the air (cmd.nav.ins.inair): the conflicts are predicted in the air only
    Q_PROPERTY(bool unitInAir READ unitInAir NOTIFY unitStateChanged)
    // the conflict parameters at the alertness level: red is a conflict within the time,
    // yellow the cones overlap (the timing apart)
    Q_PROPERTY(int alertLevel READ alertLevel NOTIFY paramsChanged)
    Q_PROPERTY(double horizonS READ horizonS NOTIFY paramsChanged) // the time
    Q_PROPERTY(double radiusKm READ radiusKm NOTIFY paramsChanged) // the request radius
    // the units of the views: nautical miles, feet, knots (as the ATC talks) or km, m, m/s;
    // the "nautical" item, toggled by the NM/km buttons of the panels. The texts are made
    // here so that every view shows the same; the nm argument keeps the bindings live
    Q_PROPERTY(bool nautical READ nautical WRITE setNautical NOTIFY paramsChanged)

public:
    explicit Traffic(Fact *parent = nullptr);

    Fact *f_enabled{nullptr};
    Fact *f_radius{nullptr};
    Fact *f_nautical{nullptr}; // the units of the views
    Fact *f_country; // airspaces country code, empty is off
    // the only parameter of the conflict prediction, see Traffic.cpp
    Fact *f_alertness{nullptr};
    Fact *f_view3d;  // 3D traffic window on/off

    QAbstractListModel *aircraft() const { return _aircraft; }
    QAbstractItemModel *aircraftSorted() const { return _aircraftSorted; }
    QAbstractListModel *airspaces() const { return _airspaces; }
    QString status() const { return _status; }
    bool offline() const { return _offline; }
    QStringList countries() const; // airspaces exports available on OpenAIP, "Off" is off
    QStringList cachedCountries() const; // the part of countries() with a file in the cache
    QString selected() const { return _selected; }
    void setSelected(const QString &hex);
    QString highlighted() const { return _highlighted; }
    void setHighlighted(const QString &hex);
    QVariantList track() const;
    bool unitOrigin() const { return _unit.valid; }
    bool unitInAir() const { return _unit.inAir; }
    double unitAltM() const { return _unit.altM; }
    QString unitAltSrc() const;
    int alertLevel() const;
    double horizonS() const;
    double spreadSin() const; // the sine of the cone half angle at the level
    double radiusKm() const;
    bool nautical() const;
    void setNautical(bool v);
    Q_INVOKABLE QString distText(double km, bool nm) const;    // "12.3 km" or "6.6 NM"
    Q_INVOKABLE QString altText(double m, bool nm) const;      // "1234 m" or "4049 ft", "---" unknown
    Q_INVOKABLE QString altDiffText(double m, bool nm) const;  // "+123 m" or "+404 ft"
    Q_INVOKABLE QString vsText(double ms, bool nm) const;      // "2.5 m/s" or "492 ft/min"
    Q_INVOKABLE QString spdText(double kt, bool nm) const;     // "120 m/s" or "233 kt"
    Q_INVOKABLE QString tauText(double s) const;               // "45 s" or "12:30", "---" never
    Q_INVOKABLE QString distUnit(bool nm) const { return nm ? "NM" : "km"; }
    Q_INVOKABLE double distToKm(double v, bool nm) const { return nm ? v * 1.852 : v; }
    Q_INVOKABLE double distFromKm(double km, bool nm) const { return nm ? km / 1.852 : km; }

    // map view center, used when the current unit has no position
    Q_INVOKABLE void setMapCenter(const QGeoCoordinate &c) { _mapCenter = c; }

    // the prediction for the 3D view (empty hex is the unit): a list of {t, ring, lo, hi},
    // the ring a flat [east, north, ...] m, lo/hi the altitude band, relative to the
    // aircraft: the cone of its motion over the ground
    Q_INVOKABLE QVariantList reachVolume(const QString &hex) const;

private:
    AircraftModel *_aircraft;
    QSortFilterProxyModel *_aircraftSorted;
    AirspaceModel *_airspaces;
    QObject *_window3d{nullptr};

    QNetworkAccessManager _net;
    QTimer _timer;
    QPointer<QNetworkReply> _adsbReply;
    QPointer<QNetworkReply> _atcReply;

    QGeoCoordinate _mapCenter;
    qint64 _adsbHoldMs{0}; // no ADS-B requests until this time (rate limit backoff)
    int _adsbBackoffMs{0};

    // airspaces: the country file is parsed in a worker thread and kept,
    // the model gets the part around the origin and is updated when the origin moves
    QFutureWatcher<QList<Airspace>> _atcWatcher;
    QList<Airspace> _atcAll;
    QString _atcCountry;   // country of _atcAll (and of the request in progress)
    qint64 _atcRetryAtMs{0}; // retry the download at this time (HTTP errors), 0 is none
    QGeoCoordinate _atcFilterOrigin;
    double _atcFilterDist{0};
    QList<int> _atcShown;  // indexes of _atcAll in the model
    // the download failed without a connection: only the cached countries are offered,
    // no downloads until the plugin is switched off and on
    bool _atcBlocked{false};
    // the country files are kept in the storage next to the maps cache (as TileLoader does):
    // Storage/airspaces/openaip/<cc>.geojson
    static auto cachePath() { return AppDirs::storage().absoluteFilePath("airspaces"); }
    static auto cacheFile(const QString &cc)
    {
        return QStringList({cachePath(), "openaip", cc + ".geojson"}).join('/');
    }
    void filterAirspaces(bool force = false);
    void clearAirspaces();
    void updateCountryDescr();

    QString _selected;
    QString _highlighted;
    void dropGone(); // clear the selection and the highlight of an aircraft that is gone

    // The paths of all aircraft in range, kept while they are there, so that the whole
    // path is known when one is chosen. Cheap: a point is 12 bytes and is added when the
    // aircraft moved by the step; a full path is thinned to every second point and its
    // step doubled, so a path is never over track_points_max points, however long
    struct TrackPoint
    {
        qint32 lat, lon; // 1e-7 deg
        float alt;       // m, NaN when unknown
    };
    struct Track
    {
        QList<TrackPoint> points;
        float step{50}; // m
    };
    QHash<QString, Track> _tracks;
    void updateTracks(const QList<Aircraft> &list);
    QString trackHex() const { return _selected.isEmpty() ? _highlighted : _selected; }

    // the unit position, altitude and velocity the alerts are relative to
    struct UnitState
    {
        bool valid{false}; // the unit has a position (otherwise the map center is the origin)
        QGeoCoordinate pos;
        double altM{qQNaN()}; // NaN when unknown
        bool baro{false};     // altM is the pressure altitude (compare with the ADS-B baro)
        double spdMs{0};      // ground speed, m/s
        double crsDeg{0};     // course, deg
        double vsMs{0};       // vertical speed, m/s
        bool inAir{false};    // cmd.nav.ins.inair yes or hover, and not parked (see unitState)
    };
    UnitState _unit;
    UnitState unitState() const;

    QString _status;
    QString _adsbStatus;
    QString _atcStatus;
    void updateStatus();

    // offline is reported while the plugin is enabled and either the OS says the network
    // is unreachable or the last request failed below HTTP (no route, DNS, timeout).
    // ADS-B goes on at a slower rate while offline, a reply clears both flags.
    bool _offline{false};
    bool _netDown{false}; // QNetworkInformation reachability
    bool _reqDown{false}; // the last reply failed at the network layer
    static bool isNetworkDown(QNetworkReply *reply);
    void setRequestDown(bool v);
    void updateOffline();

    // the unit position, or the map center when the unit has no position
    QGeoCoordinate origin() const;
    static void abortReply(QNetworkReply *reply); // abort by the plugin, not a timeout

    void requestAdsb();
    void requestAtc();

private slots:
    void onEnabledChanged();
    void onTimer();
    void onAdsbReply();
    void onAtcReply();
    void onAtcParsed();
    void onReachabilityChanged();

signals:
    void statusChanged();
    void offlineChanged();
    void selectedChanged();
    void highlightedChanged();
    void trackChanged();
    void unitStateChanged();
    void paramsChanged(); // alertness, radius
    void useChanged();    // the "use" item was switched (the panel comes to front)
    void trafficUpdated(); // a complete ADS-B reply was merged into the model
};
