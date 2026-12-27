#pragma once

#include "layout.h"

#include <QFileSystemWatcher>
#include <QMap>
#include <QObject>
#include <QTimer>

// The built-in layouts plus the user's. A user file replaces the built-in
// layout with the same file name. Reloads when files change.
class LayoutStore : public QObject
{
    Q_OBJECT

public:
    LayoutStore(const QString &builtinDir, const QString &userDir, QObject *parent = nullptr);

    QStringList ids() const { return m_layouts.keys(); }
    bool contains(const QString &id) const { return m_layouts.contains(id); }
    Layout layout(const QString &id) const { return m_layouts.value(id); }
    QString next(const QString &id) const;
    // The user's file for a layout, copied from the built-in one if needed.
    // Empty if it can't be created.
    QString editableFile(const QString &id);
    void reload();

    bool isBuiltin(const QString &id) const;
    bool isUser(const QString &id) const;
    // An unused id for a new layout with this name.
    QString newId(const QString &name) const;
    // Both return an error message, or an empty string.
    QString save(const Layout &layout);
    QString trashUserFile(const QString &id);

Q_SIGNALS:
    void changed();
    void loadFailed(const QString &file, const QString &error);

private:
    QString m_builtinDir;
    QString m_userDir;
    QMap<QString, Layout> m_layouts;
    QFileSystemWatcher m_watcher;
    QTimer m_reloadTimer;
};
