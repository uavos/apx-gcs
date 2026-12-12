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
#include <App/AppSecrets.h>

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

// A plugin library is a file, or a bundle directory on macOS (findLibPlugins lists both):
// a directory is removed with its content, a file or a link with QFile.
static bool removeLibPlugin(const QString &path)
{
    const QFileInfo fi(path);
    if (fi.isDir() && !fi.isSymLink())
        return QDir(path).removeRecursively();
    return QFile::remove(path);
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

    // account of a private package, kept in the keychain of the system: shown when read
    f_user = new Fact(this,
                      "user",
                      tr("User"),
                      tr("GitHub user name, for a private package"),
                      Text,
                      "account");
    f_token = new Fact(this,
                       "token",
                       tr("Token"),
                       tr("GitHub access token of the package (scope read:packages)"),
                       Text,
                       "key");
    // the field shows the mask of the kept token: a new token is hidden while it is typed
    f_token->setOpt("secret", "edit");
    for (auto f : {f_user, f_token}) {
        f->setSection(tr("Account"));
        f->setVisible(isInstalled());
        // not edited before the kept account is known
        f->setEnabled(false);
        connect(f, &Fact::valueChanged, this, &AppPluginsGithubRepo::accountEdited);
    }

    auto secrets = AppSecrets::instance();
    connect(secrets, &AppSecrets::changed, this, [this](QString name) {
        if (name != secretName())
            return;
        showAccount();
        updateCredentials();
    });
    connect(secrets, &AppSecrets::loaded, this, [this](QString name) {
        if (name != secretName())
            return;
        showAccount();
        updateCredentials();
        // the check or the install which was waiting for the account
        if (!_resume)
            return;
        const auto resume = _resume;
        _resume = nullptr;
        setProgress(-1);
        (this->*resume)();
    });
    const auto where = [this]() {
        if (!f_token)
            return;
        f_token->setDescr(tr("GitHub access token of the package (scope read:packages), kept in")
                              .append(": ")
                          + AppSecrets::instance()->storage());
    };
    connect(secrets, &AppSecrets::storageChanged, this, where);
    where();

    // the account of the installed package is read for the update check on start,
    // the keychain is not asked when the package has none
    if (hasAccount())
        secrets->load(secretName());
    showAccount();
    updateCredentials();

    // GithubPackages
    connect(&_gh, &GithubPackages::tagsInfo, this, &AppPluginsGithubRepo::tagsInfo);
    connect(&_gh, &GithubPackages::manifestInfo, this, &AppPluginsGithubRepo::manifestInfo);
    connect(&_gh, &GithubPackages::downloadFinished, this, &AppPluginsGithubRepo::downloadFinished);
    connect(&_gh, &GithubPackages::downloadProgress, this, [this](qint64 rcv, qint64 total) {
        if (total > 0)
            setProgress(static_cast<int>(rcv * 100 / total));
    });
    connect(&_gh, &GithubPackages::finished, this, [this]() { setProgress(-1); });
    connect(&_gh, &GithubPackages::error, this, &AppPluginsGithubRepo::packageFailed);
    connect(&_gh, &GithubPackages::warning, this, [this](QString msg) {
        apxConsoleW() << title().append(':') << msg;
    });

    updateStatus();
}

QString AppPluginsGithubRepo::secretName() const
{
    return QString("plugins/github/%1").arg(_repo.toLower());
}

// the account is one secret: "<user>:<token>", a token alone when there is no colon
static void splitAccount(const QString &secret, QString &user, QString &token)
{
    const auto i = secret.indexOf(':');
    user = i < 0 ? QString() : secret.left(i).trimmed();
    token = secret.mid(i + 1).trimmed();
}
static QString joinAccount(const QString &user, const QString &token)
{
    // no account without a token: a public package is read anonymously
    if (token.isEmpty())
        return {};
    return user + ":" + token;
}

// the token itself is never shown
void AppPluginsGithubRepo::showAccount()
{
    if (!f_user || !f_token)
        return;
    auto secrets = AppSecrets::instance();
    QString user, token;
    splitAccount(secrets->value(secretName()), user, token);
    // no account is kept without a token: the user entered before the token is not lost
    if (token.isEmpty())
        user = _pendingUser;
    else
        _pendingUser.clear();
    _accountUpdating = true;
    f_user->setValue(user);
    f_token->setValue(AppSecrets::mask(token));
    _accountUpdating = false;
    // nothing to wait for when no account is kept
    const bool known = isInstalled() && (!hasAccount() || secrets->isLoaded(secretName()));
    f_user->setEnabled(known);
    f_token->setEnabled(known);
}

void AppPluginsGithubRepo::accountEdited()
{
    if (_accountUpdating || !isInstalled())
        return;
    auto secrets = AppSecrets::instance();
    // the kept account is not read yet: nothing to change in it
    if (hasAccount() && !secrets->isLoaded(secretName())) {
        showAccount();
        return;
    }
    QString user, token;
    splitAccount(secrets->value(secretName()), user, token);
    user = f_user->text().trimmed();
    user.remove(':');
    // the mask is not a token: left as it is, or edited by mistake
    const QString text = f_token->text().trimmed();
    if (!AppSecrets::masked(text))
        token = text;
    _pendingUser = token.isEmpty() ? user : QString();
    if (!token.isEmpty()) {
        // marked before it is kept: a mark without an account is read as no account
        setHasAccount(true);
        secrets->setValue(secretName(), joinAccount(user, token));
    } else if (hasAccount()) {
        secrets->setValue(secretName(), {});
        setHasAccount(false);
    }
    // no token and no account kept: the keychain is not touched
    showAccount();
    updateCredentials();
}

void AppPluginsGithubRepo::setHasAccount(bool v)
{
    if (v == hasAccount() || !isInstalled())
        return;
    if (v)
        _info["account"] = true;
    else
        _info.remove("account");
    const QString path = infoPath();
    const QString part = path + ".part";
    QFile::remove(part);
    if (writeInfo(part, _info) && (QFile::remove(path) || !QFile::exists(path))
        && QFile::rename(part, path))
        return;
    QFile::remove(part);
    apxMsgW() << title().append(':') << tr("can't write the file %1").arg(path);
    if (v)
        apxMsgW() << title().append(':')
                  << tr("The account is to be entered again after restart");
}

void AppPluginsGithubRepo::updateCredentials()
{
    // a repository being installed uses the account entered for it, see setCredentials
    if (!isInstalled())
        return;
    QString user, token;
    splitAccount(AppSecrets::instance()->value(secretName()), user, token);
    _gh.setCredentials(user, token);
}

// The account is read from the keychain in the background: a check started before the answer
// would go without the token and fail for a private package.
bool AppPluginsGithubRepo::tokenPending(void (AppPluginsGithubRepo::*resume)())
{
    // no account kept: nothing to wait for, the keychain is not asked
    if (!hasAccount())
        return false;
    auto secrets = AppSecrets::instance();
    if (secrets->isLoaded(secretName()))
        return false;
    _resume = resume;
    setProgress(0);
    secrets->load(secretName());
    return true;
}

void AppPluginsGithubRepo::setCredentials(const QString &user, const QString &token)
{
    _newUser = user.trimmed();
    _newUser.remove(':');
    _newToken = token.trimmed();
    _gh.setCredentials(_newUser, _newToken);
}

void AppPluginsGithubRepo::clearCredentials()
{
    _newUser.clear();
    _newToken.clear();
    _pendingUser.clear();
    _resume = nullptr;
    // the folder with the release info may be gone already: the mark is dropped here only
    if (hasAccount()) {
        AppSecrets::instance()->setValue(secretName(), {});
        _info.remove("account");
    }
    showAccount();
    _gh.setCredentials({}, {});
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
    // the failure of the last check or download is what the entry tells first
    if (!_lastError.isEmpty())
        setDescr(_lastError);
    else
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
    if (tokenPending(&AppPluginsGithubRepo::check))
        return;
    _stage = Checking;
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
    _stage = Idle;
    _lastError.clear();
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
        apxMsgW() << title().append(':')
                  << tr("The plugin is being checked or downloaded, wait for it to finish");
        return;
    }
    if (tokenPending(&AppPluginsGithubRepo::install))
        return;
    if (!_checked) {
        _installAfterCheck = true;
        check();
        return;
    }
    if (!hasUpdate()) {
        apxMsg() << title().append(':') << status();
        return;
    }
    _stage = Downloading;
    if (!dir().mkpath(".")) {
        fail(tr("can't create the folder %1").arg(dir().absolutePath()));
        return;
    }
    setProgress(0);
    apxMsg() << title().append(':') << tr("Downloading") << _latestAsset << _latestTag;
    _gh.requestDownload(_latestDigest);
}

void AppPluginsGithubRepo::downloadFinished(QString digest, QFile *data)
{
    if (digest != _latestDigest) {
        fail(tr("an unexpected file is received (%1)").arg(digest));
        return;
    }
    const QDir d = dir();
    const QString ext = QFileInfo(_latestAsset).suffix().toLower();
    const QString infoName = _repo + ".json";

    // the release info is written together with the library: the loader reads it to check the version
    // the mark of the kept account: the one entered for a new install, kept as it is by an update
    const bool account = isInstalled() ? hasAccount() : !_newToken.isEmpty();
    auto makeInfo = [this, account](const QString &libName) {
        QJsonObject info;
        if (account)
            info["account"] = true;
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
            fail(tr("can't create a folder in %1").arg(d.absolutePath()));
            return;
        }
        if (!archiveIsSafe(data->fileName())) {
            fail(tr("the archive %1 is refused: it is damaged, or has links or paths leading "
                    "outside the plugin folder")
                     .arg(_latestAsset));
            return;
        }
        const QDir sd(staging.path());
        if (JlCompress::extractDir(data->fileName(), sd.absolutePath()).isEmpty()) {
            fail(tr("can't unpack the archive %1").arg(_latestAsset));
            return;
        }
        const auto libs = AppPlugins::findLibPlugins(sd);
        if (libs.isEmpty()) {
            fail(tr("no plugin library in the archive %1").arg(_latestAsset));
            return;
        }
        // the archive must not take over plugins living outside this repository
        for (const auto &lib : libs) {
            const QString pname = AppPlugins::pluginName(lib);
            const auto p = App::appPlugins()->plugin(pname);
            if (p && !p->libFileName.startsWith(d.absolutePath() + "/")) {
                fail(tr("the plugin %1 is already installed from another source (%2)")
                         .arg(pname, p->libFileName));
                return;
            }
        }
        info = makeInfo(QFileInfo(libs.first()).fileName());
        if (!writeInfo(sd.absoluteFilePath(infoName), info)) {
            fail(tr("can't write the file %1").arg(infoPath()));
            return;
        }
        // commit: the old libraries are replaced with the archive content and the new info;
        // a library left behind would be loaded instead of the new one of the same plugin
        for (const auto &f : AppPlugins::findLibPlugins(d)) {
            if (!removeLibPlugin(f)) {
                fail(tr("can't remove the previous library %1").arg(f));
                return;
            }
        }
        for (const auto &fi : sd.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot)) {
            const QString dest = d.absoluteFilePath(fi.fileName());
            if (fi.isDir())
                QDir(dest).removeRecursively();
            else
                QFile::remove(dest);
            if (!QFile::rename(fi.absoluteFilePath(), dest)) {
                fail(tr("can't write the file %1").arg(dest));
                return;
            }
        }
        libPath = d.absoluteFilePath(QFileInfo(libs.first()).fileName());
    } else {
        // bare library: <Name>.so.part and <repo>.json.part are renamed when both are written
        const auto p = App::appPlugins()->plugin(_latestPlugin);
        if (p && !p->libFileName.startsWith(d.absolutePath() + "/")) {
            fail(tr("the plugin %1 is already installed from another source (%2)")
                     .arg(_latestPlugin, p->libFileName));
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
            fail(tr("can't write to the folder %1").arg(d.absolutePath()));
            return;
        }
        // the previous repository libraries are replaced, not accumulated (as the zip path does):
        // a library left behind would be loaded instead of the new one of the same plugin
        for (const auto &f : AppPlugins::findLibPlugins(d)) {
            if (removeLibPlugin(f))
                continue;
            QFile::remove(partPath);
            QFile::remove(infoPartPath);
            fail(tr("can't remove the previous library %1").arg(f));
            return;
        }
        QFile::remove(infoPath());
        if (!QFile::rename(partPath, libPath) || !QFile::rename(infoPartPath, infoPath())) {
            QFile::remove(partPath);
            QFile::remove(infoPartPath);
            fail(tr("can't write to the folder %1").arg(d.absolutePath()));
            return;
        }
    }

    const bool newInstall = _info.isEmpty();
    _info = info;

    // the account which has read the package is kept for its updates, in the keychain only;
    // none for a public package: the keychain is not touched then
    if (newInstall) {
        if (hasAccount())
            AppSecrets::instance()->setValue(secretName(), joinAccount(_newUser, _newToken));
        _newUser.clear();
        _newToken.clear();
        f_user->setVisible(true);
        f_token->setVisible(true);
        showAccount();
        updateCredentials();
    }

    _stage = Idle;
    _lastError.clear();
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
    _resume = nullptr;
    _stage = Idle;
    _gh.abort();
    setProgress(-1);
}

void AppPluginsGithubRepo::retire()
{
    abort();
    _info = {};
    _checked = false;
    _latestTag.clear();
    clearCredentials();
    for (auto f : {f_library, f_update, f_remove, f_user, f_token})
        f->deleteFact();
    f_library = f_update = f_remove = f_user = f_token = nullptr;
    setValue(QVariant());
    setDescr(tr("Removed, restart the application to unload the plugin"));
}

// what has failed: the install of a new repository, or the check or the update of an installed one
QString AppPluginsGithubRepo::operation() const
{
    if (!isInstalled())
        return tr("Install failed");
    return _stage == Downloading ? tr("Update failed") : tr("Check for updates failed");
}

// The request to the package has failed: the reason comes from GithubPackages,
// what to do about it depends on where the account of the repository is entered.
void AppPluginsGithubRepo::packageFailed(const QString &msg)
{
    _installAfterCheck = false;
    _candidates.clear();

    const bool installed = isInstalled();
    QString hint;
    switch (_gh.failure()) {
    case GithubPackages::NoTokenFailure:
        hint = installed
                   ? tr("For a private package enter User and Token in the entry of the plugin "
                        "(section Account)")
                   : tr("For a private package enter User and Token on the Install plugin page");
        if (!AppSecrets::instance()->available())
            hint.append(". ").append(tr("The system keychain is not available, so the token is "
                                        "not kept and is to be entered after every start"));
        break;
    case GithubPackages::TokenRejectedFailure:
    case GithubPackages::NoAccessFailure:
        hint = installed ? tr("Check User and Token in the entry of the plugin (section Account), "
                              "or ask the owner of the package for a new token")
                         : tr("Check the address of the package, User and Token on the Install "
                              "plugin page");
        break;
    case GithubPackages::NetworkFailure:
        hint = tr("Check the internet connection");
        break;
    default:
        break;
    }
    fail(msg, hint);
}

void AppPluginsGithubRepo::fail(const QString &msg, const QString &hint)
{
    const QString text = operation() + ": " + msg;
    _stage = Idle;
    _lastError = text;
    setProgress(-1);
    updateStatus();
    apxMsgW() << title().append(':') << (hint.isEmpty() ? text : text + ". " + hint);
    emit failed(text);
}
