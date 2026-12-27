#pragma once

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QString>
#include <memory>

struct xkb_keymap;

// Which keys type which characters on the current system keyboard layout.
class Keymap
{
public:
    // From an XKB keymap as text. Null if it is invalid.
    static std::shared_ptr<Keymap> fromText(const QByteArray &text);
    // From layout names, such as "us,de". For tests.
    static std::shared_ptr<Keymap> fromNames(const char *layouts, const char *variants = "");

    // Plasma's layouts are the keymap's groups, in the same order.
    void setGroup(int group);

    // The current layout's name, such as "English (US)".
    QString name() const { return m_name; }

    // The keys to press together for each character: modifiers, then the key.
    // Empty if a character isn't on the layout; `missing` is then that one.
    QList<QList<int>> strokes(const QString &text, QString *missing) const;

private:
    explicit Keymap(xkb_keymap *keymap);

    std::shared_ptr<xkb_keymap> m_keymap;
    QString m_name;
    QHash<char32_t, QList<int>> m_strokes;
};
