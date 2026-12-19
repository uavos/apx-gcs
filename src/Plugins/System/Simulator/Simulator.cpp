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
#include "Simulator.h"
#include "SimMods.h"
#include "SimSwarm.h"

#include <App/App.h>
#include <Fleet/Fleet.h>
#include <Fleet/Unit.h>
#include <Mandala/Mandala.h>
#include <Mission/Runway.h>
#include <Mission/UnitMission.h>
#include <App/AppDirs.h>
#include <App/AppGcs.h>
#include <App/AppLog.h>
#include <App/AppPrefs.h>
#include <QDesktopServices>

#include <tcp_ports.h>

APX_LOGGING_CATEGORY(SimLog, "Simulator")

Simulator::Simulator(Fact *parent)
    : Fact(parent,
           QString(PLUGIN_NAME).toLower(),
           tr("Simulator"),
           tr("Software in the loop simulation"),
           Group)
{
    setIcon("fan");
    //parent->insertIntoSection(FactSystem::ApplicationSection,this);

#if defined(Q_OS_MACOS)
    target_os = "darwin";
#elif defined(Q_OS_LINUX)
    target_os = "linux";
#endif

    sim_executable = "sim-" + target_os;

    AppLog::add(SimLog().categoryName(), "sim.txt", true);

    f_launch = new Fact(this, "launch", tr("Start"), tr("Start simulation"), Action | Apply, "play");
    connect(f_launch, &Fact::triggered, this, &Simulator::launch);

    f_stop = new Fact(this, "stop", tr("Stop"), tr("Stop APX app"), Action | Stop, "stop");
    f_stop->setEnabled(false);
    connect(f_stop, &Fact::triggered, this, &Simulator::stopShiva);

    f_instances = new Fact(this,
                           "instances",
                           tr("SIL instances"),
                           tr("Number of SIL nodes to run"),
                           Int | PersistentValue);
    f_instances->setIcon("numeric");
    f_instances->setMin(1);
    f_instances->setMax(32);
    f_instances->setDefaultValue(1);

    // Xplane group
    f_type = new Fact(this,
                      "type",
                      tr("Type"),
                      tr("Simulator type"),
                      Enum | PersistentValue);
    f_type->setIcon("package-variant");
    connect(f_type, &Fact::valueChanged, this, &Simulator::updateType);
    connect(f_instances, &Fact::valueChanged, this, &Simulator::updateType);

    // `model` is a property of Fact itself (the QML list model), so the
    // option is named after what it selects, not after the parameter
    f_model = new Fact(this,
                       "aircraft",
                       tr("Model"),
                       tr("Aircraft model, user files in %1")
                           .arg(QDir::home().relativeFilePath(userModelsDir().absolutePath())),
                       Enum | PersistentValue);
    f_model->setIcon("airplane");
    userModelsDir().mkpath(".");
    // the list is sorted by name, the first one is not the one to start with
    f_model->setDefaultValue("S1C");
    updateModels();

    // the list follows the folders, so a model dropped into the user folder shows up at once
    auto models_watcher = new QFileSystemWatcher(this);
    for (const auto &dir : modelsDirs())
        models_watcher->addPath(dir.absolutePath());
    connect(models_watcher, &QFileSystemWatcher::directoryChanged, this, [this]() {
        updateModels();
        updateType();
    });

    f_sxpl = new Fact(this, "sxpl", tr("Start XPlane"), tr("Run X-Plane on start"), Bool);
    connect(f_sxpl, &Fact::triggered, this, &Simulator::launchXplane);

    f_cmd = new Fact(this,
                     "cmd",
                     tr("Command"),
                     tr("Command line arguments"),
                     Text | PersistentValue);
    f_cmd->setDefaultValue("--window=200x200 --no_sound --no_joysticks --disable_networking "
                           "--no_aniso_filtering --limited_glsl --no_threaded_ogl");

    // jamming
    new SimMods(this);

    // swarm bundles relay between instances
    new SimSwarm(this);

    updateType();

    // the plugin control is never deleted on exit (AppPlugin::unload is empty),
    // so the destructor can't be relied on to stop the child processes
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this]() {
        _user_stop = true;
        stopInstances();
        stopFdm();
        pShivaKill();
        fdmKill();
        if (_keep_awake)
            _keep_awake->kill();
    });

    QTimer::singleShot(2000, this, &Simulator::detectXplane);
}
Simulator::~Simulator()
{
    //qDebug() << "kill sim";
    stopInstances();
    stopFdm();
    pShivaKill();
    fdmKill();
}

quint16 Simulator::port_uplink(int idx)
{
    return UDP_PORT_AP_UPLINK + idx * port_stride;
}
quint16 Simulator::port_sns(int idx)
{
    return UDP_PORT_AP_SNS + idx * port_stride;
}
quint16 Simulator::port_ctr(int idx)
{
    return UDP_PORT_SIM_CTR + idx * port_stride;
}

void Simulator::pShivaKill()
{
    // synchronous call: a detached killall could kill the instances started right after
    QProcess::execute("killall", QStringList() << sim_executable);
}

void Simulator::fdmKill()
{
    // a stray app keeps the UDP ports of the instances and serves them its own
    // start point, i.e. the aircraft appear somewhere else than the mission runway
    QProcess::execute("killall", QStringList() << fdm_executable);
}

bool Simulator::extract_apxfw()
{
    ApxFw *apxfw = AppGcs::apxfw();

    QByteArray data;
    apxfw->loadFirmware("sim", "APX", "application-" + target_os, &data, nullptr);

    if (data.size() <= 0)
        return false;

    QDir dir(AppDirs::firmware().absoluteFilePath("sim"));
    dir.mkpath(".");
    QFile fsim(dir.absoluteFilePath(sim_executable));
    fsim.remove();
    if (!fsim.open(QFile::WriteOnly)) {
        qWarning() << "can't write" << fsim.fileName();
        return false;
    }
    fsim.write(data);
    fsim.close();
    fsim.setPermissions(QFileDevice::ReadOwner | QFileDevice::ExeOwner);
    return true;
}

void Simulator::detectXplane()
{
    QStringList st;
    QFileInfoList files;
    QStringList locations;
    locations << QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    locations << QStandardPaths::writableLocation(QStandardPaths::HomeLocation) + "/.x-plane";

    for (auto i : locations) {
        files = QDir(i, "x-plane_install*.txt").entryInfoList();
        if (!files.isEmpty())
            break;
    }

    for (const auto &fi : files) {
        QString s = fi.baseName();
        int ver = 0;
        QString sv = s.split('_').last();
        if (!sv.isEmpty())
            ver = sv.toUInt();
        if (ver < 9)
            ver = 9;
        //read dir
        QFile file(fi.absoluteFilePath());
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            apxConsoleW() << "Can't open file for reading:" << file.fileName();
            continue;
        }
        QString xpath;
        while (!file.atEnd()) {
            QString s = file.readLine().trimmed();
            if (s.isEmpty())
                continue;
            QDir dir(s);
            if (!dir.exists())
                continue;
            xpath = dir.absolutePath();
            xplaneDirs.append(xpath);
            s = QString("XPlane %1").arg(ver);
            if (!st.contains(s)) {
                st.append(s);
                continue;
            }
            int n = 2;
            QString sn = s;
            while (st.contains(sn)) {
                sn = QString("%1 (%2)").arg(s).arg(n++);
            }
            st.append(sn);
        }
        if (xpath.isEmpty()) {
            apxConsoleW() << "Error reading X-Plane config:" << file.fileName() << xpath;
        }
    }
    //qDebug() << st << xplaneDirs;

    // the built-in model is always available, X-Plane indexes xplaneDirs as before
    st.append(fdm_type);
    f_type->setEnumStrings(st);

    // the saved option text can only be resolved now, when the list is known
    f_type->loadPresistentValue();

    updateType();
}

void Simulator::launch()
{
    apxMsg() << tr("Launching simulation").append("...");

    // the type list is filled with a delay after start, resolve it now when
    // the simulation is launched before that, or the type is still unknown
    if (f_type->enumStrings().isEmpty())
        detectXplane();

    if (isFdm()) {
        launchFdm();
    } else if (f_sxpl->value().toBool()) {
        launchXplane();
    }

    launchShiva();
}
void Simulator::launchXplane()
{
    apxMsg() << tr("Launching X-Plane").append("...");

    QString xplaneDir;
    xplaneDir = xplaneDirs.value(f_type->value().toInt());
    while (!xplaneDir.isEmpty()) {
        //install xpl plugins
        QDir d(xplaneDir);
        if (d.cd("Resources") && d.cd("plugins")) {
            QDir dir = QDir(AppDirs::res().absoluteFilePath("xplane"), "*.xpl");
            if (dir.isEmpty())
                dir = QDir(AppDirs::libs().absolutePath(), "*.xpl");
            if (dir.isEmpty())
                apxMsgW() << tr("XPL Plugin not found");

            for (const auto &fiSource : dir.entryInfoList()) {
                QString destPath = d.absoluteFilePath(fiSource.fileName());
                QFileInfo fiDest(destPath);

                if (QFile::exists(destPath)) {
                    if (fiDest.lastModified() == fiSource.lastModified())
                        continue;

                    QFile::remove(destPath);
                }

                if (QFile::copy(fiSource.absoluteFilePath(), fiDest.absoluteFilePath())) {
                    QFile fDest(destPath);
                    if (!fDest.open(QFile::ReadOnly)) {
                        apxMsgW() << tr("XPL Plugin error").append(":") << destPath;
                    } else {
                        fDest.setFileTime(fiSource.lastModified(), QFile::FileModificationTime);
                        apxMsg() << tr("XPL Plugin installed").append(":") << destPath;
                    }
                } else {
                    apxMsgW() << tr("XPL Plugin error").append(":") << destPath;
                }
            }

            // now check if there are duplicates found
            auto xplFiles = QDir(d.absolutePath(), "ApxSIL_*.xpl").entryInfoList();
            if (xplFiles.size() > 1) {
                apxMsgW() << tr("Multiple XPL plugins found in X-Plane plugins directory. Please "
                                "remove duplicates.");
            }
        }

        break;
    }
    if (!xplaneDir.isEmpty())
        _launchXplane(xplaneDir);
}

QDir Simulator::instanceDir(int idx)
{
    QDir dir(AppDirs::firmware().absoluteFilePath(QString("sim/units/%1").arg(idx)));
    dir.mkpath(".");
    return dir;
}

void Simulator::startInstance(int idx)
{
    while (_instances.size() <= idx)
        _instances.append(Instance{});

    Instance &inst = _instances[idx];
    QProcess *p = inst.process;
    if (!p) {
        p = new QProcess(this);
        inst.process = p;
        connect(p,
                QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
                this,
                [this, idx](int exitCode, QProcess::ExitStatus exitStatus) {
                    instanceFinished(idx, exitCode, exitStatus);
                });
        connect(p, &QProcess::errorOccurred, this, [this, idx](QProcess::ProcessError error) {
            instanceErrorOccurred(idx, error);
        });
    }

    if (p->state() != QProcess::NotRunning)
        return;

    QDir dir = instanceDir(idx);

    p->setProgram(AppDirs::firmware().absoluteFilePath("sim/" + sim_executable));
    p->setWorkingDirectory(dir.absolutePath());

    // each instance listens on its own UDP ports
    QStringList args;
    args << "-u" << QString::number(port_uplink(idx));
    args << "-s" << QString::number(port_sns(idx));
    args << "-x" << QString::number(port_ctr(idx));

    // a distinct unit uid and callsign suffix, otherwise GCS sees all instances
    // as one unit; #0 keeps the identity of the usual single sim setup
    if (idx > 0)
        args << "-i" << QString::number(idx);
    p->setArguments(args);

    // node config is stored in $HOME/.config - separate it per instance
    // instance #0 keeps the user HOME to preserve the existing SIM unit config
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    if (idx > 0)
        env.insert("HOME", dir.absolutePath());
    p->setProcessEnvironment(env);

    // console output goes to a per-instance log file
    p->setProcessChannelMode(QProcess::MergedChannels);
    p->setStandardOutputFile(dir.absoluteFilePath("sim.log"), QIODevice::Truncate);

    qCDebug(SimLog) << "SIL" << idx << p->program() << args << dir.absolutePath();

    _user_stop = false;
    inst.started.start();
    p->start();
    updateState();
}

void Simulator::stopInstances()
{
    for (auto &inst : _instances) {
        QProcess *p = inst.process;
        if (!p)
            continue;
        disconnect(p, nullptr, this, nullptr);
        if (p->state() != QProcess::NotRunning) {
            p->terminate();
            if (!p->waitForFinished(1000))
                p->kill();
        }
        p->deleteLater();
    }
    _instances.clear();
}

QList<int> Simulator::runningInstances() const
{
    QList<int> list;
    for (int i = 0; i < _instances.size(); ++i) {
        const auto p = _instances.at(i).process;
        if (p && p->state() != QProcess::NotRunning)
            list.append(i);
    }
    return list;
}

bool Simulator::isRunning() const
{
    for (const auto &inst : _instances) {
        if (inst.process && inst.process->state() != QProcess::NotRunning)
            return true;
    }
    // flight dynamics belongs to the session: it holds UDP ports and keeps
    // the host awake even when no SIL node is left
    return _fdm && _fdm->state() != QProcess::NotRunning;
}

void Simulator::updateState()
{
    bool running = isRunning();
    f_launch->setEnabled(!running);
    f_stop->setEnabled(running);
    updateKeepAwake();
}

void Simulator::updateKeepAwake()
{
#if defined(Q_OS_MACOS)
    const bool running = isRunning();
    if (running) {
        if (_keep_awake && _keep_awake->state() != QProcess::NotRunning)
            return;
        if (!_keep_awake) {
            _keep_awake = new QProcess(this);
            _keep_awake->setProgram("/usr/bin/caffeinate");
            // -i: no idle system sleep (the display may still sleep)
            // -w: ends with the GCS, so that nothing is left behind if it crashes
            _keep_awake->setArguments(
                {"-i", "-w", QString::number(QCoreApplication::applicationPid())});
        }
        _keep_awake->start();
        apxMsg() << tr("System sleep disabled while the simulation runs");
        return;
    }
    if (_keep_awake && _keep_awake->state() != QProcess::NotRunning) {
        _keep_awake->terminate();
        _keep_awake->waitForFinished(500);
    }
#endif
}

QDir Simulator::userModelsDir()
{
    // a top-level user folder, versioned like Missions, Scripts, etc.
    return QDir(AppDirs::versioned_dir(QDir(AppDirs::user().absoluteFilePath("FDM"))).absolutePath(),
                "*.fdm");
}

QList<QDir> Simulator::modelsDirs()
{
    return {userModelsDir(), QDir(AppDirs::res().absoluteFilePath("fdm"), "*.fdm")};
}

void Simulator::updateModels()
{
    QStringList st;
    for (const auto &dir : modelsDirs()) {
        for (const auto &fi : dir.entryInfoList(QDir::Files)) {
            const auto name = fi.completeBaseName();
            if (!st.contains(name))
                st.append(name);
        }
    }
    st.sort(Qt::CaseInsensitive);

    f_model->setEnumStrings(st);
    f_model->setEnabled(!st.isEmpty());

    // the saved option text can only be resolved when the list is known
    f_model->loadPresistentValue();
}

QString Simulator::modelFile() const
{
    const auto name = f_model->valueText();
    if (name.isEmpty())
        return {};

    for (const auto &dir : modelsDirs()) {
        auto fi = QFileInfo(dir, name + ".fdm");
        if (fi.exists())
            return fi.absoluteFilePath();
    }
    apxMsgW() << tr("Aircraft model not found, built-in is used").append(":") << name;
    return {};
}

bool Simulator::isFdm() const
{
    return f_type->valueText() == fdm_type;
}

void Simulator::updateType()
{
    if (f_type->enumStrings().isEmpty())
        return; // X-Plane installations are not detected yet

    const bool fdm = isFdm();

    const auto max = fdm ? max_instances_fdm : max_instances_xplane;
    f_instances->setMax(max);
    if (f_instances->value().toInt() > max) {
        if (!fdm)
            apxMsgW() << tr("X-Plane serves one SIL instance only");
        f_instances->setValue(max);
    }

    // the model belongs to apx-fdm, the rest to X-Plane
    f_model->setEnabled(fdm && !f_model->enumStrings().isEmpty());
    f_sxpl->setEnabled(!fdm);
    f_cmd->setEnabled(!fdm);
}

bool Simulator::unitStartPoint(Unit *unit, QGeoCoordinate &p, double &hdg) const
{
    if (!unit)
        return false;

    auto mission = unit->f_mission;
    if (!mission)
        return false;

    // takeoff starts at the threshold of the first runway
    auto rw = qobject_cast<Runway *>(mission->f_rw->child(0));
    if (!rw)
        return false;

    p = rw->coordinate();
    if (!p.isValid())
        return false;

    hdg = rw->heading();

    auto hmsl = rw->f_hmsl->value().toDouble();
    if (hmsl == 0) {
        // runway altitude is `default`, i.e. the unit home reference
        if (auto mandala = unit->f_mandala) {
            if (auto f = mandala->fact(mandala::est::nav::ref::hmsl::uid))
                hmsl = f->value().toDouble();
        }
    }
    if (hmsl == 0) {
        // the node has no position fix yet (apx-fdm is started after the SIL
        // nodes), so the reference is unknown: keep the altitude of the
        // previous launch when it was at the same runway
        QGeoCoordinate prev;
        double prev_hdg{};
        if (loadStartPoint(prev, prev_hdg) && prev.distanceTo(p) < same_runway_dist)
            hmsl = prev.altitude();
    }
    p.setAltitude(hmsl);

    return true;
}

bool Simulator::localStartPoint(QGeoCoordinate &p, double &hdg) const
{
    // the mission of the LOCAL unit, i.e. the one edited in the GCS without a
    // vehicle; the missions of the connected units are not looked at
    for (auto f : Fleet::instance()->facts()) {
        auto unit = qobject_cast<Unit *>(f);
        if (unit && unit->isLocal())
            return unitStartPoint(unit, p, hdg);
    }
    return false;
}

void Simulator::saveStartPoint(const QGeoCoordinate &p, double hdg) const
{
    const QString grp = "simulator";
    auto alt = p.altitude();
    if (alt == 0) {
        // an unknown altitude must not erase the known one of the same runway
        QGeoCoordinate prev;
        double prev_hdg{};
        if (loadStartPoint(prev, prev_hdg) && prev.distanceTo(p) < same_runway_dist)
            alt = prev.altitude();
    }
    AppPrefs::instance()->saveValue("start_lat", p.latitude(), grp);
    AppPrefs::instance()->saveValue("start_lon", p.longitude(), grp);
    AppPrefs::instance()->saveValue("start_alt", alt, grp);
    AppPrefs::instance()->saveValue("start_hdg", hdg, grp);
}

bool Simulator::loadStartPoint(QGeoCoordinate &p, double &hdg) const
{
    const QString grp = "simulator";
    auto prefs = AppPrefs::instance();
    const auto lat = prefs->loadValue("start_lat", grp);
    const auto lon = prefs->loadValue("start_lon", grp);
    if (lat.isNull() || lon.isNull())
        return false;

    p = QGeoCoordinate(lat.toDouble(), lon.toDouble());
    if (!p.isValid())
        return false;

    p.setAltitude(prefs->loadValue("start_alt", grp).toDouble());
    hdg = prefs->loadValue("start_hdg", grp).toDouble();
    return true;
}

void Simulator::launchFdm()
{
    auto fdm_path = QDir(QCoreApplication::applicationDirPath()).absoluteFilePath(fdm_executable);
    if (!QFile::exists(fdm_path)) {
        apxMsgW() << tr("Flight dynamics app unavailable").append(":") << fdm_path;
        return;
    }

    // the runway of the LOCAL mission, then the point of the previous launch,
    // then the apx-fdm default
    QGeoCoordinate p;
    double hdg{};
    if (localStartPoint(p, hdg)) {
        apxMsg() << tr("Start point: LOCAL runway");
        saveStartPoint(p, hdg);
    } else if (loadStartPoint(p, hdg)) {
        apxMsg() << tr("Start point: previous launch");
    } else {
        apxMsgW() << tr("Start point: default");
    }
    launchFdmAt(p, hdg);
}

void Simulator::launchFdmAt(const QGeoCoordinate &p, double hdg)
{
    stopFdm();
    fdmKill();

    auto fdm_path = QDir(QCoreApplication::applicationDirPath()).absoluteFilePath(fdm_executable);

    int count = f_instances->value().toInt();
    if (count < 1)
        count = 1;

    QStringList args;
    args << "-n" << QString::number(count);

    const auto model = modelFile();
    if (!model.isEmpty())
        args << "--model" << model;

    if (p.isValid()) {
        args << "--lat" << QString::number(p.latitude(), 'f', 8);
        args << "--lon" << QString::number(p.longitude(), 'f', 8);
        args << "--alt" << QString::number(p.altitude(), 'f', 1);
        args << "--hdg" << QString::number(hdg, 'f', 1);
    }

    QDir dir(AppDirs::firmware().absoluteFilePath("sim"));
    dir.mkpath(".");

    _fdm = new QProcess(this);
    connect(_fdm,
            QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this,
            [this](int exitCode, QProcess::ExitStatus exitStatus) {
                updateState();
                if (_user_stop)
                    return;
                apxMsgW() << tr("Flight dynamics stopped").append(":") << exitCode << exitStatus;
            });
    connect(_fdm, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        apxMsgW() << tr("Flight dynamics").append(":") << _fdm->errorString() << error;
        updateState();
    });

    _fdm->setProgram(fdm_path);
    _fdm->setArguments(args);
    _fdm->setWorkingDirectory(dir.absolutePath());
    _fdm->setProcessChannelMode(QProcess::MergedChannels);
    _fdm->setStandardOutputFile(dir.absoluteFilePath("apx-fdm.log"), QIODevice::Truncate);

    qCDebug(SimLog) << "FDM" << fdm_path << args;

    _fdm->start();
    updateState();
}

void Simulator::stopFdm()
{
    if (!_fdm)
        return;

    disconnect(_fdm, nullptr, this, nullptr);
    if (_fdm->state() != QProcess::NotRunning) {
        _fdm->terminate();
        if (!_fdm->waitForFinished(1000))
            _fdm->kill();
    }
    _fdm->deleteLater();
    _fdm = nullptr;
    updateState();
}

void Simulator::launchShiva()
{
    apxMsg() << tr("Launching SIL").append("...");

    // stop all instances, including stray ones
    stopInstances();
    pShivaKill();

    if (!extract_apxfw()) {
        apxMsgW() << tr("Simulation firmware unavailable");
        updateState();
        return;
    }

    int count = f_instances->value().toInt();
    if (count < 1)
        count = 1;

    for (int i = 0; i < count; ++i) {
        startInstance(i);
    }
}

void Simulator::stopShiva()
{
    _user_stop = true;
    stopFdm();
    for (const auto &inst : _instances) {
        if (inst.process && inst.process->state() != QProcess::NotRunning)
            inst.process->terminate();
    }
}

void Simulator::_launchXplane(QString xplaneDir)
{
    //mount image
    QFileInfoList fiList;
    fiList = QDir(xplaneDir, "*.img").entryInfoList();
    if (fiList.isEmpty())
        fiList = QDir(xplaneDir, "*.iso").entryInfoList();

    while (!fiList.isEmpty()) {
        QString imgFile = fiList.first().absoluteFilePath();
#if defined Q_OS_MACOS
        if (QProcess::execute("hdiutil", QStringList() << "attach" << imgFile) == 0)
            break;
#elif defined Q_OS_LINUX
        QDir("/media/cdrom").mkpath(".");
        if (QProcess::execute("mount",
                              QStringList() << imgFile << "/media/cdrom"
                                            << "-o loop,ro")
            == 0)
            break;
#endif
        apxMsgW() << tr("Failed to mount X-Plane image") << imgFile << "(/media/cdrom)";
        break;
    }

    //launch xplane
    QString xplaneApp("X-Plane");
#if defined Q_OS_MACOS
    xplaneApp.append(".app");
    xplaneApp = QDir(xplaneApp).filePath("Contents/MacOS/X-Plane");
#elif defined Q_OS_WIN
    xplaneApp.append(".exe");
#else
    xplaneApp.append("-x86_64");
#endif
    /*QUrl xplaneUrl(QUrl::fromLocalFile(xplaneDir + "/" + xplaneApp));
    if (!QDesktopServices::openUrl(xplaneUrl)) {
        apxMsgW() << tr("Failed to start X-Plane app") << xplaneUrl;
    }*/
    QStringList args = f_cmd->text().split(' ');
    QString exe = QDir(xplaneDir).absoluteFilePath(xplaneApp);
    if (!QProcess::startDetached(exe, args)) {
        apxMsgW() << tr("Failed to start X-Plane app") << exe;
    }
}

void Simulator::instanceFinished(int idx, int exitCode, QProcess::ExitStatus exitStatus)
{
    apxMsg() << tr("SIL simulation stopped").append(QString(" #%1").arg(idx));
    updateState();

    if (idx >= _instances.size())
        return;
    Instance &inst = _instances[idx];

    // restart requested by the node
    if (exitStatus == QProcess::NormalExit && exitCode == 7) {
        startInstance(idx);
        return;
    }

    // crashed on startup - retry
    if (!_user_stop && exitStatus == QProcess::CrashExit
        && inst.started.elapsed() < startup_timeout_ms && inst.restarts < max_restarts) {
        inst.restarts++;
        apxMsgW() << tr("SIL crashed on start, restarting")
                         .append(QString(" #%1 (%2)").arg(idx).arg(inst.restarts));
        startInstance(idx);
    }
}
void Simulator::instanceErrorOccurred(int idx, QProcess::ProcessError error)
{
    QProcess *p = _instances.value(idx).process;
    apxMsgW() << QString("SIL #%1:").arg(idx) << (p ? p->errorString() : QString()) << error;
    updateState();
}
