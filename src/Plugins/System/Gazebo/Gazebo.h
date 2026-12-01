#pragma once

#include <Fact/Fact.h>
#include <QtCore>
Q_DECLARE_LOGGING_CATEGORY(GazeboLog)

// Starts and stops a Gazebo scene: a folder with start.sh, its worlds and models.
// The scene itself (what flies, the camera stream) is described in that folder.
class Gazebo : public Fact
{
    Q_OBJECT

public:
    explicit Gazebo(Fact *parent = nullptr);
    ~Gazebo();

    Fact *f_launch;
    Fact *f_stop;

    Fact *f_path;
    Fact *f_vehicle;
    Fact *f_system;
    Fact *f_navai;
    Fact *f_headless;
    Fact *f_autopilot;

private:
    QProcess pScene;
    QByteArray _line; // unfinished line of the scene output

    void setRunning(bool running);

    // the autopilot for the PC (sim.APX) from the firmware package, empty when there is none
    QString autopilotExecutable();

private slots:
    void detect();
    void launch();
    void stop();

    void sceneOutput();
    void sceneFinished(int exitCode, QProcess::ExitStatus exitStatus);
    void sceneErrorOccurred(QProcess::ProcessError error);
};
