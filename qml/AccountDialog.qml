import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtQuick.Window
import BreezeMail.Core

// Adds or changes a mail account
Window {
    id: dialog

    // Account to change, empty to add one
    property string accountId: ""
    readonly property bool isNew: accountId.length === 0
    // The user changed the servers: they are not replaced by proposals any more
    property bool serversEdited: false
    // Provider chosen in the list or recognized by the address, empty for any other one
    property string providerId: ""
    // What is known about the provider (see AccountStore::suggest)
    property var proposal: ({})

    // Chooses a provider and fills in its servers
    function chooseProvider(id) {
        providerId = id
        serversEdited = false
        propose()
    }

    // Fills in the servers for the address and the chosen provider
    function propose() {
        if (!isNew || serversEdited)
            return
        var values = Mail.suggestServers(email.text, providerId)
        proposal = values
        // An address of another provider changes the choice; an own domain keeps it
        if (values.provider !== undefined)
            providerId = values.provider
        provider.currentIndex = Math.max(0, provider.indexOfValue(providerId))
        if (!values.imapHost) {
            imapHost.text = ""
            smtpHost.text = ""
            return
        }
        imapHost.text = values.imapHost
        imapPort.text = values.imapPort
        imapSecurity.currentIndex = values.imapSecurity
        smtpHost.text = values.smtpHost
        smtpPort.text = values.smtpPort
        smtpSecurity.currentIndex = values.smtpSecurity
    }

    function save() {
        error.text = Mail.saveAccount({
            id: accountId, name: name.text, email: email.text, userName: userName.text,
            password: password.text, savePassword: savePassword.checked, signature: signature.text,
            imapHost: imapHost.text, imapPort: parseInt(imapPort.text) || 0, imapSecurity: imapSecurity.currentIndex,
            smtpHost: smtpHost.text, smtpPort: parseInt(smtpPort.text) || 0, smtpSecurity: smtpSecurity.currentIndex
        })
        if (error.text.length === 0) {
            password.text = ""
            dialog.close()
        }
    }

    title: isNew ? qsTr("Add account") : qsTr("Account")
    width: 600
    height: Math.min(720, Screen.desktopAvailableHeight - 60)
    minimumWidth: 520
    minimumHeight: 420
    modality: Qt.ApplicationModal
    flags: Qt.Dialog | Qt.WindowTitleHint | Qt.WindowCloseButtonHint

    Material.theme: Settings.darkMode ? Material.Dark : Material.Light
    Material.accent: Material.LightBlue
    color: Material.backgroundColor

    Component.onCompleted: {
        if (!isNew) {
            var values = Mail.accountDetails(accountId)
            name.text = values.name
            email.text = values.email
            userName.text = values.userName
            savePassword.checked = values.savePassword
            signature.text = values.signature
            imapHost.text = values.imapHost
            imapPort.text = values.imapPort
            imapSecurity.currentIndex = values.imapSecurity
            smtpHost.text = values.smtpHost
            smtpPort.text = values.smtpPort
            smtpSecurity.currentIndex = values.smtpSecurity
        }
        // Also explains the provider of an account that exists already
        if (!isNew)
            proposal = Mail.suggestServers(email.text)
        name.forceActiveFocus()
    }

    component Heading: Label {
        font.pixelSize: 14
        font.weight: Font.DemiBold
        color: Material.accentColor
        Layout.topMargin: 8
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        ScrollView {
            id: scroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            rightPadding: ScrollBar.vertical.width + 12
            contentWidth: availableWidth
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
            ScrollBar.vertical.policy: ScrollBar.AlwaysOn

            ColumnLayout {
                x: 20
                width: scroll.availableWidth - 20
                spacing: 10

                Heading { text: qsTr("Mail provider"); visible: dialog.isNew; Layout.topMargin: 16 }

                ComboBox {
                    id: provider
                    visible: dialog.isNew
                    textRole: "name"
                    valueRole: "id"
                    model: [{ id: "", name: qsTr("Other (found by the mail address)") }].concat(Mail.mailProviders())
                    Accessible.name: qsTr("Mail provider")
                    Layout.fillWidth: true
                    onActivated: dialog.chooseProvider(currentValue)
                }

                Heading { text: qsTr("You"); Layout.topMargin: dialog.isNew ? 8 : 16 }

                TextField {
                    id: name
                    placeholderText: qsTr("Your name (recipients see it)")
                    selectByMouse: true
                    Layout.fillWidth: true
                }

                TextField {
                    id: email
                    placeholderText: qsTr("Mail address")
                    selectByMouse: true
                    inputMethodHints: Qt.ImhEmailCharactersOnly
                    Layout.fillWidth: true
                    onTextEdited: dialog.propose()
                }

                Label {
                    id: note
                    text: dialog.proposal.note || ""
                    visible: text.length > 0
                    textFormat: Text.PlainText
                    color: Settings.darkMode ? "#ffb74d" : "#e65100"
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }

                PushButton {
                    text: qsTr("Open the provider's page")
                    visible: !!dialog.proposal.page
                    onClicked: Mail.openLink(dialog.proposal.page)
                }

                TextField {
                    id: password
                    visible: !dialog.proposal.webSignIn
                    placeholderText: !dialog.isNew ? qsTr("New password (leave empty to keep it)")
                                     : dialog.proposal.appPassword ? qsTr("App password (not your normal password)") : qsTr("Password")
                    echoMode: TextInput.Password
                    Layout.fillWidth: true
                }

                CheckBox {
                    id: savePassword
                    text: dialog.proposal.webSignIn ? qsTr("Stay signed in (encrypted for your Windows account)")
                                                    : qsTr("Save the password (encrypted for your Windows account)")
                }

                Label {
                    visible: !!dialog.proposal.webSignIn && !dialog.proposal.unsupported && Settings.route !== 0
                    text: qsTr("The browser does not use the Tor or proxy route of BreezeMail.")
                    wrapMode: Text.WordWrap
                    opacity: 0.7
                    font.pixelSize: 12
                    Layout.fillWidth: true
                }

                Heading { text: qsTr("Servers") }

                Label {
                    text: qsTr("BreezeMail proposes the usual names without asking anybody. If they are wrong, your provider's help pages list the right ones.")
                    wrapMode: Text.WordWrap
                    opacity: 0.7
                    font.pixelSize: 12
                    Layout.fillWidth: true
                }

                GridLayout {
                    columns: 3
                    columnSpacing: 8
                    rowSpacing: 10
                    Layout.fillWidth: true

                    TextField {
                        id: imapHost
                        placeholderText: qsTr("Reading (IMAP)")
                        selectByMouse: true
                        Layout.fillWidth: true
                        onTextEdited: dialog.serversEdited = true
                    }

                    TextField {
                        id: imapPort
                        text: "993"
                        placeholderText: qsTr("Port")
                        validator: IntValidator { bottom: 1; top: 65535 }
                        Layout.preferredWidth: 108
                        onTextEdited: dialog.serversEdited = true
                    }

                    ComboBox {
                        id: imapSecurity
                        model: ["TLS", "STARTTLS"]
                        Layout.preferredWidth: 150
                        onActivated: function(index) {
                            dialog.serversEdited = true
                            imapPort.text = index === 0 ? "993" : "143"
                        }
                    }

                    TextField {
                        id: smtpHost
                        placeholderText: qsTr("Sending (SMTP)")
                        selectByMouse: true
                        Layout.fillWidth: true
                        onTextEdited: dialog.serversEdited = true
                    }

                    TextField {
                        id: smtpPort
                        text: "465"
                        placeholderText: qsTr("Port")
                        validator: IntValidator { bottom: 1; top: 65535 }
                        Layout.preferredWidth: 108
                        onTextEdited: dialog.serversEdited = true
                    }

                    ComboBox {
                        id: smtpSecurity
                        model: ["TLS", "STARTTLS"]
                        Layout.preferredWidth: 150
                        onActivated: function(index) {
                            dialog.serversEdited = true
                            smtpPort.text = index === 0 ? "465" : "587"
                        }
                    }
                }

                TextField {
                    id: userName
                    placeholderText: qsTr("User name (empty: the mail address)")
                    selectByMouse: true
                    Layout.fillWidth: true
                }

                Heading { text: qsTr("Signature") }

                TextArea {
                    id: signature
                    textFormat: TextEdit.PlainText
                    placeholderText: qsTr("Text below new mails")
                    wrapMode: TextEdit.Wrap
                    selectByMouse: true
                    Layout.fillWidth: true
                    Layout.minimumHeight: 90
                }

                Item { Layout.preferredHeight: 12 }
            }
        }

        Rectangle {
            implicitHeight: 1
            color: Material.dividerColor
            Layout.fillWidth: true
        }

        RowLayout {
            spacing: 8
            Layout.margins: 12
            Layout.fillWidth: true

            Label {
                id: error
                textFormat: Text.PlainText
                color: Settings.darkMode ? "#ef9a9a" : "#c62828"
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }

            PushButton {
                text: !dialog.isNew ? qsTr("Save") : dialog.proposal.webSignIn && !dialog.proposal.unsupported
                                                     ? qsTr("Continue in the browser") : qsTr("Add")
                highlighted: true
                enabled: !dialog.isNew || dialog.serversEdited || !dialog.proposal.unsupported
                onClicked: dialog.save()
            }

            PushButton {
                text: qsTr("Cancel")
                onClicked: dialog.close()
            }
        }
    }
}
