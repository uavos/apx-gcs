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

#include <ApxMisc/DelayedEvent.h>
#include <Fact/Fact.h>

#include "JoystickBackend.h"

class Joystick : public Fact
{
    Q_OBJECT
public:
    explicit Joystick(Fact *parent, const JoystickDeviceInfo &info, int device_index);

    int device_index; // number of the controller among the same models
    QString uid;      // hardware model id
    int instanceID;   // backend device id, negative when disconnected
    QString devName;

    Fact *f_conf;

    Fact *f_title;

    Fact *f_axes;
    Fact *f_buttons;
    Fact *f_hats;

    Fact *f_save;
    Fact *f_remove;

    QString juid() const;

    bool connected() const { return instanceID >= 0; }
    // true when the device is the same model with the same set of controls
    bool matches(const JoystickDeviceInfo &info) const;

    void setConnected(int id);
    void setDisconnected();

    void updateAxis(int i, qreal v);
    void updateButton(int i, bool v);
    void updateHat(int i, quint8 v);

    void loadConfig(const QJsonObject &config);
    QJsonObject saveConfig();

    // The greatest numbers of controls of a device: more than the system can
    // report (Linux: 63 axes, 767 buttons, 4 hats). Controls are created for
    // every number up to the greatest one found in a configuration,
    // so a configuration is not allowed to have numbers beyond these.
    static constexpr int MaxAxes = 256;
    static constexpr int MaxButtons = 1024;
    static constexpr int MaxHats = 64;
    // The configuration without settings of controls which can't exist.
    // Configurations come from files, which may be edited or damaged.
    static QJsonObject validConfig(QJsonObject config);

    // Controls of a device and their settings ("config" object of a configuration),
    // shared with the editor of saved configurations.
    // Controls are appended until the given numbers are reached.
    static void addControls(Fact *axes, Fact *buttons, Fact *hats, int na, int nb, int nh);
    static void loadControls(const QJsonObject &conf, Fact *axes, Fact *buttons, Fact *hats);
    static QJsonObject saveControls(Fact *axes, Fact *buttons, Fact *hats);
    // Edited settings are shown as modified until they are saved:
    // take the current settings of the page as the saved ones.
    static void markSaved(Fact *page, Fact *axes);

    void markSaved() { markSaved(this, f_axes); }

private:
    DelayedEvent saveEvent;

signals:
    void save();
};
