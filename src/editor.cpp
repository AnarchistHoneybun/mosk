#include "editor.h"
#include "keysink.h"

#include <algorithm>
#include <cmath>
#include <linux/input-event-codes.h>

namespace
{
double snap(double value)
{
    return std::round(value / Editor::Grid) * Editor::Grid;
}

bool overlap(const Key &a, const Key &b)
{
    constexpr double tolerance = 0.001;
    return a.x < b.x + b.w - tolerance && b.x < a.x + a.w - tolerance && a.y < b.y + b.h - tolerance
        && b.y < a.y + a.h - tolerance;
}

// The left and right versions of a modifier are the same to a shortcut.
int leftModifier(int code)
{
    switch (code) {
    case KEY_RIGHTSHIFT:
        return KEY_LEFTSHIFT;
    case KEY_RIGHTCTRL:
        return KEY_LEFTCTRL;
    case KEY_RIGHTMETA:
        return KEY_LEFTMETA;
    }
    return code; // right Alt is AltGr, a different key
}
}

Editor::Editor(LayoutStore *store, QObject *parent)
    : QAbstractListModel(parent), m_store(store)
{
    connect(m_store, &LayoutStore::changed, this, &Editor::layoutsChanged);
}

int Editor::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_state.layout.keys.size();
}

QHash<int, QByteArray> Editor::roleNames() const
{
    return {{LabelRole, "label"}, {XRole, "keyX"}, {YRole, "keyY"}, {WidthRole, "keyWidth"}, {HeightRole, "keyHeight"},
            {SelectedRole, "selected"}, {OverlapsRole, "overlaps"}, {UnassignedRole, "unassigned"}};
}

QVariant Editor::data(const QModelIndex &index, int role) const
{
    if (index.row() < 0 || index.row() >= rowCount())
        return {};
    const Key &key = m_state.layout.keys.at(index.row());
    switch (role) {
    case LabelRole:
        return key.displayLabel();
    case XRole:
        return key.x;
    case YRole:
        return key.y;
    case WidthRole:
        return key.w;
    case HeightRole:
        return key.h;
    case SelectedRole:
        return m_state.selection.contains(index.row());
    case OverlapsRole:
        return m_overlaps.value(index.row());
    case UnassignedRole:
        return !key.hasAction();
    }
    return {};
}

QVariantList Editor::layouts() const
{
    QVariantList result;
    for (const QString &id : m_store->ids()) {
        result.append(QVariantMap{{QStringLiteral("id"), id},
                                  {QStringLiteral("name"), m_store->layout(id).name},
                                  {QStringLiteral("builtin"), m_store->isBuiltin(id)},
                                  {QStringLiteral("user"), m_store->isUser(id)}});
    }
    return result;
}

QVariantMap Editor::key() const
{
    if (m_state.selection.isEmpty())
        return {};
    const Key &key = m_state.layout.keys.at(m_state.selection.last());
    QVariantList modifiers;
    for (qsizetype i = 0; i + 1 < key.codes.size(); ++i)
        modifiers.append(leftModifier(key.codes.at(i)));
    QStringList sends;
    for (int code : key.codes)
        sends.append(keyLabelFromCode(code));
    return {
        {QStringLiteral("label"), key.label},
        {QStringLiteral("defaultLabel"), key.defaultLabel()},
        {QStringLiteral("shiftLabel"), key.shiftLabel},
        {QStringLiteral("w"), key.w},
        {QStringLiteral("h"), key.h},
        {QStringLiteral("main"), key.codes.isEmpty() ? 0 : key.codes.last()},
        {QStringLiteral("modifiers"), modifiers},
        {QStringLiteral("sends"), sends.join(QStringLiteral(" + "))},
        {QStringLiteral("layout"), key.layout},
        {QStringLiteral("text"), key.text},
        {QStringLiteral("index"), m_state.selection.last()},
    };
}

QVariantList Editor::keyChoices() const
{
    QVariantList result;
    for (int code = 1; code <= MaxKeyCode; ++code) {
        const QString name = keyNameFromCode(code);
        if (name.isEmpty())
            continue;
        result.append(QVariantMap{{QStringLiteral("code"), code},
                                  {QStringLiteral("name"), name.mid(4).toLower()},
                                  {QStringLiteral("label"), keyLabelFromCode(code)}});
    }
    return result;
}

void Editor::setState(const State &state)
{
    const bool sameCount = state.layout.keys.size() == m_state.layout.keys.size();
    if (!sameCount)
        beginResetModel();
    m_state = state;
    const QList<Key> &keys = m_state.layout.keys;
    m_overlaps = QList<bool>(keys.size(), false);
    for (qsizetype i = 0; i < keys.size(); ++i) {
        for (qsizetype j = 0; j < i; ++j) {
            if (overlap(keys.at(i), keys.at(j)))
                m_overlaps[i] = m_overlaps[j] = true;
        }
    }
    if (!sameCount)
        endResetModel();
    else if (!keys.isEmpty())
        Q_EMIT dataChanged(index(0), index(keys.size() - 1));
    Q_EMIT changed();
}

void Editor::pushUndo(const State &state)
{
    m_undo.append(state);
    if (m_undo.size() > 200)
        m_undo.removeFirst();
    m_redo.clear();
}

void Editor::edit(const std::function<void(State &)> &change, const QString &tag)
{
    State state = m_state;
    change(state);
    if (state.layout == m_state.layout)
        return;
    if (tag.isEmpty() || tag != m_lastTag)
        pushUndo(m_state);
    m_lastTag = tag;
    setState(state);
}

void Editor::editCurrent(const std::function<void(Key &)> &change, const QString &tag)
{
    if (m_state.selection.isEmpty())
        return;
    edit([&](State &state) { change(state.layout.keys[state.selection.last()]); }, tag);
}

void Editor::load(const Layout &layout, bool saved)
{
    m_undo.clear();
    m_redo.clear();
    m_lastTag.clear();
    m_dragging = false;
    m_saved = saved ? layout : Layout{};
    setState({layout, {}});
}

bool Editor::open(const QString &id)
{
    if (!m_store->contains(id))
        return false;
    load(m_store->layout(id), true);
    return true;
}

void Editor::create(const QString &name, bool copyCurrent)
{
    Layout layout = copyCurrent ? m_state.layout : Layout{};
    layout.name = name.trimmed().isEmpty() ? tr("New layout") : name.trimmed();
    layout.id = m_store->newId(layout.name);
    load(layout, false);
}

bool Editor::save()
{
    Layout layout = m_state.layout;
    if (layout.keys.isEmpty()) {
        Q_EMIT failed(tr("Add a key first: a layout can't be empty."));
        return false;
    }
    for (qsizetype i = 0; i < layout.keys.size(); ++i) {
        if (!layout.keys.at(i).hasAction()) {
            select(i);
            Q_EMIT failed(tr("The selected key doesn't do anything yet. Choose what it sends, then save again."));
            return false;
        }
    }
    // Leave no empty margin at the top and left.
    double left = layout.keys.first().x;
    double top = layout.keys.first().y;
    for (const Key &key : layout.keys) {
        left = std::min(left, key.x);
        top = std::min(top, key.y);
    }
    for (Key &key : layout.keys) {
        key.x -= left;
        key.y -= top;
    }
    const QString error = m_store->save(layout);
    if (!error.isEmpty()) {
        Q_EMIT failed(tr("Not saved: %1").arg(error));
        return false;
    }
    m_saved = m_state.layout;
    m_lastTag.clear();
    Q_EMIT changed();
    return true;
}

void Editor::removeUserFile()
{
    const QString id = layoutId();
    const QString error = m_store->trashUserFile(id);
    if (!error.isEmpty()) {
        Q_EMIT failed(tr("Not deleted: %1").arg(error));
        return;
    }
    if (!open(id))
        open(m_store->next(id));
}

void Editor::undo()
{
    if (m_undo.isEmpty() || m_dragging)
        return;
    m_redo.append(m_state);
    m_lastTag.clear();
    setState(m_undo.takeLast());
}

void Editor::redo()
{
    if (m_redo.isEmpty() || m_dragging)
        return;
    m_undo.append(m_state);
    m_lastTag.clear();
    setState(m_redo.takeLast());
}

void Editor::select(int index, bool extend)
{
    if (index < 0 || index >= rowCount())
        return;
    State state = m_state;
    if (!extend)
        state.selection = {index};
    else if (!state.selection.removeOne(index))
        state.selection.append(index);
    m_lastTag.clear();
    setState(state);
}

void Editor::selectAll()
{
    State state = m_state;
    state.selection.clear();
    for (int i = 0; i < rowCount(); ++i)
        state.selection.append(i);
    m_lastTag.clear();
    setState(state);
}

void Editor::clearSelection()
{
    State state = m_state;
    state.selection.clear();
    m_lastTag.clear();
    setState(state);
}

void Editor::addKey()
{
    // Next to the selected key if there's room, or on a new row.
    Key key;
    key.y = std::ceil(rows());
    if (!m_state.selection.isEmpty()) {
        const Key &current = m_state.layout.keys.at(m_state.selection.last());
        Key beside;
        beside.x = current.x + current.w;
        beside.y = current.y;
        const QList<Key> &keys = m_state.layout.keys;
        if (std::none_of(keys.begin(), keys.end(), [&](const Key &other) { return overlap(beside, other); }))
            key = beside;
    }
    addKeyAt(key.x, key.y);
}

void Editor::addKeyAt(double x, double y)
{
    edit([&](State &state) {
        Key key;
        key.x = std::max(0.0, snap(x));
        key.y = std::max(0.0, snap(y));
        state.layout.keys.append(key);
        state.selection = {int(state.layout.keys.size()) - 1};
    });
}

void Editor::duplicateSelection()
{
    if (m_state.selection.isEmpty())
        return;
    edit([&](State &state) {
        // Below the whole layout, so that the copies cover nothing.
        const QList<int> originals = state.selection;
        double top = state.layout.keys.at(originals.first()).y;
        for (int index : originals)
            top = std::min(top, state.layout.keys.at(index).y);
        const double offset = std::ceil(state.layout.rows()) - top;
        state.selection.clear();
        for (int index : originals) {
            Key copy = state.layout.keys.at(index);
            copy.y += offset;
            state.selection.append(state.layout.keys.size());
            state.layout.keys.append(copy);
        }
    });
}

void Editor::removeSelection()
{
    edit([](State &state) {
        std::sort(state.selection.begin(), state.selection.end(), std::greater<>());
        for (int index : std::as_const(state.selection))
            state.layout.keys.removeAt(index);
        state.selection.clear();
    });
}

void Editor::beginDrag()
{
    m_dragStart = m_state;
    m_dragging = true;
}

void Editor::dragMove(double dx, double dy)
{
    if (!m_dragging || m_dragStart.selection.isEmpty())
        return;
    State state = m_dragStart;
    // Snap the key under the pointer, and move the others along with it.
    const Key &main = state.layout.keys.at(state.selection.last());
    dx = snap(main.x + dx) - main.x;
    dy = snap(main.y + dy) - main.y;
    for (int index : std::as_const(state.selection)) {
        dx = std::max(dx, -state.layout.keys.at(index).x);
        dy = std::max(dy, -state.layout.keys.at(index).y);
    }
    for (int index : std::as_const(state.selection)) {
        state.layout.keys[index].x += dx;
        state.layout.keys[index].y += dy;
    }
    setState(state);
}

void Editor::dragResize(double dw, double dh)
{
    if (!m_dragging)
        return;
    State state = m_dragStart;
    for (int index : std::as_const(state.selection)) {
        Key &key = state.layout.keys[index];
        key.w = std::max(Grid, snap(key.w + dw));
        key.h = std::max(Grid, snap(key.h + dh));
    }
    setState(state);
}

void Editor::endDrag()
{
    if (!m_dragging)
        return;
    m_dragging = false;
    m_lastTag.clear();
    if (m_dragStart.layout != m_state.layout) {
        pushUndo(m_dragStart);
        Q_EMIT changed();
    }
}

void Editor::nudge(double dx, double dy)
{
    if (m_dragging)
        return;
    beginDrag();
    dragMove(dx, dy);
    endDrag();
}

void Editor::nudgeSize(double dw, double dh)
{
    if (m_dragging)
        return;
    beginDrag();
    dragResize(dw, dh);
    endDrag();
}

void Editor::setName(const QString &name)
{
    edit([&](State &state) { state.layout.name = name; }, QStringLiteral("name"));
}

void Editor::setOpacity(double opacity)
{
    edit([&](State &state) { state.layout.opacity = std::clamp(opacity, 0.05, 1.0); }, QStringLiteral("opacity"));
}

void Editor::setIdleOpacity(double opacity)
{
    edit([&](State &state) { state.layout.idleOpacity = std::clamp(opacity, 0.0, 1.0); }, QStringLiteral("idleOpacity"));
}

void Editor::setIdleDelayMs(int delay)
{
    edit([&](State &state) { state.layout.idleDelayMs = std::clamp(delay, 0, 3600000); }, QStringLiteral("idleDelay"));
}

void Editor::setLabel(const QString &label)
{
    editCurrent([&](Key &key) { key.label = label; }, QStringLiteral("label"));
}

void Editor::setShiftLabel(const QString &label)
{
    editCurrent([&](Key &key) { key.shiftLabel = label; }, QStringLiteral("shiftLabel"));
}

void Editor::setSize(double w, double h)
{
    editCurrent([&](Key &key) {
        key.w = std::clamp(w, Grid, 100.0);
        key.h = std::clamp(h, Grid, 100.0);
    }, QStringLiteral("size"));
}

void Editor::setCodes(const QList<int> &codes)
{
    if (codes.isEmpty())
        return;
    editCurrent([&](Key &key) {
        key.codes = codes;
        key.layout.clear();
        key.text.clear();
    });
}

void Editor::setMainKey(int code)
{
    editCurrent([&](Key &key) {
        key.layout.clear();
        key.text.clear();
        if (!key.codes.isEmpty())
            key.codes.removeLast();
        key.codes.removeAll(code);
        key.codes.append(code);
    });
}

void Editor::setSentModifier(int modifier, bool sent)
{
    editCurrent([&](Key &key) {
        if (key.codes.isEmpty())
            return;
        const int main = key.codes.takeLast();
        key.codes.removeIf([modifier](int code) { return leftModifier(code) == modifier; });
        if (sent && leftModifier(main) != modifier)
            key.codes.append(modifier);
        key.codes.append(main);
    });
}

void Editor::setTargetLayout(const QString &layout)
{
    editCurrent([&](Key &key) {
        key.codes.clear();
        key.text.clear();
        key.layout = layout;
    });
}

void Editor::setText(const QString &text)
{
    editCurrent([&](Key &key) {
        // Without text, the codes would turn it into a normal key.
        if (key.text.isEmpty() || text.isEmpty())
            key.codes.clear();
        key.layout.clear();
        key.text = text;
    }, QStringLiteral("text"));
}

void Editor::setEnterAfterText(bool enter)
{
    editCurrent([&](Key &key) {
        if (!key.text.isEmpty())
            key.codes = enter ? QList<int>{KEY_ENTER} : QList<int>{};
    });
}

void Editor::clearAction()
{
    setTargetLayout(QString());
}
