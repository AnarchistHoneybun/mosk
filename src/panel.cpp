#include "panel.h"

#include <LayerShellQt/Window>
#include <QGuiApplication>
#include <QQmlContext>
#include <QQuickItem>
#include <QScreen>
#include <algorithm>
#include <cmath>
#include <linux/input-event-codes.h>

using LayerWindow = LayerShellQt::Window;

Panel::Panel(LayoutStore *store, KeyEngine *engine, QSettings *settings)
    : m_store(store), m_engine(engine), m_settings(settings), m_layer(LayerWindow::get(this))
{
    setFlags(Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus);
    setColor(Qt::transparent);
    setResizeMode(QQuickView::SizeRootObjectToView);

    m_layer->setLayer(LayerWindow::LayerOverlay);
    m_layer->setKeyboardInteractivity(LayerWindow::KeyboardInteractivityNone);
    m_layer->setAnchors(LayerWindow::Anchors(LayerWindow::AnchorTop | LayerWindow::AnchorLeft));
    // Position relative to the whole screen, ignoring Plasma's panels.
    m_layer->setExclusiveZone(-1);
    m_layer->setScope(QStringLiteral("mosk"));
    m_layer->setCloseOnDismissed(false);

    connect(m_store, &LayoutStore::changed, this, &Panel::reloadLayout);
    connect(m_engine, &KeyEngine::armedChanged, this, &Panel::armedChanged);
    connect(&m_drag, &PointerDrag::moved, this, [this](QPointF delta) {
        // Follow the pointer, which stops at the edges of the screen, even
        // where the panel itself can't.
        const QSize screen = screenSize();
        m_grab = {std::clamp(m_grab.x() + delta.x(), 0.0, double(screen.width())),
                  std::clamp(m_grab.y() + delta.y(), 0.0, double(screen.height()))};
        moveTo(m_grab - m_grabOffset);
    });
    connect(qGuiApp, &QGuiApplication::primaryScreenChanged, this, &Panel::followScreen);

    rootContext()->setContextProperty(QStringLiteral("panel"), this);
}

bool Panel::shiftArmed() const
{
    return armed().contains(KEY_LEFTSHIFT) || armed().contains(KEY_RIGHTSHIFT);
}

bool Panel::setLayout(const QString &id)
{
    if (!m_store->contains(id))
        return false;
    m_engine->release();
    m_engine->disarmAll();
    useLayout(m_store->layout(id));
    m_settings->setValue(QStringLiteral("layout"), id);
    return true;
}

void Panel::reloadLayout()
{
    if (m_store->contains(m_layout.id)) {
        m_engine->release();
        useLayout(m_store->layout(m_layout.id));
    } else if (!m_layout.id.isEmpty()) {
        setLayout(m_store->next(m_layout.id));
    }
}

void Panel::useLayout(const Layout &layout)
{
    const bool sameLayout = layout.id == m_layout.id;
    const QSize oldSize = panelSize(m_scale);
    m_layout = layout;
    m_keys.clear();
    for (const Key &key : layout.keys) {
        m_keys.append(QVariantMap{
            {QStringLiteral("label"), key.displayLabel()},
            {QStringLiteral("shiftLabel"), key.shiftLabel},
            {QStringLiteral("x"), key.x},
            {QStringLiteral("y"), key.y},
            {QStringLiteral("w"), key.w},
            {QStringLiteral("h"), key.h},
            {QStringLiteral("modifier"), key.isModifier() ? key.codes.first() : 0},
        });
    }

    if (!sameLayout) {
        const QString group = QStringLiteral("panel-%1/").arg(layout.id);
        m_scale = std::clamp(m_settings->value(group + QStringLiteral("scale"), 1.0).toDouble(), 0.5, 3.0);
        const QSize screen = screenSize();
        const QSize size = panelSize(m_scale);
        if (m_settings->contains(group + QStringLiteral("x"))) {
            m_position = {m_settings->value(group + QStringLiteral("x")).toDouble(),
                          m_settings->value(group + QStringLiteral("y")).toDouble()};
        } else if (!m_placed) {
            m_position = QPointF(screen.width() - size.width() - 40, screen.height() - size.height() - 80);
        } else {
            // Keep the corner that is nearest to a corner of the screen.
            if (m_position.x() + oldSize.width() / 2.0 > screen.width() / 2.0)
                m_position.rx() += oldSize.width() - size.width();
            if (m_position.y() + oldSize.height() / 2.0 > screen.height() / 2.0)
                m_position.ry() += oldSize.height() - size.height();
        }
        m_placed = true;
    }
    fitToScreen();
    Q_EMIT layoutChanged();
}

QSize Panel::panelSize(double scale) const
{
    return {int(std::ceil(m_layout.columns() * BaseUnit * scale)) + 2 * padding(),
            int(std::ceil(m_layout.rows() * BaseUnit * scale)) + 2 * padding() + headerHeight()};
}

QSize Panel::screenSize() const
{
    return screen() ? screen()->size() : QSize(1920, 1080);
}

void Panel::setPanelScale(double scale)
{
    if (m_layout.keys.isEmpty())
        return;
    const QSize available = screenSize();
    scale = std::clamp(scale, 0.5, 3.0);
    scale = std::min({scale,
                      (available.width() - 2.0 * padding() - 1) / (m_layout.columns() * BaseUnit),
                      (available.height() - 2.0 * padding() - headerHeight() - 1) / (m_layout.rows() * BaseUnit)});
    m_scale = scale;
    resize(panelSize(scale));
    Q_EMIT unitChanged();
}

void Panel::fitToScreen()
{
    setPanelScale(m_scale);
    moveTo(m_position);
}

void Panel::moveTo(QPointF position)
{
    const QSize available = screenSize();
    const QSize size = panelSize(m_scale);
    m_position = {std::clamp(position.x(), 0.0, std::max(0.0, double(available.width() - size.width()))),
                  std::clamp(position.y(), 0.0, std::max(0.0, double(available.height() - size.height())))};
    const QPoint rounded = m_position.toPoint();
    m_layer->setMargins(QMargins(rounded.x(), rounded.y(), 0, 0));
    // The new margins apply with the next frame, so make sure there is one.
    update();
}

void Panel::followScreen(QScreen *screen)
{
    if (!screen)
        return;
    // A layer surface can't change screens, so it has to be shown again.
    const bool wasVisible = isVisible();
    hide();
    setScreen(screen);
    fitToScreen();
    setVisible(wasVisible);
}

void Panel::startMove(QPointF grab)
{
    m_grabOffset = grab;
    m_grab = m_position + grab;
    if (!m_drag.start())
        qWarning("mosk: the compositor doesn't support relative pointer motion; cannot move the panel");
}

void Panel::endMove()
{
    m_drag.stop();
    saveGeometry();
}

void Panel::resizeToWidth(double width)
{
    setPanelScale((width - 2 * padding()) / (m_layout.columns() * BaseUnit));
}

void Panel::saveGeometry()
{
    moveTo(m_position);
    const QString group = QStringLiteral("panel-%1/").arg(m_layout.id);
    m_settings->setValue(group + QStringLiteral("scale"), m_scale);
    m_settings->setValue(group + QStringLiteral("x"), qRound(m_position.x()));
    m_settings->setValue(group + QStringLiteral("y"), qRound(m_position.y()));
}

void Panel::setPanelVisible(bool visible)
{
    if (visible == isVisible())
        return;
    if (!visible) {
        m_engine->release();
        m_engine->disarmAll();
        m_drag.stop();
        setClickThrough(false);
    }
    setLowered(false);
    setVisible(visible);
    Q_EMIT panelVisibleChanged(visible);
}

void Panel::setClickThrough(bool enabled)
{
    if (enabled == m_clickThrough)
        return;
    if (enabled) {
        cancelPress();
        m_engine->disarmAll();
        setPanelVisible(true);
    }
    m_clickThrough = enabled;
    Q_EMIT clickThroughChanged(enabled);
}

void Panel::setInputArea(QRectF area)
{
    // On Wayland this limits only the clicks, not what is drawn.
    setMask(area.isEmpty() ? QRegion() : QRegion(area.toAlignedRect()));
    // It applies with the next frame, so make sure there is one.
    update();
}

void Panel::setLowered(bool lowered)
{
    m_layer->setLayer(lowered ? LayerWindow::LayerTop : LayerWindow::LayerOverlay);
    update();
}

void Panel::pressKey(int index, bool withShift)
{
    if (index < 0 || index >= m_layout.keys.size())
        return;
    const Key &key = m_layout.keys.at(index);
    if (key.layout.isEmpty())
        m_engine->press(key, withShift);
}

void Panel::releaseKey(int index)
{
    m_engine->release();
    if (index < 0 || index >= m_layout.keys.size())
        return;
    const QString target = m_layout.keys.at(index).layout;
    if (target.isEmpty())
        return;
    // Switching replaces the key that is handling this click, so do it after.
    QMetaObject::invokeMethod(this, [this, target] {
        if (target == QLatin1String("next"))
            nextLayout();
        else if (!setLayout(target))
            qWarning("mosk: no layout named \"%s\"", qPrintable(target));
    }, Qt::QueuedConnection);
}

void Panel::nextLayout()
{
    setLayout(m_store->next(m_layout.id));
}

void Panel::cancelPress()
{
    m_engine->release();
    // Tells the key, or whatever else was clicked, that the click is over.
    if (QQuickItem *item = mouseGrabberItem())
        item->ungrabMouse();
}

bool Panel::event(QEvent *event)
{
    // While a button is down the pointer stays with the panel, so if it leaves
    // anyway, the compositor took it away (to lock the screen, for example).
    if (event->type() == QEvent::Hide || event->type() == QEvent::Leave)
        cancelPress();
    return QQuickView::event(event);
}
