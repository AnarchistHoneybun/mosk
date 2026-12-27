#include "pointerdrag.h"

#include "relative-pointer-client-protocol.h"

#include <QGuiApplication>
#include <cstring>

PointerDrag::PointerDrag(QObject *parent)
    : QObject(parent)
{
    static const wl_registry_listener listener{global, globalRemove};
    if (auto *wayland = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>()) {
        m_registry = wl_display_get_registry(wayland->display());
        wl_registry_add_listener(m_registry, &listener, this);
    }
}

PointerDrag::~PointerDrag()
{
    stop();
    if (m_manager)
        zwp_relative_pointer_manager_v1_destroy(m_manager);
    if (m_registry)
        wl_registry_destroy(m_registry);
}

void PointerDrag::global(void *data, wl_registry *registry, uint32_t name, const char *interface, uint32_t)
{
    auto *self = static_cast<PointerDrag *>(data);
    if (strcmp(interface, zwp_relative_pointer_manager_v1_interface.name) == 0) {
        self->m_manager = static_cast<zwp_relative_pointer_manager_v1 *>(
            wl_registry_bind(registry, name, &zwp_relative_pointer_manager_v1_interface, 1));
    }
}

bool PointerDrag::start()
{
    static const zwp_relative_pointer_v1_listener listener{motion};
    stop();
    auto *wayland = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    if (!m_manager || !wayland || !wayland->pointer())
        return false;
    m_pointer = zwp_relative_pointer_manager_v1_get_relative_pointer(m_manager, wayland->pointer());
    zwp_relative_pointer_v1_add_listener(m_pointer, &listener, this);
    return true;
}

void PointerDrag::stop()
{
    if (m_pointer)
        zwp_relative_pointer_v1_destroy(m_pointer);
    m_pointer = nullptr;
}

void PointerDrag::motion(void *data, zwp_relative_pointer_v1 *, uint32_t, uint32_t, int32_t dx, int32_t dy, int32_t, int32_t)
{
    Q_EMIT static_cast<PointerDrag *>(data)->moved({wl_fixed_to_double(dx), wl_fixed_to_double(dy)});
}
