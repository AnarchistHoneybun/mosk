#pragma once

#include <QColor>
#include <QFileSystemWatcher>
#include <QMap>
#include <QObject>
#include <QTimer>
#include <QVariantMap>

struct Theme {
    QString name;
    QColor background;
    QColor key;
    QColor text;
    QColor accent; // pressed and armed keys
    // These follow from the others if they aren't set.
    QColor border;
    QColor keyBorder;
    QColor mutedText;
    int radius = 6; // of a key's corners

    // Fills in the colours that aren't set.
    void complete();
    // Everything that the QML draws with, including the colours of each state.
    QVariantMap toMap() const;
    QByteArray toJson() const;
    static Theme parse(const QByteArray &json, const QString &id, QString *error);
};

// The built-in themes, the user's, and "system", which has the desktop's
// colours. A user file replaces the theme with the same name.
class ThemeStore : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantMap current READ current NOTIFY changed)

public:
    ThemeStore(const QString &builtinDir, const QString &userDir, QObject *parent = nullptr);

    QStringList ids() const { return m_themes.keys(); }
    QString name(const QString &id) const { return m_themes.value(id).name; }
    QVariantMap current() const { return m_themes.value(currentId()).toMap(); }
    // The selected theme, or "dark" while that doesn't exist.
    QString currentId() const { return m_themes.contains(m_selected) ? m_selected : QStringLiteral("dark"); }
    bool select(const QString &id);
    void setSystemTheme(const Theme &theme);
    // The current theme's file. If it isn't the user's, that is a new copy,
    // which becomes the current theme. Empty if it can't be created.
    QString editableFile();
    void reload();

Q_SIGNALS:
    void changed();
    void selected(const QString &id);
    void loadFailed(const QString &file, const QString &error);

private:
    QString m_builtinDir;
    QString m_userDir;
    QString m_selected;
    Theme m_system;
    QMap<QString, Theme> m_themes;
    QFileSystemWatcher m_watcher;
    QTimer m_reloadTimer;
};
