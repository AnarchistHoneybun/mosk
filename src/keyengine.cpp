#include "keyengine.h"

#include <algorithm>
#include <linux/input-event-codes.h>

KeyEngine::KeyEngine(std::unique_ptr<KeySink> sink, QObject *parent)
    : QObject(parent), m_sink(std::move(sink))
{
    // Not all at once: long text could overflow the kernel's event queue, and
    // some apps lose keys that arrive too fast.
    m_typeTimer.setInterval(8);
    connect(&m_typeTimer, &QTimer::timeout, this, &KeyEngine::typeNext);
}

KeyEngine::~KeyEngine()
{
    release();
}

void KeyEngine::send(int code, bool down)
{
    if (!m_sink->send(code, down))
        Q_EMIT sendFailed(m_sink->error());
}

void KeyEngine::press(const Key &key, bool withShift)
{
    if (typing())
        return;
    release();
    if (!key.text.isEmpty()) {
        type(key);
        disarmUnlocked();
        return;
    }
    QList<int> codes = m_armed;
    if (withShift && !codes.contains(KEY_LEFTSHIFT) && !codes.contains(KEY_RIGHTSHIFT))
        codes.append(KEY_LEFTSHIFT);
    for (int code : key.codes) {
        if (!codes.contains(code))
            codes.append(code);
    }

    for (int code : codes) {
        m_down.append(code);
        send(code, true);
    }
    const bool canHold = std::none_of(codes.begin(), codes.end(), [](int code) {
        return isModifierCode(code) && code != KEY_LEFTSHIFT && code != KEY_RIGHTSHIFT;
    });
    if (!canHold || key.isModifier())
        release();
    disarmUnlocked();
}

void KeyEngine::disarmUnlocked()
{
    if (m_armed == m_locked)
        return;
    m_armed = m_locked;
    Q_EMIT armedChanged();
}

void KeyEngine::type(const Key &key)
{
    if (!m_keymap) {
        Q_EMIT sendFailed(tr("The system keyboard layout isn't known, so text can't be typed."));
        return;
    }
    // Half a command could do harm, so type all of it or nothing.
    QString missing;
    m_pending = m_keymap->strokes(key.text, &missing);
    if (!missing.isEmpty()) {
        // "English (US)", without brackets inside brackets.
        const QString name = m_keymap->name().remove(QLatin1Char('(')).remove(QLatin1Char(')'));
        Q_EMIT sendFailed(tr("Your system keyboard (%1) has no key for \"%2\".").arg(name, missing));
        return;
    }
    if (!key.codes.isEmpty())
        m_pending.append(key.codes);
    typeNext();
    m_typeTimer.start();
}

void KeyEngine::typeNext()
{
    if (m_pending.isEmpty()) {
        m_typeTimer.stop();
        return;
    }
    const QList<int> stroke = m_pending.takeFirst();
    for (int code : stroke)
        send(code, true);
    for (auto it = stroke.crbegin(); it != stroke.crend(); ++it)
        send(*it, false);
}

void KeyEngine::stopTyping()
{
    m_pending.clear();
    m_typeTimer.stop();
}

void KeyEngine::release()
{
    while (!m_down.isEmpty())
        send(m_down.takeLast(), false);
}

void KeyEngine::cycleArmed(int modifier)
{
    if (!m_armed.contains(modifier)) {
        m_armed.append(modifier);
    } else if (!m_locked.contains(modifier)) {
        m_locked.append(modifier);
    } else {
        m_armed.removeOne(modifier);
        m_locked.removeOne(modifier);
    }
    Q_EMIT armedChanged();
}

void KeyEngine::disarmAll()
{
    if (m_armed.isEmpty())
        return;
    m_armed.clear();
    m_locked.clear();
    Q_EMIT armedChanged();
}
