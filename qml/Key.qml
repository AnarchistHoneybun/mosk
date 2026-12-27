import QtQuick

Item {
    id: key

    required property int index
    required property var modelData
    readonly property bool modifier: modelData.modifier !== 0
    readonly property bool armed: modifier && panel.armed.includes(modelData.modifier)
    readonly property bool locked: modifier && panel.locked.includes(modelData.modifier)

    x: modelData.x * panel.unit
    y: modelData.y * panel.unit
    width: modelData.w * panel.unit
    height: modelData.h * panel.unit

    KeyCap {
        label: panel.shiftArmed && key.modelData.shiftLabel ? key.modelData.shiftLabel : key.modelData.label
        unit: panel.unit
        pressed: mouse.pressed
        hovered: hover.hovered
        armed: key.armed
        locked: key.locked
    }

    HoverHandler {
        id: hover
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        // Right-click arms a modifier for the next key, then locks it, then
        // turns it off.
        // On any other key it types the key with Shift.
        onPressed: event => {
            if (event.button === Qt.RightButton && key.modifier)
                panel.cycleArmed(key.modelData.modifier)
            else
                panel.pressKey(key.index, event.button === Qt.RightButton)
        }
        onReleased: panel.releaseKey(key.index)
        onCanceled: panel.releaseKey(-1)
    }
}
