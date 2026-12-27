#pragma once

#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <optional>

// For the layout and theme files.
inline std::optional<QJsonObject> parseObject(const QByteArray &json, QString *error)
{
    error->clear();
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        const auto line = json.left(parseError.offset).count('\n') + 1;
        *error = QStringLiteral("line %1: %2").arg(line).arg(parseError.errorString());
        return {};
    }
    if (!document.isObject()) {
        *error = QStringLiteral("the file must contain a JSON object");
        return {};
    }
    return document.object();
}

// Reads typed fields from an object. Keeps the first error, and reports
// unknown fields, which are usually typos.
class Reader
{
public:
    Reader(const QJsonObject &object, const QString &where, QString *error)
        : m_object(object), m_where(where), m_error(error)
    {
    }

    void fail(const QString &message)
    {
        if (m_error->isEmpty())
            *m_error = m_where + QStringLiteral(": ") + message;
    }

    double number(const QString &field, double fallback, double min, double max)
    {
        m_known.insert(field);
        const QJsonValue value = m_object.value(field);
        if (value.isUndefined())
            return fallback;
        if (!value.isDouble() || value.toDouble() < min || value.toDouble() > max) {
            fail(QStringLiteral("\"%1\" must be a number from %2 to %3").arg(field).arg(min).arg(max));
            return fallback;
        }
        return value.toDouble();
    }

    QString string(const QString &field, const QString &fallback = {})
    {
        m_known.insert(field);
        const QJsonValue value = m_object.value(field);
        if (value.isUndefined())
            return fallback;
        if (!value.isString())
            fail(QStringLiteral("\"%1\" must be a string").arg(field));
        return value.toString();
    }

    QJsonValue value(const QString &field)
    {
        m_known.insert(field);
        return m_object.value(field);
    }

    void finish()
    {
        for (const QString &field : m_object.keys()) {
            if (!m_known.contains(field))
                fail(QStringLiteral("unknown field \"%1\"").arg(field));
        }
    }

private:
    QJsonObject m_object;
    QString m_where;
    QString *m_error;
    QSet<QString> m_known;
};
