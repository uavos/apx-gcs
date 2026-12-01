#include "Gazebo.h"

#include <App/App.h>
#include <App/AppDirs.h>
#include <App/AppGcs.h>
#include <App/AppLog.h>

APX_LOGGING_CATEGORY(GazeboLog, "Gazebo")

static const char *scene_script = "start.sh";
static const char *scene_video = "rtsp://127.0.0.1:8554/cam";

Gazebo::Gazebo(Fact *parent)
    : Fact(parent,
           QString(PLUGIN_NAME).toLower(),
           tr("Gazebo"),
           tr("Gazebo scene simulation"),
           Group)
{
    setIcon("cube-scan");

    AppLog::add(GazeboLog().categoryName(), "gazebo.txt", true);

    f_launch = new Fact(this, "launch", tr("Start"), tr("Start the scene"), Action | Apply, "play");
    connect(f_launch, &Fact::triggered, this, &Gazebo::launch);

    f_stop = new Fact(this, "stop", tr("Stop"), tr("Stop the scene"), Action | Stop, "stop");
    f_stop->setEnabled(false);
    connect(f_stop, &Fact::triggered, this, &Gazebo::stop);

    f_path = new Fact(this,
                      "path",
                      tr("Scene folder"),
                      tr("Folder with start.sh, worlds and models"),
                      Text | PersistentValue,
                      "folder");
    f_path->setDefaultValue(AppDirs::user().absoluteFilePath("Gazebo"));

    // what carries the camera: config/<vehicle>.json of the scene folder
    f_vehicle = new Fact(this,
                         "vehicle",
                         tr("Vehicle"),
                         tr("What carries the camera and follows the target by the tracker"),
                         Enum | PersistentValue,
                         "target");
    f_vehicle->setEnumStrings({"quad", "turret", "plane", "fw10"});
    f_vehicle->setDefaultValue("quad");

    // what is tested on the vehicle: config/systems/<system>.json of the scene folder
    f_system = new Fact(this,
                        "system",
                        tr("System"),
                        tr("What works on the camera: default is the one of the vehicle"),
                        Enum | PersistentValue,
                        "eye");
    f_system->setEnumStrings({"default", "tracking", "hen", "navai", "guide", "navai-guide", "none"});
    f_system->setDefaultValue("default");

    f_navai = new Fact(this,
                       "navai",
                       tr("NAVAI folder"),
                       tr("Where the tracker is, empty: next to the scene folder"),
                       Text | PersistentValue,
                       "folder-search");

    f_headless = new Fact(this,
                          "headless",
                          tr("No window"),
                          tr("Do not open the Gazebo window"),
                          Bool | PersistentValue,
                          "monitor-off");

    f_autopilot = new Fact(this,
                           "autopilot",
                           tr("Autopilot"),
                           tr("Run the SIL autopilot on the sensors of the scene, the vehicle is shown as a unit"),
                           Bool | PersistentValue,
                           "airplane");
    f_autopilot->setDefaultValue(true);

    pScene.setProcessChannelMode(QProcess::MergedChannels);
    connect(&pScene, &QProcess::readyRead, this, &Gazebo::sceneOutput);
    connect(&pScene,
            QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this,
            &Gazebo::sceneFinished);
    connect(&pScene, &QProcess::errorOccurred, this, &Gazebo::sceneErrorOccurred);

    QTimer::singleShot(2000, this, &Gazebo::detect);
}

Gazebo::~Gazebo()
{
    disconnect(&pScene, nullptr, nullptr, nullptr);
    if (pScene.state() != QProcess::NotRunning) {
        // the script stops everything it started when it gets the signal
        pScene.terminate();
        if (!pScene.waitForFinished(3000))
            pScene.kill();
    }
}

void Gazebo::detect()
{
    if (!QStandardPaths::findExecutable("gz").isEmpty())
        return;

    f_launch->setEnabled(false);
    setDescr(tr("Gazebo is not installed"));
    qCWarning(GazeboLog) << "gz executable not found";
}

QString Gazebo::autopilotExecutable()
{
#if defined(Q_OS_MACOS)
    const QString target_os = "darwin";
#else
    const QString target_os = "linux";
#endif
    QDir dir(AppDirs::firmware().absoluteFilePath("sim"));
    QString path = dir.absoluteFilePath("sim-" + target_os);

    // the same file the Simulator plugin runs, taken from the current firmware package
    QByteArray data;
    AppGcs::apxfw()->loadFirmware("sim", "APX", "application-" + target_os, &data, nullptr);
    if (data.size() > 0) {
        dir.mkpath(".");
        QFile file(path);
        file.remove();
        if (file.open(QFile::WriteOnly)) {
            file.write(data);
            file.close();
            file.setPermissions(QFileDevice::ReadOwner | QFileDevice::ExeOwner);
        }
    }
    return QFileInfo(path).isExecutable() ? path : QString();
}

void Gazebo::setRunning(bool running)
{
    f_launch->setEnabled(!running);
    f_stop->setEnabled(running);
    setActive(running);
}

void Gazebo::launch()
{
    if (pScene.state() != QProcess::NotRunning)
        return;

    QDir dir(f_path->text().trimmed());
    if (!dir.exists(scene_script)) {
        apxMsgW() << tr("Gazebo scene not found").append(":") << dir.absoluteFilePath(scene_script);
        return;
    }

    QStringList args;
    args << "--vehicle" << f_vehicle->text();
    if (f_system->text() != "default")
        args << "--system" << f_system->text();
    if (f_headless->value().toBool())
        args << "--headless";

    // Gazebo has its own Qt: the paths of the bundled one must not reach it
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    for (auto name : {"QT_PLUGIN_PATH", "QT_QPA_PLATFORM_PLUGIN_PATH", "QML2_IMPORT_PATH", "QML_IMPORT_PATH"})
        env.remove(name);
    if (env.contains("APPDIR"))
        env.remove("LD_LIBRARY_PATH");
    QString navai = f_navai->text().trimmed();
    if (!navai.isEmpty())
        env.insert("NAVAI", navai);

    if (f_autopilot->value().toBool()) {
        QString sim = autopilotExecutable();
        if (sim.isEmpty())
            apxMsgW() << tr("Simulation firmware unavailable");
        else
            env.insert("APX_SIM", sim);
    }

    apxMsg() << tr("Launching Gazebo scene").append("...");

    _line.clear();
    pScene.setProcessEnvironment(env);
    pScene.setWorkingDirectory(dir.absolutePath());
    pScene.start(dir.absoluteFilePath(scene_script), args);
    setRunning(true);

    apxMsg() << tr("Scene video").append(":") << scene_video;
}

void Gazebo::stop()
{
    if (pScene.state() == QProcess::NotRunning)
        return;

    pScene.terminate();
    QTimer::singleShot(3000, &pScene, [this]() {
        if (pScene.state() != QProcess::NotRunning)
            pScene.kill();
    });
}

void Gazebo::sceneOutput()
{
    _line.append(pScene.readAll());
    while (true) {
        auto pos = _line.indexOf('\n');
        if (pos < 0)
            break;
        QString s = QString::fromUtf8(_line.left(pos)).trimmed();
        _line.remove(0, pos + 1);
        if (!s.isEmpty())
            qCDebug(GazeboLog).noquote() << s;
    }
}

void Gazebo::sceneFinished(int exitCode, QProcess::ExitStatus exitStatus)
{
    Q_UNUSED(exitStatus)
    sceneOutput();
    apxMsg() << tr("Gazebo scene stopped");
    if (exitCode != 0)
        qCWarning(GazeboLog) << "exit code" << exitCode;
    setRunning(false);
}

void Gazebo::sceneErrorOccurred(QProcess::ProcessError error)
{
    apxMsgW() << pScene.errorString() << error;
    if (pScene.state() == QProcess::NotRunning)
        setRunning(false);
}
