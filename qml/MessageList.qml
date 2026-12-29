import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import BreezeMail.Core

// Mails of the shown folder
Rectangle {
    id: messageList
    objectName: "messageList"

    // Main window
    property var host: null
    // Selected mail, 0 when there is none
    property int currentUid: 0
    // Identifiers of the mails when several are selected (Ctrl+A, Ctrl or Shift and click), otherwise empty
    property var uids: []
    readonly property int selectedCount: uids.length
    readonly property bool many: uids.length > 1
    // Largest number of mails opened in tabs at once
    readonly property int maxTabs: 20
    // Line where a selection with Shift starts
    property int anchorRow: -1

    // A mail was selected
    signal selected(int uid)
    // A mail should open in its own tab
    signal opened(int uid, string subject)

    // Selects a line
    function selectRow(row) {
        if (row < 0 || row >= list.count) {
            currentUid = 0
            return
        }
        uids = []
        anchorRow = row
        list.currentIndex = row
        currentUid = Mail.messages.get(row).uid
        list.positionViewAtIndex(row, ListView.Contain)
        selected(currentUid)
    }

    // Selects the mail that took the place of a deleted one
    function selectNext() {
        selectRow(Math.min(list.currentIndex < 0 ? 0 : list.currentIndex, list.count - 1))
    }

    // Selects exactly these mails
    function setSelection(selected) {
        if (selected.length === 1) {
            selectRow(Mail.messages.indexOf(selected[0]))
        } else {
            currentUid = 0
            uids = selected
        }
    }

    // Selects all mails of the list
    function selectAll() {
        list.forceActiveFocus()
        selectRange(0, list.count - 1)
    }

    // Selects the lines between two lines
    function selectRange(from, to) {
        var selected = []
        for (var i = Math.max(0, Math.min(from, to)); i <= Math.min(list.count - 1, Math.max(from, to)); ++i)
            selected.push(Mail.messages.get(i).uid)
        if (selected.length > 0)
            setSelection(selected)
    }

    // Adds a mail to the selection or takes it out
    function toggle(row, uid) {
        var selected = many ? uids.slice() : (currentUid > 0 ? [currentUid] : [])
        var position = selected.indexOf(uid)
        if (position < 0)
            selected.push(uid)
        else if (selected.length > 1)
            selected.splice(position, 1)
        setSelection(selected)
        anchorRow = row
        list.currentIndex = row
    }

    // Selects from the start of the selection to a line
    function extend(row) {
        var start = anchorRow >= 0 ? anchorRow : Math.max(0, list.currentIndex)
        row = Math.max(0, Math.min(row, list.count - 1))
        selectRange(start, row)
        anchorRow = start
        list.currentIndex = row
        list.positionViewAtIndex(row, ListView.Contain)
    }

    // Selected mails that are still in the list
    function selection() {
        return uids.filter(function(uid) { return Mail.messages.indexOf(uid) >= 0 })
    }

    // True when a selected mail is not flagged yet: flagging then flags all of them, otherwise it removes the flags
    function flagMissing() {
        return selection().some(function(uid) { return !Mail.messages.get(Mail.messages.indexOf(uid)).flagged })
    }

    // Flags the selected mails, or removes the flags when all have one
    function toggleFlags() {
        Mail.setManyFlagged(Mail.currentAccount, Mail.currentFolder, selection(), flagMissing())
    }

    // True when at least one selected mail is read, or unread
    function hasSeen(seen) {
        return selection().some(function(uid) { return Mail.messages.get(Mail.messages.indexOf(uid)).seen === seen })
    }

    // Marks the selected mails as read or unread
    function markSelected(seen) {
        Mail.setManySeen(Mail.currentAccount, Mail.currentFolder, selection(), seen)
    }

    // Opens the selected mails in tabs, in the order of the list
    function openSelected() {
        if (selectedCount > maxTabs)
            return
        var rows = selection().map(function(uid) { return Mail.messages.indexOf(uid) })
        rows.sort(function(a, b) { return a - b })
        host.openMessageTabs(Mail.currentAccount, Mail.currentFolder, rows.map(function(row) { return Mail.messages.get(row) }))
    }

    // Asks for a folder and moves the selected mails there, or one mail when there is no selection of several
    function moveFrom(uid) {
        var account = Mail.currentAccount
        var folder = Mail.currentFolder
        folderMenu.choose(account, folder, many ? function(path) { host.moveSelected(path) }
                                                : function(path) { Mail.moveMessage(account, folder, uid, path) })
    }

    // Ends the selection of several mails
    function dropSelection() {
        uids = []
        anchorRow = -1
    }

    function clearSelection() {
        dropSelection()
        currentUid = 0
        list.currentIndex = -1
    }

    color: Settings.darkMode ? "#1c2024" : "#ffffff"

    ListView {
        id: list

        anchors.fill: parent
        clip: true
        focus: true
        activeFocusOnTab: true
        currentIndex: -1
        model: Mail.messages
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        highlightFollowsCurrentItem: false

        Keys.onUpPressed: function(event) {
            if (event.modifiers & Qt.ShiftModifier)
                messageList.extend(currentIndex - 1)
            else
                messageList.selectRow(currentIndex - 1 < 0 ? 0 : currentIndex - 1)
        }
        Keys.onDownPressed: function(event) {
            if (event.modifiers & Qt.ShiftModifier)
                messageList.extend(currentIndex + 1)
            else
                messageList.selectRow(Math.min(currentIndex + 1, count - 1))
        }
        Keys.onEscapePressed: messageList.dropSelection()
        Keys.onReturnPressed: if (currentIndex >= 0 && !messageList.many) messageList.opened(messageList.currentUid, Mail.messages.get(currentIndex).subject)

        delegate: ItemDelegate {
            id: row

            required property int index
            required property int uid
            required property string person
            required property string subject
            required property string date
            required property bool seen
            required property bool flagged
            required property bool answered
            required property bool attachments
            required property int label
            // How probable the label is, in percent; 0 when it is not known
            required property int sure
            // Text and color of the label a language model gave
            readonly property var tag: [unknown, { text: qsTr("REPLY"), color: "#fdd835", ink: "#000000" }, { text: qsTr("OK"), color: "#2e7d32", ink: "#ffffff" },
                                        { text: qsTr("ARCHIVE"), color: "#1565c0", ink: "#ffffff" }, { text: qsTr("NEWSLETTER"), color: "#7b1fa2", ink: "#ffffff" },
                                        { text: qsTr("RECEIPT"), color: "#6d4c41", ink: "#ffffff" }, { text: qsTr("SPAM"), color: "#d32f2f", ink: "#ffffff" }][label] || null
            // A new mail of the inbox that was not checked yet
            readonly property var unknown: !seen && Labeler.ready && Mail.currentRole === 0
                                           ? { text: "???", color: Settings.darkMode ? "#ffffff" : "#000000", ink: Settings.darkMode ? "#000000" : "#ffffff" } : null

            width: list.width
            height: 64
            leftPadding: 16
            rightPadding: 14
            // Keys held down when the mouse was pressed
            property int modifiers: 0

            highlighted: uid === messageList.currentUid || messageList.uids.indexOf(uid) >= 0
            Accessible.name: person + ", " + subject + (tag ? ", " + tag.text : "")
            onClicked: {
                list.forceActiveFocus()
                if (modifiers & Qt.ShiftModifier)
                    messageList.extend(index)
                else if (modifiers & Qt.ControlModifier)
                    messageList.toggle(index, uid)
                else
                    messageList.selectRow(index)
            }
            onDoubleClicked: if (modifiers === 0) messageList.opened(uid, subject)

            TapHandler {
                acceptedButtons: Qt.LeftButton
                onPressedChanged: if (pressed) row.modifiers = point.modifiers
            }

            TapHandler {
                acceptedButtons: Qt.RightButton
                onTapped: {
                    // The menu works on the selection when it is opened there
                    if (messageList.uids.indexOf(row.uid) < 0)
                        messageList.selectRow(row.index)
                    menu.flagMissing = messageList.many ? messageList.flagMissing() : !row.flagged
                    menu.hasRead = messageList.many ? messageList.hasSeen(true) : row.seen
                    menu.hasUnread = messageList.many ? messageList.hasSeen(false) : !row.seen
                    menu.popup()
                }
            }

            // Mark of an unread mail
            Rectangle {
                visible: !row.seen
                width: 4
                height: parent.height - 16
                y: 8
                x: 3
                radius: 2
                color: Material.accentColor
            }

            Menu {
                id: menu

                // The entry sets the flag; otherwise it removes it
                property bool flagMissing: true
                // There are read or unread mails to mark; several mails can have both
                property bool hasRead: false
                property bool hasUnread: false

                // As wide as the longest text; the languages differ
                width: {
                    var result = 200
                    for (var i = 0; i < count; ++i)
                        result = Math.max(result, itemAt(i).implicitWidth)
                    return result
                }

                MenuItem {
                    text: messageList.many ? qsTr("Open %n mail(s) in tabs", "", messageList.selectedCount) : qsTr("Open in a tab")
                    enabled: messageList.selectedCount <= messageList.maxTabs
                    onTriggered: messageList.many ? messageList.openSelected() : messageList.opened(row.uid, row.subject)
                }

                MenuItem {
                    text: messageList.many ? qsTr("Mark %n mail(s) as unread", "", messageList.selectedCount) : qsTr("Mark as unread")
                    visible: menu.hasRead
                    height: visible ? implicitHeight : 0
                    onTriggered: messageList.many ? messageList.markSelected(false)
                                                  : Mail.setSeen(Mail.currentAccount, Mail.currentFolder, row.uid, false)
                }

                MenuItem {
                    text: messageList.many ? qsTr("Mark %n mail(s) as read", "", messageList.selectedCount) : qsTr("Mark as read")
                    visible: menu.hasUnread
                    height: visible ? implicitHeight : 0
                    onTriggered: messageList.many ? messageList.markSelected(true)
                                                  : Mail.setSeen(Mail.currentAccount, Mail.currentFolder, row.uid, true)
                }

                MenuItem {
                    text: messageList.many ? (menu.flagMissing ? qsTr("Flag %n mail(s)", "", messageList.selectedCount)
                                                                 : qsTr("Remove flag from %n mail(s)", "", messageList.selectedCount))
                                           : (menu.flagMissing ? qsTr("Flag") : qsTr("Remove flag"))
                    onTriggered: messageList.many ? messageList.toggleFlags()
                                                  : Mail.setFlagged(Mail.currentAccount, Mail.currentFolder, row.uid, menu.flagMissing)
                }

                MenuItem {
                    text: messageList.many ? qsTr("Move %n mail(s) to a folder", "", messageList.selectedCount) : qsTr("Move to a folder")
                    onTriggered: messageList.moveFrom(row.uid)
                }

                MenuItem {
                    text: messageList.many ? qsTr("Delete %n mail(s)", "", messageList.selectedCount) : qsTr("Delete")
                    onTriggered: messageList.many ? messageList.host.deleteSelected()
                                                  : messageList.host.deleteMessage(Mail.currentAccount, Mail.currentFolder, row.uid)
                }
            }

            contentItem: ColumnLayout {
                spacing: 3

                RowLayout {
                    spacing: 8

                    Label {
                        text: row.person.length > 0 ? row.person : qsTr("(unknown)")
                        textFormat: Text.PlainText
                        font.pixelSize: 14
                        font.weight: row.seen ? Font.Normal : Font.Bold
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }

                    Label {
                        text: row.date
                        font.pixelSize: 12
                        opacity: 0.65
                    }
                }

                RowLayout {
                    spacing: 8

                    Label {
                        visible: row.answered
                        text: "\uE8CA"
                        font.family: "Segoe Fluent Icons"
                        font.pixelSize: 12
                        opacity: 0.6
                    }

                    Label {
                        text: row.subject.length > 0 ? row.subject : qsTr("(no subject)")
                        textFormat: Text.PlainText
                        font.weight: row.seen ? Font.Normal : Font.DemiBold
                        font.pixelSize: 13
                        opacity: row.seen ? 0.75 : 1
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }

                    Rectangle {
                        visible: row.tag !== null
                        color: row.tag ? row.tag.color : "transparent"
                        radius: 4
                        implicitWidth: tagText.implicitWidth + 12
                        implicitHeight: tagText.implicitHeight + 4

                        ToolTip.visible: tagHover.hovered && row.label > 0 && row.sure > 0
                        ToolTip.delay: 300
                        ToolTip.text: qsTr("%1 % sure").arg(row.sure)

                        HoverHandler {
                            id: tagHover
                        }

                        Label {
                            id: tagText
                            anchors.centerIn: parent
                            text: row.tag ? row.tag.text : ""
                            color: row.tag ? row.tag.ink : "transparent"
                            font.pixelSize: 11
                            font.weight: Font.Bold
                        }
                    }

                    Label {
                        visible: row.attachments
                        text: "\uE723"
                        font.family: "Segoe Fluent Icons"
                        font.pixelSize: 13
                        opacity: 0.6
                    }

                    Label {
                        visible: row.flagged
                        text: "\uE7C1"
                        font.family: "Segoe Fluent Icons"
                        font.pixelSize: 13
                        color: "#e53935"
                    }
                }
            }

            Rectangle {
                anchors.bottom: parent.bottom
                x: 16
                width: parent.width - 16
                height: 1
                color: Material.dividerColor
                opacity: 0.5
            }
        }

        footer: Item {
            width: list.width
            height: more.visible ? 56 : 0

            PushButton {
                id: more
                anchors.centerIn: parent
                visible: Mail.searchText.length === 0 && list.count > 0 && list.count < Mail.total
                enabled: !Mail.loading
                flat: true
                text: Mail.loading ? qsTr("Loading...") : qsTr("Show older mails")
                onClicked: Mail.loadMore()
            }
        }
    }

    // Outside of the lines, which can be renewed while it is open
    FolderMenu { id: folderMenu }

    // First start and empty states
    ColumnLayout {
        anchors.centerIn: parent
        width: parent.width - 60
        visible: list.count === 0
        spacing: 12

        BusyIndicator {
            running: visible
            visible: Mail.loading
            Layout.alignment: Qt.AlignHCenter
        }

        Label {
            visible: !Mail.loading
            text: {
                if (Mail.accounts.length === 0)
                    return qsTr("Add your mail account to begin.")
                if (Mail.listError.length > 0)
                    return Mail.listError
                if (Mail.currentFolder.length === 0)
                    return ""
                return Mail.searchText.length > 0 ? qsTr("Nothing found") : qsTr("No mails here")
            }
            textFormat: Text.PlainText
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            opacity: 0.65
            Layout.fillWidth: true
        }

        PushButton {
            visible: Mail.accounts.length === 0
            text: qsTr("Add account")
            highlighted: true
            Layout.alignment: Qt.AlignHCenter
            onClicked: messageList.host.openAccount("")
        }
    }
}
