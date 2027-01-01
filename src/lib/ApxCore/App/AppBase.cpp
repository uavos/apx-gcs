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
#include "AppBase.h"
#include "AppDirs.h"
#include "AppLog.h"

#include <app_def.h>
#include <QIcon>

AppBase *AppBase::_instance = nullptr;

AppBase::AppBase(int &argc, char **argv, const QString &name)
    : QApplication(argc, argv)
{
    _instance = this;

#ifdef Q_OS_ANDROID
    // Qt sets TMPDIR from Java as the application starts. Where an ARM build runs through
    // a binary translator (x86 emulators, Chromebooks) the C library of the application
    // has an environment of its own and does not get it: the temporary directory is then
    // /tmp, which an application can not write to. The cache directory is what Qt sets.
    if (qEnvironmentVariableIsEmpty("TMPDIR")) {
        const QString path = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
        if (!path.isEmpty())
            qputenv("TMPDIR", path.toUtf8());
    }
#endif

    setObjectName("application");

    QCoreApplication::setOrganizationName("uavos");
    QCoreApplication::setOrganizationDomain("uavos.com");
    QCoreApplication::setApplicationName(name);
    QCoreApplication::setApplicationVersion(VERSION);

    QSettings::setDefaultFormat(QSettings::IniFormat);
    //prefs
    QDir prefs_dir(AppDirs::prefs());
    if (!prefs_dir.exists())
        prefs_dir.mkpath(".");
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, prefs_dir.absolutePath());

    QApplication::setWindowIcon(QIcon("qrc:///icons/uavos-logo.icns"));

    // app constants
    m_version = VERSION;
    apxConsole() << tr("Version").append(":") << m_version;

    m_hash = GIT_HASH;
    m_time = GIT_TIME;
    m_year = GIT_YEAR;

    // identity
    m_hostname = QSysInfo::machineHostName().simplified();
    if (m_hostname.endsWith(".local"))
        m_hostname = m_hostname.left(m_hostname.length() - 6);
    if (m_hostname.isEmpty())
        m_hostname = "localhost";

    // machine ID
    auto uid = QSysInfo::machineUniqueId();
    uid.append(QSysInfo::machineHostName().toUtf8());
    m_machineUID = QCryptographicHash::hash(uid, QCryptographicHash::Sha1).toHex().toUpper();

    // guess user name
    QString sname = "user";
    for (auto s : QProcess::systemEnvironment()) {
        if (!s.startsWith("USER"))
            continue;
        s = s.mid(s.indexOf('=') + 1).trimmed();
        if (s.isEmpty())
            break;
        sname = s;
        break;
    }
    m_username = sname;

    m_host = {
        {"uid", m_machineUID},
        {"username", m_username},
        {"hostname", m_hostname},
    };

    // check dry run
    QSettings sx;
    QString lastVer = sx.value("version").toString();
    m_dryRun = lastVer != version();
    if (m_dryRun) {
        apxConsole() << tr("First time run of this version");
        connect(this, &QCoreApplication::aboutToQuit, this, []() {
            QSettings().setValue("version", version());
        });
    }

    // check last segfault
    if (m_dryRun) {
        m_segfault = false;
    } else {
        m_segfault = sx.value("segfault").toString() != version();
        if (m_segfault) {
            apxMsgW() << tr("Application didn't exit properly");
        }
    }
    sx.remove("segfault");
    connect(this, &QCoreApplication::aboutToQuit, this, []() {
        QSettings().setValue("segfault", version());
    });

// check debug
#ifdef QT_DEBUG
    m_debug = true;
#endif

    // check installation
    m_installed = false;
    m_bundle = false;
    QStringList destPaths(QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation));
    QStringList appPaths;
    QDir appDir(QCoreApplication::applicationDirPath());
    appPaths << appDir.absolutePath();
#if defined Q_OS_LINUX
    const QString appImage(qEnvironmentVariable("APPIMAGE"));
    if (!appImage.isEmpty() && QFile::exists(appImage)) {
        m_bundle = true;
        m_bundlePath = appImage;
        appPaths << appImage;
    }
    const QString destApp(QDir(QStandardPaths::writableLocation(QStandardPaths::HomeLocation))
                              .absoluteFilePath("Applications"));
    destPaths << destApp;
    m_installDir = destApp;
#elif defined Q_OS_MACOS
    // bundle?
    m_bundle = appDir.path().endsWith(".app/Contents/MacOS");

    // installed?
    m_installDir = "/Applications";
    QDir bundleDir(appDir);
    bundleDir.cdUp();
    bundleDir.cdUp();
    if (bundleDir.dirName().endsWith(".app"))
        m_bundlePath = bundleDir.absolutePath();
#endif

    //    qDebug() << appPaths;
    //    qDebug() << destPaths;
    //    qDebug() << bundlePath();
    //    qDebug() << installDir();

    // installed?
    QString bundleName = QFileInfo(m_bundlePath).completeBaseName();
    if (!(bundleName.contains('-') || bundleName.contains('.'))) {
        for (auto p : destPaths) {
            if (m_installed)
                break;
            for (auto a : appPaths) {
                if (!a.startsWith(p))
                    continue;
                m_installed = true;
                break;
            }
        }
    }
    if (m_debug) {
        apxConsoleW() << tr("Debug build");
    }
    if (!m_bundle) {
        apxConsoleW() << tr("Application is not a bundle");
    }
    if (!m_installed) {
        apxConsoleW() << tr("Application is not installed");
    }

    if (!_guard.tryToRun()) {
        m_multipleInstances = true;
        apxConsoleW() << tr("Another application instance is running");
    }
}

QString AppBase::aboutString()
{
    QStringList lines;
    lines << QString("%1: %2 %3")
                 .arg(tr("Version"))
                 .arg(QCoreApplication::applicationName())
                 .arg(version());
    lines << QString("%1: %2").arg(tr("Timestamp")).arg(git_time());

    lines << QString("%1: %2 (%3)")
                 .arg(tr("Platform"), QSysInfo::productType(), QSysInfo::buildCpuArchitecture());

    lines << QString("Qt: %1 (%2, %3 bit, %4)")
                 .arg(QLatin1String(qVersion()),
                      compilerString(),
                      QString::number(QSysInfo::WordSize),
                      QSysInfo::buildCpuArchitecture());

    lines << QString("%1: %2 %3").arg(tr("Built"), QLatin1String(__DATE__), QLatin1String(__TIME__));
    lines << QString("%1: %2").arg(tr("Hash")).arg(git_hash());

    lines << QString("%1: %2 (%3@%4)").arg(tr("Machine"), machineUID(), username(), hostname());

    /*lines << "";
    lines << QString("%1: http://docs.uavos.com/").arg(tr("Documentation"));
    lines << QString("%1: https://uavos.github.io/apx-gcs/CHANGELOG.html").arg(tr("Changelog"));
    lines << QString("%1: https://github.com/uavos/apx-gcs/releases").arg(tr("Releases"));
*/
    lines << "";
    lines << QString("%1: 2007-%2").arg(tr("Copyright")).arg(git_year());
    lines << "Aliaksei Stratsilatau <sa@uavos.com>";
    lines << "All rights reserved.";

    lines << "";
    lines << "The program is provided AS IS with NO WARRANTY OF ANY KIND, "
             "INCLUDING THE WARRANTY OF DESIGN, MERCHANTABILITY AND FITNESS FOR A "
             "PARTICULAR PURPOSE.";

    return lines.join('\n');
}
QString AppBase::compilerString()
{
#if defined(Q_CC_CLANG) // must be before GNU, because clang claims to be GNU too
    QString isAppleString;
#if defined(__apple_build_version__) // Apple clang has other version numbers
    isAppleString = QLatin1String(" (Apple)");
#endif
    return QLatin1String("Clang ") + QString::number(__clang_major__) + QLatin1Char('.')
           + QString::number(__clang_minor__) + isAppleString;
#elif defined(Q_CC_GNU)
    return QLatin1String("GCC ") + QLatin1String(__VERSION__);
#elif defined(Q_CC_MSVC)
    if (_MSC_VER > 1999)
        return QLatin1String("MSVC <unknown>");
    if (_MSC_VER >= 1910)
        return QLatin1String("MSVC 2017");
    if (_MSC_VER >= 1900)
        return QLatin1String("MSVC 2015");
#else
    return QLatin1String("<unknown compiler>");
#endif
}

#if defined Q_OS_LINUX
// Program path as an argument of the Exec key of a desktop entry
static QString desktopExecArg(QString s)
{
    static const QRegularExpression reserved("[^A-Za-z0-9_./+@:=-]");
    if (!s.contains(reserved))
        return s;
    // quoted argument
    QString arg;
    for (const QChar c : s) {
        if (QString("\\\"`$").contains(c))
            arg.append('\\');
        arg.append(c);
    }
    // escaped as a string value, '%' is a field code
    arg.replace('\\', "\\\\");
    arg.replace('%', "%%");
    return '"' + arg + '"';
}
#endif

bool AppBase::install()
{
    if (installed()) {
        apxMsgW() << tr("Already installed");
        return false;
    }
    if (installDir().isEmpty()) {
        apxMsgW() << tr("Installation path is missing");
        return false;
    }
    if (!QFile::exists(bundlePath()) || !bundle()) {
        apxMsgW() << tr("Bundle not exist").append(':') << bundlePath();
        return false;
    }
    apxMsg() << tr("Installing application").append("...");
    bool rv = false;

#if defined Q_OS_LINUX
    QFileInfo fiBundle(bundlePath());
    QString bundleFileName(fiBundle.fileName());
    QString bundleBaseName(fiBundle.baseName());
    QString bundleExt(fiBundle.suffix());
    if (bundleBaseName.contains('-')) {
        bundleBaseName = bundleBaseName.left(bundleBaseName.indexOf('-'));
        bundleFileName = bundleBaseName + "." + bundleExt;
    }
    QDir(installDir()).mkpath(".");
    QFileInfo fiBundleDest(QDir(installDir()).absoluteFilePath(bundleFileName));
    qDebug() << "cp" << fiBundleDest.absoluteFilePath();
    int execrv = QProcess::execute("cp",
                                   QStringList()
                                       << "-af" << bundlePath() << fiBundleDest.absoluteFilePath());
    rv = execrv == 0;
    if (rv) {
        // copy desktop files
        // The entry is edited as text: QSettings cuts the lists of values
        // at the first separator and drops the arguments of the command
        const QDir appsDir(QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation));
        appsDir.mkpath(".");
        for (auto fi : QDir(AppDirs::res().absoluteFilePath("../applications"))
                           .entryInfoList(QStringList() << "*.desktop")) {
            QFile src(fi.absoluteFilePath());
            if (!src.open(QIODevice::Text | QIODevice::ReadOnly))
                continue;
            QString data = QString::fromUtf8(src.readAll());
            src.close();

            // fix Exec path, the arguments (%F) are kept
            static const QRegularExpression reExec("^Exec=\\S+",
                                                   QRegularExpression::MultilineOption);
            const auto m = reExec.match(data);
            if (m.hasMatch()) {
                data.replace(m.capturedStart(),
                             m.capturedLength(),
                             "Exec=" + desktopExecArg(fiBundleDest.absoluteFilePath()));
            }

            QFile dest(appsDir.absoluteFilePath(fi.fileName()));
            qDebug() << "cp desktop" << dest.fileName();
            if (!dest.open(QIODevice::Text | QIODevice::WriteOnly | QIODevice::Truncate))
                continue;
            dest.write(data.toUtf8());
            dest.close();
        }

        // register file types, to open the files from the file manager
        const QDir mimeDir(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
                           + "/mime");
        mimeDir.mkpath("packages");
        for (auto fi : QDir(AppDirs::res().absoluteFilePath("../mime/packages"))
                           .entryInfoList(QStringList() << "*.xml")) {
            const QString dest = mimeDir.absoluteFilePath("packages/" + fi.fileName());
            qDebug() << "cp mime" << dest;
            QFile::remove(dest);
            QFile::copy(fi.absoluteFilePath(), dest);
        }
        QProcess::execute("update-mime-database", QStringList() << mimeDir.absolutePath());
        QProcess::execute("update-desktop-database", QStringList() << appsDir.absolutePath());

        AppDirs::copyPath(AppDirs::res().absoluteFilePath("../icons"),
                          QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
                              + "/icons");
        //restart
        QProcess::startDetached(fiBundleDest.absoluteFilePath(), QStringList());
        exit();
    }

#elif defined Q_OS_MACOS

    apxMsgW() << tr("Manually move application to '%1' folder").arg(installDir());

#endif
    if (rv) {
        apxMsg() << tr("Application successfully installed");
    } else {
        apxMsgW() << tr("Application is not installed");
    }
    return rv;
}
