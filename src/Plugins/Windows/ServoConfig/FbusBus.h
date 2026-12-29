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

#include <QtCore>

#include "fbus_master.h"

// FBUS bus master on top of a serial port of the node.
// Every interval one packet is sent to the port: the control frame (channels)
// followed by the downlink frame (service request or telemetry poll).
class FbusBus : public QObject
{
    Q_OBJECT

public:
    explicit FbusBus(QObject *parent = nullptr);

    using result_e = fbus::Master::result_e;

    void start();
    void stop(); // active service is cancelled
    bool active() const { return _timer.isActive(); }
    bool busy() const { return _master.busy(); }

    void setInterval(int ms);
    void setChannel(int ch);    // channel to control [1..16] or zero for all channels
    void setPosition(double v); // position of controlled channels [-1..+1], others are in the middle

    // services, the bus is started when necessary
    // return false if another service is active or the value is not acceptable
    bool scan();
    bool read(uint id);
    bool write(uint id, int idx, int value); // idx is fbus::settings index

public slots:
    void receive(const QByteArray &data); // data received by the port

private:
    struct Master : fbus::Master
    {
        explicit Master(FbusBus *bus)
            : bus(bus)
        {}
        FbusBus *bus;

        void fbus_found(uint8_t id, uint16_t appid) override { emit bus->found(id, appid); }
        void fbus_scan_done(uint8_t cnt) override { emit bus->scanDone(cnt); }
        void fbus_setting(uint8_t id, size_t idx, int32_t value) override
        {
            bus->settingRead(id, (int) idx, value);
        }
        void fbus_done(uint8_t id, result_e result) override { bus->serviceDone(id, result); }
    };
    Master _master{this};

    QTimer _timer;
    QElapsedTimer _time;

    int _channel{};
    double _position{};

    QList<quint8> _ids; // devices to poll for telemetry
    int _poll{};
    int _id_old{-1}; // physical ID of the servo before it is changed by the service

    QByteArray _dl; // last downlink frame
    QByteArray _rx;
    QElapsedTimer _rx_time;

    quint32 time() const { return (quint32) (_time.nsecsElapsed() / 1000); } // [us]

    void uplink(const fbus::uplink_s &f);
    void settingRead(uint id, int idx, int value);
    void serviceDone(uint id, result_e result);

private slots:
    void update();

signals:
    void send(QByteArray data); // data to send to the port

    void activeChanged();

    void found(uint id, uint appid); // appid is zero until the device sends telemetry
    void scanDone(uint cnt);
    void setting(uint id, int idx, int value);
    void idChanged(uint id, uint id_new);
    void done(uint id, FbusBus::result_e result);

    void telemetry(uint id, uint appid, quint32 data);
};
