import QtQuick

// How a key looks, on the keyboard and in the editor.
Rectangle {
    id: cap

    property string label
    property real unit: 52
    property bool pressed: false
    property bool hovered: false
    property bool armed: false
    property bool locked: false

    anchors.fill: parent
    anchors.margins: 2
    radius: themes.current.radius
    color: pressed ? themes.current.accent : locked ? themes.current.lockedKey : armed ? themes.current.armedKey
        : hovered ? themes.current.hoveredKey : themes.current.key
    border.color: armed ? themes.current.highlight : themes.current.keyBorder
    border.width: armed ? 2 : 1

    Text {
        anchors.fill: parent
        anchors.margins: 3
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        text: cap.label
        textFormat: Text.PlainText
        color: cap.pressed ? themes.current.accentText : cap.locked ? themes.current.lockedText
            : cap.armed ? themes.current.armedText : themes.current.text
        font.pixelSize: Math.max(9, cap.unit * (text.length > 1 ? 0.27 : 0.4))
        fontSizeMode: Text.Fit
        minimumPixelSize: 7
        elide: Text.ElideRight
    }

    // Like the light on a Caps Lock key.
    Rectangle {
        visible: cap.locked
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 5
        width: 6
        height: 6
        radius: 3
        color: themes.current.lockedText
    }
}
