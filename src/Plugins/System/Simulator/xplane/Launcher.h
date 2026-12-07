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

/*
    Launcher: a catapult or a bungee for aircraft that do not take off from a runway.

    An aircraft that has "apxsil.ini" next to its .acf file is held in the air at the
    launch attitude when a flight starts. When "uavos/launch" is written with a value
    above zero, the aircraft is let go and pushed forward. See README.md of the
    Simulator plugin for the file format.

    The datarefs exist only while such an aircraft is loaded, so they do not clash with
    aircraft that create the same names in scripts of their own:
      uavos/launch       write 1 to launch; reads 1 while the aircraft is being pushed
      uavos/on_catapult  1 while the aircraft is held on the launcher

    Launch by hand: "Plugins > APX > Launch" or the "apx/launch" command.
*/
namespace launcher {

void start();
void stop();

void enable();
void disable();

void message(long msg, void *param);

} // namespace launcher
