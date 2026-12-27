import QtQuick
import QtQuick.Window

FocusScope {
    id: stage
    readonly property var profile: profiles.list.find(p => p.id === profiles.current)
    readonly property string heading: profile ? profile.name : ""
    readonly property string status: library.status

    readonly property var apps: [
        { title: "Live TV", color: "#F2C230", note: "Channels", kind: 0 },
        { title: "Movies", color: "#4CC9D6", note: "On demand", kind: 1 },
        { title: "Series", color: "#6CCB6A", note: "Every season", kind: 2 },
        { title: "Saved", color: "#9B8CF2", note: "Downloads", kind: -3 },
        { title: "YouTube", color: "#FF5A4F", note: "On your TV", kind: -4 },
        { title: "Spotify", color: "#E67DBE", note: "Not available yet", kind: -1 },
        { title: "Settings", color: "#F29A4A", note: "Profiles and exit", kind: -2 }
    ]
    property int current: 0
    property bool opened: false

    function close() { opened = false; forceActiveFocus() }
    function comeBack() { stage.Window.window.raise(); stage.Window.window.requestActivate() }
    Connections {
        target: player
        function onActiveChanged() { if (!player.active) stage.comeBack() }
        function onFailed(text) { problem.show(text) }
    }
    Connections {
        target: youtube
        function onActiveChanged() { if (!youtube.active) stage.comeBack() }
    }

    Keys.onPressed: event => {
        if (opened) return
        switch (event.key) {
        case Qt.Key_Left: current = Math.max(0, current - 1); break
        case Qt.Key_Right: current = Math.min(apps.length - 1, current + 1); break
        case Qt.Key_Return: case Qt.Key_Enter: case Qt.Key_Space:
            if (event.isAutoRepeat) break
            if (apps[current].kind === -4) youtube.open(); else opened = true
            break
        default: return
        }
        event.accepted = true
    }

    Row {
        anchors.fill: parent
        Repeater {
            model: stage.apps
            Bar {
                required property var modelData
                required property int index
                height: parent.height
                title: modelData.title
                note: modelData.note
                color: modelData.color
                selected: stage.current === index
                strip: stage.opened
                width: stage.opened ? (selected ? 112 : 0) : (selected ? 620 : 1300 / (stage.apps.length - 1))
            }
        }
    }

    Loader {
        id: content
        x: 112
        width: stage.width - x
        height: stage.height
        focus: stage.opened
        active: stage.opened
        readonly property var app: stage.apps[stage.current]
        sourceComponent: app.kind >= 0 ? browser : app.kind === -3 ? saved : notice
        opacity: stage.opened ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 220 } }
        onLoaded: item.forceActiveFocus()
    }
    Component {
        id: browser
        Browser { kind: content.app.kind; accent: content.app.color; onBack: stage.close() }
    }
    Component {
        id: saved
        Saved { accent: content.app.color; onBack: stage.close() }
    }
    Component {
        id: notice
        Notice { settings: content.app.kind === -2; accent: content.app.color; onBack: stage.close() }
    }

    Rectangle {
        id: problem
        property Item before
        function show(text) { message.text = text; before = stage.Window.window.activeFocusItem; forceActiveFocus() }
        visible: activeFocus
        anchors.centerIn: parent
        width: 1200
        height: message.height + 160
        radius: 12
        color: "#F3F6EE"
        Keys.onPressed: event => {
            event.accepted = true
            if (!event.isAutoRepeat && [Qt.Key_Return, Qt.Key_Enter, Qt.Key_Escape, Qt.Key_Back].includes(event.key)) before.forceActiveFocus()
        }
        Text { id: message; color: "#0E2A33"; font { pixelSize: 36; weight: Font.DemiBold } wrapMode: Text.Wrap; x: 60; y: 48; width: parent.width - 120 }
        Text { text: "Press Enter to go back."; color: "#0E2A33"; font.pixelSize: 30; x: 60; anchors { bottom: parent.bottom; bottomMargin: 36 } }
    }
}
