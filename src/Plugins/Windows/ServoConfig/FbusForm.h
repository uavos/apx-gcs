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

#include <QWidget>
#include <QtCore>

#include "FbusBus.h"

namespace Ui {
class FbusForm;
}

class Unit;
class QTreeWidgetItem;
class QLabel;

class FbusForm : public QWidget
{
    Q_OBJECT

public:
    explicit FbusForm(QWidget *parent = nullptr);
    ~FbusForm();

    void setPort(int portID); // ID of the node serial port the servos are connected to
    void stop();              // stop sending frames to the port

private:
    Ui::FbusForm *ui;

    FbusBus bus;
    int _port{};
    QMetaObject::Connection _rx; // serial data of the selected unit

    // servo settings, indexed as fbus::settings
    QList<QWidget *> _editors;
    QList<QWidget *> _labels;
    QList<int> _values; // values read from the servo
    QList<bool> _known; // value is read from the servo
    int _sid{-1};       // servo the settings belong to
    bool _loaded{};     // settings are read from the servo

    enum { None, Read, Write } _op{None};
    QList<QPair<int, int>> _wq; // settings to write: index, value

    bool ready();
    int selected() const; // physical ID of the selected servo or -1
    QTreeWidgetItem *row(uint id, bool create = true);

    int editorValue(int idx) const;
    void setEditorValue(int idx, int value);
    void markModified(int idx);
    void clearSettings();
    void writeNext();

    void message(const QString &text, bool warning = false);

private slots:
    void unitSelected(Unit *unit);
    void serialData(quint8 portID, QByteArray data);
    void send(const QByteArray &data);

    void updateState();

    void btnRun(bool checked);
    void btnScan();
    void btnRead();
    void btnWrite();

    void found(uint id, uint appid);
    void scanDone(uint cnt);
    void setting(uint id, int idx, int value);
    void idChanged(uint id, uint id_new);
    void done(uint id, FbusBus::result_e result);
    void telemetry(uint id, uint appid, quint32 data);
};
