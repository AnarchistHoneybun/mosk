#include "keysink.h"

#include <QHash>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <libevdev/libevdev.h>
#include <linux/uinput.h>
#include <sys/ioctl.h>
#include <unistd.h>

UInputSink::UInputSink()
{
    open();
}

UInputSink::~UInputSink()
{
    if (m_fd >= 0) {
        ioctl(m_fd, UI_DEV_DESTROY);
        close(m_fd);
    }
}

bool UInputSink::open()
{
    const int fd = ::open("/dev/uinput", O_WRONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) {
        m_error = QStringLiteral("Cannot open /dev/uinput: %1").arg(QString::fromLocal8Bit(strerror(errno)));
        return false;
    }

    bool ok = ioctl(fd, UI_SET_EVBIT, EV_KEY) == 0;
    for (int code = 1; ok && code <= MaxKeyCode; ++code)
        ok = ioctl(fd, UI_SET_KEYBIT, code) == 0;

    uinput_setup setup{};
    setup.id.bustype = BUS_VIRTUAL;
    setup.id.vendor = 0x6d6f;
    setup.id.product = 0x736b;
    setup.id.version = 1;
    strncpy(setup.name, "mosk virtual keyboard", sizeof(setup.name) - 1);
    ok = ok && ioctl(fd, UI_DEV_SETUP, &setup) == 0 && ioctl(fd, UI_DEV_CREATE) == 0;
    if (!ok) {
        m_error = QStringLiteral("Cannot create the virtual keyboard: %1").arg(QString::fromLocal8Bit(strerror(errno)));
        close(fd);
        return false;
    }
    m_fd = fd;
    m_error.clear();
    return true;
}

bool UInputSink::write(int type, int code, int value)
{
    input_event event{};
    event.type = type;
    event.code = code;
    event.value = value;
    if (::write(m_fd, &event, sizeof(event)) == sizeof(event))
        return true;
    m_error = QStringLiteral("Cannot send a key: %1").arg(QString::fromLocal8Bit(strerror(errno)));
    return false;
}

bool UInputSink::send(int code, bool down)
{
    // Access may have been granted since the last try. The compositor needs a
    // moment to pick up a new device, so this first key may be lost.
    if (m_fd < 0 && !open())
        return false;
    return write(EV_KEY, code, down ? 1 : 0) && write(EV_SYN, SYN_REPORT, 0);
}

bool LogSink::send(int code, bool down)
{
    fprintf(stderr, "key %s %s\n", qPrintable(keyNameFromCode(code)), down ? "down" : "up");
    return true;
}

std::unique_ptr<KeySink> createKeySink()
{
    if (qgetenv("MOSK_SINK") == "log")
        return std::make_unique<LogSink>();
    return std::make_unique<UInputSink>();
}

int keyCodeFromName(const QString &name)
{
    const int code = libevdev_event_code_from_name(EV_KEY, name.toLatin1().constData());
    return code >= 1 && code <= MaxKeyCode ? code : -1;
}

QString keyNameFromCode(int code)
{
    return QString::fromLatin1(libevdev_event_code_get_name(EV_KEY, code));
}

QString keyLabelFromCode(int code)
{
    static const QHash<int, QString> labels{
        {KEY_GRAVE, "`"}, {KEY_MINUS, "-"}, {KEY_EQUAL, "="}, {KEY_LEFTBRACE, "["}, {KEY_RIGHTBRACE, "]"},
        {KEY_BACKSLASH, "\\"}, {KEY_SEMICOLON, ";"}, {KEY_APOSTROPHE, "'"}, {KEY_COMMA, ","}, {KEY_DOT, "."},
        {KEY_SLASH, "/"}, {KEY_UP, "↑"}, {KEY_DOWN, "↓"}, {KEY_LEFT, "←"}, {KEY_RIGHT, "→"},
        {KEY_LEFTSHIFT, "Shift"}, {KEY_RIGHTSHIFT, "Shift"}, {KEY_LEFTCTRL, "Ctrl"}, {KEY_RIGHTCTRL, "Ctrl"},
        {KEY_LEFTALT, "Alt"}, {KEY_RIGHTALT, "Alt"}, {KEY_LEFTMETA, "Super"}, {KEY_RIGHTMETA, "Super"},
        {KEY_CAPSLOCK, "Caps"}, {KEY_SYSRQ, "PrtSc"}, {KEY_PAGEUP, "PgUp"}, {KEY_PAGEDOWN, "PgDn"},
        {KEY_COMPOSE, "Menu"}, {KEY_DELETE, "Del"}, {KEY_INSERT, "Ins"}, {KEY_VOLUMEUP, "Vol +"},
        {KEY_VOLUMEDOWN, "Vol −"}, {KEY_PLAYPAUSE, "Play"}, {KEY_NEXTSONG, "Next"}, {KEY_PREVIOUSSONG, "Prev"},
    };
    if (const auto it = labels.find(code); it != labels.end())
        return it.value();
    const QString name = keyNameFromCode(code).mid(4); // without KEY_
    return name.size() > 1 && !name.at(1).isDigit() ? name.at(0) + name.mid(1).toLower() : name;
}
