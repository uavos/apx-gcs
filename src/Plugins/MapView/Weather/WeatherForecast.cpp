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
#include "WeatherForecast.h"

#include <cmath>

static constexpr double cloud_layer_pct = 50; // cover that makes a layer (broken)

// pressure levels with wind, temperature, cloud cover and geopotential height, surface to ~5.5 km
static const int levels_hpa[] = {1000, 975, 950, 925, 900, 850, 800, 700, 600, 500};
// near surface winds, height above the model terrain
static const int levels_agl[] = {10, 80, 120, 180};
// values with no height
static const char *surface_vars[] = {
    "temperature_2m",
    "dew_point_2m",
    "pressure_msl",
    "surface_pressure",
    "cloud_cover",
    "cloud_cover_low",
    "cloud_cover_mid",
    "cloud_cover_high",
    "precipitation",
    "precipitation_probability",
    "wind_gusts_10m",
    "freezing_level_height",
    "weather_code",
};


// WeatherSample

WeatherSample WeatherSample::mix(const WeatherSample &a, const WeatherSample &b, double k)
{
    if (!a.valid)
        return b;
    if (!b.valid)
        return a;
    static constexpr double WeatherSample::*fields[] = {
        &WeatherSample::u,          &WeatherSample::v,          &WeatherSample::t,
        &WeatherSample::p,          &WeatherSample::cloud,      &WeatherSample::cloudTotal,
        &WeatherSample::cloudLow,   &WeatherSample::cloudMid,   &WeatherSample::cloudHigh,
        &WeatherSample::freezing,   &WeatherSample::elevation,  &WeatherSample::t2m,
        &WeatherSample::dew,        &WeatherSample::qnh,        &WeatherSample::precip,
        &WeatherSample::precipProb, &WeatherSample::gusts,
    };
    WeatherSample r = k < 0.5 ? a : b; // the weather code of the nearest
    for (auto f : fields) {
        const double va = a.*f, vb = b.*f;
        r.*f = qIsNaN(va) ? vb : qIsNaN(vb) ? va : va + (vb - va) * k;
    }
    // The cloud base has no value where there is no cloud layer: that is not a value
    // missing, to be taken from the other. Between a clear sky and a layer it is of the
    // nearest, as r has it: a clear hour gets no cloud base of the hour after
    if (!qIsNaN(a.cloudBase) && !qIsNaN(b.cloudBase))
        r.cloudBase = a.cloudBase + (b.cloudBase - a.cloudBase) * k;
    return r;
}

// ForecastNode

// value of the levels at the altitude, the levels with no value are skipped
static double levelValue(const QList<ForecastNode::Level> &levels, double ForecastNode::Level::*m, double alt)
{
    const ForecastNode::Level *below = nullptr;
    for (const auto &l : levels) {
        if (qIsNaN(l.*m))
            continue;
        if (alt <= l.h) {
            if (!below)
                return l.*m;
            const double k = l.h > below->h ? (alt - below->h) / (l.h - below->h) : 0;
            return below->*m + (l.*m - below->*m) * k;
        }
        below = &l;
    }
    return below ? below->*m : qQNaN();
}

WeatherSample ForecastNode::sample(int hour, double altMsl) const
{
    WeatherSample s;
    if (hour < 0 || hour >= profile.size() || hour >= surface.size())
        return s;
    const auto &levels = profile.at(hour);
    const auto &sf = surface.at(hour);
    s.valid = true;
    s.u = levelValue(levels, &Level::u, altMsl);
    s.v = levelValue(levels, &Level::v, altMsl);
    s.t = levelValue(levels, &Level::t, altMsl);
    s.p = levelValue(levels, &Level::p, altMsl);
    s.cloud = levelValue(levels, &Level::cloud, altMsl);
    // under the lowest level with the cloud cover: clear when under the cloud base
    if (!qIsNaN(sf.cloudBase) && altMsl < sf.cloudBase)
        s.cloud = 0;
    s.cloudBase = sf.cloudBase;
    s.cloudTotal = sf.cloudTotal;
    s.cloudLow = sf.cloudLow;
    s.cloudMid = sf.cloudMid;
    s.cloudHigh = sf.cloudHigh;
    s.freezing = sf.freezing;
    s.elevation = elevation;
    s.t2m = sf.t2m;
    s.dew = sf.dew;
    s.qnh = sf.qnh;
    s.precip = sf.precip;
    s.precipProb = sf.precipProb;
    s.gusts = sf.gusts;
    s.code = sf.code;
    return s;
}

WeatherSample ForecastNode::sampleAt(qint64 epoch, double altMsl) const
{
    if (hours.isEmpty())
        return {};
    const double pos = double(epoch - hours.first()) / 3600.0;
    if (pos <= 0)
        return sample(0, altMsl);
    const int last = int(hours.size()) - 1;
    if (pos >= last)
        return sample(last, altMsl);
    const int i = int(pos);
    return WeatherSample::mix(sample(i, altMsl), sample(i + 1, altMsl), pos - i);
}

// request and reply

QStringList forecastVariables()
{
    QStringList vars;
    for (auto v : surface_vars)
        vars << v;
    for (int h : levels_agl)
        vars << QString("wind_speed_%1m").arg(h) << QString("wind_direction_%1m").arg(h);
    for (int p : levels_hpa)
        vars << QString("wind_speed_%1hPa").arg(p) << QString("wind_direction_%1hPa").arg(p)
             << QString("geopotential_height_%1hPa").arg(p) << QString("temperature_%1hPa").arg(p)
             << QString("cloud_cover_%1hPa").arg(p);

    return vars;
}

static QList<double> jsonDoubles(const QJsonObject &hourly, const QString &key, int n)
{
    QList<double> list;
    auto arr = hourly.value(key).toArray();
    for (int i = 0; i < n; ++i) {
        auto v = arr.at(i);
        list.append(v.isDouble() ? v.toDouble() : qQNaN());
    }
    return list;
}

// base of the lowest cloud layer: the height where the cover of the levels gets to a layer.
// Under the lowest level it is the condensation level of the surface air (125 m per degree
// of the dew point spread)
static double cloudBase(const QList<ForecastNode::Level> &levels, double elevation, double t2m, double dew, double cloudLow)
{
    const double lcl = (qIsNaN(t2m) || qIsNaN(dew)) ? qQNaN() : elevation + 125.0 * qMax(0.0, t2m - dew);
    const ForecastNode::Level *below = nullptr;
    for (const auto &l : levels) {
        if (qIsNaN(l.cloud))
            continue;
        if (l.cloud >= cloud_layer_pct) {
            if (!below)
                return qIsNaN(lcl) ? l.h : qMin(l.h, lcl);
            return below->h + (cloud_layer_pct - below->cloud) / (l.cloud - below->cloud) * (l.h - below->h);
        }
        below = &l;
    }
    // the levels are too far apart to see a thin low layer
    if (!qIsNaN(cloudLow) && cloudLow >= cloud_layer_pct && !qIsNaN(lcl))
        return lcl;
    return qQNaN();
}

bool parseForecast(const QByteArray &json,
                   const QList<QGeoCoordinate> &requested,
                   QList<ForecastNode> *nodes,
                   QString *error)
{
    auto doc = QJsonDocument::fromJson(json);
    QJsonArray results;
    if (doc.isArray())
        results = doc.array();
    else
        results.append(doc.object());

    QList<ForecastNode> list;
    for (int ni = 0; ni < results.size(); ++ni) {
        auto r = results.at(ni).toObject();
        if (r.contains("error")) {
            *error = r.value("reason").toString();
            return false;
        }
        ForecastNode n;
        n.coordinate = ni < requested.size()
                           ? requested.at(ni)
                           : QGeoCoordinate(r.value("latitude").toDouble(), r.value("longitude").toDouble());
        n.elevation = r.value("elevation").toDouble();
        auto hourly = r.value("hourly").toObject();
        auto times = hourly.value("time").toArray();
        int cnt = times.size();
        for (const auto &t : times) {
            auto dt = QDateTime::fromString(t.toString(), Qt::ISODate);
            dt.setTimeZone(QTimeZone::utc());
            n.hours.append(dt.toSecsSinceEpoch());
        }

        QHash<QString, QList<double>> sf;
        for (auto v : surface_vars)
            sf.insert(v, jsonDoubles(hourly, v, cnt));

        // profile per hour
        struct Src
        {
            QList<double> h, s, d, t, c;
            double p;
        };
        QList<Src> src;
        for (int h : levels_agl) {
            Src s;
            s.s = jsonDoubles(hourly, QString("wind_speed_%1m").arg(h), cnt);
            s.d = jsonDoubles(hourly, QString("wind_direction_%1m").arg(h), cnt);
            s.h = QList<double>(cnt, n.elevation + h);
            s.t = s.c = QList<double>(cnt, qQNaN());
            s.p = qQNaN();
            src.append(s);
        }
        for (int p : levels_hpa) {
            Src s;
            s.s = jsonDoubles(hourly, QString("wind_speed_%1hPa").arg(p), cnt);
            s.d = jsonDoubles(hourly, QString("wind_direction_%1hPa").arg(p), cnt);
            s.h = jsonDoubles(hourly, QString("geopotential_height_%1hPa").arg(p), cnt);
            s.t = jsonDoubles(hourly, QString("temperature_%1hPa").arg(p), cnt);
            s.c = jsonDoubles(hourly, QString("cloud_cover_%1hPa").arg(p), cnt);
            s.p = p;
            src.append(s);
        }
        for (int hi = 0; hi < cnt; ++hi) {
            const double t2m = sf["temperature_2m"].at(hi);
            QList<ForecastNode::Level> levels;
            // the surface air
            levels.append({n.elevation + 2, qQNaN(), qQNaN(), t2m, qQNaN(), sf["surface_pressure"].at(hi)});
            for (const auto &s : src) {
                const double h = s.h.at(hi), sp = s.s.at(hi), dir = s.d.at(hi);
                // a pressure level under the terrain is not the weather
                if (qIsNaN(h) || h < n.elevation)
                    continue;
                ForecastNode::Level l{h, qQNaN(), qQNaN(), s.t.at(hi), s.c.at(hi), s.p};
                if (!qIsNaN(sp) && !qIsNaN(dir)) {
                    const double rad = qDegreesToRadians(dir);
                    l.u = -sp * std::sin(rad);
                    l.v = -sp * std::cos(rad);
                }
                levels.append(l);
            }
            std::sort(levels.begin(), levels.end(), [](const auto &a, const auto &b) {
                return a.h < b.h;
            });
            n.profile.append(levels);

            ForecastNode::Surface s;
            s.t2m = t2m;
            s.dew = sf["dew_point_2m"].at(hi);
            s.qnh = sf["pressure_msl"].at(hi);
            s.cloudTotal = sf["cloud_cover"].at(hi);
            s.cloudLow = sf["cloud_cover_low"].at(hi);
            s.cloudMid = sf["cloud_cover_mid"].at(hi);
            s.cloudHigh = sf["cloud_cover_high"].at(hi);
            s.cloudBase = cloudBase(levels, n.elevation, s.t2m, s.dew, s.cloudLow);
            s.precip = sf["precipitation"].at(hi);
            s.precipProb = sf["precipitation_probability"].at(hi);
            s.gusts = sf["wind_gusts_10m"].at(hi);
            s.freezing = sf["freezing_level_height"].at(hi);
            const double code = sf["weather_code"].at(hi);
            s.code = qIsNaN(code) ? -1 : int(code);
            n.surface.append(s);
        }
        if (!n.hours.isEmpty())
            list.append(n);
    }
    if (list.isEmpty()) {
        *error = "empty reply";
        return false;
    }
    *nodes = list;
    return true;
}

WeatherSample sampleNodes(const QList<ForecastNode> &nodes, const QGeoCoordinate &c, double altMsl, qint64 epoch)
{
    if (nodes.isEmpty())
        return {};
    // two nearest nodes
    int i1 = -1, i2 = -1;
    double d1 = 1e12, d2 = 1e12;
    for (int i = 0; i < nodes.size(); ++i) {
        double d = nodes.at(i).coordinate.distanceTo(c);
        if (d < d1) {
            i2 = i1;
            d2 = d1;
            i1 = i;
            d1 = d;
        } else if (d < d2) {
            i2 = i;
            d2 = d;
        }
    }
    const auto s1 = nodes.at(i1).sampleAt(epoch, altMsl);
    if (i2 < 0 || d1 < 1)
        return s1;
    // inverse distance weights
    const auto s2 = nodes.at(i2).sampleAt(epoch, altMsl);
    return WeatherSample::mix(s1, s2, d1 / (d1 + d2));
}

// RainGrid

int precipKind(int code)
{
    if ((code >= 71 && code <= 77) || code == 85 || code == 86)
        return PrecipSnow;
    if (code == 56 || code == 57 || code == 66 || code == 67)
        return PrecipSleet; // freezing drizzle and rain
    if (code >= 95)
        return PrecipThunderstorm;
    return PrecipRain;
}

// Mercator ordinate of the latitude, part of the world map side from the north
static double mercatorY(double lat)
{
    const double r = qDegreesToRadians(qBound(-85.0, lat, 85.0));
    return (1.0 - std::log(std::tan(r) + 1.0 / std::cos(r)) / M_PI) / 2.0;
}
static double mercatorLat(double y)
{
    return qRadiansToDegrees(std::atan(std::sinh(M_PI * (1.0 - 2.0 * y))));
}

RainGrid RainGrid::area(double west, double east, double south, double north, int cols, int rows)
{
    RainGrid g;
    g.west = west;
    g.east = east;
    g.south = south;
    g.north = north;
    g.cols = cols;
    g.rows = rows;
    return g;
}

double RainGrid::wrap(double lon)
{
    lon = std::fmod(lon + 180.0, 360.0);
    return (lon < 0 ? lon + 360.0 : lon) - 180.0;
}

double RainGrid::near(double lon) const
{
    const double mid = (west + east) / 2;
    return mid + wrap(lon - mid);
}

QList<QGeoCoordinate> RainGrid::places() const
{
    QList<QGeoCoordinate> list;
    if (cols < 2 || rows < 2)
        return list;
    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < cols; ++c)
            list.append(QGeoCoordinate(south + (north - south) * r / (rows - 1),
                                       wrap(west + (east - west) * c / (cols - 1))));
    }
    return list;
}

bool RainGrid::covers(double w, double e, double s, double n) const
{
    // the same area may be told a turn of the world away
    const double turn = near((w + e) / 2) - (w + e) / 2;
    return valid() && w + turn >= west && e + turn <= east && s >= south && n <= north;
}

double RainGrid::at(double lat, double lon, qint64 epoch) const
{
    if (!valid())
        return qQNaN();
    lon = near(lon);
    if (lat < south || lat > north || lon < west || lon > east)
        return qQNaN();
    const double fc = (lon - west) / (east - west) * (cols - 1);
    const double fr = (lat - south) / (north - south) * (rows - 1);
    const int c0 = qBound(0, int(fc), cols - 2);
    const int r0 = qBound(0, int(fr), rows - 2);
    const double kc = fc - c0, kr = fr - r0;

    const int last = int(hours.size()) - 1;
    const double pos = qBound(0.0, double(epoch - hours.first()) / 3600.0, double(last));
    const int h0 = qMin(int(pos), qMax(0, last - 1));
    const int h1 = qMin(h0 + 1, last);
    const double kh = pos - h0;

    // a place with no value does not take part
    double sum = 0, weight = 0;
    auto add = [&](int r, int c, double k) {
        const auto &v = values.at(r * cols + c);
        if (h1 >= v.size())
            return;
        const double a = v.at(h0), b = v.at(h1);
        const double x = qIsNaN(a) ? b : qIsNaN(b) ? a : a + (b - a) * kh;
        if (qIsNaN(x))
            return;
        sum += x * k;
        weight += k;
    };
    add(r0, c0, (1 - kr) * (1 - kc));
    add(r0, c0 + 1, (1 - kr) * kc);
    add(r0 + 1, c0, kr * (1 - kc));
    add(r0 + 1, c0 + 1, kr * kc);
    return weight > 0 ? sum / weight : qQNaN();
}

int RainGrid::kindAt(double lat, double lon, qint64 epoch) const
{
    if (!valid() || codes.size() != values.size())
        return PrecipRain;
    lon = near(lon);
    const int c0 = qBound(0, int((lon - west) / (east - west) * (cols - 1)), cols - 2);
    const int r0 = qBound(0, int((lat - south) / (north - south) * (rows - 1)), rows - 2);
    const int h = qBound(0, qRound(double(epoch - hours.first()) / 3600.0), int(hours.size()) - 1);
    double best = -1;
    int code = -1;
    for (int place : {r0 * cols + c0, r0 * cols + c0 + 1, (r0 + 1) * cols + c0, (r0 + 1) * cols + c0 + 1}) {
        const auto &v = values.at(place);
        const auto &k = codes.at(place);
        if (h >= v.size() || h >= k.size() || qIsNaN(v.at(h)) || qIsNaN(k.at(h)))
            continue;
        if (v.at(h) > best) {
            best = v.at(h);
            code = int(k.at(h));
        }
    }
    return precipKind(code);
}

QVariantMap RainGrid::picture(qint64 epoch, int size) const
{
    QVariantMap m;
    if (!valid() || size < 2)
        return m;
    const double yn = mercatorY(north), ys = mercatorY(south);
    QList<double> list;
    QList<int> kinds;
    list.reserve(size * size);
    kinds.reserve(size * size);
    double max = 0;
    int maxKind = PrecipRain;
    for (int r = 0; r < size; ++r) {
        // centres of the picture cells
        const double lat = mercatorLat(yn + (ys - yn) * (r + 0.5) / size);
        for (int c = 0; c < size; ++c) {
            const double lon = west + (east - west) * (c + 0.5) / size;
            const double v = at(lat, lon, epoch);
            const int kind = kindAt(lat, lon, epoch);
            list.append(v);
            kinds.append(kind);
            if (v > max) {
                max = v;
                maxKind = kind;
            }
        }
    }
    m["size"] = size;
    m["values"] = QVariant::fromValue(list);
    m["kinds"] = QVariant::fromValue(kinds);
    m["maxKind"] = maxKind;
    m["latitude"] = mercatorLat((yn + ys) / 2);
    m["longitude"] = wrap((west + east) / 2);
    m["width"] = (east - west) / 360.0;
    m["height"] = ys - yn;
    m["max"] = max;
    return m;
}

QStringList rainVariables()
{
    return {"precipitation", "weather_code"};
}

bool parseRain(const QByteArray &json, RainGrid *grid, QString *error)
{
    auto doc = QJsonDocument::fromJson(json);
    QJsonArray results;
    if (doc.isArray())
        results = doc.array();
    else
        results.append(doc.object());

    if (results.size() == 1 && results.at(0).toObject().contains("error")) {
        *error = results.at(0).toObject().value("reason").toString();
        return false;
    }
    if (results.size() != grid->cols * grid->rows) {
        *error = "incomplete reply";
        return false;
    }
    QList<qint64> hours;
    QList<QList<double>> values, codes;
    for (const auto &rv : results) {
        auto hourly = rv.toObject().value("hourly").toObject();
        auto times = hourly.value("time").toArray();
        if (hours.isEmpty()) {
            for (const auto &t : times) {
                auto dt = QDateTime::fromString(t.toString(), Qt::ISODate);
                dt.setTimeZone(QTimeZone::utc());
                hours.append(dt.toSecsSinceEpoch());
            }
        }
        values.append(jsonDoubles(hourly, "precipitation", int(hours.size())));
        codes.append(jsonDoubles(hourly, "weather_code", int(hours.size())));
    }
    if (hours.isEmpty()) {
        *error = "empty reply";
        return false;
    }
    grid->hours = hours;
    grid->values = values;
    grid->codes = codes;
    return true;
}
