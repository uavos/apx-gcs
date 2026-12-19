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
#include "Launcher.h"

#include "XPLMDataAccess.h"
#include "XPLMMenus.h"
#include "XPLMPlanes.h"
#include "XPLMPlugin.h"
#include "XPLMProcessing.h"
#include "XPLMUtilities.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>

namespace launcher {

static const char *CONFIG_FILE = "apxsil.ini";

// an aircraft moving faster than this when a flight starts is not on a launcher
static constexpr float SPEED_ON_LAUNCHER = 5.f; // m/s

// a bungee that never gets slack is cut after this time
static constexpr float PUSH_TIME_MAX = 10.f; // s

struct Conf
{
    float pitch{0.f};   // deg, attitude on the launcher
    float height{0.f};  // m above the ground
    float push{0.f};    // N, forward along the fuselage
    float lift{0.f};    // N, up, applied together with the push
    float time{0.5f};   // s, catapult: how long the push lasts
    float stretch{0.f}; // m, bungee: the push falls to zero over this distance
    float hold{1.f};    // stiffness of the hold, 1 suits aircraft up to about 50 kg
};

enum State {
    Off,      // the aircraft has no launcher
    Held,     // on the launcher
    Pushing,  // let go, pushed forward
    Released, // flying
};

static Conf conf;
static State state{Off};

static bool requested;     // level of the launch dataref as written by the autopilot
static bool anchored;      // position on the launcher is known
static float anchor_x, anchor_z;
static float agl_prev;
static float log_time;     // sim time of the last hold report
static float push_time;
static float time_prev;

static XPLMDataRef dr_launch, dr_on_launcher;
static XPLMCommandRef cmd_launch;
static XPLMMenuID menu;
static XPLMFlightLoopID loop;

static struct
{
    XPLMDataRef time;
    XPLMDataRef theta, phi, psi;
    XPLMDataRef p, q, r;
    XPLMDataRef agl, x, z, vx, vz, speed, mass;
    XPLMDataRef f_side, f_normal, f_axial;
    XPLMDataRef m_roll, m_pitch, m_yaw;
} sim;

static void log(const char *fmt, float a = 0.f, float b = 0.f, float c = 0.f)
{
    char buf[256];
    snprintf(buf, sizeof(buf), fmt, a, b, c);
    const std::string s = std::string("ApxSIL launcher: ") + buf + "\n";
    XPLMDebugString(s.c_str());
    fputs(s.c_str(), stdout);
    fflush(stdout);
}

static float radians(float deg)
{
    return deg * (float) (M_PI / 180.0);
}

static void force(float side, float normal, float axial, float roll, float pitch, float yaw)
{
    XPLMSetDataf(sim.f_side, side);     // positive right
    XPLMSetDataf(sim.f_normal, normal); // positive up
    XPLMSetDataf(sim.f_axial, axial);   // positive aft
    XPLMSetDataf(sim.m_roll, roll);
    XPLMSetDataf(sim.m_pitch, pitch);
    XPLMSetDataf(sim.m_yaw, yaw);
}

static std::string trim(const std::string &s)
{
    const char *ws = " \t\r\n";
    const auto a = s.find_first_not_of(ws);
    if (a == std::string::npos)
        return {};
    return s.substr(a, s.find_last_not_of(ws) - a + 1);
}

// "[launcher]" section of "key = value" lines, "#" starts a comment
static bool read_conf(const std::string &path, Conf *c)
{
    std::ifstream f(path);
    if (!f)
        return false;

    const struct
    {
        const char *key;
        float *value;
    } keys[] = {
        {"pitch", &c->pitch},
        {"height", &c->height},
        {"push", &c->push},
        {"lift", &c->lift},
        {"time", &c->time},
        {"stretch", &c->stretch},
        {"hold", &c->hold},
    };

    bool found = false;
    bool section = false;
    std::string line;
    while (std::getline(f, line)) {
        line = trim(line.substr(0, line.find('#')));
        if (line.empty())
            continue;
        if (line.front() == '[') {
            section = line == "[launcher]";
            found |= section;
            continue;
        }
        const auto eq = line.find('=');
        if (!section || eq == std::string::npos)
            continue;

        const std::string key = trim(line.substr(0, eq));
        for (const auto &k : keys) {
            if (key == k.key)
                *k.value = (float) atof(line.c_str() + eq + 1);
        }
    }
    return found;
}

static float flight_loop(float, float, int, void *);

// the aircraft is back on the launcher
static void arm()
{
    if (state == Off)
        return;

    if (state == Held || state == Pushing)
        force(0, 0, 0, 0, 0, 0);

    state = Held;
    anchored = false;
    push_time = 0.f;
    time_prev = XPLMGetDataf(sim.time);
    if (loop)
        XPLMScheduleFlightLoop(loop, -1.f, 1);
}

static void unregister_datarefs();
static void register_datarefs();

static void unload()
{
    if (state == Held || state == Pushing)
        force(0, 0, 0, 0, 0, 0);
    state = Off;
    unregister_datarefs();
}

static void load()
{
    unload();

    char file[256] = {};
    char path[512] = {};
    XPLMGetNthAircraftModel(0, file, path);

    std::string dir(path);
    const auto sep = dir.rfind(XPLMGetDirectorySeparator());
    if (sep == std::string::npos)
        return;
    dir.resize(sep + 1);

    conf = {};
    if (!read_conf(dir + CONFIG_FILE, &conf))
        return; // an aircraft without a launcher

    log(conf.stretch > 0.f ? "pitch %.1f deg, height %.1f m, bungee %.0f N" : "pitch %.1f deg, height %.1f m, catapult %.0f N",
        conf.pitch,
        conf.height,
        conf.push);

    register_datarefs();
    state = Released;
    arm();
}

static void launch()
{
    if (state != Held || !anchored) {
        log(state == Off ? "launch: the aircraft has no launcher (no apxsil.ini)" : "launch: the aircraft is not on the launcher");
        return;
    }

    log("launch");
    state = Pushing;
    push_time = 0.f;
}

static void hold(float dt)
{
    const float agl = XPLMGetDataf(sim.agl);
    const float x = (float) XPLMGetDatad(sim.x);
    const float z = (float) XPLMGetDatad(sim.z);

    if (!anchored) {
        if (XPLMGetDataf(sim.speed) > SPEED_ON_LAUNCHER) {
            log("the flight has started in the air: no launch");
            state = Released;
            return;
        }
        anchored = true;
        anchor_x = x;
        anchor_z = z;
        agl_prev = agl;
        log_time = 0.f;
        log("on the launcher: mass %.1f kg, %.2f m above the ground", XPLMGetDataf(sim.mass), agl);
    }

    const float theta = XPLMGetDataf(sim.theta);

    const float psi = radians(XPLMGetDataf(sim.psi));
    const float cos_psi = std::cos(psi);
    const float sin_psi = std::sin(psi);

    // attitude: launch pitch, wings level, no rotation
    const float m_pitch = -20.f * (XPLMGetDataf(sim.q) + (theta - conf.pitch));
    const float m_roll = -(0.5f * XPLMGetDataf(sim.p) + XPLMGetDataf(sim.phi));
    const float m_yaw = -10.f * XPLMGetDataf(sim.r);

    // height above the ground
    const float d_agl = agl - agl_prev;
    agl_prev = agl;
    const float f_up = 750.f * (conf.height - agl) - 50000.f * d_agl;

    // position: speed and offset from the anchor, along the aircraft and across it
    const float vx = XPLMGetDataf(sim.vx);
    const float vz = XPLMGetDataf(sim.vz);
    const float v_fwd = sin_psi * vx - cos_psi * vz;
    const float v_right = cos_psi * vx + sin_psi * vz;

    const float dx = x - anchor_x;
    const float dz = z - anchor_z;
    const float f_fwd = std::clamp(10000.f * (sin_psi * dx - cos_psi * dz), -1000.f, 1000.f);
    const float f_right = std::clamp(10000.f * (cos_psi * dx + sin_psi * dz), -1000.f, 1000.f);

    const float f_back = 500.f * v_fwd + f_fwd; // horizontal, against the motion
    const float f_side = -500.f * v_right - f_right;

    // applied as the catapult scripts of the models did: straight in the aircraft axes
    const float k = conf.hold;
    force(k * f_side, k * f_up, k * f_back, k * m_roll, k * m_pitch, k * m_yaw);

    // report every 2 s, to see how the hold goes
    log_time += dt;
    if (log_time >= 2.f) {
        log_time = 0.f;
        log("held: %.2f m above the ground, pitch %.1f deg, up force %.0f N", agl, theta, k * f_up);
    }
}

static void push(float dt)
{
    push_time += dt;

    float f = conf.push;
    bool done = push_time > conf.time;

    if (conf.stretch > 0.f) {
        // bungee: pulls less as the aircraft moves away, until it gets slack
        const float dx = (float) XPLMGetDatad(sim.x) - anchor_x;
        const float dz = (float) XPLMGetDatad(sim.z) - anchor_z;
        const float left = 1.f - std::sqrt(dx * dx + dz * dz) / conf.stretch;
        f *= std::max(left, 0.f);
        done = left <= 0.f || push_time > PUSH_TIME_MAX;
    }

    if (done) {
        log("released after %.2f s", push_time);
        state = Released;
        force(0, 0, 0, 0, 0, 0);
        return;
    }
    force(0, conf.lift, -f, 0, 0, 0);
}

static float flight_loop(float, float, int, void *)
{
    if (state == Off || state == Released)
        return 1.f;

    // simulation time: stands still on pause
    const float now = XPLMGetDataf(sim.time);
    const float dt = now - time_prev;
    time_prev = now;
    if (dt < 1e-4f || dt > 0.5f)
        return -1.f;

    if (state == Held)
        hold(dt);
    else
        push(dt);

    return -1.f; // every frame
}

static int read_launch(void *)
{
    return state == Pushing ? 1 : 0;
}
static void write_launch(void *, int v)
{
    // the autopilot writes its channel all the time: launch when it goes up
    const bool on = v > 0;
    if (on && !requested)
        launch();
    requested = on;
}
static int read_on_launcher(void *)
{
    return state == Held ? 1 : 0;
}
static void write_ignored(void *, int) {}

static XPLMDataRef int_dataref(const char *name, XPLMGetDatai_f read, XPLMSetDatai_f write)
{
    return XPLMRegisterDataAccessor(name, xplmType_Int, 1,
                                    read, write,
                                    nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
                                    nullptr, nullptr, nullptr, nullptr,
                                    nullptr, nullptr);
}

static void register_datarefs()
{
    if (dr_launch)
        return;
    requested = false;
    dr_launch = int_dataref("uavos/launch", read_launch, write_launch);
    dr_on_launcher = int_dataref("uavos/on_catapult", read_on_launcher, write_ignored);
}

static void unregister_datarefs()
{
    if (!dr_launch)
        return;
    XPLMUnregisterDataAccessor(dr_launch);
    XPLMUnregisterDataAccessor(dr_on_launcher);
    dr_launch = nullptr;
    dr_on_launcher = nullptr;
}

// "apx/launch" command and the "Plugins > APX > Launch" menu: launch by hand or by a key
static int command_launch(XPLMCommandRef, XPLMCommandPhase phase, void *)
{
    if (phase == xplm_CommandBegin)
        launch();
    return 1;
}
static void menu_handler(void *, void *)
{
    launch();
}

void start()
{
    XPLMEnableFeature("XPLM_USE_NATIVE_PATHS", 1);

    sim.time = XPLMFindDataRef("sim/time/total_flight_time_sec");
    sim.theta = XPLMFindDataRef("sim/flightmodel/position/theta");
    sim.phi = XPLMFindDataRef("sim/flightmodel/position/phi");
    sim.psi = XPLMFindDataRef("sim/flightmodel/position/true_psi");
    sim.p = XPLMFindDataRef("sim/flightmodel/position/P");
    sim.q = XPLMFindDataRef("sim/flightmodel/position/Q");
    sim.r = XPLMFindDataRef("sim/flightmodel/position/R");
    sim.agl = XPLMFindDataRef("sim/flightmodel/position/y_agl");
    sim.x = XPLMFindDataRef("sim/flightmodel/position/local_x");
    sim.z = XPLMFindDataRef("sim/flightmodel/position/local_z");
    sim.vx = XPLMFindDataRef("sim/flightmodel/position/local_vx");
    sim.vz = XPLMFindDataRef("sim/flightmodel/position/local_vz");
    sim.speed = XPLMFindDataRef("sim/flightmodel/position/groundspeed");
    sim.mass = XPLMFindDataRef("sim/flightmodel/weight/m_total");
    sim.f_side = XPLMFindDataRef("sim/flightmodel/forces/fside_plug_acf");
    sim.f_normal = XPLMFindDataRef("sim/flightmodel/forces/fnrml_plug_acf");
    sim.f_axial = XPLMFindDataRef("sim/flightmodel/forces/faxil_plug_acf");
    sim.m_roll = XPLMFindDataRef("sim/flightmodel/forces/L_plug_acf");
    sim.m_pitch = XPLMFindDataRef("sim/flightmodel/forces/M_plug_acf");
    sim.m_yaw = XPLMFindDataRef("sim/flightmodel/forces/N_plug_acf");

    cmd_launch = XPLMCreateCommand("apx/launch", "Launch the aircraft from the catapult");
    XPLMRegisterCommandHandler(cmd_launch, command_launch, 1, nullptr);

    const int item = XPLMAppendMenuItem(XPLMFindPluginsMenu(), "APX", nullptr, 0);
    menu = XPLMCreateMenu("APX", XPLMFindPluginsMenu(), item, menu_handler, nullptr);
    XPLMAppendMenuItem(menu, "Launch", nullptr, 0);
}

void stop()
{
    unregister_datarefs();
    XPLMUnregisterCommandHandler(cmd_launch, command_launch, 1, nullptr);
    XPLMDestroyMenu(menu);
}

void enable()
{
    // plugin forces act on the next step of the flight model: write them right before it
    XPLMCreateFlightLoop_t params{};
    params.structSize = sizeof(params);
    params.phase = xplm_FlightLoop_Phase_BeforeFlightModel;
    params.callbackFunc = flight_loop;
    params.refcon = nullptr;
    loop = XPLMCreateFlightLoop(&params);

    load();
}

void disable()
{
    unload();
    XPLMDestroyFlightLoop(loop);
    loop = nullptr;
}

void message(long msg, void *param)
{
    const bool user_aircraft = (intptr_t) param == 0;

    switch (msg) {
    case XPLM_MSG_PLANE_LOADED:
        if (user_aircraft)
            load();
        break;
    case XPLM_MSG_PLANE_UNLOADED:
        if (user_aircraft)
            unload();
        break;
    case XPLM_MSG_AIRPORT_LOADED:
        arm(); // a new flight
        break;
    }
}

} // namespace launcher
