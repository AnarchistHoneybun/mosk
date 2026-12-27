#include "layoutstore.h"

#include <QDir>
#include <QSaveFile>

LayoutStore::LayoutStore(const QString &builtinDir, const QString &userDir, QObject *parent)
    : QObject(parent), m_builtinDir(builtinDir), m_userDir(userDir)
{
    // Editors save in several steps, so wait until the files settle.
    m_reloadTimer.setSingleShot(true);
    m_reloadTimer.setInterval(150);
    connect(&m_reloadTimer, &QTimer::timeout, this, &LayoutStore::reload);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_reloadTimer, qOverload<>(&QTimer::start));
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, &m_reloadTimer, qOverload<>(&QTimer::start));
    QDir().mkpath(m_userDir);
}

void LayoutStore::reload()
{
    QMap<QString, Layout> layouts;
    QStringList watched{m_userDir};
    for (const QString &dir : {m_builtinDir, m_userDir}) {
        for (const QFileInfo &info : QDir(dir).entryInfoList({QStringLiteral("*.json")}, QDir::Files)) {
            const QString path = info.absoluteFilePath();
            const QString id = info.completeBaseName();
            if (dir == m_userDir)
                watched.append(path);

            QString error;
            Layout layout;
            QFile file(path);
            if (file.open(QIODevice::ReadOnly))
                layout = Layout::parse(file.readAll(), id, &error);
            else
                error = file.errorString();

            if (error.isEmpty()) {
                layouts.insert(id, layout);
            } else {
                // Keep the last version that worked.
                if (m_layouts.contains(id))
                    layouts.insert(id, m_layouts.value(id));
                Q_EMIT loadFailed(path, error);
            }
        }
    }
    m_layouts = layouts;
    // An editor may have replaced a file, which ends its watch.
    m_watcher.addPaths(watched);
    Q_EMIT changed();
}

QString LayoutStore::next(const QString &id) const
{
    auto it = m_layouts.upperBound(id);
    if (it == m_layouts.end())
        it = m_layouts.begin();
    return it == m_layouts.end() ? QString() : it.key();
}

QString LayoutStore::editableFile(const QString &id)
{
    const QString name = QStringLiteral("/%1.json").arg(id);
    const QString path = m_userDir + name;
    if (QFile::exists(path))
        return path;
    if (!QFile::copy(m_builtinDir + name, path))
        return {};
    // Files in Qt resources are read-only, and so are their copies.
    QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther);
    return path;
}

bool LayoutStore::isBuiltin(const QString &id) const
{
    return QFile::exists(QStringLiteral("%1/%2.json").arg(m_builtinDir, id));
}

bool LayoutStore::isUser(const QString &id) const
{
    return QFile::exists(QStringLiteral("%1/%2.json").arg(m_userDir, id));
}

QString LayoutStore::newId(const QString &name) const
{
    QString base;
    for (const QChar c : name.toLower()) {
        if (c.isLetterOrNumber())
            base += c;
        else if (!base.isEmpty() && !base.endsWith(QLatin1Char('-')))
            base += QLatin1Char('-');
    }
    if (base.endsWith(QLatin1Char('-')))
        base.chop(1);
    // "next" means something else in a layout action.
    if (base.isEmpty() || base == QLatin1String("next"))
        base = QStringLiteral("layout");
    QString id = base;
    // Also skip files that failed to load.
    for (int i = 2; contains(id) || isUser(id); ++i)
        id = QStringLiteral("%1-%2").arg(base).arg(i);
    return id;
}

QString LayoutStore::save(const Layout &layout)
{
    const QByteArray json = layout.toJson();
    QString error;
    Layout::parse(json, layout.id, &error);
    if (!error.isEmpty())
        return error;
    QSaveFile file(QStringLiteral("%1/%2.json").arg(m_userDir, layout.id));
    if (!file.open(QIODevice::WriteOnly) || file.write(json) != json.size() || !file.commit())
        return QStringLiteral("%1: %2").arg(file.fileName(), file.errorString());
    reload();
    return {};
}

QString LayoutStore::trashUserFile(const QString &id)
{
    QFile file(QStringLiteral("%1/%2.json").arg(m_userDir, id));
    if (!file.moveToTrash())
        return QStringLiteral("%1: %2").arg(file.fileName(), file.errorString());
    m_layouts.remove(id);
    reload();
    return {};
}
