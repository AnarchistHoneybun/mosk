#include "theme.h"
#include "jsonreader.h"

#include <QDir>
#include <QJsonArray>
#include <QSaveFile>
#include <cmath>

namespace
{
QColor mix(const QColor &a, const QColor &b, double amount)
{
    const auto part = [amount](float x, float y) { return float(x + (y - x) * amount); };
    return QColor::fromRgbF(part(a.redF(), b.redF()), part(a.greenF(), b.greenF()), part(a.blueF(), b.blueF()),
                            part(a.alphaF(), b.alphaF()));
}

// As WCAG defines them.
double luminance(const QColor &color)
{
    const auto linear = [](double c) { return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); };
    return 0.2126 * linear(color.redF()) + 0.7152 * linear(color.greenF()) + 0.0722 * linear(color.blueF());
}

double contrast(const QColor &a, const QColor &b)
{
    const double x = luminance(a) + 0.05;
    const double y = luminance(b) + 0.05;
    return std::max(x, y) / std::min(x, y);
}

// The theme's own text colour if it can be read there, else black or white.
QColor textOn(const QColor &surface, const QColor &text)
{
    if (contrast(surface, text) >= 3)
        return text;
    return contrast(surface, Qt::white) >= contrast(surface, Qt::black) ? Qt::white : Qt::black;
}

QString hex(const QColor &color)
{
    return color.name(color.alpha() == 255 ? QColor::HexRgb : QColor::HexArgb);
}
}

void Theme::complete()
{
    if (!border.isValid())
        border = mix(background, text, 0.15);
    if (!keyBorder.isValid())
        keyBorder = mix(key, text, 0.15);
    if (!mutedText.isValid())
        mutedText = mix(text, background, 0.3);
}

QVariantMap Theme::toMap() const
{
    const QColor armed = mix(key, accent, 0.5);
    const QColor locked = mix(accent, key, 0.15);
    return {
        {QStringLiteral("background"), background},
        {QStringLiteral("border"), border},
        {QStringLiteral("text"), text},
        {QStringLiteral("mutedText"), mutedText},
        {QStringLiteral("accent"), accent},
        {QStringLiteral("accentText"), textOn(accent, text)},
        {QStringLiteral("highlight"), mix(accent, text, 0.4)},
        {QStringLiteral("key"), key},
        {QStringLiteral("keyBorder"), keyBorder},
        {QStringLiteral("hoveredKey"), mix(key, text, 0.12)},
        {QStringLiteral("armedKey"), armed},
        {QStringLiteral("armedText"), textOn(armed, text)},
        {QStringLiteral("lockedKey"), locked},
        {QStringLiteral("lockedText"), textOn(locked, text)},
        {QStringLiteral("radius"), radius},
        {QStringLiteral("panelRadius"), radius ? radius + 4 : 0},
    };
}

QByteArray Theme::toJson() const
{
    // By hand, to keep the fields in a readable order.
    const QByteArray quotedName = QJsonDocument(QJsonArray{name}).toJson(QJsonDocument::Compact);
    QByteArray json = "{\n  \"name\": " + quotedName.sliced(1, quotedName.size() - 2) + ",\n";
    const std::pair<const char *, QColor> colors[] = {{"background", background}, {"border", border}, {"key", key},
        {"keyBorder", keyBorder}, {"text", text}, {"mutedText", mutedText}, {"accent", accent}};
    for (const auto &[field, color] : colors)
        json += QByteArray("  \"") + field + "\": \"" + hex(color).toLatin1() + "\",\n";
    return json + "  \"radius\": " + QByteArray::number(radius) + "\n}\n";
}

Theme Theme::parse(const QByteArray &json, const QString &id, QString *error)
{
    const std::optional<QJsonObject> object = parseObject(json, error);
    if (!object)
        return {};
    Reader reader(*object, QStringLiteral("theme"), error);
    const auto color = [&](const QString &field, bool required) {
        const QString text = reader.string(field);
        const QColor result = QColor::fromString(text);
        if (required ? !result.isValid() : !text.isEmpty() && !result.isValid())
            reader.fail(QStringLiteral("\"%1\" must be a colour like \"#33373d\"").arg(field));
        return result;
    };
    Theme theme;
    theme.name = reader.string(QStringLiteral("name"), id);
    theme.background = color(QStringLiteral("background"), true);
    theme.key = color(QStringLiteral("key"), true);
    theme.text = color(QStringLiteral("text"), true);
    theme.accent = color(QStringLiteral("accent"), true);
    theme.border = color(QStringLiteral("border"), false);
    theme.keyBorder = color(QStringLiteral("keyBorder"), false);
    theme.mutedText = color(QStringLiteral("mutedText"), false);
    theme.radius = int(reader.number(QStringLiteral("radius"), theme.radius, 0, 26));
    reader.finish();
    theme.complete();
    return error->isEmpty() ? theme : Theme{};
}

ThemeStore::ThemeStore(const QString &builtinDir, const QString &userDir, QObject *parent)
    : QObject(parent), m_builtinDir(builtinDir), m_userDir(userDir)
{
    // As in LayoutStore: wait until the files settle.
    m_reloadTimer.setSingleShot(true);
    m_reloadTimer.setInterval(150);
    connect(&m_reloadTimer, &QTimer::timeout, this, &ThemeStore::reload);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_reloadTimer, qOverload<>(&QTimer::start));
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, &m_reloadTimer, qOverload<>(&QTimer::start));
    QDir().mkpath(m_userDir);
}

void ThemeStore::reload()
{
    QMap<QString, Theme> themes;
    if (m_system.background.isValid())
        themes.insert(QStringLiteral("system"), m_system);
    QStringList watched{m_userDir};
    for (const QString &dir : {m_builtinDir, m_userDir}) {
        for (const QFileInfo &info : QDir(dir).entryInfoList({QStringLiteral("*.json")}, QDir::Files)) {
            const QString path = info.absoluteFilePath();
            const QString id = info.completeBaseName();
            if (dir == m_userDir)
                watched.append(path);
            QString error;
            Theme theme;
            QFile file(path);
            if (file.open(QIODevice::ReadOnly))
                theme = Theme::parse(file.readAll(), id, &error);
            else
                error = file.errorString();
            if (error.isEmpty()) {
                themes.insert(id, theme);
            } else {
                // Keep the last version that worked.
                if (m_themes.contains(id))
                    themes.insert(id, m_themes.value(id));
                Q_EMIT loadFailed(path, error);
            }
        }
    }
    m_themes = themes;
    m_watcher.addPaths(watched);
    Q_EMIT changed();
}

bool ThemeStore::select(const QString &id)
{
    if (!m_themes.contains(id))
        return false;
    m_selected = id;
    Q_EMIT selected(id);
    Q_EMIT changed();
    return true;
}

void ThemeStore::setSystemTheme(const Theme &theme)
{
    m_system = theme;
    m_system.complete();
    reload();
}

QString ThemeStore::editableFile()
{
    const auto path = [this](const QString &id) { return QStringLiteral("%1/%2.json").arg(m_userDir, id); };
    if (QFile::exists(path(currentId())))
        return path(currentId());
    QString id = QStringLiteral("my-theme");
    Theme copy = m_themes.value(currentId());
    copy.name = QStringLiteral("My theme");
    for (int i = 2; m_themes.contains(id) || QFile::exists(path(id)); ++i) {
        id = QStringLiteral("my-theme-%1").arg(i);
        copy.name = QStringLiteral("My theme %1").arg(i);
    }
    QSaveFile file(path(id));
    if (!file.open(QIODevice::WriteOnly) || file.write(copy.toJson()) < 0 || !file.commit())
        return {};
    reload();
    select(id);
    return path(id);
}
