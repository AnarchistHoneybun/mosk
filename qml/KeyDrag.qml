import QtQuick

// Selects a key when pressed, and reports how far it is dragged, in key units.
MouseArea {
    id: area

    required property EditorKey key
    property point start
    property bool moved: false
    signal dragged(real dx, real dy)

    preventStealing: true
    onPressed: event => {
        const extend = event.modifiers & (Qt.ControlModifier | Qt.ShiftModifier)
        // Keep a selection of several keys, to drag them together.
        if (extend || !key.selected)
            editor.select(key.index, extend)
        key.canvas.forceActiveFocus()
        start = mapToItem(key.canvas, event.x, event.y)
        moved = false
        editor.beginDrag()
    }
    onPositionChanged: event => {
        const now = mapToItem(key.canvas, event.x, event.y)
        if (!moved && Math.hypot(now.x - start.x, now.y - start.y) < 4)
            return
        moved = true
        dragged((now.x - start.x) / key.unit, (now.y - start.y) / key.unit)
    }
    onReleased: event => {
        editor.endDrag()
        // A plain click on one of several selected keys selects only that.
        if (!moved && !(event.modifiers & (Qt.ControlModifier | Qt.ShiftModifier)))
            editor.select(key.index)
    }
    onCanceled: editor.endDrag()
}
