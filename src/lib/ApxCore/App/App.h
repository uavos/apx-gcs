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

#include <QApplication>
#include <QFont>
#include <QQuickWindow>
#include <QtCore>

#include "AppBase.h"
#include "AppEngine.h"
#include "AppInstances.h"
#include "AppLog.h"
#include "AppNotify.h"
#include "AppNotifyListModel.h"
#include "AppPlugins.h"
#include "AppPrefs.h"
#include "AppRoot.h"
#include "AppSettings.h"

class App : public AppBase
{
    Q_OBJECT
    Q_PROPERTY(AppEngine *engine READ engine CONSTANT)
    Q_PROPERTY(QQuickWindow *window READ window NOTIFY windowChanged)
    Q_PROPERTY(double scale READ scale NOTIFY scaleChanged)

    Q_PROPERTY(AppLog *appLog READ appLog CONSTANT)
    Q_PROPERTY(AppNotify *appNotify READ appNotify CONSTANT)
    Q_PROPERTY(AppNotifyListModel *notifyModel READ notifyModel CONSTANT)

    Q_PROPERTY(AppPrefs *prefs READ prefs CONSTANT)

    Q_PROPERTY(QString lang READ lang CONSTANT)
    Q_PROPERTY(bool loaded READ loaded() NOTIFY loadingFinished)

public:
    explicit App(int &argc, char **argv, const QString &name, const QUrl &url);
    ~App();
    static App *instance() { return _instance; }
    static AppPlugins *appPlugins() { return _instance->plugins; }

    Q_INVOKABLE static void sound(const QString &v) { _instance->playSoundEffect(v); }

    //js
    static void jsync(Fact *fact);
    Q_INVOKABLE static QJSValue jsexec(const QString &s);
    Q_INVOKABLE static QObject *loadQml(const QString &qmlFile, const QVariantMap &opts);
    // read a text file (path, file:// or qrc: url), empty string when missing
    Q_INVOKABLE static QString loadText(const QString &fileName);
    // append a line to a text file (path or file:// url), creates the directories
    Q_INVOKABLE static bool appendText(const QString &fileName, const QString &line);
    // parse JSON file (path or file:// url) into JS object; invalid value when the file is missing, empty object on parse error
    Q_INVOKABLE static QVariant loadJson(const QString &fileName);
    // write JSON text to file (path or file:// url), creates directories
    Q_INVOKABLE static bool saveJson(const QString &fileName, const QString &json);

    template<class T>
    static T propertyValue(const QString &path)
    {
        if (!_instance->engine())
            return T();
        return _instance->engine()->jsGetProperty(path).toVariant().value<T>();
    }
    static void setGlobalProperty(const QString &path, const QVariant &value);
    static void setGlobalProperty(const QString &path, const QJSValue &value);
    static void setGlobalProperty(const QString &path, QObject *object);

    static void setContextProperty(const QString name, const QVariant &value);
    static void setContextProperty(const QString name, QObject *object);

    Q_INVOKABLE static QFont getMonospaceFont();
    Q_INVOKABLE static bool isFixedPitch(const QFont &font);
    Q_INVOKABLE static QString materialIconChar(const QString &name);

    // the part of the screen of the window its contents may take: without the panels
    // of the system and the frame of the window
    Q_INVOKABLE static QRect windowWorkArea(QQuickWindow *window);

    QStringList languages() const { return m_languages; }

    static AppPlugin *plugin(QString name);

    static bool loaded() { return _instance->_loaded; }

    // Files given on the command line were passed to the instance which
    // is already running: this instance is not initialized and must exit.
    bool filesForwarded() const { return _filesForwarded; }

public:
    AppEngine *engine() const;

    QQuickWindow *window() const;
    double scale() const;
    void setScale(double v);

    AppLog *appLog() const;
    AppNotify *appNotify() const;
    AppNotifyListModel *notifyModel() const;

    AppPrefs *prefs() const;

    QString lang() const;

public slots:
    void openFiles(const QStringList &fileNames);

protected:
    bool event(QEvent *e) override;

    AppRoot *f_apx;

    virtual void loadFonts();
    virtual void loadServices();

    AppEngine *m_engine{};
    QQuickWindow *m_window;
    double m_scale;
    AppNotify *m_appNotify{};
    AppNotifyListModel *m_notifyModel{};
    AppLog *m_appLog{};
    AppPrefs *m_prefs;
    QString m_lang;

private:
    static App *_instance;

    QStringList oPlugins;
    QString oQml;

    QStringList m_languages;

    AppPlugins *plugins;
    AppInstances *appInstances;

    bool _loaded{};

    // files requested to open by the system or by another instance,
    // kept until the application is loaded
    QStringList _openFiles;
    bool _filesForwarded{};
    void openPendingFiles();

    void loadTranslations();
    void loadTranslator(const QString &fileName);

private slots:
    void appStateChanged(Qt::ApplicationState state);

    void mainWindowClosed(QCloseEvent *event);
    void appAboutToQuit();

    void updateSurfaceFormat();

    void updateAppFont();

public slots:
    void registerUiComponent(QObject *item, QString name);

    //load
    virtual void loadApp();

    void hide();

signals:
    void loadingFinished();

    // a file to open (import), emitted when the application is loaded
    void fileOpenRequest(QString fileName);
    void uiComponentLoaded(QString name, QJSValue object);

    void visibilityChanged(QWindow::Visibility visibility);
    void playSoundEffect(const QString &v);

    void about();

    void appQuit();

    void windowChanged();
    void scaleChanged();
};
