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

// Secrets of the application, such as API keys: kept in the keychain of the system
// (macOS Keychain, Linux Secret Service), or in a file of the user's own where the system
// has none. Never kept with the application preferences.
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

    QString value(const QString &name) const;
    // empty value removes the secret
    void setValue(const QString &name, const QString &value);

    // where the secrets are kept: the keychain, or the path of the file
    QString storage() const;

    // what the settings show of a secret, never the secret itself
    static QString mask(const QString &value);
    static bool masked(const QString &text);

signals:
    void declaredChanged();
    void changed(QString name);
    void storageChanged();

private:
    static AppSecrets *_instance;

    QList<Info> _declared;
    QHash<QString, QString> _values;
    QSet<QString> _loaded;  // asked of the storage
    QSet<QString> _written; // set since started: what the storage reads later is older

    // keychain of the system is not used: not built with, or not answering
    bool _file;
    void useFile(const QString &reason);

    void read(const QString &name);
    void write(const QString &name, const QString &value);

    // file of the user's own, read and written by the user alone
    static QString filePath();
    static QString fileRead(const QString &name);
    static void fileWrite(const QString &name, const QString &value);

    void update(const QString &name, const QString &value);
};
