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
#include "MapPrefs.h"

#include <App/AppRoot.h>
#include <App/AppSecrets.h>

// secrets the tiles loader declares for the keys of the providers
static const QString keysPrefix = QStringLiteral("tiles/");

MapPrefs::MapPrefs(Fact *parent)
    : Fact(parent, "prefs", tr("Preferences"), tr("Map view settings"), Action | IconOnly, "wrench")
{
    // Offline mode, the maps in files and the tile servers are facts of the tiles loader, shown
    // here with the rest of the map settings: bound as its plugin is loaded, their values stay
    // where they were
    f_offline = new Fact(this, "offline");
    f_offline->setVisible(false);

    // providers and their map types are those of the tiles loader, set by the map view
    f_provider = new Fact(this,
                          "provider",
                          tr("Tiles provider"),
                          tr("Source of the map tiles"),
                          Text | PersistentValue,
                          "earth-box");
    f_provider->setDefaultValue("eox");

    f_type = new Fact(this,
                      "maptype",
                      tr("Map type"),
                      tr("Map of the provider"),
                      Text | PersistentValue,
                      "terrain");
    f_type->setDefaultValue("hybrid");

    // the plugin is put in the tree after it is made, and an action is not told of that:
    // what is saved is under the path of then, read before the map asks
    if (parent) {
        connect(parent, &Fact::pathChanged, this, [this]() {
            f_provider->loadPresistentValue();
            f_type->loadPresistentValue();
        });
    }

    f_keys = new Fact(this,
                      "keys",
                      tr("API keys"),
                      tr("Keys of the providers that ask one"),
                      Group,
                      "key");
    auto secrets = AppSecrets::instance();
    connect(secrets, &AppSecrets::declaredChanged, this, &MapPrefs::updateKeys);
    connect(secrets, &AppSecrets::storageChanged, this, &MapPrefs::updateKeys);
    updateKeys();

    // read when the page is opened, not before: a locked keychain asks to unlock it
    connect(f_keys, &Fact::triggered, this, [this]() {
        auto secrets = AppSecrets::instance();
        for (const auto &info : secrets->declared(keysPrefix))
            secrets->load(info.name);
    });

    f_pmtiles = new Fact(this, "pmtiles", "", "", Group);
    f_pmtiles->setVisible(false);

    f_servers = new Fact(this, "servers", "", "", Group);
    f_servers->setVisible(false);

    auto tools = AppRoot::instance()->f_tools;
    connect(tools, &Fact::itemInserted, this, &MapPrefs::updateLoader);
    connect(tools, &Fact::itemRemoved, this, &MapPrefs::updateLoader);
    updateLoader();
}

void MapPrefs::updateLoader()
{
    // the tiles loader, where its plugin is loaded
    const auto loader = AppRoot::instance()->f_tools->child("location");
    const auto bind = [loader](Fact *f) {
        const auto src = loader ? loader->child(f->name()) : nullptr;
        f->setBinding(src);
        f->setVisible(src != nullptr);
    };
    bind(f_offline);
    bind(f_pmtiles);
    bind(f_servers);
}

void MapPrefs::updateKeys()
{
    auto secrets = AppSecrets::instance();

    // where the keys are kept: never with the preferences
    f_keys->setDescr(tr("Kept in").append(": ") + secrets->storage());

    // a field for every key declared, as the tiles loader plugin is loaded
    for (const auto &info : secrets->declared(keysPrefix)) {
        const auto name = info.name.mid(keysPrefix.size());
        if (f_keys->child(name))
            continue;

        auto f = new Fact(f_keys, name, info.title, info.descr, Text, "key");
        const auto secret = info.name;
        // the key itself is never shown
        f->setValue(AppSecrets::mask(secrets->value(secret)));
        connect(f, &Fact::valueChanged, this, [this, f, secret]() { keyEdited(f, secret); });
        connect(secrets, &AppSecrets::changed, f, [f, secret](QString changed) {
            if (changed == secret)
                f->setValue(AppSecrets::mask(AppSecrets::instance()->value(secret)));
        });
    }
}

void MapPrefs::keyEdited(Fact *f, const QString &name)
{
    auto secrets = AppSecrets::instance();
    const auto shown = AppSecrets::mask(secrets->value(name));
    const auto text = f->value().toString().trimmed();
    if (text == shown)
        return; // shown by us

    if (AppSecrets::masked(text)) {
        // what is shown was edited: that is no key
        f->setValue(shown);
        return;
    }
    secrets->setValue(name, text);
    f->setValue(AppSecrets::mask(text));
}
