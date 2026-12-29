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
#include "FbusBus.h"

// received bytes are not parts of the same frame after the pause
static constexpr qint64 rx_gap_ms{100};

FbusBus::FbusBus(QObject *parent)
    : QObject(parent)
{
    _time.start();
    _timer.setTimerType(Qt::PreciseTimer);
    _timer.setInterval(20);
    connect(&_timer, &QTimer::timeout, this, &FbusBus::update);
}

void FbusBus::start()
{
    if (active())
        return;
    _rx.clear();
    _dl.clear();
    _timer.start();
    emit activeChanged();
}

void FbusBus::stop()
{
    if (!active())
        return;
    _timer.stop();
    _master = Master(this);
    _id_old = -1;
    emit activeChanged();
}

void FbusBus::setInterval(int ms)
{
    _timer.setInterval(ms);
}

void FbusBus::setChannel(int ch)
{
    _channel = ch;
}

void FbusBus::setPosition(double v)
{
    _position = v;
}

bool FbusBus::scan()
{
    if (busy())
        return false;
    _ids.clear();
    _master.scan(time());
    start();
    return true;
}

bool FbusBus::read(uint id)
{
    if (busy() || id > fbus::phy_id_max)
        return false;
    _master.read(time(), (uint8_t) id);
    start();
    return true;
}

bool FbusBus::write(uint id, int idx, int value)
{
    if (busy() || id > fbus::phy_id_max || idx < 0)
        return false;
    if (!_master.write(time(), (uint8_t) id, (size_t) idx, value))
        return false;
    if (fbus::settings[idx].field == fbus::FIELD_PHY_ID && (uint) value != id)
        _id_old = (int) id;
    start();
    return true;
}

void FbusBus::update()
{
    uint8_t buf[fbus::control_size + fbus::downlink_size];

    // channels
    uint16_t ch[fbus::channels];
    const uint16_t v = fbus::ch_value((float) _position);
    for (size_t i = 0; i < fbus::channels; i++)
        ch[i] = (_channel == 0 || _channel == (int) i + 1) ? v : fbus::ch_mid;
    const size_t pos = fbus::encode_control(buf, ch);

    // service request or telemetry poll
    uint8_t *dl = &buf[pos];
    size_t size = _master.downlink(time(), dl);
    if (!size) {
        if (_ids.isEmpty()) {
            size = fbus::encode_null(dl);
        } else {
            if (_poll >= _ids.size())
                _poll = 0;
            size = fbus::encode_poll(dl, _ids.at(_poll++));
        }
    }
    _dl = QByteArray((const char *) dl, (qsizetype) size);

    emit send(QByteArray((const char *) buf, (qsizetype) (pos + size)));
}

void FbusBus::receive(const QByteArray &data)
{
    if (!active())
        return;

    if (_rx_time.isValid() && _rx_time.elapsed() > rx_gap_ms)
        _rx.clear();
    _rx_time.start();
    _rx.append(data);

    // frames may start at any position of the received data
    qsizetype pos = 0;
    while (_rx.size() - pos >= (qsizetype) fbus::uplink_size) {
        const auto *p = (const uint8_t *) _rx.constData() + pos;
        fbus::uplink_s f;
        if (!fbus::decode_uplink(p, &f)) {
            pos++;
            continue;
        }
        // the port may receive its own transmission
        const bool echo = _dl.size() == (qsizetype) fbus::uplink_size
                          && memcmp(p, _dl.constData(), fbus::uplink_size) == 0;
        pos += fbus::uplink_size;
        if (!echo)
            uplink(f);
    }
    _rx.remove(0, pos);
}

void FbusBus::uplink(const fbus::uplink_s &f)
{
    if (f.phy_id > fbus::phy_id_max)
        return;

    // replies of a device, see fbus::Master::uplink
    const bool empty = f.prim == fbus::PRIM_NULL && !f.appid && !f.data;
    const bool tlm = f.prim == fbus::PRIM_DATA && f.appid;
    const bool reply = empty || tlm || f.prim == fbus::PRIM_RESPONSE;
    if (reply && !_ids.contains(f.phy_id))
        _ids.append(f.phy_id);

    _master.uplink(time(), f);

    if (tlm)
        emit telemetry(f.phy_id, f.appid, f.data);
}

void FbusBus::settingRead(uint id, int idx, int value)
{
    if (_id_old >= 0 && (int) id != _id_old) {
        // the servo has answered by its new physical ID
        const uint id_old = (uint) _id_old;
        _id_old = -1;
        _ids.removeAll((quint8) id_old);
        if (!_ids.contains((quint8) id))
            _ids.append((quint8) id);
        emit idChanged(id_old, id);
    }
    emit setting(id, idx, value);
}

void FbusBus::serviceDone(uint id, result_e result)
{
    _id_old = -1;
    emit done(id, result);
}
