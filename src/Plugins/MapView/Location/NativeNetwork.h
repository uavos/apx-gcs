/*
 * APX Autopilot project <http://docs.uavos.com>
 *
 * Copyright (c) 2003-2026, Aliaksei Stratsilatau <sa@uavos.com>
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

#include <QtNetwork>

// The network access of the tiles loader.
// On macOS Qt talks TLS through Secure Transport, which knows no TLS 1.3: a server that
// takes nothing older is not reached. There the requests over https are made by the
// system (NSURLSession), and answered as replies of Qt, so those who ask see no difference.
// Everything else, and every other system, is the network access of Qt as it is.
#ifdef Q_OS_DARWIN
QNetworkAccessManager *createNativeNetwork(QObject *parent);
#else
inline QNetworkAccessManager *createNativeNetwork(QObject *parent)
{
    return new QNetworkAccessManager(parent);
}
#endif
