#include "keyrecorder.h"
#include "keysink.h"

#include <QKeyEvent>

void KeyRecorder::setRecording(bool recording)
{
    if (recording == m_recording)
        return;
    m_recording = recording;
    m_codes.clear();
    Q_EMIT recordingChanged();
}

bool KeyRecorder::eventFilter(QObject *, QEvent *event)
{
    if (!m_recording)
        return false;
    switch (event->type()) {
    case QEvent::ShortcutOverride:
        event->accept(); // or Ctrl+S would save instead of being recorded
        return true;
    case QEvent::KeyPress: {
        const auto *key = static_cast<QKeyEvent *>(event);
        const int code = int(key->nativeScanCode()) - 8; // XKB codes are evdev codes + 8
        if (!key->isAutoRepeat() && code >= 1 && code <= MaxKeyCode && !m_codes.contains(code))
            m_codes.append(code);
        return true;
    }
    case QEvent::KeyRelease: {
        // Ignore the release of the shortcut that started the recording.
        if (static_cast<QKeyEvent *>(event)->isAutoRepeat() || m_codes.isEmpty())
            return true;
        const QList<int> codes = m_codes;
        setRecording(false);
        Q_EMIT recorded(codes);
        return true;
    }
    case QEvent::FocusOut:
        setRecording(false);
        return false;
    default:
        return false;
    }
}
