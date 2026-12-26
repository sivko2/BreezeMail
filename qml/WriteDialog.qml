import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import BreezeMail.Core

// Asks whether a language model writes the first text of an answer or a forwarded mail
Dialog {
    id: dialog

    // Main window, opens the new mail
    property var host: null
    // Start values of the new mail
    property var values: null
    // Language models that can be used (see Settings::LabelEngine)
    property var engines: []
    // Kind of text (DraftInput::Style)
    property int style: 4
    // The user chose the kind of text; a typed recipient does not change it any more
    property bool chosen: false
    // The mail is forwarded: the recipient is not known yet
    readonly property bool forwards: !!values && !!values.source && values.source.kind === 2
    readonly property int engine: engines.length > 0 ? engines[Math.max(0, engineBox.currentIndex)] : 0

    function ask(mailValues, usable) {
        values = mailValues
        engines = usable
        engineBox.currentIndex = 0
        chosen = false
        recipient.text = mailValues.to || ""
        suggestStyle()
        open()
        if (forwards)
            recipient.forceActiveFocus()
        else
            noButton.forceActiveFocus()
    }

    // The type of the contact decides; for "other" and strangers a formal text is never wrong
    function suggestStyle() {
        var type = Contacts.typeOf(recipient.text)
        if (!chosen)
            style = type >= 0 && type < 4 ? type : 4
    }

    // Opens the new mail, with a text of the language model or without
    function finish(write) {
        var result = Object.assign({}, values)
        if (forwards)
            result.to = recipient.text
        if (write)
            result.writing = Object.assign({}, values.source, { engine: engine, style: style })
        delete result.source
        // Its attachments now belong to the new mail
        values = null
        close()
        host.compose(result)
    }

    parent: Overlay.overlay
    anchors.centerIn: parent
    modal: true
    width: 480
    title: qsTr("Use a language model?")

    onClosed: {
        if (values)
            Mail.releaseAttachments((values.attachments || []).map(function(entry) { return entry.token }))
        values = null
        recipient.text = ""
    }

    ColumnLayout {
        width: parent.width
        spacing: 10

        Label {
            text: qsTr("A language model can read this mail and write a first text for you. Check it before you send it: it can be wrong or made up.")
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }

        AddressField {
            id: recipient
            objectName: "writeRecipient"
            visible: dialog.forwards
            placeholderText: qsTr("To")
            Layout.fillWidth: true
            onTextChanged: dialog.suggestStyle()
        }

        Label { text: qsTr("Type of text") }

        ComboBox {
            objectName: "writeStyle"
            // In the order of DraftInput::Style
            model: [qsTr("Family"), qsTr("Friend"), qsTr("Colleague"), qsTr("Acquaintance"), qsTr("Formal")]
            // Names in a new language must not change the choice
            onModelChanged: currentIndex = Qt.binding(function() { return dialog.style })
            currentIndex: dialog.style
            Accessible.name: qsTr("Type of text")
            onActivated: function(index) {
                dialog.style = index
                dialog.chosen = true
            }
            Layout.fillWidth: true
        }

        Label {
            visible: engineBox.visible
            text: qsTr("Language model")
        }

        ComboBox {
            id: engineBox
            objectName: "writeEngine"
            visible: dialog.engines.length > 1
            model: dialog.engines.map(function(entry) { return Settings.labelEngineNames[entry] })
            Accessible.name: qsTr("Language model")
            Layout.fillWidth: true
        }

        Label {
            text: dialog.engine === 3
                  ? qsTr("The mail stays on this computer. Writing can take a minute or longer. Gemma 4 E4B writes much better than the other models.")
                  : qsTr("With Yes, the name of the sender, the subject and up to 4000 characters of this mail are sent to %1, who can read them and may keep them for a time. You pay for this with your own account there. Addresses and attachments are not sent.")
                    .arg(dialog.engine === 1 ? "Anthropic" : "OpenAI")
            wrapMode: Text.WordWrap
            font.pixelSize: 12
            Layout.fillWidth: true
        }
    }

    footer: RowLayout {
        spacing: 8

        PushButton {
            text: qsTr("Cancel")
            flat: true
            Layout.bottomMargin: 12
            Layout.leftMargin: 16
            onClicked: dialog.close()
        }

        Item { Layout.fillWidth: true }

        PushButton {
            text: qsTr("Yes")
            highlighted: true
            Layout.bottomMargin: 12
            onClicked: dialog.finish(true)
        }

        PushButton {
            id: noButton
            text: qsTr("No")
            Layout.bottomMargin: 12
            Layout.rightMargin: 16
            onClicked: dialog.finish(false)
        }
    }
}
