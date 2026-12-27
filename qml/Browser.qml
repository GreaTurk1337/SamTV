import QtQuick
import TvApp.Core

FocusScope {
    id: root
    property int kind
    property color accent
    signal back()

    readonly property bool live: kind === 0
    readonly property var sorts: live ? [[0, "Channel number"], [1, "Name"]]
                                      : [[2, "Recently added"], [1, "Name"], [3, "Rating"]]
    property int sortIndex: 0
    property string query
    property real now: Date.now() / 1000
    property var playing    // the channel that is on
    readonly property var programs: root.now && live && grid.currentItem ? items.guide(grid.currentItem.itemId) : []

    function time(seconds) { return Qt.formatTime(new Date(seconds * 1000), "HH:mm") }
    function updateGuide() {
        now = Date.now() / 1000
        items.updatePrograms()
        if (player.active && playing) player.setGuide(guideText(playing))
    }
    function guideText(id) {
        const list = items.guide(id), next = list.findIndex(p => p.start > Date.now() / 1000)
        return (next !== 0 && list.length ? list[0].title : "") + (next >= 0 ? (next ? "     " : "") + time(list[next].start) + "  " + list[next].title : "")
    }
    Timer { interval: 60000; repeat: true; running: root.live; onTriggered: root.updateGuide() }

    ItemModel {
        id: items
        kind: root.kind
        sort: root.sorts[root.sortIndex][0]
        search: root.query
        category: categories.currentItem ? categories.currentItem.modelData.id : 0
        group: categories.currentItem ? categories.currentItem.modelData.group : ""
        onLoaded: {
            // The first list arrives while this screen is open; the categories come with it.
            if (categories.tree.length < 4) categories.model = categories.tree = items.categories()
            grid.currentIndex = Math.max(0, Math.min(grid.keep, items.count - 1))
            if (!grid.keep) grid.positionViewAtBeginning()
            grid.keep = 0
        }
    }

    function open() {
        const cell = grid.currentItem
        if (!cell) return
        const url = library.url(cell.itemId)
        if (url) {
            player.play(url, cell.name, live)
            playing = live ? cell.itemId : undefined
            if (live) player.setGuide(guideText(playing))
            watched.start(cell.itemId)
        }
        else if (kind === 2) episodes.load(cell.itemId, cell.name)
        else toast.show("This item could not be opened. Update the channel list in Settings.")
    }
    function favorite() {
        const cell = grid.currentItem
        if (!cell) return
        const name = cell.name
        toast.show(name + (items.toggleFavorite(grid.currentIndex) ? " added to favorites" : " removed from favorites"))
        if (items.category === -1) { grid.keep = grid.currentIndex; items.refresh() }
    }
    function save(url, title) {
        toast.show(downloads.add(url, title) ? "Download added. See Saved on the home screen." : "This is already in Saved")
    }
    function options() {
        const cell = grid.currentItem
        if (!cell) return
        if (kind !== 1) { favorite(); return }
        const url = library.url(cell.itemId), name = cell.name
        if (!url) { favorite(); return }
        menu.show(name, grid, [["Play", open], ["Download", () => save(url, name)], [cell.favorite ? "Remove from favorites" : "Add to favorites", favorite]])
    }
    function askClear() {
        if (items.count) confirm.forceActiveFocus()
        else toast.show("The recently watched list is already empty")
    }
    // Keeps channels that were only passed by out of the list.
    Timer {
        id: watched
        property var itemId
        function start(id) { itemId = id; restart() }
        interval: 10000
        onTriggered: items.markWatched(itemId)
    }
    Connections {
        target: library
        function onImported(kind) { if (kind === root.kind) { categories.folder = -1; categories.model = categories.tree = []; items.refresh() } }
        function onGuideChanged() { if (root.live) root.updateGuide() }
        function onEpisodesReady(itemId, list, error) { if (itemId === episodes.series) episodes.ready(list, error) }
    }
    Connections {
        target: player
        function onStep(delta) {
            const next = grid.currentIndex + delta
            if (!root.live || next < 0 || next >= grid.count) return
            grid.currentIndex = next
            root.open()
        }
        function onActiveChanged() {
            if (player.active) return
            root.playing = undefined
            watched.stop()
            if (items.category === -2) items.refresh()
        }
    }

    Keys.onPressed: event => {
        if (event.key === Qt.Key_Escape || event.key === Qt.Key_Back) {
            if (episodes.visible) episodes.close()
            else if (query) query = ""
            else if (categories.folder >= 0) categories.closeFolder()
            else back()
        } else if (event.key === Qt.Key_Tab) {
            sortIndex = (sortIndex + 1) % sorts.length
        } else if (event.key === Qt.Key_Delete && items.category === -2 && !episodes.visible) {
            askClear()
        } else if (event.key === Qt.Key_Backspace) {
            query = query.slice(0, -1)
        } else if (event.text.length === 1 && event.text >= " " && !(event.modifiers & (Qt.ControlModifier | Qt.AltModifier))) {
            if (event.text !== " " || query) query += event.text
        } else return
        event.accepted = true
    }

    ListView {
        id: categories
        x: 48
        width: 330
        height: parent.height
        model: []
        property var tree: []
        property int folder: -1     // row of the open folder in the list above
        function openFolder() { folder = currentIndex; model = tree[folder].children; currentIndex = 0 }
        function closeFolder() { const at = folder; folder = -1; model = tree; currentIndex = at; positionViewAtIndex(at, ListView.Center); forceActiveFocus() }
        KeyNavigation.right: grid
        Keys.onLeftPressed: if (folder >= 0) closeFolder()
        highlightMoveDuration: 120
        Keys.onPressed: event => {
            const row = currentItem ? currentItem.modelData : null
            event.accepted = (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && row && (row.id === -2 || !!row.children)
            if (!event.accepted || event.isAutoRepeat) return
            if (row.children) openFolder()
            else root.askClear()
        }
        delegate: Item {
            required property var modelData
            required property int index
            readonly property bool here: ListView.isCurrentItem
            width: 330
            height: 76
            Rectangle {
                anchors.fill: parent
                anchors.margins: 3
                radius: 10
                color: here && categories.activeFocus ? root.accent : here ? "#1E4A57" : "transparent"
            }
            Text {
                text: modelData.name
                color: here && categories.activeFocus ? "#0E2A33" : "#F3F6EE"
                font.pixelSize: 30
                elide: Text.ElideRight
                x: 22
                width: total.x - x - 12
                anchors.verticalCenter: parent.verticalCenter
            }
            Text {
                id: total
                text: modelData.id < 0 ? "" : Number(modelData.count).toLocaleString(Qt.locale("en_US"), "f", 0) + (modelData.children ? "  \u203a" : "")
                color: here && categories.activeFocus ? "#0E2A33" : "#9DBAC0"
                font.pixelSize: 26
                anchors { right: parent.right; rightMargin: 20; verticalCenter: parent.verticalCenter }
            }
        }
    }

    Item {
        id: bar
        x: 420
        width: parent.width - x - 64
        height: 72
        Text {
            text: root.query ? root.query : root.kind === 1 ? "Type to search. Hold Enter to download" : "Type to search. Hold Enter to favorite"
            color: root.query ? "#F3F6EE" : "#9DBAC0"
            font.pixelSize: 38
            elide: Text.ElideLeft
            width: parent.width - 620
            anchors.verticalCenter: parent.verticalCenter
        }
        Text {
            text: Number(items.count).toLocaleString(Qt.locale("en_US"), "f", 0) + (items.count === 1 ? " item" : " items") + (items.category === -2 ? "  (Delete clears)" : ", sorted by " + root.sorts[root.sortIndex][1].toLowerCase() + "  (Tab)")
            color: "#9DBAC0"
            font.pixelSize: 30
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
        }
        Rectangle { width: parent.width; height: 3; anchors.bottom: parent.bottom; color: root.query ? root.accent : "#1E4A57" }
    }

    GridView {
        id: grid
        focus: true
        clip: true
        x: 420
        y: 92
        width: bar.width
        height: parent.height - y - (root.live ? 92 : 0)
        model: items
        cellWidth: root.live ? width : Math.floor(width / 6)
        cellHeight: root.live ? 88 : 424
        cacheBuffer: cellHeight * 4
        highlightMoveDuration: 110
        preferredHighlightBegin: root.live ? cellHeight : 0
        preferredHighlightEnd: root.live ? height - cellHeight : height
        highlightRangeMode: GridView.ApplyRange

        property int keep: 0        // row to keep selected after a refresh
        property bool pressed: false
        property bool held: false
        readonly property int columns: root.live ? 1 : 6
        readonly property int pageStep: columns * Math.max(1, Math.floor(height / cellHeight))
        Keys.onLeftPressed: if (currentIndex % columns === 0) categories.forceActiveFocus(); else currentIndex--
        Keys.onPressed: event => {
            switch (event.key) {
            case Qt.Key_PageDown: currentIndex = Math.min(count - 1, currentIndex + pageStep); break
            case Qt.Key_PageUp: currentIndex = Math.max(0, currentIndex - pageStep); break
            case Qt.Key_Home: currentIndex = 0; break
            case Qt.Key_End: currentIndex = count - 1; break
            // A short press opens on release. Holding shows the options of a film and changes the favourite of anything else.
            case Qt.Key_Return: case Qt.Key_Enter:
                if (!event.isAutoRepeat) { pressed = true; held = false }
                else if (pressed && !held) { held = true; pressed = false; root.options() }
                break
            default: return
            }
            event.accepted = true
        }
        Keys.onReleased: event => {
            if (event.isAutoRepeat || (event.key !== Qt.Key_Return && event.key !== Qt.Key_Enter)) return
            if (pressed && !held) root.open()
            pressed = false
        }

        delegate: Item {
            id: cell
            required property string name
            required property int num
            required property real rating
            required property var itemId
            required property string logo
            required property bool favorite
            required property string program
            required property real programStart
            required property real programStop
            readonly property bool here: GridView.isCurrentItem && grid.activeFocus
            readonly property color ink: here ? "#0E2A33" : "#F3F6EE"
            width: grid.cellWidth
            height: grid.cellHeight

            Rectangle {
                anchors { fill: parent; margins: root.live ? 3 : 6 }
                radius: 10
                color: cell.here ? root.accent : "transparent"
            }
            Rectangle {
                visible: !root.live && !picture.visible
                anchors.fill: picture
                color: cell.here ? "#0E2A33" : "#17404C"
                Text {
                    text: cell.name.replace(/^[^\p{L}\p{N}]+/u, "").charAt(0)
                    color: root.accent
                    font { pixelSize: 110; weight: Font.Bold }
                    anchors.centerIn: parent
                }
            }
            Image {
                id: picture
                source: cell.logo.startsWith("http") ? cell.logo : ""
                asynchronous: true
                fillMode: root.live ? Image.PreserveAspectFit : Image.PreserveAspectCrop
                sourceSize: root.live ? Qt.size(200, 128) : Qt.size(440, 660)
                x: root.live ? 130 : 14
                y: root.live ? 12 : 14
                width: root.live ? 100 : cell.width - 28
                height: root.live ? cell.height - 24 : 296
                visible: status === Image.Ready
            }
            Rectangle {
                visible: !root.live && cell.rating > 0
                anchors { right: picture.right; top: picture.top; margins: 8 }
                width: score.width + 20
                height: 38
                radius: 6
                color: "#0E2A33"
                Text {
                    id: score
                    text: cell.rating.toLocaleString(Qt.locale("en_US"), "f", 1)
                    color: "#F3F6EE"
                    font { pixelSize: 24; weight: Font.DemiBold }
                    anchors.centerIn: parent
                }
            }
            Rectangle {
                visible: cell.favorite
                x: root.live ? cell.width - 72 : 22
                y: root.live ? (cell.height - height) / 2 : 22
                width: 44
                height: 38
                radius: 6
                color: "#0E2A33"
                Text { text: "\u2605"; color: "#F2C230"; font.pixelSize: 26; anchors.centerIn: parent }
            }
            Text {
                visible: root.live
                text: cell.num
                color: cell.here ? "#0E2A33" : "#9DBAC0"
                font.pixelSize: 30
                horizontalAlignment: Text.AlignRight
                width: 100
                anchors.verticalCenter: parent.verticalCenter
            }
            Text {
                text: cell.name
                color: cell.ink
                font.pixelSize: root.live ? 38 : 26
                font.weight: cell.here && !root.live ? Font.DemiBold : Font.Normal
                wrapMode: root.live ? Text.NoWrap : Text.Wrap
                elide: Text.ElideRight
                maximumLineCount: root.live ? 1 : 3
                lineHeight: root.live ? 1 : 0.92
                x: root.live ? 256 : 16
                y: root.live ? (cell.height - height) / 2 : 318
                width: (cell.program ? 760 : cell.width) - x - (root.live && !cell.program ? 88 : 16)
            }
            Text {
                visible: cell.program
                text: cell.program
                color: cell.ink
                font.pixelSize: 30
                elide: Text.ElideRight
                x: 776
                y: 18
                width: cell.width - x - 88
            }
            Rectangle {
                visible: cell.program
                x: 776
                y: 62
                width: cell.width - x - 88
                height: 5
                color: cell.here ? "#5C0E2A33" : "#1E4A57"
                Rectangle {
                    width: parent.width * Math.max(0, Math.min(1, (root.now - cell.programStart) / (cell.programStop - cell.programStart)))
                    height: parent.height
                    color: cell.here ? "#0E2A33" : root.accent
                }
            }
        }
    }

    Row {
        id: upcoming
        visible: root.live && items.count > 0
        x: 420
        y: parent.height - 80
        width: bar.width
        readonly property var list: root.programs.filter(p => p.start > root.now).slice(0, 3)
        Text { visible: !upcoming.list.length; text: "No upcoming programmes for this channel"; color: "#9DBAC0"; font.pixelSize: 28; x: 24; height: 64; verticalAlignment: Text.AlignVCenter }
        Repeater {
            model: upcoming.list
            Item {
                required property var modelData
                width: upcoming.width / 3
                height: 64
                Text { id: starts; text: root.time(modelData.start); color: root.accent; font { pixelSize: 28; weight: Font.DemiBold } x: 24; anchors.verticalCenter: parent.verticalCenter }
                Text { text: modelData.title; color: "#F3F6EE"; font.pixelSize: 28; elide: Text.ElideRight; x: starts.x + starts.width + 16; width: parent.width - x; anchors.verticalCenter: parent.verticalCenter }
            }
        }
    }

    Text {
        visible: items.count === 0
        text: root.query ? "No results. Press Esc to clear the search." : library.busy ? "Preparing the list"
            : items.category === -1 ? "No favorites yet. Hold Enter on an item to add it."
            : items.category === -2 ? "Nothing watched yet." : "Nothing here yet."
        color: "#F3F6EE"
        font.pixelSize: 40
        x: 420
        y: 130
    }

    Rectangle {
        id: episodes
        property var series
        property string name
        property string info
        function load(id, title) {
            series = id; name = title; list.model = []; info = "Loading episodes"
            visible = true; list.forceActiveFocus()
            library.requestEpisodes(id)
        }
        function ready(items, error) { list.model = items; info = error || (items.length ? "" : "No episodes found for this series.") }
        function close() { visible = false; series = undefined; grid.forceActiveFocus() }
        visible: false
        anchors.fill: parent
        color: "#0E2A33"
        Text {
            text: episodes.name
            color: "#F3F6EE"
            font.pixelSize: 64
            font.weight: Font.Bold
            elide: Text.ElideRight
            x: 72; width: parent.width - 520
        }
        Text { text: episodes.info; color: "#9DBAC0"; font.pixelSize: 40; x: 72; y: 120 }
        Text { visible: list.count > 0; text: "Hold Enter to download"; color: "#9DBAC0"; font.pixelSize: 30; anchors { right: parent.right; rightMargin: 64 } y: 24 }
        ListView {
            id: list
            clip: true
            x: 48; y: 110
            width: parent.width - 112
            height: parent.height - y
            highlightMoveDuration: 110
            property bool pressed: false
            Keys.onPressed: event => {
                if (event.key !== Qt.Key_Return && event.key !== Qt.Key_Enter) return
                event.accepted = true
                if (!event.isAutoRepeat) pressed = true
                else if (pressed) { pressed = false; options() }
            }
            Keys.onReleased: event => {
                if (event.isAutoRepeat || (event.key !== Qt.Key_Return && event.key !== Qt.Key_Enter)) return
                if (pressed) play()
                pressed = false
            }
            function title(e) { return episodes.name + "  S" + e.season + " E" + e.episode }
            function options() {
                const e = model[currentIndex]
                if (!e) return
                const season = model.filter(x => x.season === e.season)
                menu.show(title(e), list, [["Play", play], ["Download this episode", () => root.save(e.url, title(e))],
                    ["Download season " + e.season + " (" + season.length + (season.length === 1 ? " episode)" : " episodes)"), () => {
                        const added = season.filter(x => downloads.add(x.url, title(x))).length
                        toast.show(added ? added + (added === 1 ? " episode" : " episodes") + " will be downloaded. See Saved on the home screen." : "This season is already in Saved")
                    }]])
            }
            function play() {
                const e = model[currentIndex]
                if (!e) return
                player.play(e.url, title(e), false)
                watched.start(episodes.series)
            }
            delegate: Rectangle {
                required property var modelData
                readonly property color ink: ListView.isCurrentItem ? "#0E2A33" : "#F3F6EE"
                width: ListView.view.width
                height: 84
                radius: 10
                color: ListView.isCurrentItem ? root.accent : "transparent"
                Text {
                    id: number
                    text: "Season " + modelData.season + ", episode " + modelData.episode
                    color: ink; font.pixelSize: 34; font.weight: Font.DemiBold
                    x: 24; width: 370
                    anchors.verticalCenter: parent.verticalCenter
                }
                Text {
                    text: modelData.title
                    color: ink; font.pixelSize: 34; elide: Text.ElideRight
                    x: 420; width: parent.width - x - 24
                    anchors.verticalCenter: parent.verticalCenter
                }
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
            if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) items.clearWatched()
            else if (event.key !== Qt.Key_Escape && event.key !== Qt.Key_Back) return
            categories.forceActiveFocus()
        }
        Text { id: question; text: "Clear the recently watched list?"; color: "#0E2A33"; font { pixelSize: 44; weight: Font.Bold } x: 60; y: 48 }
        Text { text: "Enter clears it. Esc keeps it."; color: "#0E2A33"; font.pixelSize: 32; x: 60; y: 124 }
    }

    Rectangle {
        id: menu
        property var choices: []
        property int current: 0
        property Item opener
        function show(title, from, list) { heading.text = title; opener = from; choices = list; current = 0; forceActiveFocus() }
        visible: activeFocus
        anchors.centerIn: parent
        width: 860
        height: 150 + choices.length * 84
        radius: 12
        color: "#F3F6EE"
        Keys.onPressed: event => {
            event.accepted = true
            if (event.key === Qt.Key_Up) current = Math.max(0, current - 1)
            else if (event.key === Qt.Key_Down) current = Math.min(choices.length - 1, current + 1)
            else if (event.isAutoRepeat) return
            else if (event.key === Qt.Key_Escape || event.key === Qt.Key_Back) opener.forceActiveFocus()
            else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) { opener.forceActiveFocus(); choices[current][1]() }
        }
        Text { id: heading; color: "#0E2A33"; font { pixelSize: 40; weight: Font.Bold } elide: Text.ElideRight; x: 48; y: 36; width: parent.width - 96 }
        Column {
            x: 24
            y: 110
            Repeater {
                model: menu.choices
                Rectangle {
                    required property var modelData
                    required property int index
                    width: menu.width - 48
                    height: 84
                    radius: 10
                    color: menu.current === index ? root.accent : "transparent"
                    Text { text: modelData[0]; color: "#0E2A33"; font.pixelSize: 36; x: 24; anchors.verticalCenter: parent.verticalCenter }
                }
            }
        }
    }

    Rectangle {
        id: toast
        function show(text) { message.text = text; visible = true; hide.restart() }
        visible: false
        color: "#F3F6EE"
        radius: 12
        width: message.width + 72
        height: 88
        anchors { bottom: parent.bottom; bottomMargin: 48; horizontalCenter: grid.horizontalCenter }
        Text {
            id: message
            anchors.centerIn: parent
            color: "#0E2A33"
            font.pixelSize: 32
            elide: Text.ElideRight
            width: Math.min(implicitWidth, 1240)
        }
        Timer { id: hide; interval: 3000; onTriggered: toast.visible = false }
    }
}
