#pragma once

#include "layoutstore.h"

#include <QAbstractListModel>
#include <QVariantMap>
#include <functional>

// The layout being edited, as a model of its keys, with selection and undo.
class Editor : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(QVariantList layouts READ layouts NOTIFY layoutsChanged)
    Q_PROPERTY(QString layoutId READ layoutId NOTIFY changed)
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY changed)
    Q_PROPERTY(double opacity READ opacity WRITE setOpacity NOTIFY changed)
    Q_PROPERTY(double idleOpacity READ idleOpacity WRITE setIdleOpacity NOTIFY changed)
    Q_PROPERTY(int idleDelayMs READ idleDelayMs WRITE setIdleDelayMs NOTIFY changed)
    Q_PROPERTY(double columns READ columns NOTIFY changed)
    Q_PROPERTY(double rows READ rows NOTIFY changed)
    Q_PROPERTY(bool dirty READ dirty NOTIFY changed)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY changed)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY changed)
    Q_PROPERTY(bool overlapping READ overlapping NOTIFY changed)
    Q_PROPERTY(int selectionCount READ selectionCount NOTIFY changed)
    // The key selected last: the one that the side panel shows.
    Q_PROPERTY(QVariantMap key READ key NOTIFY changed)
    Q_PROPERTY(QVariantList keyChoices READ keyChoices CONSTANT)

public:
    enum Role { LabelRole = Qt::UserRole, XRole, YRole, WidthRole, HeightRole, SelectedRole, OverlapsRole, UnassignedRole };
    static constexpr double Grid = 0.25;

    explicit Editor(LayoutStore *store, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    const Layout &layout() const { return m_state.layout; }
    QVariantList layouts() const;
    QString layoutId() const { return m_state.layout.id; }
    QString name() const { return m_state.layout.name; }
    double opacity() const { return m_state.layout.opacity; }
    double idleOpacity() const { return m_state.layout.idleOpacity; }
    int idleDelayMs() const { return m_state.layout.idleDelayMs; }
    double columns() const { return m_state.layout.columns(); }
    double rows() const { return m_state.layout.rows(); }
    bool dirty() const { return m_state.layout != m_saved; }
    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }
    bool overlapping() const { return m_overlaps.contains(true); }
    int selectionCount() const { return m_state.selection.size(); }
    QVariantMap key() const;
    QVariantList keyChoices() const;

    void setName(const QString &name);
    void setOpacity(double opacity);
    void setIdleOpacity(double opacity);
    void setIdleDelayMs(int delay);

    Q_INVOKABLE bool open(const QString &id);
    Q_INVOKABLE void create(const QString &name, bool copyCurrent);
    Q_INVOKABLE bool save();
    // Deletes the user's file: back to the built-in layout if there is one.
    Q_INVOKABLE void removeUserFile();
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();

    Q_INVOKABLE void select(int index, bool extend = false);
    Q_INVOKABLE void selectAll();
    Q_INVOKABLE void clearSelection();

    Q_INVOKABLE void addKey();
    Q_INVOKABLE void addKeyAt(double x, double y);
    Q_INVOKABLE void duplicateSelection();
    Q_INVOKABLE void removeSelection();
    Q_INVOKABLE void nudge(double dx, double dy);
    Q_INVOKABLE void nudgeSize(double dw, double dh);

    // While dragging, distances are from where the drag started. A whole drag
    // is one step to undo.
    Q_INVOKABLE void beginDrag();
    Q_INVOKABLE void dragMove(double dx, double dy);
    Q_INVOKABLE void dragResize(double dw, double dh);
    Q_INVOKABLE void endDrag();

    // These change the key selected last.
    Q_INVOKABLE void setLabel(const QString &label);
    Q_INVOKABLE void setShiftLabel(const QString &label);
    Q_INVOKABLE void setSize(double w, double h);
    Q_INVOKABLE void setCodes(const QList<int> &codes);
    Q_INVOKABLE void setMainKey(int code); // keeps the modifiers sent with it
    Q_INVOKABLE void setSentModifier(int modifier, bool sent);
    Q_INVOKABLE void setText(const QString &text); // keeps what is pressed after it
    Q_INVOKABLE void setEnterAfterText(bool enter);
    Q_INVOKABLE void clearAction();
    Q_INVOKABLE void setTargetLayout(const QString &layout);

Q_SIGNALS:
    void changed();
    void layoutsChanged();
    void failed(const QString &message);

private:
    struct State {
        Layout layout;
        QList<int> selection;
    };

    void load(const Layout &layout, bool saved);
    // Edits with the same tag in a row, such as typing, are one step to undo.
    void edit(const std::function<void(State &)> &change, const QString &tag = {});
    void editCurrent(const std::function<void(Key &)> &change, const QString &tag = {});
    void setState(const State &state);
    void pushUndo(const State &state);

    LayoutStore *m_store;
    State m_state;
    State m_dragStart;
    bool m_dragging = false;
    Layout m_saved;
    QList<State> m_undo;
    QList<State> m_redo;
    QString m_lastTag;
    QList<bool> m_overlaps;
};
