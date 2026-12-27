#pragma once

#include "keymap.h"

#include <QObject>

struct wl_keyboard;
struct wl_registry;
struct wl_seat;

// Follows the system's keyboard layout. The compositor sends the keymap even
// to clients without focus, but not which of its layouts is active, so that
// comes from Plasma.
class KeymapWatcher : public QObject
{
    Q_OBJECT

public:
    explicit KeymapWatcher(QObject *parent = nullptr);
    ~KeymapWatcher() override;

Q_SIGNALS:
    void changed(const std::shared_ptr<Keymap> &keymap);

private Q_SLOTS:
    void setGroup(uint group);

private:
    friend struct KeymapListeners;

    void queryGroup();
    void setKeymap(const QByteArray &text);
    void setHasKeyboard(bool has);

    wl_registry *m_registry = nullptr;
    wl_seat *m_seat = nullptr;
    wl_keyboard *m_keyboard = nullptr;
    std::shared_ptr<Keymap> m_keymap;
    int m_group = 0;
};
