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
#include "FbusForm.h"
#include <App/AppLog.h>
#include <Fleet/Fleet.h>

#include <QtWidgets>

#include "ui_FbusForm.h"

// servos table columns
enum { COL_ID, COL_APPID, COL_CUR, COL_VLT, COL_TMP, COL_STS };

// editors of servo settings, indexed as fbus::settings
struct setting_ui_s
{
    QString title;
    QString descr;
    QString suffix;
    QStringList options;
};
static QList<setting_ui_s> settings_ui()
{
    return {
        {FbusForm::tr("Physical ID"), FbusForm::tr("Address of the servo on the bus"), {}, {}},
        {FbusForm::tr("Application ID"),
         FbusForm::tr("Telemetry sensor ID is 6800 (hex) plus this value"),
         {},
         {}},
        {FbusForm::tr("Telemetry interval"), {}, FbusForm::tr(" ms"), {}},
        {FbusForm::tr("Range"), {}, {}, {"120°", "90°", "180°"}},
        {FbusForm::tr("Direction"),
         {},
         {},
         {FbusForm::tr("clockwise"), FbusForm::tr("counterclockwise")}},
        {FbusForm::tr("Pulse"), {}, {}, {FbusForm::tr("1500 us"), FbusForm::tr("760 us")}},
        {FbusForm::tr("Channel"), FbusForm::tr("Control channel of the servo"), {}, {}},
        {FbusForm::tr("Center"), FbusForm::tr("Neutral position offset"), {}, {}},
        {FbusForm::tr("Holding strength"), {}, {}, {}},
        {FbusForm::tr("Smoothing"), {}, {}, {}},
        {FbusForm::tr("Deadband"), {}, {}, {}},
        {FbusForm::tr("Firmware"), {}, {}, {}},
    };
}

FbusForm::FbusForm(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::FbusForm)
{
    ui->setupUi(this);

    ui->eInterval->setValue(QSettings().value(objectName() + "_interval", 20).toInt());
    bus.setInterval(ui->eInterval->value());
    connect(ui->eInterval, &QSpinBox::valueChanged, this, [this](int v) {
        QSettings().setValue(objectName() + "_interval", v);
        bus.setInterval(v);
    });

    // servos
    ui->tree->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    ui->tree->header()->setSectionResizeMode(QHeaderView::Stretch);
    ui->tree->header()->setSectionResizeMode(COL_ID, QHeaderView::ResizeToContents);
    ui->tree->sortByColumn(COL_ID, Qt::AscendingOrder);
    ui->tree->setSortingEnabled(true);
    connect(ui->tree, &QTreeWidget::currentItemChanged, this, &FbusForm::updateState);

    // settings
    const auto sui = settings_ui();
    Q_ASSERT(sui.size() == (qsizetype) fbus::settings_cnt);
    for (int i = 0; i < (int) fbus::settings_cnt; i++) {
        const auto &s = fbus::settings[i];
        const auto &u = sui.at(i);
        QWidget *w;
        if (!s.writable) {
            w = new QLabel(this);
        } else if (!u.options.isEmpty()) {
            auto e = new QComboBox(this);
            e->addItems(u.options);
            connect(e, &QComboBox::currentIndexChanged, this, [this, i]() { markModified(i); });
            w = e;
        } else {
            auto e = new QSpinBox(this);
            e->setRange(s.min, s.max);
            e->setSuffix(u.suffix);
            connect(e, &QSpinBox::valueChanged, this, [this, i]() { markModified(i); });
            w = e;
        }
        w->setToolTip(u.descr);
        // settings are in two columns
        auto label = new QLabel(u.title + ":", this);
        const int rows = (int) (fbus::settings_cnt + 1) / 2;
        const int col = i < rows ? 0 : 3;
        ui->gridSettings->addWidget(label, i % rows, col);
        ui->gridSettings->addWidget(w, i % rows, col + 1);
        _editors.append(w);
        _labels.append(label);
        _values.append(0);
        _known.append(false);
    }
    ui->gridSettings->setColumnMinimumWidth(2, 12);
    ui->gridSettings->setColumnStretch(1, 1);
    ui->gridSettings->setColumnStretch(4, 1);
    clearSettings();

    // test
    ui->cbChannel->addItem(tr("All"));
    for (int i = 1; i <= (int) fbus::channels; i++)
        ui->cbChannel->addItem(QString::number(i));
    connect(ui->cbChannel, &QComboBox::currentIndexChanged, &bus, &FbusBus::setChannel);
    connect(ui->sPos, &QSlider::valueChanged, this, [this](int v) {
        bus.setPosition(v / 100.0);
        ui->lbPos->setText(QString("%1 %").arg(v));
    });
    connect(ui->btnMin, &QPushButton::clicked, this, [this]() {
        ui->sPos->setValue(ui->sPos->minimum());
    });
    connect(ui->btnMid, &QPushButton::clicked, this, [this]() { ui->sPos->setValue(0); });
    connect(ui->btnMax, &QPushButton::clicked, this, [this]() {
        ui->sPos->setValue(ui->sPos->maximum());
    });

    connect(ui->btnRun, &QPushButton::toggled, this, &FbusForm::btnRun);
    connect(ui->btnScan, &QPushButton::clicked, this, &FbusForm::btnScan);
    connect(ui->btnRead, &QPushButton::clicked, this, &FbusForm::btnRead);
    connect(ui->btnWrite, &QPushButton::clicked, this, &FbusForm::btnWrite);

    connect(&bus, &FbusBus::send, this, &FbusForm::send);
    connect(&bus, &FbusBus::activeChanged, this, &FbusForm::updateState);
    connect(&bus, &FbusBus::found, this, &FbusForm::found);
    connect(&bus, &FbusBus::scanDone, this, &FbusForm::scanDone);
    connect(&bus, &FbusBus::setting, this, &FbusForm::setting);
    connect(&bus, &FbusBus::idChanged, this, &FbusForm::idChanged);
    connect(&bus, &FbusBus::done, this, &FbusForm::done);
    connect(&bus, &FbusBus::telemetry, this, &FbusForm::telemetry);

    connect(Fleet::instance(), &Fleet::unitSelected, this, &FbusForm::unitSelected);
    unitSelected(Fleet::instance()->current());
    updateState();
}

FbusForm::~FbusForm()
{
    delete ui;
}

void FbusForm::setPort(int portID)
{
    _port = portID;
}

void FbusForm::stop()
{
    if (!bus.active())
        return;
    bus.stop();
    ui->lbStatus->setText(tr("Stopped"));
    updateState();
}

void FbusForm::unitSelected(Unit *unit)
{
    // frames are not sent to another unit without the user's command
    disconnect(_rx);
    stop();

    auto protocol = unit ? unit->protocol() : nullptr;
    if (!protocol)
        return;
    _rx = connect(protocol->data(), &PData::serialData, this, &FbusForm::serialData);
}

void FbusForm::serialData(quint8 portID, QByteArray data)
{
    if ((int) portID != _port)
        return;
    bus.receive(data);
}

void FbusForm::send(const QByteArray &data)
{
    auto unit = Fleet::instance()->current();
    auto protocol = unit ? unit->protocol() : nullptr;
    if (!protocol)
        return;
    protocol->data()->sendSerial(static_cast<quint8>(_port), data);
}

bool FbusForm::ready()
{
    auto unit = Fleet::instance()->current();
    if (unit && unit->protocol())
        return true;
    message(tr("No datalink with the selected unit"), true);
    return false;
}

void FbusForm::message(const QString &text, bool warning)
{
    ui->lbStatus->setText(text);
    if (warning)
        apxMsgW() << text;
    else
        apxMsg() << text;
}

int FbusForm::selected() const
{
    auto item = ui->tree->currentItem();
    return item ? item->data(COL_ID, Qt::DisplayRole).toInt() : -1;
}

QTreeWidgetItem *FbusForm::row(uint id, bool create)
{
    for (int i = 0; i < ui->tree->topLevelItemCount(); i++) {
        auto item = ui->tree->topLevelItem(i);
        if (item->data(COL_ID, Qt::DisplayRole).toUInt() == id)
            return item;
    }
    if (!create)
        return nullptr;

    auto item = new QTreeWidgetItem();
    item->setData(COL_ID, Qt::DisplayRole, id);
    ui->tree->addTopLevelItem(item);
    if (!ui->tree->currentItem())
        ui->tree->setCurrentItem(item);
    return item;
}

void FbusForm::updateState()
{
    const bool active = bus.active();
    const bool busy = bus.busy();
    const int id = selected();
    const bool loaded = _loaded && id >= 0 && id == _sid;

    if (!active) {
        // active command is cancelled when the bus is stopped
        _op = None;
        _wq.clear();
    }

    {
        QSignalBlocker b(ui->btnRun);
        ui->btnRun->setChecked(active);
        ui->btnRun->setText(active ? tr("Stop") : tr("Start"));
    }

    ui->btnScan->setEnabled(!busy);
    ui->btnRead->setEnabled(!busy && id >= 0);
    ui->btnWrite->setEnabled(!busy && loaded);
    for (int i = 0; i < _editors.size(); i++)
        _editors.at(i)->setEnabled(!busy && loaded && _known.at(i));

    ui->gbSettings->setTitle(_sid >= 0 ? tr("Settings of servo #%1").arg(_sid) : tr("Settings"));
}

void FbusForm::btnRun(bool checked)
{
    if (!checked) {
        stop();
    } else if (ready()) {
        bus.start();
        ui->lbStatus->setText(tr("Running"));
    }
    updateState();
}

void FbusForm::btnScan()
{
    if (!ready())
        return;
    ui->tree->clear();
    clearSettings();
    if (bus.scan())
        message(tr("Scanning for servos").append("..."));
    updateState();
}

void FbusForm::btnRead()
{
    const int id = selected();
    if (id < 0 || !ready())
        return;
    clearSettings();
    if (bus.read((uint) id)) {
        _sid = id;
        _op = Read;
        ui->lbStatus->setText(tr("Reading settings of servo #%1").arg(id).append("..."));
    }
    updateState();
}

void FbusForm::btnWrite()
{
    if (!_loaded || !ready())
        return;

    // changed settings, servo IDs are changed last
    _wq.clear();
    QList<QPair<int, int>> ids;
    for (int i = 0; i < _editors.size(); i++) {
        if (!_known.at(i) || !fbus::settings[i].writable)
            continue;
        const int v = editorValue(i);
        if (v == _values.at(i))
            continue;
        const uint8_t field = fbus::settings[i].field;
        if (field == fbus::FIELD_PHY_ID)
            ids.append({i, v});
        else if (field == fbus::FIELD_APP_ID)
            ids.prepend({i, v});
        else
            _wq.append({i, v});
    }
    _wq.append(ids);

    if (_wq.isEmpty()) {
        ui->lbStatus->setText(tr("Settings are not changed"));
        return;
    }
    _op = Write;
    writeNext();
}

void FbusForm::writeNext()
{
    const auto w = _wq.takeFirst();
    const QString name = fbus::settings[w.first].name;
    if (bus.write((uint) _sid, w.first, w.second)) {
        ui->lbStatus->setText(tr("Writing %1 of servo #%2").arg(name).arg(_sid).append("..."));
    } else {
        _op = None;
        _wq.clear();
        message(tr("Servo #%1: %2 is not written").arg(_sid).arg(name), true);
    }
    updateState();
}

int FbusForm::editorValue(int idx) const
{
    QWidget *w = _editors.at(idx);
    if (auto e = qobject_cast<QSpinBox *>(w))
        return e->value();
    if (auto e = qobject_cast<QComboBox *>(w))
        return e->currentIndex() < 0 ? _values.at(idx) : e->currentIndex();
    return _values.at(idx);
}

void FbusForm::setEditorValue(int idx, int value)
{
    QWidget *w = _editors.at(idx);
    QSignalBlocker b(w);
    if (auto e = qobject_cast<QSpinBox *>(w))
        e->setValue(value);
    else if (auto e = qobject_cast<QComboBox *>(w))
        e->setCurrentIndex(value < e->count() ? value : -1);
    else if (auto e = qobject_cast<QLabel *>(w))
        e->setText(QString::number(value));
}

void FbusForm::markModified(int idx)
{
    auto label = _labels.at(idx);
    QFont f = label->font();
    f.setBold(_known.at(idx) && editorValue(idx) != _values.at(idx));
    label->setFont(f);
}

void FbusForm::clearSettings()
{
    _sid = -1;
    _loaded = false;
    for (int i = 0; i < _editors.size(); i++) {
        _known[i] = false;
        QWidget *w = _editors.at(i);
        QSignalBlocker b(w);
        if (auto e = qobject_cast<QSpinBox *>(w))
            e->clear();
        else if (auto e = qobject_cast<QComboBox *>(w))
            e->setCurrentIndex(-1);
        else if (auto e = qobject_cast<QLabel *>(w))
            e->clear();
        markModified(i);
    }
}

void FbusForm::found(uint id, uint appid)
{
    auto item = row(id);
    if (appid)
        item->setText(COL_APPID, QString::number(appid, 16).toUpper());
}

void FbusForm::scanDone(uint cnt)
{
    message(tr("Scan finished: %1 found").arg(cnt), cnt == 0);
    updateState();
}

void FbusForm::setting(uint id, int idx, int value)
{
    if ((int) id != _sid || idx < 0 || idx >= _editors.size())
        return;
    _values[idx] = value;
    _known[idx] = true;
    setEditorValue(idx, value);
    markModified(idx);
}

void FbusForm::idChanged(uint id, uint id_new)
{
    if ((int) id == _sid)
        _sid = (int) id_new;

    auto item = row(id, false);
    auto item_new = row(id_new, false);
    if (item && item_new && item != item_new) {
        // the servo has already replied by the new ID
        delete item;
        item = nullptr;
    }
    if (item)
        item->setData(COL_ID, Qt::DisplayRole, id_new);
    else
        item = item_new ? item_new : row(id_new);
    ui->tree->setCurrentItem(item);
}

void FbusForm::done(uint id, FbusBus::result_e result)
{
    const auto op = _op;

    if (result != fbus::Master::DONE) {
        _op = None;
        _wq.clear();
        QString s;
        switch (result) {
        default:
            s = tr("not found");
            break;
        case fbus::Master::NO_DATA:
            s = tr("no telemetry, application ID is unknown");
            break;
        case fbus::Master::NO_REPLY:
            s = tr("no reply to the request");
            break;
        case fbus::Master::MISMATCH:
            s = tr("value is not accepted");
            break;
        }
        message(tr("Servo #%1: %2").arg(id).arg(s), true);
        updateState();
        return;
    }

    switch (op) {
    default:
        break;
    case Read:
        _op = None;
        _loaded = true;
        ui->lbStatus->setText(tr("Settings of servo #%1 are read").arg(id));
        break;
    case Write:
        if (!_wq.isEmpty()) {
            writeNext();
            return;
        }
        _op = None;
        message(tr("Settings of servo #%1 are saved").arg(id));
        break;
    }
    updateState();
}

void FbusForm::telemetry(uint id, uint appid, quint32 data)
{
    auto item = row(id);
    item->setText(COL_APPID, QString::number(appid, 16).toUpper());

    if (appid < fbus::appid_servo_first || appid > fbus::appid_servo_last) {
        // not a servo
        item->setText(COL_CUR, QString("%1").arg(data, 8, 16, QChar('0')).toUpper());
        return;
    }
    const uint sts = (data >> 24) & 0xFF;
    item->setText(COL_CUR, QString("%1 A").arg((data & 0xFF) * 0.1, 0, 'f', 1));
    item->setText(COL_VLT, QString("%1 V").arg(((data >> 8) & 0xFF) * 0.1, 0, 'f', 1));
    item->setText(COL_TMP, QString("%1 °C").arg((data >> 16) & 0xFF));
    item->setText(COL_STS, sts ? tr("stall (%1)").arg(sts, 2, 16, QChar('0')) : tr("ok"));
}
