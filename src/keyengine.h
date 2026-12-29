#pragma once

#include "keymap.h"
#include "keysink.h"
#include "layout.h"

#include <QObject>
#include <QTimer>

// Turns clicks on keys into key presses, and keeps track of armed modifiers.
class KeyEngine : public QObject
{
    Q_OBJECT

public:
    explicit KeyEngine(std::unique_ptr<KeySink> sink, QObject *parent = nullptr);
    ~KeyEngine() override;

    // Clicks the key together with any armed modifiers. Those that aren't
    // locked are then disarmed. Plain and Shift keys stay down until release(), so they
    // repeat. Other shortcuts are sent at once: one that locks the screen or
    // changes windows could otherwise leave its key held down there.
    //
    // A key with text types it, without any modifiers, and then presses its
    // codes, if it has any. Until that is done,
    // other clicks do nothing: they would end up in the middle of it.
    void press(const Key &key, bool withShift = false);
    void release();
    // Drops the text that hasn't been typed yet.
    void stopTyping();
    bool typing() const { return !m_pending.isEmpty(); }

    void setKeymap(const std::shared_ptr<Keymap> &keymap) { m_keymap = keymap; }

    // Off, armed for the next key, locked until turned off, off again.
    void cycleArmed(int modifier);
    void disarmAll();
    QList<int> armed() const { return m_armed; } // includes the locked ones
    QList<int> locked() const { return m_locked; }
    QString sinkError() const { return m_sink->error(); }

Q_SIGNALS:
    void armedChanged();
    void sendFailed(const QString &error);

private:
    void send(int code, bool down);
    void type(const Key &key);
    void typeNext();
    void disarmUnlocked();

    std::unique_ptr<KeySink> m_sink;
    QList<int> m_armed;
    QList<int> m_locked;
    QList<int> m_down;
    std::shared_ptr<Keymap> m_keymap;
    QList<QList<int>> m_pending;
    QTimer m_typeTimer;
};
