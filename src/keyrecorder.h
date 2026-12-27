#pragma once

#include <QList>
#include <QObject>

// Records a key or shortcut pressed on the real keyboard in a window.
class KeyRecorder : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool recording READ recording NOTIFY recordingChanged)

public:
    using QObject::QObject;
    void watch(QObject *window) { window->installEventFilter(this); }

    bool recording() const { return m_recording; }
    Q_INVOKABLE void start() { setRecording(true); }
    Q_INVOKABLE void stop() { setRecording(false); }

Q_SIGNALS:
    void recordingChanged();
    void recorded(const QList<int> &codes);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void setRecording(bool recording);

    bool m_recording = false;
    QList<int> m_codes;
};
