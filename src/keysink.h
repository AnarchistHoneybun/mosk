#pragma once

#include <QString>
#include <memory>

// Where key presses go. Codes are Linux evdev codes (KEY_*).
class KeySink
{
public:
    virtual ~KeySink() = default;
    virtual bool send(int code, bool down) = 0;
    virtual QString error() const { return {}; }
};

// A virtual keyboard created through /dev/uinput. If this process dies, the
// kernel removes the device and releases any key that was still down.
class UInputSink : public KeySink
{
public:
    UInputSink();
    ~UInputSink() override;
    bool send(int code, bool down) override;
    QString error() const override { return m_error; }

private:
    bool open();
    bool write(int type, int code, int value);

    int m_fd = -1;
    QString m_error;
};

// Prints key presses instead of sending them (MOSK_SINK=log).
class LogSink : public KeySink
{
public:
    bool send(int code, bool down) override;
};

std::unique_ptr<KeySink> createKeySink();

// The highest code that XKB clients can receive (evdev code + 8 <= 255).
constexpr int MaxKeyCode = 247;

int keyCodeFromName(const QString &name); // -1 if unknown
QString keyNameFromCode(int code);
// What to print on a key: "A", "Ctrl", "↑".
QString keyLabelFromCode(int code);
