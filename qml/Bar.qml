import QtQuick

// A wide colour bar on the home screen, a thin strip on the left while an app is open.
Rectangle {
    id: bar
    property string title
    property string note
    property bool selected
    property bool strip
    clip: true

    Behavior on width { NumberAnimation { duration: 260; easing.type: Easing.OutCubic } }

    Text {
        id: heading
        text: bar.title
        color: "#0E2A33"
        font.pixelSize: 132
        font.weight: Font.Bold
        // Long profile names shrink to fit.
        width: 560
        height: 160
        fontSizeMode: Text.HorizontalFit
        minimumPixelSize: 40
        elide: Text.ElideRight
        verticalAlignment: Text.AlignBottom
        x: 40
        y: bar.height - height - (bar.selected ? 130 : 40)
        transformOrigin: Item.BottomLeft
        scale: bar.selected ? 1 : 0.33
        visible: !bar.strip
        Behavior on scale { NumberAnimation { duration: 260; easing.type: Easing.OutCubic } }
        Behavior on y { NumberAnimation { duration: 260; easing.type: Easing.OutCubic } }
    }
    Text {
        text: bar.note
        color: "#0E2A33"
        font.pixelSize: 40
        x: 46
        y: bar.height - 118
        visible: bar.selected && !bar.strip
    }
    Text {
        text: bar.title
        color: "#0E2A33"
        font.pixelSize: 56
        font.weight: Font.Bold
        rotation: -90
        anchors.centerIn: parent
        visible: bar.strip && bar.selected
    }
}
