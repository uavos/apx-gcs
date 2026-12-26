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
    , _available(true)
#else
    , _available(false)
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

bool AppSecrets::isLoaded(const QString &name) const
{
    return _answered.contains(name);
}

void AppSecrets::answered(const QString &name)
{
    if (_answered.contains(name))
        return;
    _answered.insert(name);
    emit loaded(name);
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
    // not read yet: the storage may have what the value here does not tell (to be removed)
    if (!_answered.contains(name) || _values.value(name) != v) {
        write(name, v);
        update(name, v);
    }
    answered(name);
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
    return _available ? tr("System keychain") : tr("System keychain (not available)");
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

// There is no other storage: the secrets set from now on are known until the application exits.
void AppSecrets::unavailable(const QString &reason)
{
    if (!_available)
        return;
    _available = false;
    apxMsgW() << tr("System keychain is not available, secrets are not kept").append(':') << reason;
    emit storageChanged();
}

void AppSecrets::read(const QString &name)
{
#ifdef APX_KEYCHAIN
    if (_available) {
        auto job = new QKeychain::ReadPasswordJob(SERVICE, this);
        job->setKey(name);
        connect(job, &QKeychain::Job::finished, this, [this, job, name]() {
            // whatever the answer is, it is the last word of the storage
            const auto done = qScopeGuard([this, name]() { answered(name); });
            if (_written.contains(name))
                return; // set since asked
            switch (job->error()) {
            case QKeychain::NoError:
                update(name, job->textData().trimmed());
                return;
            case QKeychain::EntryNotFound:
                return;
            default:
                unavailable(job->errorString());
                return;
            }
        });
        job->start();
        return;
    }
#endif
    // nothing to read from
    answered(name);
}

void AppSecrets::write(const QString &name, const QString &value)
{
#ifdef APX_KEYCHAIN
    if (_available) {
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
            if (error == QKeychain::NoError || (value.isEmpty() && error == QKeychain::EntryNotFound))
                return;
            unavailable(job->errorString());
            if (!value.isEmpty())
                apxMsgW() << tr("Secret is not saved, it is to be entered again after restart")
                                 .append(':')
                          << name;
        });
        job->start();
        return;
    }
#endif
    if (!value.isEmpty())
        apxMsgW() << tr("Secret is not saved, it is to be entered again after restart").append(':')
                  << name;
}
