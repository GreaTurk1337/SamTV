import QtQuick

// The Settings page, and an honest page for Spotify until it exists.
FocusScope {
    id: root
    property bool settings
    property color accent
    signal back()
    readonly property var actions: !settings ? [] : [
        { label: library.busy ? library.status : "Update the channel list", run: () => library.refresh() },
        { label: "Switch, edit or delete a profile", run: () => profiles.choose() },
        { label: "Exit", run: () => Qt.quit() }
    ]
    property int current: 0

    Keys.onPressed: event => {
        if (event.key === Qt.Key_Escape || event.key === Qt.Key_Back) back()
        else if (settings && event.key === Qt.Key_Up) current = Math.max(0, current - 1)
        else if (settings && event.key === Qt.Key_Down) current = Math.min(actions.length - 1, current + 1)
        else if (settings && !event.isAutoRepeat && (event.key === Qt.Key_Return || event.key === Qt.Key_Enter)) actions[current].run()
        else return
        event.accepted = true
    }

    Column {
        x: 80
        y: 60
        width: 1500
        spacing: 36
        Text {
            text: root.settings ? "Settings" : "Spotify is not available yet"
            color: "#F3F6EE"
            font.pixelSize: 84
            font.weight: Font.Bold
        }
        Text {
            text: root.settings ? "Channels, movies and series update by themselves once a day. Last update: " + (isNaN(library.updated) ? "never" : Qt.formatDateTime(library.updated, "d MMMM, HH:mm")) + ".\n\nWhile watching, press Enter for subtitles, audio, Dolby and picture size."
                                : "This page only holds the place. Nothing here connects to Spotify in this version."
            color: "#9DBAC0"
            font.pixelSize: 40
            wrapMode: Text.WordWrap
            width: parent.width
        }
        Text {
            visible: root.settings && !library.busy && library.status !== ""
            text: library.status + (isNaN(library.updated) ? "" : " Your saved list is still here.")
            color: "#FF8A7A"
            font.pixelSize: 40
            wrapMode: Text.WordWrap
            width: parent.width
        }
        Repeater {
            model: root.actions
            Rectangle {
                required property var modelData
                required property int index
                readonly property bool selected: index === root.current
                width: label.width + 80
                height: 96
                radius: 12
                color: selected ? root.accent : "#1D4753"
                Text {
                    id: label
                    anchors.centerIn: parent
                    text: modelData.label
                    color: selected ? "#0E2A33" : "#F3F6EE"
                    font.pixelSize: 38
                    font.weight: Font.DemiBold
                }
            }
        }
    }
}
