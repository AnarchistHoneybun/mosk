#include "editorapp.h"
#include "jsonreader.h"
#include "keyengine.h"
#include "keymapwatcher.h"
#include "layoutstore.h"
#include "panel.h"
#include "service.h"
#include "theme.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusReply>
#include <QFile>
#include <QPalette>
#include <QQmlContext>
#include <QStandardPaths>
#include <cstdio>

namespace
{
int fail(const QString &message)
{
    fprintf(stderr, "mosk: %s\n", qPrintable(message));
    return 1;
}

int checkFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return fail(QStringLiteral("%1: %2").arg(path, file.errorString()));
    const QByteArray json = file.readAll();
    QString error;
    if (const auto object = parseObject(json, &error); object && !object->contains(QStringLiteral("keys")) && object->contains(QStringLiteral("background"))) {
        Theme::parse(json, QStringLiteral("check"), &error);
        if (!error.isEmpty())
            return fail(QStringLiteral("%1: %2").arg(path, error));
        printf("%s: OK, a theme\n", qPrintable(path));
        return 0;
    }
    const Layout layout = Layout::parse(json, QStringLiteral("check"), &error);
    if (!error.isEmpty())
        return fail(QStringLiteral("%1: %2").arg(path, error));
    printf("%s: OK, %d keys\n", qPrintable(path), int(layout.keys.size()));
    return 0;
}

Theme desktopTheme()
{
    const QPalette palette = QGuiApplication::palette();
    Theme theme;
    theme.name = QStringLiteral("Desktop colors");
    theme.background = palette.color(QPalette::Active, QPalette::Window);
    theme.key = palette.color(QPalette::Active, QPalette::Button);
    theme.text = palette.color(QPalette::Active, QPalette::ButtonText);
    theme.accent = palette.color(QPalette::Active, QPalette::Highlight);
    return theme;
}

// Tells when the desktop's colours change.
class PaletteWatcher : public QObject
{
public:
    explicit PaletteWatcher(ThemeStore *themes) : m_themes(themes) { qApp->installEventFilter(this); }

    bool eventFilter(QObject *object, QEvent *event) override
    {
        if (object == qApp && event->type() == QEvent::ApplicationPaletteChange)
            m_themes->setSystemTheme(desktopTheme());
        return false;
    }

private:
    ThemeStore *m_themes;
};
}

int main(int argc, char **argv)
{
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "wayland");
    // Before the application exists: it registers this with the desktop portal
    // when it starts, and that works only once.
    QGuiApplication::setDesktopFileName(QStringLiteral("mosk"));
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("mosk"));
    app.setApplicationVersion(QStringLiteral(MOSK_VERSION));
    app.setQuitOnLastWindowClosed(false);

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral(
        "On-screen keyboard. If mosk is already running, the options control that copy."));
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption toggle(QStringLiteral("toggle"), QStringLiteral("Show or hide the keyboard."));
    const QCommandLineOption hide(QStringLiteral("hide"), QStringLiteral("Hide the keyboard, or start hidden in the tray."));
    const QCommandLineOption clickThrough(QStringLiteral("click-through"), QStringLiteral("Let clicks pass through the keyboard, or stop that."));
    const QCommandLineOption next(QStringLiteral("next-layout"), QStringLiteral("Switch to the next layout."));
    const QCommandLineOption layout(QStringLiteral("layout"), QStringLiteral("Switch to a layout."), QStringLiteral("name"));
    const QCommandLineOption list(QStringLiteral("list-layouts"), QStringLiteral("List the layouts of the running copy."));
    const QCommandLineOption theme(QStringLiteral("theme"), QStringLiteral("Switch to a theme."), QStringLiteral("name"));
    const QCommandLineOption listThemes(QStringLiteral("list-themes"), QStringLiteral("List the themes of the running copy."));
    const QCommandLineOption check(QStringLiteral("check"), QStringLiteral("Check a layout or theme file for mistakes."), QStringLiteral("file"));
    const QCommandLineOption quit(QStringLiteral("quit"), QStringLiteral("Quit the running copy."));
    parser.addOptions({toggle, hide, clickThrough, next, layout, list, theme, listThemes, check, quit});
    parser.addPositionalArgument(QStringLiteral("edit"), QStringLiteral("Open the layout editor, for the named layout or the current one."),
                                 QStringLiteral("[edit [layout]]"));
    parser.process(app);
    const QStringList arguments = parser.positionalArguments();
    const bool edit = arguments.value(0) == QLatin1String("edit") && arguments.size() <= 2;
    if (!arguments.isEmpty() && !edit)
        return fail(QStringLiteral("unknown command \"%1\"; see mosk --help").arg(arguments.join(QLatin1Char(' '))));

    if (parser.isSet(check))
        return checkFile(parser.value(check));

    const QString config = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/mosk");
    LayoutStore store(QStringLiteral(":/layouts"), config + QStringLiteral("/layouts"));
    QSettings settings(config + QStringLiteral("/state.ini"), QSettings::IniFormat);

    ThemeStore themes(QStringLiteral(":/themes"), config + QStringLiteral("/themes"));
    PaletteWatcher paletteWatcher(&themes);

    if (edit) {
        themes.setSystemTheme(desktopTheme());
        themes.select(settings.value(QStringLiteral("theme")).toString());
        QObject::connect(&store, &LayoutStore::loadFailed, [](const QString &file, const QString &error) {
            fail(QStringLiteral("%1: %2").arg(file, error));
        });
        store.reload();
        QString id = arguments.value(1, settings.value(QStringLiteral("layout")).toString());
        if (!store.contains(id)) {
            if (arguments.size() == 2)
                return fail(QStringLiteral("no layout named \"%1\"").arg(id));
            id = QStringLiteral("arrows");
        }
        return runEditor(&store, &themes, id);
    }

    QDBusConnection bus = QDBusConnection::sessionBus();
    const QString busName = QString::fromLatin1(Service::BusName);
    if (bus.isConnected() && bus.interface()->isServiceRegistered(busName)) {
        QDBusInterface running(busName, QString::fromLatin1(Service::BusPath), busName, bus);
        if (parser.isSet(list) || parser.isSet(listThemes)) {
            const QDBusReply<QStringList> reply = running.call(parser.isSet(list) ? QStringLiteral("Layouts") : QStringLiteral("Themes"));
            for (const QString &id : reply.value())
                printf("%s\n", qPrintable(id));
            return reply.isValid() ? 0 : fail(reply.error().message());
        }
        if (parser.isSet(theme)) {
            const QDBusReply<bool> reply = running.call(QStringLiteral("SetTheme"), parser.value(theme));
            if (!reply.isValid())
                return fail(reply.error().message());
            if (!reply.value())
                return fail(QStringLiteral("no theme named \"%1\"").arg(parser.value(theme)));
            if (!parser.isSet(layout))
                return 0;
        }
        if (parser.isSet(layout)) {
            const QDBusReply<bool> reply = running.call(QStringLiteral("SetLayout"), parser.value(layout));
            if (!reply.isValid())
                return fail(reply.error().message());
            return reply.value() ? 0 : fail(QStringLiteral("no layout named \"%1\"").arg(parser.value(layout)));
        }
        const char *method = parser.isSet(quit) ? "Quit"
            : parser.isSet(next)                ? "NextLayout"
            : parser.isSet(clickThrough)        ? "ToggleClickThrough"
            : parser.isSet(hide)                ? "Hide"
            : parser.isSet(toggle)              ? "Toggle"
                                                : "Show";
        const QDBusMessage reply = running.call(QString::fromLatin1(method));
        return reply.type() == QDBusMessage::ErrorMessage ? fail(reply.errorMessage()) : 0;
    }
    if (parser.isSet(quit) || parser.isSet(next) || parser.isSet(list) || parser.isSet(listThemes) || parser.isSet(clickThrough))
        return fail(QStringLiteral("not running"));

    KeyEngine engine(createKeySink());
    KeymapWatcher keymaps;
    QObject::connect(&keymaps, &KeymapWatcher::changed, &engine, &KeyEngine::setKeymap);
    Panel panel(&store, &engine, &settings);
    Service service(&panel, &store, &themes, &engine);
    store.reload();
    themes.setSystemTheme(desktopTheme());
    if (parser.isSet(theme) && !themes.ids().contains(parser.value(theme)))
        return fail(QStringLiteral("no theme named \"%1\"").arg(parser.value(theme)));
    themes.select(settings.value(QStringLiteral("theme")).toString());
    QObject::connect(&themes, &ThemeStore::selected, &settings, [&settings](const QString &id) {
        settings.setValue(QStringLiteral("theme"), id);
    });
    if (parser.isSet(theme))
        themes.select(parser.value(theme));
    panel.rootContext()->setContextProperty(QStringLiteral("themes"), &themes);

    if (parser.isSet(layout) && !store.contains(parser.value(layout)))
        return fail(QStringLiteral("no layout named \"%1\"").arg(parser.value(layout)));
    const QString wanted = parser.isSet(layout) ? parser.value(layout) : settings.value(QStringLiteral("layout")).toString();
    if (!panel.setLayout(wanted))
        panel.setLayout(QStringLiteral("arrows"));
    panel.setSource(QUrl(QStringLiteral("qrc:/qml/Panel.qml")));
    if (panel.status() == QQuickView::Error)
        return fail(QStringLiteral("cannot load the panel"));

    if (!engine.sinkError().isEmpty())
        Q_EMIT engine.sendFailed(engine.sinkError());
    bus.registerObject(QString::fromLatin1(Service::BusPath), &service, QDBusConnection::ExportScriptableSlots);
    if (!bus.registerService(busName))
        return fail(QStringLiteral("cannot register on D-Bus: %1").arg(bus.lastError().message()));

    if (!parser.isSet(hide))
        panel.setPanelVisible(true);
    return app.exec();
}
