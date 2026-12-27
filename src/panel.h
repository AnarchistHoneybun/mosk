#pragma once

#include "keyengine.h"
#include "layoutstore.h"
#include "pointerdrag.h"

#include <QQuickView>
#include <QSettings>
#include <QVariantList>

namespace LayerShellQt
{
class Window;
}

// The keyboard window: a layer-shell surface that stays above everything,
// fullscreen windows included, and never takes keyboard focus.
class Panel : public QQuickView
{
    Q_OBJECT
    Q_PROPERTY(QVariantList keys READ keys NOTIFY layoutChanged)
    Q_PROPERTY(QString layoutName READ layoutName NOTIFY layoutChanged)
    Q_PROPERTY(double activeOpacity READ activeOpacity NOTIFY layoutChanged)
    Q_PROPERTY(double idleOpacity READ idleOpacity NOTIFY layoutChanged)
    Q_PROPERTY(int idleDelayMs READ idleDelayMs NOTIFY layoutChanged)
    Q_PROPERTY(double unit READ unit NOTIFY unitChanged)
    Q_PROPERTY(int padding READ padding CONSTANT)
    Q_PROPERTY(int headerHeight READ headerHeight CONSTANT)
    Q_PROPERTY(bool clickThrough READ clickThrough NOTIFY clickThroughChanged)
    Q_PROPERTY(QList<int> armed READ armed NOTIFY armedChanged)
    Q_PROPERTY(QList<int> locked READ locked NOTIFY armedChanged)
    Q_PROPERTY(bool shiftArmed READ shiftArmed NOTIFY armedChanged)

public:
    Panel(LayoutStore *store, KeyEngine *engine, QSettings *settings);

    QVariantList keys() const { return m_keys; }
    QString layoutId() const { return m_layout.id; }
    QString layoutName() const { return m_layout.name; }
    double activeOpacity() const { return m_layout.opacity; }
    double idleOpacity() const { return m_layout.idleOpacity; }
    int idleDelayMs() const { return m_layout.idleDelayMs; }
    double unit() const { return BaseUnit * m_scale; }
    int padding() const { return 6; }
    int headerHeight() const { return 22; }
    QList<int> armed() const { return m_engine->armed(); }
    QList<int> locked() const { return m_engine->locked(); }
    bool shiftArmed() const;
    bool clickThrough() const { return m_clickThrough; }

    bool setLayout(const QString &id);
    void setPanelVisible(bool visible);
    // Clicks go to whatever is behind the panel, except on the button that
    // ends this. Turning it on shows the panel; hiding the panel turns it off.
    void setClickThrough(bool enabled);
    // Goes below menus, and below fullscreen windows, until raised again.
    void setLowered(bool lowered);
    // Ends any click in progress, when its button release won't arrive.
    void cancelPress();

    Q_INVOKABLE void pressKey(int index, bool withShift);
    Q_INVOKABLE void releaseKey(int index);
    Q_INVOKABLE void cycleArmed(int modifier) { m_engine->cycleArmed(modifier); }
    Q_INVOKABLE void nextLayout();
    Q_INVOKABLE void hidePanel() { setPanelVisible(false); }
    Q_INVOKABLE void toggleClickThrough() { setClickThrough(!m_clickThrough); }
    // The part of the panel that takes clicks. Empty means all of it.
    Q_INVOKABLE void setInputArea(QRectF area);
    Q_INVOKABLE void startMove(QPointF grab);
    Q_INVOKABLE void endMove();
    Q_INVOKABLE void resizeToWidth(double width);
    Q_INVOKABLE void saveGeometry();

Q_SIGNALS:
    void layoutChanged();
    void unitChanged();
    void armedChanged();
    void clickThroughChanged(bool enabled);
    void panelVisibleChanged(bool visible);

protected:
    bool event(QEvent *event) override;

private:
    static constexpr double BaseUnit = 52;

    void useLayout(const Layout &layout);
    void reloadLayout();
    void setPanelScale(double scale);
    void moveTo(QPointF position);
    void fitToScreen();
    void followScreen(QScreen *screen);
    QSize panelSize(double scale) const;
    QSize screenSize() const;

    LayoutStore *m_store;
    KeyEngine *m_engine;
    QSettings *m_settings;
    LayerShellQt::Window *m_layer;
    PointerDrag m_drag;
    Layout m_layout;
    QVariantList m_keys;
    double m_scale = 1;
    QPointF m_position;
    QPointF m_grab; // pointer position on the screen while dragging
    QPointF m_grabOffset; // and on the panel
    bool m_placed = false;
    bool m_clickThrough = false;
};
