#include "service.h"

#include <QApplication>
#include <QDBusConnection>
#include <QDesktopServices>
#include <QProcess>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>

Service::Service(Panel *panel, LayoutStore *store, ThemeStore *themes, KeyEngine *engine)
    : m_panel(panel), m_store(store), m_themes(themes), m_engine(engine),
      m_autostart(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/autostart/mosk.desktop"),
                  QCoreApplication::applicationFilePath()),
      m_layoutActions(this), m_themeActions(this)
{
    m_toggle = m_menu.addAction(tr("Show keyboard"), this, &Service::Toggle);
    m_toggle->setCheckable(true);
    m_clickThrough = m_menu.addAction(tr("Click-through"), this, &Service::ToggleClickThrough);
    m_clickThrough->setCheckable(true);
    m_layoutMenu = m_menu.addMenu(tr("Layout"));
    m_themeMenu = m_menu.addMenu(tr("Theme"));
    m_menu.addAction(tr("Edit layout…"), this, [this] {
        QProcess::startDetached(QCoreApplication::applicationFilePath(), {QStringLiteral("edit"), m_panel->layoutId()});
    });
    m_menu.addAction(tr("Open layout file"), this, &Service::openLayoutFile);
    m_menu.addSeparator();
    m_autostartAction = m_menu.addAction(tr("Start at login"), this, &Service::setAutostart);
    m_autostartAction->setCheckable(true);
    m_autostartAction->setChecked(m_autostart.isEnabled());
    m_menu.addAction(tr("Quit"), this, &Service::Quit);

    // The overlay layer is above menus too. Lower the panel while the menu is
    // open. The timer is for when the desktop doesn't say that it closed.
    auto *raise = new QTimer(this);
    raise->setSingleShot(true);
    raise->setInterval(10000);
    connect(raise, &QTimer::timeout, this, [this] { m_panel->setLowered(false); });
    connect(&m_menu, &QMenu::aboutToShow, this, [this, raise] {
        // System Settings can change it too.
        m_autostartAction->setChecked(m_autostart.isEnabled());
        m_panel->setLowered(true);
        raise->start();
    });
    connect(&m_menu, &QMenu::aboutToHide, this, [this, raise] {
        raise->stop();
        m_panel->setLowered(false);
    });

    m_tray.setIcon(QIcon::fromTheme(QStringLiteral("input-keyboard-virtual"), QIcon::fromTheme(QStringLiteral("input-keyboard"))));
    m_tray.setToolTip(QStringLiteral("mosk"));
    m_tray.setContextMenu(&m_menu);
    m_tray.show();
    connect(&m_tray, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger)
            Toggle();
        else if (reason == QSystemTrayIcon::MiddleClick)
            NextLayout();
    });

    connect(m_panel, &Panel::panelVisibleChanged, m_toggle, &QAction::setChecked);
    connect(m_panel, &Panel::clickThroughChanged, m_clickThrough, &QAction::setChecked);
    connect(m_panel, &Panel::layoutChanged, this, &Service::rebuildLayoutMenu);
    connect(m_store, &LayoutStore::changed, this, &Service::rebuildLayoutMenu);
    connect(m_store, &LayoutStore::loadFailed, this, [this](const QString &file, const QString &error) {
        warn(tr("Layout not loaded"), QStringLiteral("%1\n%2").arg(file, error));
    });
    connect(m_themes, &ThemeStore::changed, this, &Service::rebuildThemeMenu);
    connect(m_themes, &ThemeStore::loadFailed, this, [this](const QString &file, const QString &error) {
        warn(tr("Theme not loaded"), QStringLiteral("%1\n%2").arg(file, error));
    });
    connect(m_engine, &KeyEngine::sendFailed, this, [this](const QString &error) {
        warn(tr("Cannot send keys"), error);
    });

    // Never keep a key held on the lock screen.
    QDBusConnection::sessionBus().connect(QStringLiteral("org.freedesktop.ScreenSaver"), QString(),
                                          QStringLiteral("org.freedesktop.ScreenSaver"), QStringLiteral("ActiveChanged"),
                                          this, SLOT(screenLocked(bool)));
}

void Service::screenLocked(bool locked)
{
    if (!locked)
        return;
    m_engine->stopTyping();
    m_panel->cancelPress();
    m_engine->disarmAll();
}

void Service::rebuildLayoutMenu()
{
    m_layoutMenu->clear();
    for (const QString &id : m_store->ids()) {
        QAction *action = m_layoutMenu->addAction(m_store->layout(id).name, this, [this, id] { m_panel->setLayout(id); });
        action->setCheckable(true);
        action->setChecked(id == m_panel->layoutId());
        m_layoutActions.addAction(action);
    }
}

void Service::rebuildThemeMenu()
{
    m_themeMenu->clear();
    for (const QString &id : m_themes->ids()) {
        // Later, because it rebuilds this menu.
        QAction *action = m_themeMenu->addAction(m_themes->name(id), this, [this, id] { m_themes->select(id); }, Qt::QueuedConnection);
        action->setCheckable(true);
        action->setChecked(id == m_themes->currentId());
        m_themeActions.addAction(action);
    }
    m_themeMenu->addSeparator();
    m_themeMenu->addAction(tr("Customize…"), this, &Service::openThemeFile, Qt::QueuedConnection);
}

bool Service::SetTheme(const QString &id)
{
    // It may have been saved a moment ago.
    if (!m_themes->ids().contains(id))
        m_themes->reload();
    return m_themes->select(id);
}

void Service::openThemeFile()
{
    const QString file = m_themes->editableFile();
    if (file.isEmpty())
        warn(tr("Cannot edit the theme"), tr("The theme file could not be created."));
    else
        QDesktopServices::openUrl(QUrl::fromLocalFile(file));
}

bool Service::SetLayout(const QString &id)
{
    // It may have been saved a moment ago.
    if (!m_store->contains(id))
        m_store->reload();
    return m_panel->setLayout(id);
}

void Service::openLayoutFile()
{
    const QString file = m_store->editableFile(m_panel->layoutId());
    if (file.isEmpty())
        warn(tr("Cannot edit the layout"), tr("The layout file could not be created."));
    else
        QDesktopServices::openUrl(QUrl::fromLocalFile(file));
}

void Service::setAutostart(bool enabled)
{
    QString error;
    if (!m_autostart.setEnabled(enabled, &error))
        warn(tr("Cannot change what starts at login"), error);
    m_autostartAction->setChecked(m_autostart.isEnabled());
}

void Service::warn(const QString &title, const QString &text)
{
    // A broken setup fails on every key: say it once.
    if (text == m_lastWarning)
        return;
    m_lastWarning = text;
    qWarning("mosk: %s: %s", qPrintable(title), qPrintable(text));
    m_tray.showMessage(title, text, QSystemTrayIcon::Warning);
}

void Service::Quit()
{
    m_panel->setPanelVisible(false);
    // After the D-Bus reply has been sent.
    QTimer::singleShot(0, qApp, &QCoreApplication::quit);
}
