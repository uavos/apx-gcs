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

#include <Fact/Fact.h>

class MapPrefs : public Fact
{
    Q_OBJECT

public:
    explicit MapPrefs(Fact *parent = nullptr);

    // offline mode, the maps in files and the tile servers are of the tiles loader, shown here
    Fact *f_offline;
    Fact *f_pmtiles;
    Fact *f_servers;

    Fact *f_provider;
    Fact *f_type;

    // keys of the user's own, for the providers that ask one: secrets of the application
    Fact *f_keys;

private:
    void updateLoader();
    void updateKeys();
    void keyEdited(Fact *f, const QString &name);
};
