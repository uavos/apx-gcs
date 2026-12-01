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
#include "AppPluginsGithubRepo.h"

#include <App/App.h>
#include <App/AppDirs.h>
#include <App/AppLog.h>
#include <App/AppPlugin.h>
#include <App/AppPlugins.h>

#include <quazip/JlCompress.h>
#include <quazip/quazip.h>
#include <quazip/quazipfileinfo.h>

// The extractor restores symlinks and checks paths only lexically:
// archives with symlinks or entries leading outside the folder are rejected (zip-slip).
static bool archiveIsSafe(const QString &zipPath)
{
    QuaZip zip(zipPath);
    if (!zip.open(QuaZip::mdUnzip))
        return false;
    for (bool more = zip.goToFirstFile(); more; more = zip.goToNextFile()) {
        QuaZipFileInfo64 fi;
        if (!zip.getCurrentFileInfo(&fi))
            return false;
        if (((fi.externalAttr >> 16) & 0xF000) == 0xA000) // unix S_IFLNK
            return false;
        const QString clean = QDir::cleanPath(fi.name);
        if (clean == ".." || clean.startsWith("../") || QDir::isAbsolutePath(clean))
            return false;
    }
    return zip.getZipError() == UNZ_OK;
}

AppPluginsGithubRepo::AppPluginsGithubRepo(Fact *parent, const QJsonObject &info)
    : Fact(parent,
           info.value("repo").toString().toLower(),
           QString("%1/%2").arg(info.value("owner").toString(), info.value("repo").toString()),
           info.value("url").toString(),
           Group,
           "source-repository")
    , _owner(info.value("owner").toString())
    , _repo(info.value("repo").toString())
    , _info(info)
    , _gh(QString("%1/%2").arg(_owner, _repo), this)
{
    init();
}

AppPluginsGithubRepo::AppPluginsGithubRepo(Fact *parent, const QString &owner, const QString &repo)
    : Fact(parent,
           repo.toLower(),
           QString("%1/%2").arg(owner, repo),
           QString("https://github.com/%1/%2").arg(owner, repo),
           Group,
           "source-repository")
    , _owner(owner)
    , _repo(repo)
    , _gh(QString("%1/%2").arg(_owner, _repo), this)
{
    init();
}

void AppPluginsGithubRepo::init()
{
    f_library = new Fact(this, "library", tr("Library"), tr("Installed plugin library"));

    f_update = new Fact(this,
                        "update",
                        tr("Update"),
                        tr("Download the latest release for this version"),
                        Action | Apply,
                        "update");
    connect(f_update, &Fact::triggered, this, &AppPluginsGithubRepo::install);

    f_remove = new Fact(this,
                        "remove",
                        tr("Remove"),
                        tr("Delete the plugin folder"),
                        Action | Remove | BackOnTrigger,
                        "delete");

    // GithubPackages
    connect(&_gh, &GithubPackages::tagsInfo, this, &AppPluginsGithubRepo::tagsInfo);
    connect(&_gh, &GithubPackages::manifestInfo, this, &AppPluginsGithubRepo::manifestInfo);
    connect(&_gh, &GithubPackages::downloadFinished, this, &AppPluginsGithubRepo::downloadFinished);
    connect(&_gh, &GithubPackages::downloadProgress, this, [this](qint64 rcv, qint64 total) {
        if (total > 0)
            setProgress(static_cast<int>(rcv * 100 / total));
    });
    connect(&_gh, &GithubPackages::finished, this, [this]() { setProgress(-1); });
    connect(&_gh, &GithubPackages::error, this, [this](QString msg) {
        _installAfterCheck = false;
        _candidates.clear();
        fail(msg);
    });

    updateStatus();
}

QString AppPluginsGithubRepo::url() const
{
    return QString("https://github.com/%1/%2").arg(_owner, _repo);
}

QDir AppPluginsGithubRepo::dir() const
{
    return QDir(AppDirs::githubPlugins().absoluteFilePath(_repo));
}

QString AppPluginsGithubRepo::infoPath() const
{
    return dir().absoluteFilePath(_repo + ".json");
}

QVersionNumber AppPluginsGithubRepo::installedVersion() const
{
    return AppPlugins::pluginVersion(installedTag());
}

bool AppPluginsGithubRepo::isCompatible() const
{
    return isInstalled() && AppPlugins::isCompatible(installedVersion());
}

bool AppPluginsGithubRepo::hasUpdate() const
{
    if (_latestTag.isEmpty())
        return false;
    if (!isCompatible())
        return true;
    return _latestVersion > installedVersion();
}

QString AppPluginsGithubRepo::status() const
{
    if (!_checked)
        return isInstalled() ? QString() : tr("Not installed");
    if (_latestTag.isEmpty())
        return tr("Not available for version %1").arg(App::version());
    if (!isInstalled())
        return tr("Release available").append(": ") + _latestTag;
    if (!isCompatible())
        return tr("Not compatible with version %1, reinstall %2").arg(App::version(), _latestTag);
    if (hasUpdate())
        return tr("Update available").append(": ") + _latestTag;
    return tr("Up to date");
}

void AppPluginsGithubRepo::updateStatus()
{
    if (!f_library) // retired
        return;
    const QString tag = installedTag();
    setValue(tag);
    QString lib = _info.value("library").toString();
    if (lib.isEmpty())
        lib = _info.value("asset").toString();
    f_library->setValue(isInstalled() ? lib + " " + tag : QString());

    const QString st = status();
    setDescr(st.isEmpty() ? url() : st);

    // the update action is disabled when the installed release is the latest for this version
    f_update->setEnabled(!_checked || hasUpdate());
    f_update->setDescr(_checked ? st : tr("Download the latest release for this version"));
}

// platform assets

QStringList AppPluginsGithubRepo::platformTags()
{
    QString os = QSysInfo::kernelType(); // linux, darwin, winnt
    if (os == "darwin")
        os = "macos";
    else if (os == "winnt")
        os = "windows";
    const QString arch = QSysInfo::currentCpuArchitecture(); // x86_64, arm64, i386
    QStringList tags;
    tags << os + "-" + arch;
    if (os == "macos")
        tags << os + "-universal";
    return tags;
}

QString AppPluginsGithubRepo::pickAsset(const QJsonArray &layers,
                                        QString &assetName,
                                        QString &pluginName)
{
    // zip archive with the library inside is preferred, bare library accepted
    static const QStringList exts{"zip", "so", "dylib", "gcs"};
    for (const auto &tag : platformTags()) {
        for (const auto &ext : exts) {
            const QString suffix = "-" + tag + "." + ext;
            for (const auto &v : layers) {
                const auto a = v.toObject();
                const QString name = GithubPackages::layerTitle(a);
                if (!name.endsWith(suffix, Qt::CaseInsensitive) || name.size() <= suffix.size())
                    continue;
                const QString digest = a.value("digest").toString();
                if (digest.isEmpty())
                    continue;
                assetName = name;
                pluginName = AppPlugins::pluginName(name.left(name.size() - suffix.size()));
                return digest;
            }
        }
    }
    return {};
}

// check

void AppPluginsGithubRepo::check()
{
    if (busy())
        return;
    setProgress(0);
    _gh.requestTags();
}

void AppPluginsGithubRepo::tagsInfo(QStringList tags)
{
    // package versions built for the application version (11.2.32.x), the latest first
    QList<QPair<QVersionNumber, QString>> list;
    for (const auto &tag : tags) {
        const auto version = AppPlugins::pluginVersion(tag);
        if (AppPlugins::isCompatible(version))
            list.append({version, tag});
    }
    std::sort(list.begin(), list.end(), [](const auto &a, const auto &b) {
        return a.first > b.first;
    });
    _candidates.clear();
    for (const auto &i : list)
        _candidates.append(i.second);

    checkNext();
}

// the latest version with a library for this platform: the files are listed in the version manifest
void AppPluginsGithubRepo::checkNext()
{
    if (_candidates.isEmpty()) {
        checkFinished({}, {}, {}, {});
        return;
    }
    setProgress(0);
    _gh.requestManifest(_candidates.takeFirst());
}

void AppPluginsGithubRepo::manifestInfo(QString tag, QJsonObject manifest)
{
    QString asset, plugin;
    const QString digest = pickAsset(manifest.value("layers").toArray(), asset, plugin);
    if (digest.isEmpty()) {
        checkNext();
        return;
    }
    _candidates.clear();
    checkFinished(tag, asset, plugin, digest);
}

void AppPluginsGithubRepo::checkFinished(const QString &tag,
                                         const QString &asset,
                                         const QString &plugin,
                                         const QString &digest)
{
    _checked = true;
    _latestVersion = AppPlugins::pluginVersion(tag);
    _latestTag = tag;
    _latestAsset = asset;
    _latestPlugin = plugin;
    _latestDigest = digest;

    updateStatus();
    apxConsole() << title().append(':') << status();
    emit checked();

    if (!_installAfterCheck)
        return;
    _installAfterCheck = false;
    if (hasUpdate())
        install();
    else
        apxMsg() << title().append(':') << status();
}

// install

void AppPluginsGithubRepo::install()
{
    if (busy()) {
        apxMsgW() << title().append(':') << tr("Busy");
        return;
    }
    if (!_checked) {
        _installAfterCheck = true;
        check();
        return;
    }
    if (!hasUpdate()) {
        apxMsg() << title().append(':') << status();
        return;
    }
    if (!dir().mkpath(".")) {
        fail(tr("Can't create folder").append(": ") + dir().absolutePath());
        return;
    }
    setProgress(0);
    apxMsg() << title().append(':') << tr("Downloading") << _latestAsset << _latestTag;
    _gh.requestDownload(_latestDigest);
}

void AppPluginsGithubRepo::downloadFinished(QString digest, QFile *data)
{
    if (digest != _latestDigest) {
        fail(tr("Unknown response").append(": ") + digest);
        return;
    }
    const QDir d = dir();
    const QString ext = QFileInfo(_latestAsset).suffix().toLower();
    const QString infoName = _repo + ".json";

    // the release info is written together with the library: the loader reads it to check the version
    auto makeInfo = [this](const QString &libName) {
        QJsonObject info;
        info["url"] = url();
        info["owner"] = _owner;
        info["repo"] = _repo;
        info["package"] = package();
        info["tag"] = _latestTag;
        info["asset"] = _latestAsset;
        info["digest"] = _latestDigest;
        info["library"] = libName;
        info["platform"] = platformTags().first();
        info["plugins"] = QJsonArray{AppPlugins::pluginName(libName)};
        info["installed"] = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
        return info;
    };

    QString libPath;
    QJsonObject info;
    if (ext == "zip") {
        // unpack into a staging folder next to the libraries, validate, then replace
        QTemporaryDir staging(d.absoluteFilePath(".part-XXXXXX"));
        if (!staging.isValid()) {
            fail(tr("Can't create folder").append(": ") + d.absolutePath());
            return;
        }
        if (!archiveIsSafe(data->fileName())) {
            fail(tr("Unsafe archive").append(": ") + _latestAsset);
            return;
        }
        const QDir sd(staging.path());
        if (JlCompress::extractDir(data->fileName(), sd.absolutePath()).isEmpty()) {
            fail(tr("Can't unpack").append(": ") + _latestAsset);
            return;
        }
        const auto libs = AppPlugins::findLibPlugins(sd);
        if (libs.isEmpty()) {
            fail(tr("No plugin library in").append(": ") + _latestAsset);
            return;
        }
        // the archive must not take over plugins living outside this repository
        for (const auto &lib : libs) {
            const QString pname = AppPlugins::pluginName(lib);
            const auto p = App::appPlugins()->plugin(pname);
            if (p && !p->libFileName.startsWith(d.absolutePath() + "/")) {
                fail(tr("Plugin already exists").append(": ") + pname);
                return;
            }
        }
        info = makeInfo(QFileInfo(libs.first()).fileName());
        if (!writeInfo(sd.absoluteFilePath(infoName), info)) {
            fail(tr("Can't write").append(": ") + infoPath());
            return;
        }
        // commit: the old libraries are replaced with the archive content and the new info
        for (const auto &f : AppPlugins::findLibPlugins(d))
            QFile::remove(f);
        for (const auto &fi : sd.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot)) {
            const QString dest = d.absoluteFilePath(fi.fileName());
            if (fi.isDir())
                QDir(dest).removeRecursively();
            else
                QFile::remove(dest);
            if (!QFile::rename(fi.absoluteFilePath(), dest)) {
                fail(tr("Can't write").append(": ") + dest);
                return;
            }
        }
        libPath = d.absoluteFilePath(QFileInfo(libs.first()).fileName());
    } else {
        // bare library: <Name>.so.part and <repo>.json.part are renamed when both are written
        const auto p = App::appPlugins()->plugin(_latestPlugin);
        if (p && !p->libFileName.startsWith(d.absolutePath() + "/")) {
            fail(tr("Plugin already exists").append(": ") + _latestPlugin);
            return;
        }
        libPath = d.absoluteFilePath(_latestPlugin + "." + ext);
        const QString partPath = libPath + ".part";
        const QString infoPartPath = infoPath() + ".part";
        QFile::remove(partPath);
        QFile::remove(infoPartPath);
        info = makeInfo(QFileInfo(libPath).fileName());
        if (!data->copy(partPath) || !writeInfo(infoPartPath, info)) {
            QFile::remove(partPath);
            QFile::remove(infoPartPath);
            fail(tr("Can't write").append(": ") + d.absolutePath());
            return;
        }
        QFile::remove(libPath);
        QFile::remove(infoPath());
        if (!QFile::rename(partPath, libPath) || !QFile::rename(infoPartPath, infoPath())) {
            QFile::remove(partPath);
            QFile::remove(infoPartPath);
            fail(tr("Can't write").append(": ") + d.absolutePath());
            return;
        }
        // the previous repository libraries are replaced, not accumulated (as the zip path does)
        for (const auto &f : AppPlugins::findLibPlugins(d)) {
            if (f != libPath)
                QFile::remove(f);
        }
    }

    _info = info;

    setProgress(-1);
    updateStatus();
    apxMsg() << title().append(':') << tr("Installed") << QFileInfo(libPath).fileName()
             << _latestTag;
    emit installed(libPath);
}

bool AppPluginsGithubRepo::writeInfo(const QString &path, const QJsonObject &info)
{
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text))
        return false;
    const auto data = QJsonDocument(info).toJson(QJsonDocument::Indented);
    return f.write(data) == data.size() && f.flush();
}

void AppPluginsGithubRepo::abort()
{
    _installAfterCheck = false;
    _candidates.clear();
    _gh.abort();
    setProgress(-1);
}

void AppPluginsGithubRepo::retire()
{
    abort();
    _info = {};
    _checked = false;
    _latestTag.clear();
    for (auto f : {f_library, f_update, f_remove})
        f->deleteFact();
    f_library = f_update = f_remove = nullptr;
    setValue(QVariant());
    setDescr(tr("Removed, restart the application to unload the plugin"));
}

void AppPluginsGithubRepo::fail(const QString &msg)
{
    setProgress(-1);
    apxMsgW() << title().append(':') << msg;
    emit failed(msg);
}
