import QtQuick

// The first screen: choose who is watching, or create, edit and delete profiles.
FocusScope {
    id: root
    readonly property string heading: form.visible ? "" : "Who is watching?"
    readonly property string status: form.visible ? "" : selected ? "Enter opens   E edits   Delete removes   Esc exits" : "Enter creates a profile   Esc exits"
    readonly property var colors: ["#F2C230", "#4CC9D6", "#6CCB6A", "#9B8CF2", "#FF5A4F", "#E67DBE", "#F29A4A", "#8FD3B6"]
    readonly property int count: profiles.list.length + 1
    property int current: profiles.last
    readonly property var selected: profiles.list[current]

    function edit(profile) { form.load(profile); form.forceActiveFocus() }
    function leave() { bars.forceActiveFocus() }
    Component.onCompleted: if (count === 1) edit(null)

    Row {
        id: bars
        anchors.fill: parent
        visible: !form.visible
        focus: true
        Keys.onPressed: event => {
            event.accepted = true
            if (event.key === Qt.Key_Left) root.current = Math.max(0, root.current - 1)
            else if (event.key === Qt.Key_Right) root.current = Math.min(root.count - 1, root.current + 1)
            else if (event.isAutoRepeat) return
            else if (event.key === Qt.Key_Escape || event.key === Qt.Key_Back) Qt.quit()
            else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                if (!root.selected) { root.edit(null); return }
                const problem = profiles.open(root.selected.id)
                if (problem) dialog.tell(problem)  // on success this screen is already gone
            }
            else if (event.key === Qt.Key_E && root.selected) root.edit(root.selected)
            else if (event.key === Qt.Key_Delete && root.selected) dialog.ask(root.selected)
            else event.accepted = false
        }
        Repeater {
            model: root.count
            Bar {
                required property int index
                readonly property var profile: profiles.list[index]
                height: parent.height
                title: profile ? profile.name : "New profile"
                note: !profile ? "Add a playlist or a login" : !profile.readable ? "Address needed. Press E" : profile.xtream ? "Xtream login" : "M3U playlist"
                color: profile ? root.colors[index % root.colors.length] : "#9DBAC0"
                selected: root.current === index
                width: root.count === 1 ? parent.width : selected ? 620 : 1300 / (root.count - 1)
            }
        }
    }

    ProfileForm {
        id: form
        visible: activeFocus
        anchors.fill: parent
        onDone: { root.current = profiles.last; root.leave() }
        onCancelled: root.leave()
    }

    Rectangle {
        id: dialog
        property string profile
        function tell(message) { if (!message) return; profile = ""; question.text = message; hint.text = "Press Enter to go back."; forceActiveFocus() }
        function ask(p) {
            profile = p.id
            question.text = "Delete the profile " + p.name + "?"
            hint.text = "Its address, favorites, history and YouTube sign-in are deleted. Downloaded films stay on the disk.\n\nEnter deletes it. Esc keeps it."
            forceActiveFocus()
        }
        visible: activeFocus
        anchors.centerIn: parent
        width: 1100
        height: texts.height + 96
        radius: 12
        color: "#F3F6EE"
        Keys.onPressed: event => {
            event.accepted = true
            if (event.isAutoRepeat) return
            if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                const id = profile
                root.leave()
                if (id) { dialog.tell(profiles.remove(id)); root.current = Math.min(root.current, root.count - 1) }
            } else if (event.key === Qt.Key_Escape || event.key === Qt.Key_Back) root.leave()
        }
        Column {
            id: texts
            x: 60; y: 48
            width: parent.width - 120
            spacing: 24
            Text { id: question; color: "#0E2A33"; font { pixelSize: 44; weight: Font.Bold } wrapMode: Text.Wrap; width: parent.width }
            Text { id: hint; color: "#0E2A33"; font.pixelSize: 32; wrapMode: Text.Wrap; width: parent.width }
        }
    }
}
