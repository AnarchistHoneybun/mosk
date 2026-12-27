import QtQuick

// A key in the editor: click to select, drag to move, drag its corner to
// resize. Ctrl or Shift adds to the selection.
Item {
    id: root

    required property int index
    required property string label
    required property real keyX
    required property real keyY
    required property real keyWidth
    required property real keyHeight
    required property bool selected
    required property bool overlaps
    required property bool unassigned
    property real unit
    property Item canvas // what positions are relative to

    x: keyX * unit
    y: keyY * unit
    z: selected ? 1 : 0
    width: keyWidth * unit
    height: keyHeight * unit

    KeyCap {
        label: root.unassigned && !root.label ? "?" : root.label
        unit: root.unit
        hovered: hover.hovered
        armed: root.selected
        opacity: root.unassigned ? 0.6 : 1
    }

    Rectangle {
        visible: root.overlaps
        anchors.fill: parent
        anchors.margins: 1
        radius: 7
        color: "transparent"
        border.color: "#ff6b6b"
        border.width: 2
    }

    HoverHandler {
        id: hover
    }

    KeyDrag {
        key: root
        anchors.fill: parent
        onDragged: (dx, dy) => editor.dragMove(dx, dy)
    }

    KeyDrag {
        key: root
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        width: 14
        height: 14
        visible: root.selected
        cursorShape: Qt.SizeFDiagCursor
        onDragged: (dx, dy) => editor.dragResize(dx, dy)

        Rectangle {
            anchors.centerIn: parent
            width: 8
            height: 8
            radius: 2
            color: themes.current.highlight
        }
    }
}
