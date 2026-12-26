import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Dialogs
import QtQuick.Layouts
import BreezeMail.Core

// Writes a mail
Rectangle {
    id: pane

    // Main window
    property var host: null
    // Number of the tab
    property int number: 0
    // Start values: account, to, cc, subject, body, attachments, the mail being answered, and what a language model shall write
    property var values: ({})
    // Kind of page for the main window
    readonly property bool isMessage: false
    // Something would be lost when the tab closes
    readonly property bool isModified: !sent && (to.text + cc.text + bcc.text + subject.text !== startText
                                                 || body.text !== startBody || attachments.count > startAttachments)
    // The mail is on its way
    property bool sending: false
    // A language model writes the text
    property bool writing: false
    // The mail was accepted
    property bool sent: false
    property string startText: ""
    property string startBody: ""
    property int startAttachments: 0
    // Signature that is in the text now
    property string signature: ""
    // Number of scanned documents, for their names
    property int scans: 0

    // The title of the tab changed
    signal titleChanged(string text)

    // The text of another mail is below the signature, as in an answer
    readonly property bool quotes: !!values.body && !values.asNew

    // Text of a signature in the mail
    function signatureText(index) {
        var entry = Mail.accounts[index]
        // Without the separator in an answer: many programs hide everything below it
        return entry && entry.signature.length > 0 ? (quotes ? "\n\n" : "\n\n-- \n") + entry.signature : ""
    }

    // Replaces the signature after the account was changed
    function changeSignature() {
        var next = signatureText(from.currentIndex)
        if (next === signature)
            return
        var untouched = body.text === startBody
        var position = signature.length > 0 ? body.text.indexOf(signature) : -1
        if (position >= 0)
            body.remove(position, position + signature.length)
        else
            // Above the quoted text, below what is written already
            position = quotes ? Math.max(0, body.text.lastIndexOf(values.body)) : body.length
        if (signature.length === 0 || position >= 0)
            body.insert(position, next)
        signature = next
        if (untouched)
            startBody = body.text
        body.cursorPosition = 0
    }

    // Shows a new attachment, or why there is none
    function addAttachment(result) {
        if (result.error)
            host.showNotice(result.error)
        else
            attachments.append({ token: result.token, name: result.name, size: result.size })
        return !result.error
    }

    function attach(file) { addAttachment(Mail.attachFile(file)) }

    // Attaches the scanned pages as one document
    function attachScan() {
        if (addAttachment(Scanner.attach(scans === 0 ? "Scan.pdf" : "Scan " + (scans + 1) + ".pdf"))) {
            ++scans
            scanDialog.close()
        }
    }

    function tokens() {
        var list = []
        for (var i = 0; i < attachments.count; ++i)
            list.push(attachments.get(i).token)
        return list
    }

    // Asks a language model for the text
    function startWriting() {
        writing = true
        Writer.write(String(number), Object.assign({ signed: signature.length > 0 }, values.writing))
    }

    function stopWriting() {
        Writer.cancel(String(number))
        writing = false
        body.forceActiveFocus()
    }

    function send() {
        if (sending || writing)
            return
        error.text = Mail.send(String(number), {
            account: Mail.accounts[from.currentIndex] ? Mail.accounts[from.currentIndex].id : "",
            to: to.text, cc: cc.text, bcc: bcc.text, subject: subject.text, body: body.text,
            attachments: tokens(),
            inReplyTo: values.inReplyTo || "", references: values.references || "",
            originalFolder: values.originalFolder || "", originalUid: values.originalUid || 0
        })
        sending = error.text.length === 0
    }

    // Asks before a mail without subject is sent
    function checkAndSend() {
        if (subject.text.trim().length === 0)
            host.ask(qsTr("Send without a subject?"), qsTr("The mail has no subject."), send)
        else
            send()
    }

    color: Settings.darkMode ? "#1c2024" : "#ffffff"

    Component.onCompleted: {
        // A scanner may have been connected since the last mail
        Scanner.refresh()
        var accounts = Mail.accounts
        var wanted = values.account || Mail.currentAccount
        for (var i = 0; i < accounts.length; ++i) {
            if (accounts[i].id === wanted)
                from.currentIndex = i
        }
        to.text = values.to || ""
        cc.text = values.cc || ""
        subject.text = values.subject || ""
        signature = signatureText(from.currentIndex)
        // An answer starts above the signature and the quoted text
        body.text = quotes ? signature + values.body : (values.body || "") + signature
        var given = values.attachments || []
        for (var j = 0; j < given.length; ++j)
            attachments.append(given[j])
        startText = to.text + cc.text + bcc.text + subject.text
        startBody = body.text
        startAttachments = attachments.count
        body.cursorPosition = 0
        if (to.text.length > 0)
            body.forceActiveFocus()
        else
            to.forceActiveFocus()
        if (values.writing)
            startWriting()
    }
    Component.onDestruction: {
        Writer.cancel(String(number))
        Mail.releaseAttachments(tokens())
    }

    Connections {
        target: Writer
        function onFinished(token, ok, text) {
            if (token !== String(pane.number))
                return
            pane.writing = false
            if (ok) {
                // Above the signature and the quoted text
                body.insert(0, text)
                body.cursorPosition = 0
            } else {
                error.text = text
            }
        }
    }

    Connections {
        target: Mail
        function onSendFinished(token, ok, errorText) {
            if (token !== String(pane.number))
                return
            pane.sending = false
            if (ok) {
                pane.sent = true
                pane.host.showNotice(qsTr("The mail was sent."))
                pane.host.removeTab(pane.number)
            } else {
                error.text = errorText
            }
        }
    }

    Shortcut {
        sequences: ["Ctrl+Return", "Ctrl+Enter"]
        enabled: pane.visible
        onActivated: pane.checkAndSend()
    }

    ListModel { id: attachments }

    // Files dropped on the pane are attached
    DropArea {
        anchors.fill: parent
        enabled: !pane.sending
        onDropped: function(drop) {
            for (var i = 0; i < drop.urls.length; ++i)
                pane.attach(drop.urls[i])
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 16
        spacing: 10

        RowLayout {
            spacing: 8
            Layout.fillWidth: true

            PushButton {
                text: pane.sending ? qsTr("Sending...") : qsTr("Send")
                highlighted: true
                enabled: !pane.sending && !pane.writing
                onClicked: pane.checkAndSend()
            }

            PushButton {
                text: qsTr("Attach")
                enabled: !pane.sending
                onClicked: fileDialog.open()
            }

            // Only when the computer has a scanner
            PushButton {
                text: qsTr("Scan")
                visible: Scanner.available
                enabled: !pane.sending
                onClicked: scanDialog.open()
            }

            Label {
                id: error
                textFormat: Text.PlainText
                color: Settings.darkMode ? "#ef9a9a" : "#c62828"
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }

            Label {
                text: qsTr("From")
                opacity: 0.7
            }

            ComboBox {
                id: from
                model: Mail.accounts
                textRole: "email"
                enabled: !pane.sending
                Layout.preferredWidth: 280
                onActivated: pane.changeSignature()
            }
        }

        RowLayout {
            spacing: 8
            enabled: !pane.sending
            Layout.fillWidth: true

            AddressField {
                id: to
                placeholderText: qsTr("To")
                Layout.fillWidth: true
            }

            PushButton {
                visible: !copies.shown
                flat: true
                text: qsTr("Cc / Bcc")
                onClicked: copies.wanted = true
            }
        }

        RowLayout {
            id: copies

            property bool wanted: false
            readonly property bool shown: wanted || cc.text.length > 0 || bcc.text.length > 0

            visible: shown
            spacing: 8
            enabled: !pane.sending
            Layout.fillWidth: true

            AddressField {
                id: cc
                placeholderText: qsTr("Cc")
                Layout.fillWidth: true
            }

            AddressField {
                id: bcc
                placeholderText: qsTr("Bcc (hidden from the others)")
                Layout.fillWidth: true
            }
        }

        TextField {
            id: subject
            placeholderText: qsTr("Subject")
            enabled: !pane.sending
            selectByMouse: true
            Layout.fillWidth: true
            onTextEdited: pane.titleChanged(text)
        }

        Flow {
            visible: attachments.count > 0
            spacing: 8
            Layout.fillWidth: true

            Repeater {
                model: attachments

                delegate: Rectangle {
                    id: chip

                    required property string token
                    required property string name
                    required property string size
                    required property int index

                    radius: 8
                    color: Settings.darkMode ? "#2b3a45" : "#e3f2fd"
                    implicitWidth: chipRow.implicitWidth + 16
                    implicitHeight: 34

                    RowLayout {
                        id: chipRow
                        anchors.centerIn: parent
                        spacing: 6

                        Label {
                            text: chip.name
                            textFormat: Text.PlainText
                            elide: Text.ElideMiddle
                            Layout.maximumWidth: 240
                        }

                        Label {
                            text: chip.size
                            opacity: 0.6
                            font.pixelSize: 12
                        }

                        IconButton {
                            implicitWidth: 26
                            implicitHeight: 26
                            glyph: "\uE711"
                            hint: qsTr("Remove")
                            enabled: !pane.sending
                            onClicked: {
                                Mail.releaseAttachments([chip.token])
                                attachments.remove(chip.index)
                            }
                        }
                    }
                }
            }
        }

        RowLayout {
            visible: pane.writing
            spacing: 8
            Layout.fillWidth: true

            BusyIndicator {
                running: pane.writing
                Layout.preferredWidth: 32
                Layout.preferredHeight: 32
            }

            Label {
                text: qsTr("The language model is writing...")
                elide: Text.ElideRight
                Layout.fillWidth: true
            }

            PushButton {
                text: qsTr("Cancel")
                flat: true
                onClicked: pane.stopWriting()
            }
        }

        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true

            TextArea {
                id: body
                objectName: "composeBody"
                // Plain text only: nothing hidden can be sent by accident
                textFormat: TextEdit.PlainText
                placeholderText: activeFocus ? "" : qsTr("Your message")
                wrapMode: TextEdit.Wrap
                selectByMouse: true
                readOnly: pane.sending || pane.writing
                font.pixelSize: 15
            }
        }
    }

    ScanDialog {
        id: scanDialog
        onAttachRequested: pane.attachScan()
    }

    FileDialog {
        id: fileDialog
        fileMode: FileDialog.OpenFiles
        title: qsTr("Attach files")
        onAccepted: {
            for (var i = 0; i < selectedFiles.length; ++i)
                pane.attach(selectedFiles[i])
        }
    }
}
