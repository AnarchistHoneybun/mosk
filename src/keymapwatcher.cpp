#include "keymapwatcher.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QGuiApplication>
#include <cstring>
#include <sys/mman.h>
#include <unistd.h>
#include <wayland-client.h>

namespace
{
const QString Service = QStringLiteral("org.kde.keyboard");
const QString Path = QStringLiteral("/Layouts");
const QString Interface = QStringLiteral("org.kde.KeyboardLayouts");
}

// Wayland callbacks. Version 1 of the seat is enough: it has the keymap, and
// no events beyond these.
struct KeymapListeners {
    static KeymapWatcher *self(void *data) { return static_cast<KeymapWatcher *>(data); }

    static void keymap(void *data, wl_keyboard *, uint32_t format, int fd, uint32_t size)
    {
        if (format == WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1) {
            void *map = mmap(nullptr, size, PROT_READ, MAP_PRIVATE, fd, 0);
            if (map != MAP_FAILED) {
                const char *text = static_cast<const char *>(map);
                const QByteArray copy(text, strnlen(text, size));
                munmap(map, size);
                self(data)->setKeymap(copy);
            }
        }
        close(fd);
    }
    static void enter(void *, wl_keyboard *, uint32_t, wl_surface *, wl_array *) {}
    static void leave(void *, wl_keyboard *, uint32_t, wl_surface *) {}
    static void key(void *, wl_keyboard *, uint32_t, uint32_t, uint32_t, uint32_t) {}
    static void modifiers(void *, wl_keyboard *, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) {}
    static void repeatInfo(void *, wl_keyboard *, int32_t, int32_t) {}

    static void capabilities(void *data, wl_seat *, uint32_t capabilities)
    {
        self(data)->setHasKeyboard(capabilities & WL_SEAT_CAPABILITY_KEYBOARD);
    }
    static void name(void *, wl_seat *, const char *) {}

    static void global(void *data, wl_registry *registry, uint32_t name, const char *interface, uint32_t)
    {
        static const wl_seat_listener listener{capabilities, KeymapListeners::name};
        KeymapWatcher *watcher = self(data);
        if (!watcher->m_seat && strcmp(interface, wl_seat_interface.name) == 0) {
            watcher->m_seat = static_cast<wl_seat *>(wl_registry_bind(registry, name, &wl_seat_interface, 1));
            wl_seat_add_listener(watcher->m_seat, &listener, watcher);
        }
    }
    static void globalRemove(void *, wl_registry *, uint32_t) {}
};

KeymapWatcher::KeymapWatcher(QObject *parent)
    : QObject(parent)
{
    static const wl_registry_listener listener{KeymapListeners::global, KeymapListeners::globalRemove};
    if (auto *wayland = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>()) {
        m_registry = wl_display_get_registry(wayland->display());
        wl_registry_add_listener(m_registry, &listener, this);
    }

    QDBusConnection bus = QDBusConnection::sessionBus();
    bus.connect(Service, Path, Interface, QStringLiteral("layoutChanged"), this, SLOT(setGroup(uint)));
    // At login, mosk may start before the service does.
    auto *service = new QDBusServiceWatcher(Service, bus, QDBusServiceWatcher::WatchForRegistration, this);
    connect(service, &QDBusServiceWatcher::serviceRegistered, this, &KeymapWatcher::queryGroup);
    queryGroup();
}

KeymapWatcher::~KeymapWatcher()
{
    if (m_keyboard)
        wl_keyboard_destroy(m_keyboard);
    if (m_seat)
        wl_seat_destroy(m_seat);
    if (m_registry)
        wl_registry_destroy(m_registry);
}

void KeymapWatcher::queryGroup()
{
    const auto call = QDBusConnection::sessionBus().asyncCall(
        QDBusMessage::createMethodCall(Service, Path, Interface, QStringLiteral("getLayout")));
    auto *watcher = new QDBusPendingCallWatcher(call, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        const QDBusPendingReply<uint> reply = *watcher;
        if (reply.isValid())
            setGroup(reply.value());
        watcher->deleteLater();
    });
}

void KeymapWatcher::setGroup(uint group)
{
    m_group = int(group);
    if (m_keymap)
        m_keymap->setGroup(m_group);
}

void KeymapWatcher::setKeymap(const QByteArray &text)
{
    auto keymap = Keymap::fromText(text);
    if (!keymap)
        return;
    keymap->setGroup(m_group);
    m_keymap = keymap;
    Q_EMIT changed(m_keymap);
}

void KeymapWatcher::setHasKeyboard(bool has)
{
    static const wl_keyboard_listener listener{KeymapListeners::keymap, KeymapListeners::enter, KeymapListeners::leave,
                                               KeymapListeners::key, KeymapListeners::modifiers, KeymapListeners::repeatInfo};
    if (has && !m_keyboard) {
        m_keyboard = wl_seat_get_keyboard(m_seat);
        wl_keyboard_add_listener(m_keyboard, &listener, this);
    } else if (!has && m_keyboard) {
        // Keep the last keymap: it's most likely still right.
        wl_keyboard_destroy(m_keyboard);
        m_keyboard = nullptr;
    }
}
