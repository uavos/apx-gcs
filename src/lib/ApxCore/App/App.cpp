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
#include "App.h"
#include "AppDirs.h"
#include "AppNotifyListModel.h"
#include "AppQuickView.h"

#include <ApxMisc/MaterialIcon.h>
#include <ApxMisc/SvgImageProvider.h>

#include <QApplication>
#include <QFileOpenEvent>
#include <QFontDatabase>
#include <QFontInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QQuickStyle>
#include <QQuickView>
#include <QScreen>
#include <QStyleFactory>
#include <QtQuick>

App *App::_instance = nullptr;
App::App(int &argc, char **argv, const QString &name, const QUrl &url)
    : AppBase(argc, argv, name)
    , m_window(nullptr)
    , m_scale(1.0)
{
    _instance = this;

    //    QStringList ldp;
    //    ldp << qgetenv("LD_LIBRARY_PATH");
    //    ldp << AppDirs::libs().absolutePath();
    //    ldp.removeAll("");
    //    ldp.removeDuplicates();
    //    qputenv("LD_LIBRARY_PATH", ldp.join(':').toUtf8());
    //qDebug() << qgetenv("LD_LIBRARY_PATH");

    m_prefs = new AppPrefs(this);
    m_lang = m_prefs->loadValue("lang", "apx.settings.interface").toString();

    //---------------------------------------
    // command line options
    QCommandLineParser parser;
    parser.setApplicationDescription(
        "Ground Control Software by UAVOS (C) Aliaksei Stratsilatau <sa@uavos.com>");
    parser.addHelpOption();
    parser.addVersionOption();

    QCommandLineOption dummyOption("t");
    parser.addOption(dummyOption);

    QCommandLineOption pluginsOption(
        QStringList() << "p"
                      << "plugins",
        QCoreApplication::translate("main", "Load only listed plugins <plugin1,plugin2,...>."),
        QCoreApplication::translate("main", "plugins"));
    parser.addOption(pluginsOption);

    QCommandLineOption qmlMainFile(QStringList() << "c"
                                                 << "qml",
                                   QCoreApplication::translate("main", "Load main qml from <file>."),
                                   QCoreApplication::translate("main", "file"));
    parser.addOption(qmlMainFile);

    parser.addPositionalArgument("files",
                                 QCoreApplication::translate("main", "Files to open."),
                                 "[files...]");

    parser.process(*qApp);
    oPlugins = parser.value(pluginsOption).split(',', Qt::SkipEmptyParts);
    oQml = parser.value(qmlMainFile);

    QStringList files;
    for (const auto &s : parser.positionalArguments()) {
        // file managers may give urls
        const QUrl url(s);
        files.append(QFileInfo(url.isLocalFile() ? url.toLocalFile() : s).absoluteFilePath());
    }
    //---------------------------------------

    appInstances = new AppInstances(this);

    // Files are opened by the instance which is already running.
    // They are passed before the logging is set up: the log file is shared
    // by the instances and is truncated by every instance which opens it.
    // The list is sent as a JSON array: a file name may have any characters.
    if (!files.isEmpty() && appInstances->isClient()) {
        const QJsonDocument json(QJsonArray::fromStringList(files));
        if (appInstances->sendMessage(QString::fromUtf8(json.toJson(QJsonDocument::Compact)),
                                      2000,
                                      false)) {
            _filesForwarded = true;
            return;
        }
    }
    connect(appInstances, &AppInstances::messageReceived, this, [this](QString message) {
        QStringList fileNames;
        const QJsonArray list = QJsonDocument::fromJson(message.toUtf8()).array();
        for (const QJsonValue &v : list) {
            if (!v.toString().isEmpty())
                fileNames.append(v.toString());
        }
        openFiles(fileNames);
    });
    openFiles(files);

    //setup logging
    m_appLog = new AppLog(this);
    m_appNotify = new AppNotify(this);
    m_notifyModel = new AppNotifyListModel(m_appNotify);

    connect(m_appNotify, &AppNotify::notification, this, [](QString msg) {
        if (!msg.isEmpty())
            sound(msg);
    });

    //load
    loadTranslations();

    qRegisterMetaType<QScreen *>("QScreen");

    qmlRegisterUncreatableType<App>("APX.Facts", 1, 0, "App", "Reference only");
    qmlRegisterUncreatableType<AppNotify>("APX.Facts", 1, 0, "AppNotify", "Reference only");

    //styles
    QQuickStyle::setStyle("Material");
    QFile styleSheet(":styles/style-dark.css");
    if (styleSheet.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qApp->setStyleSheet(styleSheet.readAll());
    }
#ifdef Q_OS_MACOS
    QStyle *style = QStyleFactory::create("Fusion");
#else
    QStyle *style = QStyleFactory::create("Breeze");
#endif
    if (style)
        qApp->setStyle(style);

    connect(this, &QCoreApplication::aboutToQuit, this, &App::appAboutToQuit);
    connect(this, &QGuiApplication::applicationStateChanged, this, &App::appStateChanged);

    //js engine
    m_engine = new AppEngine();

    if (!oQml.isEmpty()) {
        m_engine->globalObject().setProperty("qmlMainFile", oQml);
    } else {
        //check for overrided layout file
        QString fname = AppDirs::userPlugins().absoluteFilePath(
            QString("main/%1.qml").arg(QCoreApplication::applicationName().remove(' ')));
        QFileInfo fi(fname);
        if (fi.exists()) {
            apxMsg() << tr("Using customized layout").append(':') << fi.fileName();
            QUrl url(fname);
            if (url.scheme().isEmpty())
                url.setScheme("file");
            m_engine->globalObject().setProperty("qmlMainFile", url.toString());
        }
    }
    setGlobalProperty("ui", m_engine->newObject());
    jsexec(QString("ui.__defineGetter__('%1', function(){ return application.%1; });").arg("scale"));

    f_apx = new AppRoot();

    m_engine->jsSyncObject(this);

    // main window

    QString title = QString("%1 (%2)").arg(App::applicationName()).arg(App::applicationVersion());
    if (!installed())
        title.append(QString(" - %1").arg(tr("not installed").toUpper()));
    AppQuickView *view = new AppQuickView("main", title);

    view->setFlag(Qt::WindowSystemMenuHint);
    view->setFlag(Qt::WindowMinimizeButtonHint);
    view->setFlag(Qt::WindowFullscreenButtonHint);

    view->setMinimumSize(view->screen()->geometry().size() / 4);

    connect(view, &AppQuickView::closed, this, &App::mainWindowClosed);

    if (m_window != view) {
        connect(view, &QQuickWindow::visibilityChanged, this, &App::visibilityChanged);
        m_window = view;
        emit windowChanged();
    }
    registerUiComponent(view, "window");

    loadFonts();

    view->setSource(url);
}
App::~App()
{
    qDebug() << QDateTime::currentDateTimeUtc().toString();
}

void App::hide()
{
    if (m_window)
        m_window->hide();
}

void App::mainWindowClosed(QCloseEvent *event)
{
    event->ignore();
    emit appQuit();
    QTimer::singleShot(0, this, &App::quit);
}
void App::appAboutToQuit()
{
    apxMsg() << tr("Quit").append("...");
    m_engine->collectGarbage();
    emit appQuit();
}

void App::loadApp()
{
    apxConsole() << QObject::tr("Loading application").append("...");

    //plugins
    plugins = new AppPlugins(f_apx->f_pluginsSettings, this);
    connect(plugins, &AppPlugins::loadedTool, f_apx, &AppRoot::addToolPlugin);
    connect(plugins, &AppPlugins::loadedWindow, f_apx, &AppRoot::addWindowPlugin);
    connect(plugins, &AppPlugins::loadedControl, f_apx, &AppRoot::addControlPlugin);
    connect(this, &QCoreApplication::aboutToQuit, plugins, &AppPlugins::unload);

    jsync(f_apx);

    loadServices();
    updateSurfaceFormat();

    plugins->load(oPlugins);

    jsync(f_apx);

    apxConsole() << QObject::tr("Loading finished");

    _loaded = true;
    emit loadingFinished();

    openPendingFiles();
}

bool App::event(QEvent *e)
{
    // macOS: a file is opened in Finder or dropped on the application icon
    if (e->type() == QEvent::FileOpen) {
        const QString fileName = static_cast<QFileOpenEvent *>(e)->file();
        if (!fileName.isEmpty())
            openFiles({fileName});
        return true;
    }
    return AppBase::event(e);
}

void App::openFiles(const QStringList &fileNames)
{
    if (fileNames.isEmpty())
        return;
    _openFiles.append(fileNames);
    if (_loaded)
        QTimer::singleShot(0, this, &App::openPendingFiles);
}

void App::openPendingFiles()
{
    if (_openFiles.isEmpty())
        return;
    const QStringList files = _openFiles;
    _openFiles.clear();

    if (m_window) {
        if (m_window->visibility() == QWindow::Minimized)
            m_window->showNormal();
        m_window->raise();
        m_window->requestActivate();
    }
    for (const auto &fileName : files)
        emit fileOpenRequest(fileName);
}

void App::loadServices()
{
    apxConsole() << QObject::tr("Loading services").append("...");

    SvgImageProvider *svgProvider = new SvgImageProvider(":/");
    m_engine->addImageProvider("svg", svgProvider);
    m_engine->rootContext()->setContextProperty("svgRenderer", svgProvider);
}

void App::updateSurfaceFormat()
{
    if (!m_window)
        return;
    if (!AppSettings::instance())
        return;

    Fact *f_opengl = AppSettings::instance()->findChild("graphics.opengl");
    Fact *f_effects = AppSettings::instance()->findChild("graphics.effects");

    QSurfaceFormat fmt = m_window->format();
    //fmt.setSwapBehavior(QSurfaceFormat::SingleBuffer);
    //m_window->setFormat(fmt);
    //return;

    if (f_opengl) {
        connect(f_opengl, &Fact::valueChanged, this, &App::updateSurfaceFormat);

        int v = f_opengl->value().toInt();
        auto gl = QOpenGLContext::openGLModuleType();
        switch (v) {
        default:
            fmt.setRenderableType(QSurfaceFormat::DefaultRenderableType);
            break;
        case 1:
            if (!gl) {
                apxMsgW() << tr("Render type not supported") << "OpenGL";
                break;
            }
            fmt.setRenderableType(QSurfaceFormat::OpenGL);
            break;
        case 2:
            if (!(gl & QOpenGLContext::LibGLES)) {
                apxMsgW() << tr("Render type not supported") << "OpenGLES";
                break;
            }
            fmt.setRenderableType(QSurfaceFormat::OpenGLES);
            break;
        case 3:
            //if(!(gl&QGLFormat::OpenGL_ES_Version_2_0))break;
            //fmt.setRenderableType(QSurfaceFormat::OpenVG);
            break;
        }
    }

    /*
    // map qml lines antialiasing
    f = AppSettings::instance()->findChild("graphics.antialiasing");
    if (f) {
        int v = f->value().toInt();
        fmt.setSamples(v == 2 ? 4 : 0);
    }*/

    if (f_effects) {
        connect(f_effects, &Fact::valueChanged, this, &App::updateSurfaceFormat);

        int v = f_effects->value().toInt();
        if (v < 2) {
            fmt.setStencilBufferSize(8);
            fmt.setDepthBufferSize(8);
        }
    }

    //qDebug()<<fmt;
    m_window->setFormat(fmt);
}

AppPlugin *App::plugin(QString name)
{
    return _instance->plugins->plugin(name);
}

void App::appStateChanged(Qt::ApplicationState state)
{
    if (m_window && state == Qt::ApplicationActive) {
        if (m_window->visibility() != QWindow::FullScreen)
            m_window->raise();
    }
}

void App::registerUiComponent(QObject *item, QString name)
{
    if (!m_engine)
        return;
    //qDebug()<<item<<name;
    QJSValue obj = m_engine->jsCreateObject(item);
    setGlobalProperty(QString("ui.%1").arg(name), obj);
    emit uiComponentLoaded(name, obj);
}

QJSValue App::jsexec(const QString &s)
{
    if (!_instance->engine())
        return QJSValue();
    return _instance->engine()->jsexec(s);
}
void App::jsync(Fact *fact)
{
    if (!_instance->engine())
        return;
    _instance->engine()->jsSync(fact);
}
QObject *App::loadQml(const QString &qmlFile, const QVariantMap &opts)
{
    if (!_instance->engine())
        return nullptr;
    return _instance->engine()->loadQml(qmlFile, opts);
}
QString App::loadText(const QString &fileName)
{
    QString path = fileName;
    if (path.startsWith("file:"))
        path = QUrl(path).toLocalFile();
    else if (path.startsWith("qrc:"))
        path = path.mid(3);
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return QString();
    return QString::fromUtf8(f.readAll());
}
bool App::appendText(const QString &fileName, const QString &line)
{
    QString path = fileName;
    if (path.startsWith("file:"))
        path = QUrl(path).toLocalFile();
    QFileInfo fi(path);
    if (!fi.absoluteDir().exists() && !fi.absoluteDir().mkpath("."))
        return false;
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text))
        return false;
    f.write(line.toUtf8());
    f.write("\n");
    return true;
}
QVariant App::loadJson(const QString &fileName)
{
    QString path = fileName;
    if (path.startsWith("file:"))
        path = QUrl(path).toLocalFile();
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return QVariant();
    QJsonParseError err;
    QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);
    if (err.error != QJsonParseError::NoError) {
        apxMsgW() << tr("JSON parse error").append(':') << path << err.errorString();
        return QVariantMap();
    }
    return doc.toVariant();
}
bool App::saveJson(const QString &fileName, const QString &json)
{
    QString path = fileName;
    if (path.startsWith("file:"))
        path = QUrl(path).toLocalFile();
    QFileInfo fi(path);
    if (!fi.absoluteDir().exists() && !fi.absoluteDir().mkpath("."))
        return false;
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text))
        return false;
    auto data = json.toUtf8();
    if (!data.endsWith('\n'))
        data.append('\n');
    return f.write(data) == data.size() && f.flush();
}
void App::setGlobalProperty(const QString &path, const QVariant &value)
{
    AppEngine *e = _instance->engine();
    if (!e)
        return;
    setGlobalProperty(path, e->toScriptValue(value));
}
void App::setGlobalProperty(const QString &path, const QJSValue &value)
{
    AppEngine *e = _instance->engine();
    if (!e)
        return;

    QJSValue v = e->globalObject();

    QStringList list = path.split('.');
    for (int i = 0; i < list.size(); ++i) {
        const QString pname = list.at(i);
        if (i == (list.size() - 1)) {
            v.setProperty(pname, value);
            break;
        }
        QJSValue vp = v.property(pname);
        if (vp.isUndefined() || (!vp.isObject())) {
            vp = e->newObject();
            v.setProperty(pname, vp);
        }
        v = vp;
    }
    //e->collectGarbage();
    if (value.isQObject() || value.isObject()) {
        e->jsProtectPropertyWrite(path);
    }
}
void App::setGlobalProperty(const QString &path, QObject *object)
{
    AppEngine *e = _instance->engine();
    if (!e)
        return;
    setGlobalProperty(path, e->jsCreateObject(object));
}
void App::setContextProperty(const QString name, const QVariant &value)
{
    AppEngine *e = _instance->engine();
    if (!e)
        return;
    e->rootContext()->setContextProperty(name, value);
}
void App::setContextProperty(const QString name, QObject *object)
{
    AppEngine *e = _instance->engine();
    if (!e)
        return;
    QQmlEngine::setObjectOwnership(object, QQmlEngine::CppOwnership);
    e->rootContext()->setContextProperty(name, object);
}

void App::loadFonts()
{
    apxConsole() << QObject::tr("Loading fonts").append("...");
    QFile res;
    res.setFileName(":/fonts/ApxNarrow-Regular.ttf");
    if (res.open(QIODevice::ReadOnly)) {
        QFontDatabase::addApplicationFontFromData(res.readAll());
        res.close();
    }
    res.setFileName(":/fonts/ApxNarrow-Bold.ttf");
    if (res.open(QIODevice::ReadOnly)) {
        QFontDatabase::addApplicationFontFromData(res.readAll());
        res.close();
    }
    res.setFileName(":/fonts/Roboto-Regular.ttf");
    if (res.open(QIODevice::ReadOnly)) {
        QFontDatabase::addApplicationFontFromData(res.readAll());
        res.close();
    }
    res.setFileName(":/fonts/Roboto-Bold.ttf");
    if (res.open(QIODevice::ReadOnly)) {
        QFontDatabase::addApplicationFontFromData(res.readAll());
        res.close();
    }
    res.setFileName(":/fonts/RobotoCondensed-Regular.ttf");
    if (res.open(QIODevice::ReadOnly)) {
        QFontDatabase::addApplicationFontFromData(res.readAll());
        res.close();
    }
    res.setFileName(":/icons/material-icons.ttf");
    if (res.open(QIODevice::ReadOnly)) {
        QFontDatabase::addApplicationFontFromData(res.readAll());
        res.close();
    }

    setFont(QFont("Roboto"));

    connect(this, &App::scaleChanged, this, &App::updateAppFont);
    updateAppFont();
}
bool App::isFixedPitch(const QFont &font)
{
    const QFontInfo fi(font);
    //qDebug() << fi.family() << fi.fixedPitch();
    return fi.fixedPitch();
}
QFont App::getMonospaceFont()
{
    QFont font(QGuiApplication::font());
    font.setStyleHint(QFont::Monospace);
    font.setFixedPitch(true);
    font.setKerning(false);

    do {
#ifdef Q_OS_MACOS
        font.setFamily("Menlo");
#else
        font.setFamily("FreeMono");
#endif
        if (isFixedPitch(font))
            break;
        font.setStyleHint(QFont::Monospace);
        if (isFixedPitch(font))
            break;
        font.setStyleHint(QFont::TypeWriter);
        if (isFixedPitch(font))
            break;
        font.setFamily("monospace");
        if (isFixedPitch(font))
            break;
        font.setFamily("courier");
        if (isFixedPitch(font))
            break;
        font.setFamily("unexistent");
        if (isFixedPitch(font))
            break;
        return QGuiApplication::font();
    } while (0);
    return font;
}
void App::updateAppFont()
{
    auto f = font();
    qreal sz = 12. * scale();
    f.setPointSize(sz < 5 ? 5 : sz);
    setFont(f);
}

QRect App::windowWorkArea(QQuickWindow *window)
{
    if (!window || !window->screen())
        return {};
    return window->screen()->availableGeometry().marginsRemoved(window->frameMargins());
}

QString App::materialIconChar(const QString &name)
{
    return MaterialIcon::getChar(name);
}

void App::loadTranslations()
{
    apxConsole() << QObject::tr("Loading translations").append("...");

    QDir trDir(AppDirs::res().absoluteFilePath("translations"));
    for (auto &fi : trDir.entryInfoList(QStringList() << "*.qm", QDir::Files)) {
        m_languages.append(fi.baseName());
    }
    QDir trDirUser(AppDirs::user().absoluteFilePath("Translations"));
    for (auto &fi : trDirUser.entryInfoList(QStringList() << "*.qm", QDir::Files)) {
        m_languages.append(fi.baseName());
    }
    m_languages.removeDuplicates();
    m_languages.sort();

    QFileInfo fi = QFileInfo(trDir.absoluteFilePath(lang() + ".qm"));
    if (fi.exists()) {
        loadTranslator(fi.absoluteFilePath());
    }
    fi = QFileInfo(trDirUser.absoluteFilePath(lang() + ".qm"));
    if (fi.exists()) {
        loadTranslator(fi.absoluteFilePath());
    }

    /*QDir langsp("/usr/share/qt5/translations/");
    QString qt_langf = langsp.filePath("qt_" + lang + ".qm");
    if (QFile::exists(qt_langf)) {
        QTranslator *translator = new QTranslator();
        translator->load(qt_langf);
        qApp->installTranslator(translator);
        apxConsole() << QObject::tr("Translator added").append(": ").append(qt_langf);
    }*/
}
void App::loadTranslator(const QString &fileName)
{
    QTranslator *translator = new QTranslator();
    if (!translator->load(fileName)) {
        apxConsoleW() << "Translator load failed:" << fileName;
    } else {
        installTranslator(translator);
        apxConsole() << "Translator added:" << QFileInfo(fileName).fileName();
    }
}

QQuickWindow *App::window() const
{
    return m_window;
}
AppEngine *App::engine() const
{
    return m_engine;
}
double App::scale() const
{
    return m_scale;
}
void App::setScale(double v)
{
    if (v > 2)
        v = 2;
    else if (v < 0.5)
        v = 0.5;

    if (m_scale == v)
        return;
    m_scale = v;
    emit scaleChanged();
}
AppLog *App::appLog() const
{
    return m_appLog;
}
AppNotify *App::appNotify() const
{
    return m_appNotify;
}
AppNotifyListModel *App::notifyModel() const
{
    return m_notifyModel;
}
AppPrefs *App::prefs() const
{
    return m_prefs;
}
QString App::lang() const
{
    return m_lang;
}
