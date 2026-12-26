import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtQuick.Window
import BreezeMail.Core

// Address book: adds, changes and removes contacts and decides whose pictures are loaded
Window {
    id: dialog

    // Main window, starts new mails
    property var host: null
    // Address of the contact being changed, empty for a new one
    property string editing: ""
    // Type chosen for the contact in the fields
    property int contactType: Contacts.OtherType
    // Names of the types, in the order of ContactStore::Type
    readonly property var typeNames: [qsTr("Family member"), qsTr("Friend"), qsTr("Colleague"),
                                      qsTr("Acquaintance"), qsTr("Formal person"), qsTr("Other")]

    // Fills the fields
    function edit(oldEmail, contactName, contactEmail, contactTrusted, newType) {
        editing = oldEmail
        name.text = contactName
        email.text = contactEmail
        trusted.checked = contactTrusted
        contactType = newType
        error.text = ""
        name.forceActiveFocus()
    }

    function save() {
        error.text = Contacts.save(editing, name.text, email.text, trusted.checked, contactType)
        if (error.text.length === 0)
            edit("", "", "", false, Contacts.OtherType)
    }

    title: qsTr("Contacts")
    width: 640
    height: 600
    minimumWidth: 520
    minimumHeight: 420
    modality: Qt.ApplicationModal
    flags: Qt.Dialog | Qt.WindowTitleHint | Qt.WindowCloseButtonHint

    Material.theme: Settings.darkMode ? Material.Dark : Material.Light
    Material.accent: Material.LightBlue
    color: Material.backgroundColor

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 16
        spacing: 10

        RowLayout {
            spacing: 8
            Layout.fillWidth: true

            TextField {
                id: name
                placeholderText: qsTr("Name")
                selectByMouse: true
                Layout.fillWidth: true
                onAccepted: dialog.save()
            }

            TextField {
                id: email
                placeholderText: qsTr("Mail address")
                selectByMouse: true
                Layout.fillWidth: true
                onAccepted: dialog.save()
            }

            PushButton {
                text: dialog.editing.length > 0 ? qsTr("Save") : qsTr("Add")
                highlighted: true
                enabled: email.text.length > 0
                onClicked: dialog.save()
            }

            PushButton {
                visible: dialog.editing.length > 0
                text: qsTr("Cancel")
                onClicked: dialog.edit("", "", "", false, Contacts.OtherType)
            }
        }

        RowLayout {
            spacing: 8
            Layout.fillWidth: true

            Label { text: qsTr("Type") }

            ComboBox {
                objectName: "contactType"
                model: dialog.typeNames
                // Names in a new language must not change the choice
                onModelChanged: currentIndex = Qt.binding(function() { return dialog.contactType })
                currentIndex: dialog.contactType
                Accessible.name: qsTr("Type")
                onActivated: function(index) { dialog.contactType = index }
                Layout.preferredWidth: 260
            }
        }

        CheckBox {
            id: trusted
            text: qsTr("Trusted: load the remote pictures of this sender without asking")
        }

        Label {
            id: error
            visible: text.length > 0
            textFormat: Text.PlainText
            color: Settings.darkMode ? "#ef9a9a" : "#c62828"
            Layout.fillWidth: true
        }

        ListView {
            id: list
            model: Contacts
            clip: true
            Layout.fillWidth: true
            Layout.fillHeight: true
            ScrollBar.vertical: ScrollBar {}

            Label {
                anchors.centerIn: parent
                visible: list.count === 0
                text: qsTr("No contacts yet")
                opacity: 0.6
            }

            delegate: ItemDelegate {
                id: row

                required property string name
                required property string email
                required property bool trusted
                required property int type

                width: list.width
                height: 56
                onClicked: dialog.edit(email, name, email, trusted, type)

                contentItem: RowLayout {
                    spacing: 8

                    ColumnLayout {
                        spacing: 0
                        Layout.fillWidth: true

                        Label {
                            text: row.name.length > 0 ? row.name : row.email
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }

                        Label {
                            text: row.email
                            textFormat: Text.PlainText
                            opacity: 0.6
                            font.pixelSize: 12
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                    }

                    Label {
                        text: dialog.typeNames[row.type]
                        opacity: 0.6
                        font.pixelSize: 12
                    }

                    Label {
                        visible: row.trusted
                        text: qsTr("Trusted")
                        color: Settings.darkMode ? "#81c784" : "#2e7d32"
                        font.pixelSize: 12
                    }

                    IconButton {
                        glyph: "\uE715"
                        hint: qsTr("Write a mail")
                        onClicked: {
                            dialog.host.compose({ to: Contacts.complete(row.email)[0] || row.email })
                            dialog.close()
                        }
                    }

                    IconButton {
                        glyph: "\uE74D"
                        hint: qsTr("Remove")
                        onClicked: Contacts.remove(row.email)
                    }
                }
            }
        }

        PushButton {
            text: qsTr("Close")
            Layout.alignment: Qt.AlignRight
            onClicked: dialog.close()
        }
    }
}
