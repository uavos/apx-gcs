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
#include <GithubPackages.h>
#include <QtCore>

/*
 * A third party plugin repository installed from GitHub (or being installed):
 * AppDirs::githubPlugins()/<repo>/<Name>.so with the release info in <repo>/<repo>.json.
 * The plugin is released as the public package ghcr.io/<owner>/<repo> (GitHub Packages), so the
 * repository itself may be private. The file <Name>-<os>-<arch>.zip of the package version is
 * unpacked into the repository folder.
 * Package versions are tagged with the application version plus the plugin build number
 * ([v]11.2.32.1), check() finds the latest one built for the current application version.
 */
class AppPluginsGithubRepo : public Fact
{
    Q_OBJECT
public:
    // installed repository, info from <repo>/<repo>.json
    explicit AppPluginsGithubRepo(Fact *parent, const QJsonObject &info);
    // new repository to install
    AppPluginsGithubRepo(Fact *parent, const QString &owner, const QString &repo);

    auto owner() const { return _owner; }
    auto repo() const { return _repo; }
    auto info() const { return _info; }
    QString url() const;
    // ghcr.io/<owner>/<repo>
    QString package() const { return _gh.packageRef(); }
    QDir dir() const;

    bool isInstalled() const { return !_info.isEmpty(); }
    QString installedTag() const { return _info.value("tag").toString(); }
    QVersionNumber installedVersion() const;
    // the installed release matches the application version
    bool isCompatible() const;

    // check() results
    bool isChecked() const { return _checked; }
    // the latest release for the application version
    auto latestTag() const { return _latestTag; }
    // the plugin name from the asset name (Emip-linux-x86_64.zip -> Emip)
    auto latestPlugin() const { return _latestPlugin; }
    // the latest release is newer than the installed one, or the installed one is not compatible
    bool hasUpdate() const;
    // short text: Up to date, Update available: v.., Not compatible.., Not available..
    QString status() const;

    // release asset suffixes for this platform, most specific first: linux-x86_64, macos-universal
    static QStringList platformTags();
    // the file for this platform among the package version files (manifest layers):
    // <Name>-<tag>.zip with the library inside (or a bare <Name>-<tag>.so|dylib), returns its digest
    static QString pickAsset(const QJsonArray &layers, QString &assetName, QString &pluginName);

    Fact *f_library{};
    Fact *f_update{};
    Fact *f_remove{};

public slots:
    // find the latest release for the application version
    void check();
    // download the latest release library (checks first when needed)
    void install();
    void abort();

public:
    // The repository is removed, but its plugin stays loaded until the application restarts.
    // A loaded plugin may keep its settings under this entry (it finds the entry by its path),
    // so the entry is left in place, without the release info and the management actions.
    void retire();

signals:
    void checked();
    // the library file is replaced, libPath is AppDirs::githubPlugins()/<repo>/<Name>.so
    void installed(QString libPath);
    void failed(QString msg);

private:
    QString _owner;
    QString _repo;
    QJsonObject _info;

    GithubPackages _gh;

    bool _checked{};
    bool _installAfterCheck{};

    QStringList _candidates; // check: tags for the application version to look into, the latest first

    QVersionNumber _latestVersion;
    QString _latestTag;
    QString _latestAsset;
    QString _latestPlugin;
    QString _latestDigest;

    void init();
    void updateStatus();
    QString infoPath() const;
    static bool writeInfo(const QString &path, const QJsonObject &info);
    void fail(const QString &msg);

    void checkNext();
    void checkFinished(const QString &tag,
                       const QString &asset,
                       const QString &plugin,
                       const QString &digest);

private slots:
    void tagsInfo(QStringList tags);
    void manifestInfo(QString tag, QJsonObject manifest);
    void downloadFinished(QString digest, QFile *data);
};
