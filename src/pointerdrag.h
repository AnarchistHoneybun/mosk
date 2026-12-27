#pragma once

#include <QObject>
#include <QPointF>

struct wl_registry;
struct zwp_relative_pointer_manager_v1;
struct zwp_relative_pointer_v1;

// Relative pointer motion while the panel is dragged. Normal motion events are
// relative to the panel, which moves under the pointer, so using them to move
// it makes it jitter.
class PointerDrag : public QObject
{
    Q_OBJECT

public:
    explicit PointerDrag(QObject *parent = nullptr);
    ~PointerDrag() override;

    bool start();
    void stop();
    bool active() const { return m_pointer; }

Q_SIGNALS:
    void moved(QPointF delta);

private:
    static void global(void *data, wl_registry *registry, uint32_t name, const char *interface, uint32_t version);
    static void globalRemove(void *, wl_registry *, uint32_t) {}
    static void motion(void *data, zwp_relative_pointer_v1 *, uint32_t, uint32_t, int32_t dx, int32_t dy, int32_t, int32_t);

    wl_registry *m_registry = nullptr;
    zwp_relative_pointer_manager_v1 *m_manager = nullptr;
    zwp_relative_pointer_v1 *m_pointer = nullptr;
};
