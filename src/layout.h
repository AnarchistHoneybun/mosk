#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

struct Key {
    QString label; // empty for the default one
    QString shiftLabel; // shown while Shift is armed
    // Position and size in key units: 1 is the width of a letter key.
    double x = 0;
    double y = 0;
    double w = 1;
    double h = 1;
    // One of these is set (none, for a new key in the editor). Text can also
    // have codes, which are pressed after it.
    QList<int> codes; // pressed in order, released in reverse
    QString layout; // layout to switch to, or "next"
    QString text; // to type, on one line

    static constexpr int MaxTextLength = 1000;
    bool hasAction() const { return !codes.isEmpty() || !layout.isEmpty() || !text.isEmpty(); }

    bool isModifier() const;
    QString defaultLabel() const;
    QString displayLabel() const { return label.isEmpty() ? defaultLabel() : label; }
    bool operator==(const Key &) const = default;
};

struct Layout {
    QString id; // file name without .json
    QString name;
    double opacity = 0.95;
    double idleOpacity = 0.3;
    int idleDelayMs = 2000;
    QList<Key> keys;

    double columns() const;
    double rows() const;

    // On failure, returns a layout without keys and sets `error`.
    bool operator==(const Layout &) const = default;

    QByteArray toJson() const;
    static Layout parse(const QByteArray &json, const QString &id, QString *error);
};

bool isModifierCode(int code);
