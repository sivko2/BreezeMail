import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import BreezeMail.Core

// Asks for the password of an account that does not keep it, or whose password was refused
Dialog {
    id: dialog

    property string account: ""
    property string email: ""
    property string error: ""
    // The account is opened with a sign-in in the browser, not with a password
    property bool web: false

    // Accounts that wait for their turn
    property var waiting: []

    function ask(accountId, address, errorText) {
        if (visible && account !== accountId) {
            waiting.push([accountId, address, errorText])
            return
        }
        account = accountId
        email = address
        error = errorText
        password.text = ""
        web = Mail.usesWebSignIn(accountId)
        remember.checked = Mail.accountDetails(accountId).savePassword === true
        open()
        if (!web)
            password.forceActiveFocus()
    }

    function submit() {
        if (web) {
            close()
            Mail.signInOnWeb(account, remember.checked)
            return
        }
        if (password.text.length === 0)
            return
        var typed = password.text
        password.text = ""
        close()
        Mail.providePassword(account, typed, remember.checked)
    }

    parent: Overlay.overlay
    anchors.centerIn: parent
    modal: true
    width: 500
    title: qsTr("Sign in")

    onClosed: {
        password.text = ""
        if (waiting.length > 0) {
            var next = waiting.shift()
            Qt.callLater(function() { dialog.ask(next[0], next[1], next[2]) })
        }
    }

    ColumnLayout {
        width: parent.width
        spacing: 8

        Label {
            text: dialog.email
            textFormat: Text.PlainText
            font.weight: Font.DemiBold
            elide: Text.ElideRight
            Layout.fillWidth: true
        }

        Label {
            visible: dialog.error.length > 0
            text: dialog.error
            textFormat: Text.PlainText
            color: Settings.darkMode ? "#ef9a9a" : "#c62828"
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }

        Label {
            visible: dialog.web
            text: qsTr("Your browser opens Microsoft's sign-in page. BreezeMail never sees your password.")
                  + (Settings.route !== 0 ? " " + qsTr("The browser does not use the Tor or proxy route of BreezeMail.") : "")
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }

        TextField {
            id: password
            visible: !dialog.web
            placeholderText: qsTr("Password")
            echoMode: TextInput.Password
            Layout.fillWidth: true
            Layout.topMargin: 6
            onAccepted: dialog.submit()
        }

        CheckBox {
            id: remember
            text: dialog.web ? qsTr("Stay signed in (encrypted for your Windows account)")
                             : qsTr("Save the password (encrypted for your Windows account)")
            Layout.fillWidth: true
        }
    }

    footer: RowLayout {
        spacing: 8

        Item { Layout.fillWidth: true }

        PushButton {
            text: dialog.web ? qsTr("Continue in the browser") : qsTr("Sign in")
            highlighted: true
            enabled: dialog.web || password.text.length > 0
            Layout.bottomMargin: 12
            onClicked: dialog.submit()
        }

        PushButton {
            text: qsTr("Cancel")
            Layout.bottomMargin: 12
            Layout.rightMargin: 16
            onClicked: dialog.close()
        }
    }
}
