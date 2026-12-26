import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Dialogs
import QtQuick.Layouts
import BreezeMail.Core

// Shows one mail: next to the list, or in its own tab
Rectangle {
    id: pane

    // Main window
    property var host: null
    // Mail being shown
    property string account: ""
    property string folder: ""
    property int uid: 0
    // Mails selected in the list next to it
    property int selectedCount: 0
    // Kind of page for the main window
    readonly property bool isMessage: true
    readonly property bool isModified: false
    // Magnification of the text
    property real zoom: 1
    // Address of the link under the mouse
    readonly property string hoveredLink: body.hoveredLink
    // The mail is flagged for follow-up
    readonly property bool flagged: view.flagged

    // Shows a mail
    function show(accountId, folderPath, id) {
        account = accountId
        folder = folderPath
        uid = id
        attachmentDialog.close()
        flick.contentY = 0
        flick.contentX = 0
        view.load(account, folder, uid)
    }

    // Asks where to save an attachment
    function saveAttachment(index, name) {
        saveDialog.index = index
        saveDialog.selectedFile = saveDialog.currentFolder + "/" + encodeURIComponent(name)
        saveDialog.open()
    }

    // Asks whether to open or save an attachment
    function askAttachment(index, name) {
        attachmentDialog.index = index
        attachmentDialog.name = name
        attachmentDialog.open()
    }

    // Shows nothing
    function forget() {
        attachmentDialog.close()
        uid = 0
        view.clear()
    }

    // Opens a compose tab with an answer
    function answer(mode) {
        if (view.loaded)
            host.composeAnswer(view.answer(mode))
    }

    function remove() {
        if (uid > 0)
            host.deleteMessage(account, folder, uid)
    }

    // Flags the mail, or removes the flag
    function toggleFlag() {
        if (view.loaded)
            Mail.setFlagged(account, folder, uid, !view.flagged)
    }

    // Zooms in (1), out (-1) or back to normal (0)
    function changeZoom(direction) {
        zoom = direction === 0 ? 1 : Math.max(0.5, Math.min(3, Math.round((zoom + direction * 0.1) * 10) / 10))
        host.showNotice(qsTr("Zoom: %1%").arg(Math.round(zoom * 100)))
    }

    color: Settings.darkMode ? "#1c2024" : "#ffffff"

    MessageView { id: view }

    Label {
        anchors.centerIn: parent
        width: parent.width - 60
        visible: !view.loaded && !view.loading && pane.selectedCount < 2
        text: view.error.length > 0 ? view.error : (Mail.accounts.length > 0 ? qsTr("Select a mail to read it") : "")
        textFormat: Text.PlainText
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
        opacity: 0.55
    }

    // Several mails are selected
    ColumnLayout {
        anchors.centerIn: parent
        visible: pane.selectedCount > 1
        spacing: 16

        Label {
            text: qsTr("%n mail(s) selected", "", pane.selectedCount)
            font.pixelSize: 20
            Layout.alignment: Qt.AlignHCenter
        }

        PushButton {
            text: qsTr("Delete")
            highlighted: true
            Layout.alignment: Qt.AlignHCenter
            onClicked: pane.host.deleteSelected()
        }
    }

    BusyIndicator {
        anchors.centerIn: parent
        running: view.loading
        visible: running
    }

    ColumnLayout {
        anchors.fill: parent
        visible: view.loaded
        spacing: 0

        // Actions
        RowLayout {
            spacing: 0
            Layout.fillWidth: true
            Layout.leftMargin: 8
            Layout.rightMargin: 8
            Layout.topMargin: 4

            IconButton { glyph: "\uE8CA"; hint: qsTr("Reply (Ctrl+R)"); onClicked: pane.answer("reply") }
            IconButton { glyph: "\uE8C2"; hint: qsTr("Reply to all (Ctrl+Shift+R)"); onClicked: pane.answer("replyAll") }
            IconButton { glyph: "\uE89C"; hint: qsTr("Forward (Ctrl+L)"); onClicked: pane.answer("forward") }

            // Envelope with a square in the circle, like the arrows of the three signs before it
            IconButton {
                drawing: "M888 1920H313A313 313 0 0 1 0 1607V569A313 313 0 0 1 313 256H1735A313 313 0 0 1 2048 569V1014"
                         + "A736 736 0 0 0 1920 888V753L1811 818A736 736 0 0 0 1659 760L1920 604V576A192 192 0 0 0 1728 384"
                         + "H320A192 192 0 0 0 128 576V604L870 1049A736 736 0 0 0 805 1160L128 753V1600A192 192 0 0 0 320 1792"
                         + "H809A736 736 0 0 0 888 1920Z"
                         + "M896 1472A576 576 0 0 1 2048 1472A576 576 0 0 1 896 1472Z"
                         + "M1216 1216H1728V1728H1216Z"
                hint: qsTr("Forward original, like a new mail (Ctrl+Shift+L)")
                onClicked: pane.answer("forwardOriginal")
            }

            ToolSeparator {}

            IconButton {
                readonly property string target: view.loaded ? Mail.folderFor(pane.account, 3) : ""
                visible: target.length > 0 && target !== pane.folder
                glyph: "\uE7B8"
                hint: qsTr("Archive")
                onClicked: Mail.moveMessage(pane.account, pane.folder, pane.uid, target)
            }

            IconButton {
                readonly property string target: view.loaded ? Mail.folderFor(pane.account, 4) : ""
                visible: target.length > 0 && target !== pane.folder
                glyph: "\uE7BA"
                hint: qsTr("Junk")
                onClicked: Mail.moveMessage(pane.account, pane.folder, pane.uid, target)
            }

            IconButton { glyph: "\uE74D"; hint: qsTr("Delete (Del)"); onClicked: pane.remove() }

            IconButton {
                glyph: "\uE8DE"
                hint: qsTr("Move to a folder")
                onClicked: {
                    folderMenu.targets = Mail.foldersOf(pane.account)
                    folderMenu.popup()
                }

                Menu {
                    id: folderMenu

                    property var targets: []

                    // Long lists scroll
                    height: Math.min(implicitHeight, pane.height * 0.8)

                    Repeater {
                        model: folderMenu.targets

                        MenuItem {
                            id: folderEntry

                            required property var modelData

                            enabled: modelData.path !== pane.folder
                            Accessible.name: modelData.name
                            contentItem: Label {
                                text: folderEntry.modelData.name
                                textFormat: Text.PlainText
                                elide: Text.ElideRight
                                verticalAlignment: Text.AlignVCenter
                                opacity: folderEntry.enabled ? 1 : 0.4
                            }
                            onTriggered: Mail.moveMessage(pane.account, pane.folder, pane.uid, modelData.path)
                        }
                    }
                }
            }

            Item { Layout.fillWidth: true }

            IconButton {
                glyph: "\uE7C1"
                glyphColor: view.flagged ? "#e53935" : Material.foreground
                hint: view.flagged ? qsTr("Remove flag (Ctrl+Shift+G)") : qsTr("Flag (Ctrl+Shift+G)")
                onClicked: pane.toggleFlag()
            }

            IconButton {
                glyph: "\uE8C3"
                hint: qsTr("Mark as unread")
                onClicked: Mail.setSeen(pane.account, pane.folder, pane.uid, false)
            }
        }

        // Header
        ColumnLayout {
            spacing: 3
            Layout.fillWidth: true
            Layout.leftMargin: 20
            Layout.rightMargin: 20
            Layout.topMargin: 4
            Layout.bottomMargin: 10

            TextEdit {
                text: view.subject.length > 0 ? view.subject : qsTr("(no subject)")
                textFormat: TextEdit.PlainText
                readOnly: true
                selectByMouse: true
                color: Material.foreground
                selectionColor: Material.accentColor
                font.pixelSize: 21
                font.weight: Font.DemiBold
                wrapMode: TextEdit.Wrap
                Layout.fillWidth: true
            }

            RowLayout {
                spacing: 6
                Layout.fillWidth: true
                Layout.topMargin: 4

                // The address is always shown: names are easy to fake
                Label {
                    text: view.from
                    textFormat: Text.PlainText
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }

                IconButton {
                    // Read again when the address book changes
                    visible: view.fromEmail.length > 0 && (Contacts.count, !Contacts.contains(view.fromEmail))
                    implicitWidth: 28
                    implicitHeight: 28
                    glyph: "\uE8FA"
                    hint: qsTr("Add to contacts")
                    onClicked: Contacts.save("", view.fromName === view.fromEmail ? "" : view.fromName, view.fromEmail, false)
                }

                Label {
                    text: view.date
                    opacity: 0.65
                    font.pixelSize: 12
                }
            }

            Label {
                visible: view.to.length > 0
                text: qsTr("To: %1").arg(view.to)
                textFormat: Text.PlainText
                opacity: 0.7
                font.pixelSize: 12
                elide: Text.ElideRight
                Layout.fillWidth: true
            }

            Label {
                visible: view.cc.length > 0
                text: qsTr("Cc: %1").arg(view.cc)
                textFormat: Text.PlainText
                opacity: 0.7
                font.pixelSize: 12
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
        }

        // Remote pictures and trackers
        Rectangle {
            visible: view.blockedImages > 0 || view.trackers > 0
            color: Settings.darkMode ? "#22333f" : "#e3f2fd"
            Layout.fillWidth: true
            Layout.preferredHeight: 44

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 20
                anchors.rightMargin: 12
                spacing: 6

                Label {
                    text: {
                        var parts = []
                        if (view.blockedImages > 0)
                            parts.push(qsTr("%n remote picture(s) not loaded", "", view.blockedImages))
                        if (view.trackers > 0)
                            parts.push(qsTr("%n tracker(s) removed", "", view.trackers))
                        return parts.join(", ")
                    }
                    font.pixelSize: 13
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }

                BusyIndicator {
                    running: view.loadingImages
                    visible: running
                    Layout.preferredWidth: 32
                    Layout.preferredHeight: 32
                }

                PushButton {
                    visible: view.blockedImages > 0 && !view.loadingImages && !Settings.blockRemoteContent
                    flat: true
                    text: qsTr("Load once")
                    onClicked: view.loadImages()
                }

                PushButton {
                    visible: view.blockedImages > 0 && !view.loadingImages && !Settings.blockRemoteContent
                    flat: true
                    text: qsTr("Trust sender")
                    onClicked: view.trustSender()
                }
            }
        }

        Rectangle {
            color: Material.dividerColor
            Layout.fillWidth: true
            Layout.preferredHeight: 1
        }

        // Text. Formatted mails are made for white paper, so they are shown on it in dark mode too
        Rectangle {
            clip: true
            color: view.isHtml ? "#ffffff" : "transparent"
            Layout.fillWidth: true
            Layout.fillHeight: true

            Flickable {
                id: flick

                anchors.fill: parent
                boundsBehavior: Flickable.StopAtBounds
                // The mouse selects text; the wheel and the scroll bars scroll
                acceptedButtons: Qt.NoButton
                contentWidth: Math.max(width, body.contentWidth * pane.zoom + 40)
                contentHeight: body.height * pane.zoom + 40
                ScrollBar.vertical: ScrollBar { policy: flick.contentHeight > flick.height ? ScrollBar.AlwaysOn : ScrollBar.AsNeeded }
                ScrollBar.horizontal: ScrollBar {}

                TextEdit {
                    id: body

                    x: 20
                    y: 16
                    width: (flick.width - 40) / pane.zoom
                    scale: pane.zoom
                    transformOrigin: Item.TopLeft
                    readOnly: true
                    selectByMouse: true
                    textFormat: TextEdit.RichText
                    wrapMode: TextEdit.Wrap
                    // Links of formatted mails keep their own colour on the white paper
                    text: view.isHtml || !Settings.darkMode ? view.html
                          : view.html.replace(/<a href/g, "<a style=\"color:#81d4fa\" href")
                    color: view.isHtml ? "#111111" : Material.foreground
                    selectionColor: Material.accentColor
                    selectedTextColor: "#ffffff"
                    font.pixelSize: 15
                    palette.link: "#0b63b5"
                    onLinkActivated: function(link) { pane.host.openLink(link) }

                    HoverHandler {
                        cursorShape: body.hoveredLink.length > 0 ? Qt.PointingHandCursor : Qt.IBeamCursor
                    }
                }
            }

            WheelHandler {
                acceptedModifiers: Qt.ControlModifier
                onWheel: function(event) { pane.changeZoom(event.angleDelta.y > 0 ? 1 : -1) }
            }
        }

        // Attachments
        Flow {
            visible: view.attachments.length > 0
            spacing: 8
            Layout.fillWidth: true
            Layout.margins: 12

            Repeater {
                model: view.attachments

                delegate: ItemDelegate {
                    id: attachment

                    required property var modelData
                    required property int index

                    implicitHeight: 40
                    leftPadding: 12
                    rightPadding: 12
                    Accessible.name: (modelData.viewable ? qsTr("Open or save %1") : qsTr("Save %1")).arg(modelData.name)
                    onClicked: {
                        if (modelData.viewable)
                            pane.askAttachment(index, modelData.name)
                        else
                            pane.saveAttachment(index, modelData.name)
                    }

                    background: Rectangle {
                        radius: 8
                        border.color: Material.dividerColor
                        color: attachment.hovered ? (Settings.darkMode ? "#2b3a45" : "#e3f2fd") : "transparent"
                    }

                    contentItem: RowLayout {
                        spacing: 8

                        Label {
                            text: attachment.modelData.viewable ? "\uE8A5" : "\uE896"
                            font.family: "Segoe Fluent Icons"
                        }

                        Label {
                            text: attachment.modelData.name
                            textFormat: Text.PlainText
                            elide: Text.ElideMiddle
                            Layout.maximumWidth: 260
                        }

                        Label {
                            text: attachment.modelData.size
                            opacity: 0.6
                            font.pixelSize: 12
                        }
                    }
                }
            }
        }
    }

    AttachmentDialog {
        id: attachmentDialog

        property int index: -1

        onOpenChosen: {
            var error = view.openAttachment(index)

            if (error.length > 0)
                pane.host.showNotice(error)
        }
        onSaveChosen: pane.saveAttachment(index, name)
    }

    FileDialog {
        id: saveDialog

        property int index: -1

        fileMode: FileDialog.SaveFile
        title: qsTr("Save attachment")
        onAccepted: {
            var error = view.saveAttachment(index, selectedFile)
            pane.host.showNotice(error.length > 0 ? error : qsTr("The attachment was saved."))
        }
    }
}
