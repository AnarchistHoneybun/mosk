import QtQuick

Item {
    id: root

    readonly property bool inUse: hover.hovered || moveArea.pressed || resizeArea.pressed || panel.armed.length > 0
    property bool idle: false

    // While clicks pass through, only the button that ends it still works.
    readonly property rect inputArea: panel.clickThrough
        ? Qt.rect(throughButton.x, throughButton.y, throughButton.width, throughButton.height)
        : Qt.rect(0, 0, 0, 0)
    onInputAreaChanged: panel.setInputArea(inputArea)

    onInUseChanged: {
        if (inUse)
            idle = false
    }

    Timer {
        interval: panel.idleDelayMs
        running: !root.inUse && !root.idle
        onTriggered: root.idle = true
    }

    HoverHandler {
        id: hover
    }

    Rectangle {
        id: background
        anchors.fill: parent
        radius: themes.current.panelRadius
        color: themes.current.background
        border.color: themes.current.border

        // Fade as one picture, or overlapping parts would show through.
        layer.enabled: opacity < 1
        opacity: panel.activeOpacity
        states: State {
            name: "idle"
            when: root.idle
            PropertyChanges {
                background.opacity: panel.idleOpacity
            }
        }
        // Slowly out of the way, but quickly back. Not a Behavior with a
        // duration for each: it can start before the duration has changed.
        transitions: [
            Transition {
                to: "idle"
                NumberAnimation { property: "opacity"; duration: 1200; easing.type: Easing.InOutSine }
            },
            Transition {
                from: "idle"
                NumberAnimation { property: "opacity"; duration: 150; easing.type: Easing.OutQuad }
            }
        ]

        // Any space that isn't a key or a button moves the panel.
        MouseArea {
            id: moveArea
            anchors.fill: parent
            cursorShape: pressed ? Qt.ClosedHandCursor : Qt.ArrowCursor
            onPressed: event => panel.startMove(Qt.point(event.x, event.y))
            onReleased: panel.endMove()
            onCanceled: panel.endMove()
        }

        Item {
            id: header
            x: panel.padding
            width: parent.width - 2 * panel.padding
            height: panel.headerHeight + panel.padding / 2

            HeaderButton {
                id: layoutButton
                anchors.left: parent.left
                // Leaves some empty space to move the panel by, however narrow it is.
                width: Math.max(0, Math.min(implicitWidth, header.width - closeButton.width - throughButton.width - 20))
                text: "⇄ " + panel.layoutName
                onClicked: panel.nextLayout()
            }

            HeaderButton {
                id: closeButton
                anchors.right: parent.right
                text: "✕"
                onClicked: panel.hidePanel()
            }
        }

        Item {
            x: panel.padding
            y: panel.padding + panel.headerHeight

            Repeater {
                model: panel.keys
                Key {}
            }
        }

        MouseArea {
            id: resizeArea
            property real offset: 0
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            width: 14
            height: 14
            cursorShape: Qt.SizeFDiagCursor
            onPressed: event => offset = root.width - mapToItem(root, event.x, event.y).x
            onPositionChanged: event => panel.resizeToWidth(mapToItem(root, event.x, event.y).x + offset)
            onReleased: panel.saveGeometry()
            onCanceled: panel.saveGeometry()

            Rectangle {
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.margins: 3
                width: 7
                height: 7
                radius: 2
                color: resizeArea.containsMouse || resizeArea.pressed ? themes.current.highlight : themes.current.mutedText
            }
        }
    }

    // Outside the background, so that it stays easy to find when that fades.
    HeaderButton {
        id: throughButton
        x: root.width - panel.padding - closeButton.width - width
        height: header.height
        text: "⤓"
        highlighted: panel.clickThrough
        opacity: panel.clickThrough ? Math.max(background.opacity, 0.7) : background.opacity
        onClicked: panel.toggleClickThrough()
    }

    component HeaderButton: Item {
        id: button
        property alias text: label.text
        property bool highlighted: false
        signal clicked()
        implicitWidth: label.implicitWidth + 12
        width: implicitWidth
        height: parent.height

        Rectangle {
            anchors.fill: parent
            anchors.margins: 2
            radius: 4
            visible: button.highlighted
            color: themes.current.accent
        }
        Text {
            id: label
            anchors.fill: parent
            anchors.leftMargin: 6
            anchors.rightMargin: 6
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
            color: button.highlighted ? themes.current.accentText : buttonHover.hovered ? themes.current.text : themes.current.mutedText
            font.pixelSize: 12
        }
        HoverHandler {
            id: buttonHover
        }
        MouseArea {
            anchors.fill: parent
            onClicked: button.clicked()
        }
    }
}
