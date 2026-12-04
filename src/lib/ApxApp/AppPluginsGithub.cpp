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
#include "AppPluginsGithub.h"

#include <App/App.h>
#include <App/AppDirs.h>
#include <App/AppLog.h>
#include <App/AppPlugin.h>
#include <App/AppPlugins.h>

AppPluginsGithub::AppPluginsGithub(Fact *parent)
    : Fact(parent,
           "github",
           tr("GitHub plugins"),
           tr("Third party plugins from GitHub repositories"),
           Group | ProgressTrack,
           "github")
{
    // install page: repository URL and the Install button
    f_install = new Fact(this,
                         "install",
                         tr("Install plugin"),
                         tr("Download a plugin released for version %1").arg(App::version()),
                         Group,
                         "download");

    f_url = new Fact(f_install,
                     "url",
                     tr("Repository"),
                     tr("GitHub repository or its package (https://github.com/<owner>/<repo>, "
                        "ghcr.io/<owner>/<repo>)"),
                     Text);

    f_user = new Fact(f_install,
                      "user",
                      tr("User"),
                      tr("GitHub user name, for a private package only"),
                      Text,
                      "account");
    f_token = new Fact(f_install,
                       "token",
                       tr("Token"),
                       tr("GitHub access token of a private package (scope read:packages)"),
                       Text,
                       "key");
    f_token->setOpt("secret", true); // not shown in the menu

    f_download = new Fact(f_install,
                          "download",
                          tr("Install"),
                          tr("Download the plugin library of the latest release for this version"),
                          Action | Apply | BackOnTrigger,
                          "download");
    connect(f_download, &Fact::triggered, this, &AppPluginsGithub::install);

    // updates, like the app updates
    f_auto = new Fact(this,
                      "auto",
                      tr("Auto"),
                      tr("Install plugin updates automatically, otherwise show the updates list"),
                      Bool | PersistentValue);
    f_auto->setDefaultValue(true);
    f_auto->setSection(tr("Updates"));

    f_check = new Fact(this,
                       "checkupdates",
                       tr("Check for updates"),
                       tr("Find the latest plugin releases for version %1").arg(App::version()),
                       Action | Apply,
                       "update");
    f_check->setSection(tr("Updates"));
    connect(f_check, &Fact::triggered, this, &AppPluginsGithub::checkForUpdates);

    f_updates = new Fact(this,
                         "updates",
                         tr("Updates"),
                         tr("Plugin releases for version %1").arg(App::version()),
                         Group,
                         "download-multiple");
    f_updates->setSection(tr("Updates"));

    loadRepos();
    updateStatus();

    // check on start: auto installs the updates, otherwise the updates list is shown
    if (!_repos.isEmpty()) {
        QTimer::singleShot(5000, this, [this]() {
            // skip silently when something is already going on
            if (!_checking.isEmpty() || _installing)
                return;
            for (auto r : _repos) {
                if (r->busy())
                    return;
            }
            checkForUpdates();
        });
    }
}

bool AppPluginsGithub::parseRepoUrl(const QString &url, QString &owner, QString &repo)
{
    static const QList<QRegularExpression> re{
        // the package: ghcr.io/<owner>/<repo>[:tag], and its pages on GitHub
        QRegularExpression(R"(^(?:https?://)?ghcr\.io/([\w.-]+)/([\w.-]+?)(?::[\w.-]+)?/?$)"),
        QRegularExpression(
            R"(^(?:https?://)?(?:www\.)?github\.com/(?:users|orgs)/([\w.-]+)/packages/container/(?:package/)?([\w.-]+?)(?:/.*)?$)"),
        QRegularExpression(
            R"(^(?:https?://)?(?:www\.)?github\.com/([\w.-]+)/[\w.-]+/pkgs/container/([\w.-]+?)(?:/.*)?$)"),
        // the repository
        QRegularExpression(
            R"(^(?:https?://)?(?:www\.)?github\.com/([\w.-]+)/([\w.-]+?)(?:\.git)?(?:/.*)?$)"),
        QRegularExpression(R"(^([\w.-]+)/([\w.-]+?)(?:\.git)?$)"),
    };
    const QString s = url.trimmed();
    QRegularExpressionMatch m;
    for (const auto &r : re) {
        m = r.match(s);
        if (m.hasMatch())
            break;
    }
    if (!m.hasMatch())
        return false;
    owner = m.captured(1);
    repo = m.captured(2);
    return !owner.isEmpty() && !repo.isEmpty() && !repo.startsWith('.') && !repo.startsWith('-');
}

QDir AppPluginsGithub::dir()
{
    return AppDirs::githubPlugins();
}

AppPluginsGithubRepo *AppPluginsGithub::repo(const QString &name) const
{
    for (auto r : _repos) {
        if (r->repo().compare(name, Qt::CaseInsensitive) == 0)
            return r;
    }
    return nullptr;
}

// installed repositories: github/<repo>/<repo>.json

void AppPluginsGithub::loadRepos()
{
    const QDir d = dir();
    if (!d.exists())
        return;
    for (const auto &name :
         d.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::IgnoreCase)) {
        if (name.startsWith('.') || name.startsWith('-'))
            continue;
        const auto info = AppPlugins::githubRepoInfo(d.absoluteFilePath(name));
        if (info.value("repo").toString() != name)
            continue;
        addRepo(info);
    }
}

AppPluginsGithubRepo *AppPluginsGithub::addRepo(const QJsonObject &info)
{
    auto r = new AppPluginsGithubRepo(this, info);
    r->setSection(tr("Installed"));
    connectRepo(r);
    return r;
}

void AppPluginsGithub::connectRepo(AppPluginsGithubRepo *r)
{
    _repos.append(r);
    connect(r, &AppPluginsGithubRepo::checked, this, &AppPluginsGithub::repoChecked);
    connect(r, &AppPluginsGithubRepo::installed, this, &AppPluginsGithub::repoInstalled);
    connect(r, &AppPluginsGithubRepo::failed, this, &AppPluginsGithub::repoFailed);
    connect(r->f_remove, &Fact::triggered, this, [this, r]() { removeRepo(r); });
}

void AppPluginsGithub::deleteRepo(AppPluginsGithubRepo *r)
{
    _repos.removeAll(r);
    _checking.remove(r);
    if (_installing == r) {
        _installing = nullptr;
        f_download->setEnabled(true);
    }
    r->deleteFact();
    updateStatus();
}

// The plugin of a removed repository is loaded until restart and may keep its settings
// under the repository entry: deleting the entry would delete the settings in use.
void AppPluginsGithub::retireRepo(AppPluginsGithubRepo *r)
{
    _repos.removeAll(r);
    _checking.remove(r);
    _retired.append(r);
    r->disconnect(this);
    r->retire();
    r->setSection(tr("Removed"));
    updateStatus();
}

void AppPluginsGithub::removeRepo(AppPluginsGithubRepo *r)
{
    // already removed by a repeated request
    if (!_repos.contains(r))
        return;

    // Plugins are loaded with UI events processed, so the removal may be requested while
    // a plugin of the repository is being initialized. The loader works with the plugin
    // entries and files: the removal is done when the loading has finished.
    if (App::appPlugins()->isLoading()) {
        QTimer::singleShot(100, r, [this, r]() { removeRepo(r); });
        return;
    }

    if (r->busy())
        r->abort();
    // an aborted check reports nothing, so it is not waited for anymore:
    // the repository may stay in the list when its folder can't be deleted
    _checking.remove(r);
    const QString path = r->dir().absolutePath();

    // the entry is kept when the folder can't be deleted, so the removal can be retried
    if (QDir(path).exists() && !QDir(path).removeRecursively()) {
        apxMsgW() << title().append(':') << tr("Can't remove").append(": ") << path;
        return;
    }

    auto plugins = App::appPlugins();
    bool restart = false;
    for (auto p : QList<AppPlugin *>(*plugins)) {
        if (!p->libFileName.startsWith(path + "/"))
            continue;
        if (p->isLoaded()) {
            restart = true;
            continue;
        }
        plugins->removePlugin(p);
    }
    apxMsg() << title().append(':') << tr("Removed") << r->repo();
    r->clearCredentials();
    if (restart) {
        apxMsgW() << title().append(':')
                  << tr("Restart the application to unload the removed plugin");
        retireRepo(r);
        return;
    }
    deleteRepo(r);
}

// install

void AppPluginsGithub::install()
{
    QString owner, name;
    if (f_url->text().trimmed().isEmpty()) {
        apxMsgW() << title().append(':')
                  << tr("Enter the address of the repository or of its package");
        return;
    }
    if (!parseRepoUrl(f_url->text(), owner, name)) {
        apxMsgW() << title().append(':')
                  << tr("The address is not understood (%1): https://github.com/<owner>/<repo> "
                        "or ghcr.io/<owner>/<package> is expected")
                         .arg(f_url->text());
        return;
    }
    if (repo(name) || QFileInfo::exists(dir().absoluteFilePath(name))) {
        apxMsgW() << title().append(':')
                  << tr("%1 is already installed, remove it to install again").arg(name);
        return;
    }
    // the entry of the removed repository is still used by its loaded plugin
    for (auto r : _retired) {
        if (r->repo().compare(name, Qt::CaseInsensitive) != 0)
            continue;
        apxMsgW() << title().append(':')
                  << tr("Restart the application to install the removed plugin again");
        return;
    }
    if (_installing) {
        apxMsgW() << title().append(':')
                  << tr("Another plugin is being installed, wait for it to finish");
        return;
    }
    auto r = new AppPluginsGithubRepo(this, owner, name);
    r->setSection(tr("Installing"));
    r->f_update->setVisible(false);
    r->f_remove->setVisible(false);
    connectRepo(r);
    // the account is saved with the repository when the package is installed
    r->setCredentials(f_user->text(), f_token->text());
    _installing = r;
    f_download->setEnabled(false);
    apxMsg() << title().append(':') << tr("Checking") << r->url();
    r->check();
}

void AppPluginsGithub::repoChecked()
{
    auto r = qobject_cast<AppPluginsGithubRepo *>(sender());
    if (!r)
        return;

    if (r == _installing) {
        // the release for this version is found: check the plugin name and download
        if (!r->hasUpdate()) {
            apxMsgW() << title().append(':')
                      << tr("Install failed: package %1 has no version for the application "
                            "version %2 on this platform")
                             .arg(r->package(), App::version());
            deleteRepo(r);
            return;
        }
        const QString pname = r->latestPlugin();
        if (App::appPlugins()->plugin(pname)) {
            apxMsgW() << title().append(':')
                      << tr("Install failed: the plugin %1 is already installed from another "
                            "source")
                             .arg(pname);
            deleteRepo(r);
            return;
        }
        r->install();
        return;
    }

    updateStatus();

    // checked on request by checkForUpdates
    if (!_checking.remove(r))
        return;

    // auto: install the release right away
    if (f_auto->value().toBool()) {
        if (r->hasUpdate()) {
            apxMsg() << title().append(':') << tr("Updating") << r->title() << r->latestTag();
            r->install();
        }
        return;
    }
    // show the updates list when all repositories are checked
    if (_checking.isEmpty() && f_updates->enabled())
        f_updates->trigger();
}

void AppPluginsGithub::repoInstalled(QString libPath)
{
    auto r = qobject_cast<AppPluginsGithubRepo *>(sender());
    if (!r)
        return;

    if (r == _installing) {
        _installing = nullptr;
        f_download->setEnabled(true);
        // the form is cleared, the account is kept with the installed repository
        f_url->setValue(QString());
        f_user->setValue(QString());
        f_token->setValue(QString());
        r->setSection(tr("Installed"));
        r->f_update->setVisible(true);
        r->f_remove->setVisible(true);
    }

    loadInstalled(libPath);
    updateStatus();
}

// The installed library is given to the plugins loader
void AppPluginsGithub::loadInstalled(const QString &libPath)
{
    auto plugins = App::appPlugins();
    const QString repoPath = QFileInfo(libPath).absolutePath();
    auto p = plugins->plugin(AppPlugins::pluginName(libPath));
    if (!p) {
        // not loaded yet: new, or disabled by the version mismatch
        plugins->loadGithubRepo(repoPath);
        return;
    }
    // the plugin of another origin: the installer doesn't take over such plugins
    if (!p->libFileName.startsWith(repoPath + "/")) {
        apxMsgW() << title().append(':') << tr("Plugin with the same name is loaded from")
                  << p->libFileName;
        return;
    }
    if (p->isLoaded()) {
        apxMsgW() << title().append(':')
                  << tr("Restart the application to reload the updated plugin");
        return;
    }
    if (p->libFileName != libPath) {
        // The release has another library file name (Foo.gcs -> Foo.so) and the old file
        // is deleted: the entry of the plugin, which is not loaded, is created again with
        // the new file. The enabled setting is kept, it is stored by the plugin name.
        if (!plugins->removePlugin(p)) {
            // plugins are being loaded: the entries can't be changed until it is finished
            QTimer::singleShot(100, this, [this, libPath]() {
                if (QFileInfo::exists(libPath))
                    loadInstalled(libPath);
            });
            return;
        }
        plugins->loadGithubRepo(repoPath);
        return;
    }
    if (p->f_enabled->value().toBool()) {
        // the installed library failed to load on start: retry with the replacement
        p->f_enabled->setTitle(p->name);
        p->load();
        plugins->updateStatus();
    }
    // switched off by the user: loaded on the next start when enabled
}

void AppPluginsGithub::repoFailed()
{
    auto r = qobject_cast<AppPluginsGithubRepo *>(sender());
    if (!r)
        return;
    if (r == _installing) {
        // remove the partial contents created by this new installation
        QDir target(r->dir());
        if (target.exists())
            target.removeRecursively();
        deleteRepo(r);
        return;
    }
    // the failed release check (a failed download is not counted)
    if (!_checking.remove(r))
        return;
    updateStatus();
    // a failed last check must not suppress the updates found by the other repositories
    if (!f_auto->value().toBool() && _checking.isEmpty() && f_updates->enabled())
        f_updates->trigger();
}

// updates

void AppPluginsGithub::checkForUpdates()
{
    if (!_checking.isEmpty()) {
        apxMsgW() << title().append(':') << tr("The check for updates is already going on");
        return;
    }
    QList<AppPluginsGithubRepo *> list;
    int installed = 0;
    for (auto r : _repos) {
        if (!r->isInstalled())
            continue;
        installed++;
        if (!r->busy())
            list.append(r);
    }
    if (installed == 0) {
        apxMsg() << title().append(':') << tr("No plugins installed");
        return;
    }
    if (list.isEmpty()) {
        apxMsgW() << title().append(':')
                  << tr("All plugins are being checked or downloaded, wait for them to finish");
        return;
    }
    apxMsg() << title().append(':') << tr("Checking for updates") << App::version();
    for (auto r : list)
        _checking.insert(r);
    for (auto r : list)
        r->check();
}

// the updates list: a plugin per entry, enabled when a release for this version can be installed
void AppPluginsGithub::updateStatus()
{
    f_updates->deleteChildren();

    int checked = 0, updates = 0;
    for (auto r : _repos) {
        if (!r->isInstalled() || !r->isChecked())
            continue;
        checked++;
        // up to date
        if (!r->hasUpdate() && r->isCompatible())
            continue;
        // plain item: click installs the release
        Fact *f = new Fact(f_updates,
                           r->name(),
                           r->title(),
                           r->status(),
                           NoFlags,
                           r->hasUpdate() ? "download" : "alert-circle-outline");
        if (r->hasUpdate()) {
            updates++;
            f->setValue(r->latestTag());
            connect(f, &Fact::triggered, r, &AppPluginsGithubRepo::install);
        } else {
            f->setEnabled(false);
        }
    }

    f_updates->setEnabled(f_updates->size() > 0);
    if (checked == 0)
        f_updates->setTitle(tr("Updates"));
    else if (updates > 0)
        f_updates->setTitle(tr("Updates available: %1").arg(updates));
    else
        f_updates->setTitle(tr("No updates available"));
    f_updates->setValue(f_updates->size() > 0 ? QString::number(f_updates->size()) : QString());
}
