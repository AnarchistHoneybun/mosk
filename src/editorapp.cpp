#include "editorapp.h"
#include "editor.h"
#include "keyrecorder.h"
#include "service.h"

#include <QApplication>
#include <QDBusInterface>
#include <QDBusReply>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>

namespace
{
// Shows a layout on the running keyboard, or starts one.
class Keyboard : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;

    Q_INVOKABLE void show(const QString &layoutId)
    {
        const QString name = QString::fromLatin1(Service::BusName);
        QDBusInterface running(name, QString::fromLatin1(Service::BusPath), name);
        if (running.isValid()) {
            running.call(QStringLiteral("SetLayout"), layoutId);
            running.call(QStringLiteral("Show"));
        } else {
            QProcess::startDetached(QCoreApplication::applicationFilePath(), {QStringLiteral("--layout"), layoutId});
        }
    }
};
}

int runEditor(LayoutStore *store, ThemeStore *themes, const QString &layoutId)
{
    qApp->setQuitOnLastWindowClosed(true);
    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE"))
        QQuickStyle::setStyle(QStringLiteral("org.kde.desktop"));
    QQuickStyle::setFallbackStyle(QStringLiteral("Fusion"));

    Editor editor(store);
    editor.open(layoutId);
    Keyboard keyboard;
    KeyRecorder recorder;

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("themes"), themes);
    engine.rootContext()->setContextProperty(QStringLiteral("editor"), &editor);
    engine.rootContext()->setContextProperty(QStringLiteral("recorder"), &recorder);
    engine.rootContext()->setContextProperty(QStringLiteral("keyboard"), &keyboard);
    engine.load(QUrl(QStringLiteral("qrc:/qml/Editor.qml")));
    if (engine.rootObjects().isEmpty())
        return 1;
    recorder.watch(engine.rootObjects().first());
    return qApp->exec();
}

#include "editorapp.moc"
