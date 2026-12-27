import QtQuick

FocusScope {
    id: root
    property color accent
    signal back()

    Text {
        text: downloads.count ? "Enter plays. Delete removes it from the disk." : "Nothing saved yet.\n\nHold Enter on a movie or an episode and choose Download.\nDownloads pause while you watch and continue afterwards."
        color: "#9DBAC0"
        font.pixelSize: 36
        x: 72
        y: 16
    }
    ListView {
        id: list
        focus: true
        clip: true
        x: 48
        y: 92
        width: parent.width - 112
        height: parent.height - y
        model: downloads
        highlightMoveDuration: 110
        Keys.onPressed: event => {
            event.accepted = true
            if (event.key === Qt.Key_Escape || event.key === Qt.Key_Back) root.back()
            else if (event.key === Qt.Key_Delete && currentItem) confirm.forceActiveFocus()
            else if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && currentItem) {
                if (event.isAutoRepeat) return
                const file = downloads.file(currentIndex)
                if (file) player.play(file, currentItem.title, false)
                else downloads.retry(currentIndex)
            } else event.accepted = false
        }
        delegate: Rectangle {
            id: row
            required property string title
            required property string status
            required property real progress
            required property bool ready
            readonly property bool here: ListView.isCurrentItem
            readonly property color ink: here ? "#0E2A33" : "#F3F6EE"
            width: ListView.view.width
            height: 100
            radius: 10
            color: here ? root.accent : "transparent"
            Text {
                text: row.title
                color: row.ink
                font { pixelSize: 36; weight: Font.DemiBold }
                elide: Text.ElideRight
                x: 24
                width: info.x - x - 24
                anchors.verticalCenter: parent.verticalCenter
            }
            Text {
                id: info
                text: row.status
                color: row.here ? "#0E2A33" : "#9DBAC0"
                font.pixelSize: 32
                anchors { right: parent.right; rightMargin: 24; verticalCenter: parent.verticalCenter }
            }
            Rectangle {
                visible: !row.ready && row.progress > 0
                x: 24
                y: parent.height - 14
                height: 6
                radius: 3
                width: (parent.width - 48) * row.progress
                color: row.here ? "#0E2A33" : root.accent
            }
        }
    }
    Rectangle {
        id: confirm
        visible: activeFocus
        anchors.centerIn: parent
        width: question.width + 120
        height: 220
        radius: 12
        color: "#F3F6EE"
        Keys.onPressed: event => {
            event.accepted = true
            if (event.isAutoRepeat) return
            if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) downloads.remove(list.currentIndex)
            else if (event.key !== Qt.Key_Escape && event.key !== Qt.Key_Back) return
            list.forceActiveFocus()
        }
        Text { id: question; text: "Delete this download from the disk?"; color: "#0E2A33"; font { pixelSize: 44; weight: Font.Bold } x: 60; y: 48 }
        Text { text: "Enter deletes it. Esc keeps it."; color: "#0E2A33"; font.pixelSize: 32; x: 60; y: 124 }
    }
}
