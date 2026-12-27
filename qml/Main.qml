import QtQuick
import QtQuick.Window

Window {
    id: window
    visible: true
    visibility: Window.FullScreen
    color: "#0E2A33"
    title: Qt.application.name

    // The design uses 1920x1080 units and grows with the screen.
    Item {
        id: stage
        width: 1920
        height: 1080
        scale: Math.min(window.width / width, window.height / height)
        anchors.centerIn: parent

        Item {
            id: header
            width: parent.width
            height: 160
            Image {
                id: logo
                source: "../assets/logo.svg"
                sourceSize: Qt.size(192, 192)
                width: 84; height: 84
                x: 64
                anchors.verticalCenter: parent.verticalCenter
            }
            Text {
                id: product
                text: Qt.application.name
                color: "#F3F6EE"
                font.pixelSize: 46
                font.weight: Font.DemiBold
                anchors { left: logo.right; leftMargin: 24; verticalCenter: parent.verticalCenter }
            }
            Text {
                text: page.item ? page.item.heading : ""
                color: "#9DBAC0"
                font.pixelSize: 32
                anchors { left: product.right; leftMargin: 32; verticalCenter: parent.verticalCenter }
            }
            Text {
                text: page.item ? page.item.status : ""
                color: "#9DBAC0"
                font.pixelSize: 32
                elide: Text.ElideRight
                width: Math.min(implicitWidth, 860)
                anchors { right: clock.left; rightMargin: 48; verticalCenter: parent.verticalCenter }
            }
            Text {
                id: clock
                color: "#F3F6EE"
                font.pixelSize: 46
                anchors { right: parent.right; rightMargin: 64; verticalCenter: parent.verticalCenter }
                Timer {
                    interval: 1000; running: true; repeat: true; triggeredOnStart: true
                    onTriggered: clock.text = Qt.formatTime(new Date(), "HH:mm")
                }
            }
        }
        Loader {
            id: page
            objectName: "page"
            focus: true
            anchors { top: header.bottom; bottom: parent.bottom; left: parent.left; right: parent.right }
            source: profiles.current ? "Home.qml" : "ProfileScreen.qml"
            onLoaded: item.forceActiveFocus()
        }
    }
}
