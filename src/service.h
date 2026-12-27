#pragma once

#include "autostart.h"
#include "layoutstore.h"
#include "panel.h"
#include "theme.h"

#include <QActionGroup>
#include <QMenu>
#include <QSystemTrayIcon>

// The tray icon and the D-Bus interface that `mosk --toggle` and friends use.
class Service : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mosk.Mosk")

public:
    static constexpr auto BusName = "org.mosk.Mosk";
    static constexpr auto BusPath = "/Mosk";

    Service(Panel *panel, LayoutStore *store, ThemeStore *themes, KeyEngine *engine);

public Q_SLOTS:
    Q_SCRIPTABLE void Show() { m_panel->setPanelVisible(true); }
    Q_SCRIPTABLE void Hide() { m_panel->setPanelVisible(false); }
    Q_SCRIPTABLE void Toggle() { m_panel->setPanelVisible(!m_panel->isVisible()); }
    Q_SCRIPTABLE void ToggleClickThrough() { m_panel->setClickThrough(!m_panel->clickThrough()); }
    Q_SCRIPTABLE void NextLayout() { m_panel->nextLayout(); }
    Q_SCRIPTABLE bool SetLayout(const QString &id);
    Q_SCRIPTABLE QStringList Layouts() { return m_store->ids(); }
    Q_SCRIPTABLE bool SetTheme(const QString &id);
    Q_SCRIPTABLE QStringList Themes() { return m_themes->ids(); }
    Q_SCRIPTABLE void Quit();

private Q_SLOTS:
    void screenLocked(bool locked);

private:
    void rebuildLayoutMenu();
    void rebuildThemeMenu();
    void openThemeFile();
    void openLayoutFile();
    void setAutostart(bool enabled);
    void warn(const QString &title, const QString &text);

    Panel *m_panel;
    LayoutStore *m_store;
    ThemeStore *m_themes;
    KeyEngine *m_engine;
    QMenu m_menu;
    QMenu *m_layoutMenu;
    QMenu *m_themeMenu;
    QAction *m_toggle;
    QAction *m_clickThrough;
    QAction *m_autostartAction;
    Autostart m_autostart;
    QActionGroup m_layoutActions;
    QActionGroup m_themeActions;
    QSystemTrayIcon m_tray;
    QString m_lastWarning;
};
