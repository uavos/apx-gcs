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
#include "Joystick.h"
#include <App/App.h>
#include <App/AppDirs.h>
#include <App/AppLog.h>

#include "JoystickAxis.h"

Joystick::Joystick(Fact *parent, const JoystickDeviceInfo &info, int device_index)
    : Fact(parent, "j#", "", "", Group | Bool | FlatModel | ModifiedGroup)
    , device_index(device_index)
    , uid(info.uid)
    , instanceID(info.id)
    , devName(info.name)
{
    f_conf = new Fact(this, "conf", tr("Configuration"), tr("Configuration title"), Enum);

    f_title = new Fact(this, "ctitle", tr("Title"), tr("Configuration title"), Text);
    connect(f_title, &Fact::valueChanged, this, [this]() {
        // a controller without configuration is shown by the device name
        const QString s = f_title->text().simplified();
        if (s.isEmpty()) {
            setTitle(devName);
            setDescr(QString("A%1 B%2 H%3 [%4]")
                         .arg(f_axes->size())
                         .arg(f_buttons->size())
                         .arg(f_hats->size())
                         .arg(uid));
        } else {
            setTitle(s);
            setDescr(devName);
        }
    });

    f_title->setOption(ModifiedTrack);

    f_axes = new Fact(this, "axes", tr("Axes"), "", Section | ModifiedGroup);
    f_buttons = new Fact(this, "buttons", tr("Buttons"), "", Section | ModifiedGroup);
    f_hats = new Fact(this, "hats", tr("Hats"), "", Section | ModifiedGroup);

    f_save = new Fact(this,
                      "save",
                      tr("Save"),
                      tr("Save configuration"),
                      Action | Apply,
                      "content-save");

    f_remove = new Fact(this,
                        "remove",
                        tr("Remove"),
                        tr("Remove configuration"),
                        Action | Remove,
                        "delete");

    setTitle(devName);

    addControls(f_axes, f_buttons, f_hats, info.axes, info.buttons, info.hats);

    setDescr(QString("A%1 B%2 H%3 [%4]")
                 .arg(f_axes->size())
                 .arg(f_buttons->size())
                 .arg(f_hats->size())
                 .arg(uid));

    connect(this, &Fact::valueChanged, this, [this]() { setActive(connected() && value().toBool()); });
    setValue(true);

    //save config
    saveEvent.setInterval(1000);
    connect(&saveEvent, &DelayedEvent::triggered, this, &Joystick::save);
    connect(f_title, &Fact::valueChanged, &saveEvent, &DelayedEvent::schedule);
    FactList f_list{f_axes, f_buttons, f_hats};
    for (auto f : f_list) {
        for (int i = 0; i < f->size(); ++i) {
            connect(f->child(i), &Fact::valueChanged, &saveEvent, &DelayedEvent::schedule);
            for (int j = 0; j < f->child(i)->size(); ++j) {
                connect(f->child(i)->child(j),
                        &Fact::valueChanged,
                        &saveEvent,
                        &DelayedEvent::schedule);
            }
        }
    }
}
QString Joystick::juid() const
{
    return QString("%1:%2:%3").arg(device_index).arg(devName).arg(uid);
}

bool Joystick::matches(const JoystickDeviceInfo &info) const
{
    return uid == info.uid && devName == info.name && f_axes->size() == info.axes
           && f_buttons->size() == info.buttons && f_hats->size() == info.hats * 4;
}

void Joystick::setConnected(int id)
{
    instanceID = id;
    if (value().toBool())
        setActive(true);
}
void Joystick::setDisconnected()
{
    instanceID = -1;
    const bool wasActive = active();
    setActive(false);
    // axes keep their last commands, except those set to reset
    if (wasActive) {
        for (auto f : f_axes->facts())
            static_cast<JoystickAxis *>(f)->deviceLost();
    }
    // controls can't be released anymore
    for (auto f : f_buttons->facts())
        f->setActive(false);
    for (auto f : f_hats->facts())
        f->setActive(false);
}
void Joystick::updateAxis(int i, qreal v)
{
    JoystickAxis *f = static_cast<JoystickAxis *>(f_axes->child(i));
    if (f)
        f->update(v);
}
void Joystick::updateButton(int i, bool v)
{
    Fact *f = f_buttons->child(i);
    if (!f)
        return;
    f->setActive(v);
    if (!v)
        return;
    QString s = f->text().simplified();
    if (s.isEmpty())
        return;
    App::jsexec(s);
}
void Joystick::updateHat(int i, quint8 v)
{
    quint8 m = 1;
    for (int j = 0; j < 4; ++j) {
        bool b = v & m;
        m <<= 1;
        Fact *f = f_hats->child(i * 4 + j);
        if (!f)
            continue;
        f->setActive(b);
        if (!b)
            continue;
        QString s = f->text().simplified();
        if (s.isEmpty())
            continue;
        App::jsexec(s);
    }
}

QJsonObject Joystick::validConfig(QJsonObject config)
{
    const struct
    {
        const char *name;
        int max;
    } groups[] = {
        {"axes", MaxAxes},
        {"buttons", MaxButtons},
        {"hats", MaxHats * 4}, // a hat is four controls
    };

    QJsonObject conf = config.value("config").toObject();
    bool changed = false;
    for (const auto &g : groups) {
        const QJsonArray controls = conf.value(g.name).toArray();
        QJsonArray valid;
        for (const QJsonValue &v : controls) {
            const int id = v.toObject().value("id").toInt();
            if (id >= 1 && id <= g.max)
                valid.append(v);
        }
        if (valid.size() == controls.size())
            continue;
        qWarning() << "Joystick config" << config.value("title").toString() << g.name
                   << "ignored:" << controls.size() - valid.size();
        changed = true;
        if (valid.isEmpty())
            conf.remove(g.name);
        else
            conf.insert(g.name, valid);
    }
    if (changed)
        config["config"] = conf;
    return config;
}

void Joystick::addControls(Fact *axes, Fact *buttons, Fact *hats, int na, int nb, int nh)
{
    while (axes->size() < na) {
        auto f = new JoystickAxis(axes);
        f->setOption(HighlightActive);
        f->setOption(ModifiedTrack);
        f->f_hyst->setOption(ModifiedTrack);
        f->f_reset->setOption(ModifiedTrack);
    }
    while (buttons->size() < nb) {
        const int i = buttons->size();
        auto f = new Fact(buttons, QString("button%1").arg(i), QString::number(i + 1), "", Text);
        f->setOption(HighlightActive);
        f->setOption(ModifiedTrack);
    }
    while (hats->size() < nh * 4) {
        const int i = hats->size() / 4;
        const QString n = QString::number(i + 1);
        FactList list;
        list << new Fact(hats, QString("hat%1_u").arg(i), n + "_UP", "", Text);
        list << new Fact(hats, QString("hat%1_r").arg(i), n + "_RIGHT", "", Text);
        list << new Fact(hats, QString("hat%1_d").arg(i), n + "_DOWN", "", Text);
        list << new Fact(hats, QString("hat%1_l").arg(i), n + "_LEFT", "", Text);
        for (auto f : list) {
            f->setOption(HighlightActive);
            f->setOption(ModifiedTrack);
        }
    }
}

void Joystick::loadControls(const QJsonObject &conf, Fact *axes, Fact *buttons, Fact *hats)
{
    //clear
    for (int i = 0; i < axes->size(); ++i)
        static_cast<JoystickAxis *>(axes->child(i))->loadConfig(QJsonObject());
    for (int i = 0; i < buttons->size(); ++i)
        buttons->child(i)->setValue(QVariant());
    for (int i = 0; i < hats->size(); ++i)
        hats->child(i)->setValue(QVariant());

    //load
    for (const auto jsv : conf["axes"].toArray()) {
        const auto jso = jsv.toObject();
        int i = jso.value("id").toInt() - 1;
        JoystickAxis *f = static_cast<JoystickAxis *>(axes->child(i));
        if (f)
            f->loadConfig(jso);
    }
    for (const auto jsv : conf["buttons"].toArray()) {
        const auto jso = jsv.toObject();
        int i = jso.value("id").toInt() - 1;
        Fact *f = buttons->child(i);
        if (!f)
            continue;
        f->setValue(jso.value("scr"));
    }
    for (const auto jsv : conf["hats"].toArray()) {
        const auto jso = jsv.toObject();
        int i = jso.value("id").toInt() - 1;
        Fact *f = hats->child(i);
        if (!f)
            continue;
        f->setValue(jso.value("scr"));
    }
}

QJsonObject Joystick::saveControls(Fact *axes, Fact *buttons, Fact *hats)
{
    QJsonObject conf;
    FactList f_list{axes, buttons, hats};
    for (auto f : f_list) {
        QJsonArray a;
        for (int i = 0; i < f->size(); ++i) {
            QString s = f->child(i)->text().simplified();
            if (s.isEmpty())
                continue;
            QJsonObject v;
            v.insert("id", i + 1);
            v.insert("scr", s);
            if (f == axes) {
                auto axis = static_cast<JoystickAxis *>(f->child(i));
                v.insert("hyst", axis->f_hyst->value().toDouble());
                if (axis->f_reset->value().toBool())
                    v.insert("reset", true);
            }
            a.append(v);
        }
        if (!a.empty())
            conf.insert(f->name(), a);
    }
    return conf;
}

void Joystick::markSaved(Fact *page, Fact *axes)
{
    page->backup();
    // an axis is a group with a value, which is not kept by the backup
    for (auto f : axes->facts())
        f->setBackupValue(f->value());
}

void Joystick::loadConfig(const QJsonObject &config)
{
    f_title->setValue(config["title"]);
    loadControls(config["config"].toObject(), f_axes, f_buttons, f_hats);
    markSaved();
}

QJsonObject Joystick::saveConfig()
{
    QJsonObject config;
    config.insert("title", f_title->text());
    config.insert("name", devName);
    config.insert("index", device_index);
    config.insert("uid", uid);
    config.insert("config", saveControls(f_axes, f_buttons, f_hats));
    return config;
}
