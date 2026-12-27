import QtQuick

// Creates or edits a profile. Up and Down move, Left and Right change the kind of source.
FocusScope {
    id: root
    property var profile: null
    property bool xtream: false
    property string error
    readonly property bool saved: !!profile && profile.readable && profile.xtream === xtream
    signal done()
    signal cancelled()

    function load(p) {
        profile = p
        xtream = !!p && p.xtream
        name.text = p ? p.name : ""
        address.text = xtream ? p.server : ""
        user.text = xtream ? p.user : ""
        password.text = ""
        error = ""
        name.focus = true
    }
    function save() {
        error = profiles.save(profile ? profile.id : "", name.text, xtream, address.text, user.text, password.text)
        if (!error) done()
    }
    readonly property var stops: xtream ? [name, kind, address, user, password, button] : [name, kind, address, button]
    function move(step) {
        error = ""
        const at = stops.findIndex(x => x.activeFocus) + step
        if (at >= 0 && at < stops.length) stops[at].forceActiveFocus()
    }
    Keys.onPressed: event => {
        event.accepted = true
        if (event.key === Qt.Key_Up || event.key === Qt.Key_Backtab) move(-1)
        else if (event.key === Qt.Key_Down || event.key === Qt.Key_Tab) move(1)
        else if (event.key === Qt.Key_Escape || event.key === Qt.Key_Back) cancelled()
        else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) { if (!event.isAutoRepeat) button.activeFocus ? save() : move(1) }
        else event.accepted = false
    }

    component Field: FocusScope {
        id: field
        property alias text: input.text
        property alias echoMode: input.echoMode
        property string label
        property string hint
        width: 1400
        height: 84
        Text { text: field.label; color: field.activeFocus ? "#F2C230" : "#9DBAC0"; font.pixelSize: 32; anchors.verticalCenter: parent.verticalCenter }
        Rectangle {
            x: 300
            width: parent.width - x
            height: parent.height
            radius: 10
            color: "#17404C"
            border { width: field.activeFocus ? 4 : 0; color: "#F2C230" }
            TextInput {
                id: input
                focus: true
                clip: true
                color: "#F3F6EE"
                font.pixelSize: 34
                selectByMouse: true
                selectionColor: "#4CC9D6"
                selectedTextColor: "#0E2A33"
                maximumLength: 4096
                anchors { fill: parent; leftMargin: 24; rightMargin: 24 }
                verticalAlignment: TextInput.AlignVCenter
            }
            Text { visible: !input.text; text: field.hint; color: "#9DBAC0"; font.pixelSize: 30; elide: Text.ElideRight; anchors { fill: input } verticalAlignment: Text.AlignVCenter }
        }
    }

    Column {
        x: 80
        y: 10
        spacing: 22
        Text { text: root.profile ? "Edit the profile" : "Create a profile"; color: "#F3F6EE"; font { pixelSize: 72; weight: Font.Bold } }
        Field { id: name; label: "Name"; hint: "Who is watching?" }
        FocusScope {
            id: kind
            width: 1400
            height: 84
            Keys.onLeftPressed: root.xtream = false
            Keys.onRightPressed: root.xtream = true
            Item { focus: true }
            Text { text: "Source"; color: kind.activeFocus ? "#F2C230" : "#9DBAC0"; font.pixelSize: 32; anchors.verticalCenter: parent.verticalCenter }
            Row {
                x: 300
                spacing: 20
                Repeater {
                    model: ["M3U playlist", "Xtream login"]
                    Rectangle {
                        required property string modelData
                        required property int index
                        readonly property bool on: root.xtream === (index === 1)
                        width: 300; height: 84
                        radius: 10
                        color: on ? (kind.activeFocus ? "#F2C230" : "#9DBAC0") : "#17404C"
                        Text { text: modelData; color: parent.on ? "#0E2A33" : "#F3F6EE"; font { pixelSize: 32; weight: Font.DemiBold } anchors.centerIn: parent }
                    }
                }
            }
            Text { visible: kind.activeFocus; text: "Left and Right change it"; color: "#9DBAC0"; font.pixelSize: 28; x: 960; anchors.verticalCenter: parent.verticalCenter }
        }
        Field {
            id: address
            label: root.xtream ? "Server" : "Playlist"
            hint: root.xtream ? "http://server.example:8080" : root.saved ? "Saved. Leave it empty to keep it." : "https://… or C:\\TV\\list.m3u"
        }
        Field { id: user; visible: root.xtream; label: "User name" }
        Field { id: password; visible: root.xtream; label: "Password"; echoMode: TextInput.Password; hint: root.saved ? "Saved. Leave it empty to keep it." : "" }
        Rectangle {
            id: button
            x: 300
            width: 300
            height: 84
            radius: 10
            color: activeFocus ? "#F2C230" : "#17404C"
            Text { text: "Save"; color: parent.activeFocus ? "#0E2A33" : "#F3F6EE"; font { pixelSize: 34; weight: Font.DemiBold } anchors.centerIn: parent }
        }
        Text {
            text: root.error || "Add only sources you have the right to use. Addresses are stored encrypted for your Windows account."
            color: root.error ? "#FF8A7A" : "#9DBAC0"
            font.pixelSize: root.error ? 36 : 28
            wrapMode: Text.Wrap
            width: 1700
        }
    }
}
