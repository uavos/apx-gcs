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
#include "AppSecrets.h"
#include "AppLog.h"

#ifdef APX_KEYCHAIN
#include <qtkeychain/keychain.h>
#endif

// records of the application in the keychain of the system
static const QString SERVICE = QStringLiteral("APX Ground Control");

AppSecrets *AppSecrets::_instance = nullptr;

AppSecrets::AppSecrets(QObject *parent)
    : QObject(parent)
#ifdef APX_KEYCHAIN
    , _file(false)
#else
    , _file(true)
#endif
{
    _instance = this;
}

AppSecrets::~AppSecrets()
{
    if (_instance == this)
        _instance = nullptr;
}

AppSecrets *AppSecrets::instance()
{
    if (!_instance)
        new AppSecrets(QCoreApplication::instance());
    return _instance;
}

void AppSecrets::declare(const QString &name, const QString &title, const QString &descr)
{
    for (const auto &i : std::as_const(_declared)) {
        if (i.name == name)
            return;
    }
    _declared.append({name, title, descr});
    emit declaredChanged();
}

void AppSecrets::load(const QString &name)
{
    if (_loaded.contains(name))
        return;
    _loaded.insert(name);
    read(name);
}

QList<AppSecrets::Info> AppSecrets::declared(const QString &prefix) const
{
    QList<Info> list;
    for (const auto &i : _declared) {
        if (i.name.startsWith(prefix))
            list.append(i);
    }
    return list;
}

QString AppSecrets::value(const QString &name) const
{
    return _values.value(name);
}

void AppSecrets::setValue(const QString &name, const QString &value)
{
    const auto v = value.trimmed();
    _loaded.insert(name);
    _written.insert(name);
    if (_values.value(name) == v)
        return;
    write(name, v);
    update(name, v);
}

void AppSecrets::update(const QString &name, const QString &value)
{
    if (_values.value(name) == value)
        return;
    if (value.isEmpty())
        _values.remove(name);
    else
        _values.insert(name, value);
    emit changed(name);
}

QString AppSecrets::storage() const
{
    return _file ? filePath() : tr("System keychain");
}

QString AppSecrets::mask(const QString &value)
{
    if (value.isEmpty())
        return {};
    // the end of a long one tells which it is
    const QString dots(4, QChar(0x2022));
    return value.size() < 12 ? dots : dots + value.right(4);
}

bool AppSecrets::masked(const QString &text)
{
    return text.contains(QChar(0x2022));
}

void AppSecrets::useFile(const QString &reason)
{
    if (_file)
        return;
    _file = true;
    apxConsoleW() << tr("System keychain is not available, secrets are kept in file").append(':')
                  << filePath() << QString("(%1)").arg(reason);
    emit storageChanged();
}

void AppSecrets::read(const QString &name)
{
#ifdef APX_KEYCHAIN
    if (!_file) {
        auto job = new QKeychain::ReadPasswordJob(SERVICE, this);
        job->setKey(name);
        connect(job, &QKeychain::Job::finished, this, [this, job, name]() {
            if (_written.contains(name))
                return; // set since asked
            switch (job->error()) {
            case QKeychain::NoError:
                update(name, job->textData().trimmed());
                return;
            case QKeychain::EntryNotFound: {
                // kept in the file while the keychain was not there: moved to it
                const auto v = fileRead(name);
                if (v.isEmpty())
                    return;
                update(name, v);
                write(name, v);
            }
                return;
            default:
                useFile(job->errorString());
                update(name, fileRead(name));
                return;
            }
        });
        job->start();
        return;
    }
#endif
    update(name, fileRead(name));
}

void AppSecrets::write(const QString &name, const QString &value)
{
#ifdef APX_KEYCHAIN
    if (!_file) {
        QKeychain::Job *job;
        if (value.isEmpty()) {
            job = new QKeychain::DeletePasswordJob(SERVICE, this);
        } else {
            auto w = new QKeychain::WritePasswordJob(SERVICE, this);
            w->setTextData(value);
            job = w;
        }
        job->setKey(name);
        connect(job, &QKeychain::Job::finished, this, [this, job, name, value]() {
            const auto error = job->error();
            if (error == QKeychain::NoError || (value.isEmpty() && error == QKeychain::EntryNotFound)) {
                fileWrite(name, {}); // not kept twice
                return;
            }
            useFile(job->errorString());
            fileWrite(name, value);
        });
        job->start();
        return;
    }
#endif
    fileWrite(name, value);
}

QString AppSecrets::filePath()
{
    // not with the user's documents and preferences: those are copied and shared
    const QDir dir(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation));
    return dir.absoluteFilePath("secrets.ini");
}

QString AppSecrets::fileRead(const QString &name)
{
    const auto path = filePath();
    if (!QFile::exists(path))
        return {};
    const QSettings file(path, QSettings::IniFormat);
    return file.value(name).toString().trimmed();
}

void AppSecrets::fileWrite(const QString &name, const QString &value)
{
    const auto path = filePath();
    if (value.isEmpty() && !QFile::exists(path))
        return;
    {
        QSettings file(path, QSettings::IniFormat);
        if (value.isEmpty()) {
            if (!file.contains(name))
                return;
            file.remove(name);
        } else {
            file.setValue(name, value);
        }
        file.sync();
    }
    // the user alone reads it
    QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
}
