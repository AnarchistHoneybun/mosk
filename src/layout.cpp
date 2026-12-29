#include "layout.h"
#include "jsonreader.h"
#include "keysink.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <linux/input-event-codes.h>

bool isModifierCode(int code)
{
    switch (code) {
    case KEY_LEFTSHIFT:
    case KEY_RIGHTSHIFT:
    case KEY_LEFTCTRL:
    case KEY_RIGHTCTRL:
    case KEY_LEFTALT:
    case KEY_RIGHTALT:
    case KEY_LEFTMETA:
    case KEY_RIGHTMETA:
        return true;
    }
    return false;
}

bool Key::isModifier() const
{
    return text.isEmpty() && codes.size() == 1 && isModifierCode(codes.first());
}

QString Key::defaultLabel() const
{
    if (!layout.isEmpty())
        return layout == QLatin1String("next") ? QStringLiteral("⇄") : QStringLiteral("⇄ ") + layout;
    QStringList labels;
    for (int code : codes)
        labels.append(keyLabelFromCode(code));
    const QString keys = labels.join(QLatin1Char('+'));
    if (text.isEmpty())
        return keys;
    const QString shown = text.size() > 16 ? text.left(15) + QStringLiteral("…") : text;
    if (codes.isEmpty())
        return shown;
    return shown + QLatin1Char(' ') + (codes == QList<int>{KEY_ENTER} ? QStringLiteral("↵") : keys);
}

double Layout::columns() const
{
    double result = 0;
    for (const Key &key : keys)
        result = std::max(result, key.x + key.w);
    return result;
}

double Layout::rows() const
{
    double result = 0;
    for (const Key &key : keys)
        result = std::max(result, key.y + key.h);
    return result;
}

namespace
{
void parseAction(Key &key, const QJsonValue &value, const QString &where, QString *error)
{
    Reader action(value.toObject(), where + QStringLiteral(", action"), error);
    const QJsonValue single = action.value(QStringLiteral("key"));
    const QJsonValue combo = action.value(QStringLiteral("combo"));
    const QJsonValue layout = action.value(QStringLiteral("layout"));
    const QJsonValue text = action.value(QStringLiteral("text"));
    action.finish();

    // Text can be followed by a key or a combo.
    const int others = int(!single.isUndefined()) + int(!combo.isUndefined()) + int(!layout.isUndefined());
    if (text.isUndefined() ? others != 1 : others > 1 || !layout.isUndefined()) {
        action.fail(QStringLiteral("needs exactly one of \"key\", \"combo\", \"text\" or \"layout\", "
                                   "or \"text\" with a \"key\" or \"combo\" to press after it"));
        return;
    }
    if (!text.isUndefined()) {
        key.text = text.toString();
        if (key.text.isEmpty() || key.text.size() > Key::MaxTextLength)
            action.fail(QStringLiteral("\"text\" must have 1 to %1 characters").arg(Key::MaxTextLength));
        else if (std::any_of(key.text.cbegin(), key.text.cend(), [](QChar c) { return c.category() == QChar::Other_Control; }))
            action.fail(QStringLiteral("\"text\" can't contain line breaks, tabs or other control characters"));
        if (others == 0)
            return;
    }
    if (!layout.isUndefined()) {
        key.layout = layout.toString();
        if (key.layout.isEmpty())
            action.fail(QStringLiteral("\"layout\" must be a layout name or \"next\""));
        return;
    }

    if (!combo.isUndefined() && combo.toArray().isEmpty()) {
        action.fail(QStringLiteral("\"combo\" must be a list of key names"));
        return;
    }
    const QJsonArray names = combo.isUndefined() ? QJsonArray{single} : combo.toArray();
    for (const QJsonValue &name : names) {
        const int code = keyCodeFromName(name.toString());
        if (code < 0)
            action.fail(QStringLiteral("unknown key \"%1\"").arg(name.toVariant().toString()));
        else
            key.codes.append(code);
    }
}
}

Layout Layout::parse(const QByteArray &json, const QString &id, QString *error)
{
    const std::optional<QJsonObject> object = parseObject(json, error);
    if (!object)
        return {};

    Layout layout;
    layout.id = id;
    Reader root(*object, QStringLiteral("layout"), error);
    layout.name = root.string(QStringLiteral("name"), id);
    layout.opacity = root.number(QStringLiteral("opacity"), layout.opacity, 0.05, 1);
    layout.idleOpacity = root.number(QStringLiteral("idleOpacity"), layout.idleOpacity, 0, 1);
    layout.idleDelayMs = int(root.number(QStringLiteral("idleDelayMs"), layout.idleDelayMs, 0, 3600000));
    const QJsonArray keys = root.value(QStringLiteral("keys")).toArray();
    root.finish();
    if (keys.isEmpty())
        root.fail(QStringLiteral("\"keys\" must be a list with at least one key"));

    for (qsizetype i = 0; i < keys.size(); ++i) {
        const QString where = QStringLiteral("key %1").arg(i + 1);
        Reader reader(keys.at(i).toObject(), where, error);
        Key key;
        key.x = reader.number(QStringLiteral("x"), 0, 0, 100);
        key.y = reader.number(QStringLiteral("y"), 0, 0, 100);
        key.w = reader.number(QStringLiteral("w"), 1, 0.25, 100);
        key.h = reader.number(QStringLiteral("h"), 1, 0.25, 100);
        key.label = reader.string(QStringLiteral("label"));
        key.shiftLabel = reader.string(QStringLiteral("shiftLabel"));
        const QJsonValue action = reader.value(QStringLiteral("action"));
        reader.finish();
        parseAction(key, action, where, error);
        layout.keys.append(key);
    }
    return error->isEmpty() ? layout : Layout{};
}

QByteArray Layout::toJson() const
{
    // By hand, to keep the fields in a readable order with a line per key.
    const auto quoted = [](const QString &text) {
        const QByteArray list = QJsonDocument(QJsonArray{text}).toJson(QJsonDocument::Compact);
        return list.sliced(1, list.size() - 2);
    };
    const auto number = [](double value) { return QByteArray::number(value, 'g', 6); };

    QByteArray json = "{\n  \"name\": " + quoted(name) + ",\n  \"opacity\": " + number(opacity)
        + ",\n  \"idleOpacity\": " + number(idleOpacity) + ",\n  \"idleDelayMs\": " + QByteArray::number(idleDelayMs)
        + ",\n  \"keys\": [";
    const char *separator = "\n";
    for (const Key &key : keys) {
        json += separator;
        separator = ",\n";
        json += "    {";
        if (!key.label.isEmpty())
            json += "\"label\": " + quoted(key.label) + ", ";
        if (!key.shiftLabel.isEmpty())
            json += "\"shiftLabel\": " + quoted(key.shiftLabel) + ", ";
        json += "\"x\": " + number(key.x) + ", \"y\": " + number(key.y);
        if (key.w != 1)
            json += ", \"w\": " + number(key.w);
        if (key.h != 1)
            json += ", \"h\": " + number(key.h);
        json += ", \"action\": {";
        if (!key.layout.isEmpty()) {
            json += "\"layout\": " + quoted(key.layout);
        } else if (!key.text.isEmpty()) {
            json += "\"text\": " + quoted(key.text);
            if (!key.codes.isEmpty())
                json += ", ";
        }
        if (key.codes.size() == 1) {
            json += "\"key\": " + quoted(keyNameFromCode(key.codes.first()));
        } else if (!key.codes.isEmpty() || !key.hasAction()) {
            QByteArrayList names;
            for (int code : key.codes)
                names.append(quoted(keyNameFromCode(code)));
            json += "\"combo\": [" + names.join(", ") + "]";
        }
        json += "}}";
    }
    return json + "\n  ]\n}\n";
}
