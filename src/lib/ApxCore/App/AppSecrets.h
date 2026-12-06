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

// Secrets of the application, such as API keys and access tokens: kept in the keychain of the
// system only (macOS Keychain, Linux Secret Service). Never written to a file, with the
// application preferences or elsewhere: where the keychain is not available a secret lives
// until the application exits and has to be entered again.
//
// A secret is declared by the part of the application that uses it, with what it is,
// for the settings to show a field for it. Its value is read from the storage when asked
// for with load(), in the background: empty until then, changed() when known.
// Nothing is read before: a locked keychain asks the user to unlock it.
class AppSecrets : public QObject
{
    Q_OBJECT

public:
    explicit AppSecrets(QObject *parent = nullptr);
    ~AppSecrets();

    static AppSecrets *instance();

    struct Info
    {
        QString name;
        QString title;
        QString descr;
    };

    // name is a path, the secrets of a kind have the same prefix: "tiles/google"
    void declare(const QString &name, const QString &title, const QString &descr);
    QList<Info> declared(const QString &prefix = QString()) const;

    // read from the storage, once
    void load(const QString &name);
    // the storage has answered for the secret, or it is set here: value() is what there is.
    // For those who can't go on with an empty value while the storage is being read.
    bool isLoaded(const QString &name) const;

    QString value(const QString &name) const;
    // empty value removes the secret
    void setValue(const QString &name, const QString &value);

    // where the secrets are kept, for the settings to show: the keychain of the system
    QString storage() const;
    // the keychain has not refused yet; false: secrets are not kept after exit
    bool available() const { return _available; }

    // what the settings show of a secret, never the secret itself
    static QString mask(const QString &value);
    static bool masked(const QString &text);

signals:
    void declaredChanged();
    void changed(QString name);
    // the storage has answered for the secret, also when there is none
    void loaded(QString name);
    void storageChanged();

private:
    static AppSecrets *_instance;

    QList<Info> _declared;
    QHash<QString, QString> _values;
    QSet<QString> _loaded;  // asked of the storage
    QSet<QString> _answered; // the storage has answered, or set since started
    void answered(const QString &name);
    QSet<QString> _written; // set since started: what the storage reads later is older

    // the keychain of the system answers: false when not built with, or when it has refused
    bool _available;
    void unavailable(const QString &reason);

    void read(const QString &name);
    void write(const QString &name, const QString &value);

    void update(const QString &name, const QString &value);
};
