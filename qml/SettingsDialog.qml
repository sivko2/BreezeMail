import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtQuick.Window
import BreezeMail.Core

// Settings window. Values are stored in HKCU\Software\BreezeMail\BreezeMail and every
// change is applied to the background functionality immediately.
Window {
    id: dialog

    title: qsTr("Settings")
    width: 560
    height: 600
    minimumWidth: 460
    minimumHeight: 380
    modality: Qt.ApplicationModal
    flags: Qt.Dialog | Qt.WindowTitleHint | Qt.WindowCloseButtonHint

    Material.theme: Settings.darkMode ? Material.Dark : Material.Light
    Material.accent: Material.LightBlue
    Material.primary: Material.BlueGrey
    color: Material.backgroundColor

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        ScrollView {
            id: scroll

            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            // The scroll bar gets its own lane on the right (its width plus a gap),
            // so it never lies over the switches, drop boxes or fields
            rightPadding: ScrollBar.vertical.width + 12
            contentWidth: availableWidth
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
            ScrollBar.vertical.policy: ScrollBar.AlwaysOn
            ScrollBar.vertical.interactive: true

            ColumnLayout {
                // Content fills the space left of the scroll bar lane
                width: scroll.availableWidth - 20
                x: 20
                spacing: 6

                Item { height: 12; Layout.fillWidth: true }

                Label {
                    text: qsTr("General")
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                    color: Material.accentColor
                }

                RowLayout {
                    Layout.fillWidth: true

                    ColumnLayout {
                        spacing: 0
                        Layout.fillWidth: true

                        Label { text: qsTr("Start at login") }

                        Label {
                            text: qsTr("Off by default. Turn on to start BreezeMail in the system tray when you log in to Windows.")
                            wrapMode: Text.WordWrap
                            opacity: 0.7
                            font.pixelSize: 12
                            Layout.fillWidth: true
                        }
                    }

                    Switch {
                        checked: Settings.startAtLogin
                        Accessible.name: qsTr("Start at login")
                        onToggled: Settings.startAtLogin = checked
                    }
                }

                Label {
                    text: qsTr("Language")
                    Layout.topMargin: 6
                }

                ComboBox {
                    objectName: "language"
                    model: Settings.languageNames
                    currentIndex: Settings.languageCodes.indexOf(Settings.language)
                    Accessible.name: qsTr("Language")
                    onActivated: function(index) { Settings.language = Settings.languageCodes[index] }
                    Layout.fillWidth: true
                }

                MenuSeparator { Layout.fillWidth: true }

                Label {
                    text: qsTr("Appearance")
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                    color: Material.accentColor
                }

                RowLayout {
                    Layout.fillWidth: true

                    Label {
                        text: qsTr("Dark mode")
                        Layout.fillWidth: true
                    }

                    Switch {
                        checked: Settings.darkMode
                        onToggled: Settings.darkMode = checked
                    }
                }

                MenuSeparator { Layout.fillWidth: true }

                Label {
                    text: qsTr("Network")
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                    color: Material.accentColor
                }

                Label {
                    text: qsTr("Route")
                    Layout.topMargin: 6
                }

                ComboBox {
                    model: Settings.routeNames
                    // Names in a new language must not change the choice
                    onModelChanged: currentIndex = Qt.binding(function() { return Settings.route })
                    currentIndex: Settings.route
                    onActivated: function(index) { Settings.route = index }
                    Layout.fillWidth: true
                }

                Label {
                    text: qsTr("With a Tor route, Tor must be running (start Tor Browser or the Tor service first). Host names are resolved by Tor.")
                    visible: Settings.route === 1 || Settings.route === 2
                    wrapMode: Text.WordWrap
                    opacity: 0.7
                    font.pixelSize: 12
                    Layout.fillWidth: true
                }

                RowLayout {
                    visible: Settings.route === 3
                    spacing: 8
                    Layout.fillWidth: true

                    TextField {
                        text: Settings.socksHost
                        placeholderText: qsTr("SOCKS5 host")
                        selectByMouse: true
                        Layout.fillWidth: true
                        onEditingFinished: Settings.socksHost = text
                    }

                    SpinBox {
                        from: 1
                        to: 65535
                        editable: true
                        value: Settings.socksPort
                        textFromValue: function(value) { return value.toString() }
                        valueFromText: function(text) { return parseInt(text) }
                        onValueModified: Settings.socksPort = value
                    }
                }

                Label {
                    text: qsTr("DNS over HTTPS resolver")
                    Layout.topMargin: 6
                }

                ComboBox {
                    model: Settings.dohProviderNames
                    currentIndex: Settings.dohProvider
                    enabled: Settings.route === 0
                    onActivated: function(index) { Settings.dohProvider = index }
                    Layout.fillWidth: true
                }

                Label {
                    text: qsTr("Host names are never given to the Windows resolver, so your network cannot see which mail provider you use.")
                    wrapMode: Text.WordWrap
                    opacity: 0.7
                    font.pixelSize: 12
                    Layout.fillWidth: true
                }

                MenuSeparator { Layout.fillWidth: true }

                Label {
                    text: qsTr("Security")
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                    color: Material.accentColor
                }

                RowLayout {
                    Layout.fillWidth: true

                    ColumnLayout {
                        spacing: 0
                        Layout.fillWidth: true

                        Label { text: qsTr("Strict TLS 1.3 only") }

                        Label {
                            text: qsTr("Off by default: TLS 1.2 or newer is accepted. Turn on to refuse servers that only speak TLS 1.2. BreezeMail reconnects at once.")
                            wrapMode: Text.WordWrap
                            opacity: 0.7
                            font.pixelSize: 12
                            Layout.fillWidth: true
                        }
                    }

                    Switch {
                        checked: Settings.strictTls13
                        onToggled: Settings.strictTls13 = checked
                    }
                }

                RowLayout {
                    Layout.fillWidth: true

                    ColumnLayout {
                        spacing: 0
                        Layout.fillWidth: true

                        Label { text: qsTr("Block all remote pictures") }

                        Label {
                            text: qsTr("Off by default: remote pictures are loaded when you press \"Load once\", and for contacts you trust. Turn on to never load any. Trackers are always blocked.")
                            wrapMode: Text.WordWrap
                            opacity: 0.7
                            font.pixelSize: 12
                            Layout.fillWidth: true
                        }
                    }

                    Switch {
                        checked: Settings.blockRemoteContent
                        onToggled: Settings.blockRemoteContent = checked
                    }
                }

                MenuSeparator { Layout.fillWidth: true }

                Label {
                    text: qsTr("New mail")
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                    color: Material.accentColor
                }

                RowLayout {
                    Layout.fillWidth: true

                    Label {
                        text: qsTr("Minutes between checks (0: only when I ask)")
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }

                    SpinBox {
                        from: 0
                        to: 1440
                        editable: true
                        value: Settings.checkMinutes
                        onValueModified: Settings.checkMinutes = value
                    }
                }

                MenuSeparator { Layout.fillWidth: true }

                Label {
                    text: qsTr("Labels")
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                    color: Material.accentColor
                }

                Label {
                    text: qsTr("Label mails with")
                    Layout.topMargin: 6
                }

                ComboBox {
                    objectName: "labelEngine"
                    model: Settings.labelEngineNames
                    // Names in a new language must not change the choice
                    onModelChanged: currentIndex = Qt.binding(function() { return Settings.labelEngine })
                    currentIndex: Settings.labelEngine
                    Accessible.name: qsTr("Label mails with")
                    onActivated: function(index) { Settings.labelEngine = index }
                    Layout.fillWidth: true
                }

                Label {
                    text: Settings.labelEngine === 0
                          ? qsTr("Off by default. A language model can mark unread mails of the inbox as REPLY (needs an answer), ARCHIVE, NEWSLETTER, RECEIPT or SPAM (possible spam), and all others as OK (a message); ??? means not checked yet. It only marks them: nothing is moved or deleted.")
                          : Settings.labelEngine === 3
                          ? qsTr("Your mails stay on this computer. The model is downloaded once from Hugging Face, who then see your internet address and which model you chose, but nothing about your mails. Labels appear one after another, a few seconds each.")
                          : Settings.labelEngine === 4
                          ? qsTr("Your mails stay on this computer, and nothing is downloaded. The small model comes with BreezeMail and needs only a moment for a mail. Point at a label to see how sure it is.")
                          : qsTr("The sender, the subject and up to 2000 characters of every unread mail in the inbox you open are sent to %1, who can read them and may keep them for a time. You pay for this with your own account there. Attachments and recipients are not sent.")
                            .arg(Settings.labelEngine === 1 ? "Anthropic" : "OpenAI")
                    wrapMode: Text.WordWrap
                    opacity: Settings.labelEngine === 0 ? 0.7 : 1
                    font.pixelSize: 12
                    Layout.fillWidth: true
                }

                Label {
                    // The built-in model cannot write
                    visible: Settings.labelEngine !== 4
                    text: qsTr("A language model that is set up here can also write the first text when you reply to or forward a mail, even when labels are off. BreezeMail asks every time.")
                    wrapMode: Text.WordWrap
                    opacity: 0.7
                    font.pixelSize: 12
                    Layout.fillWidth: true
                }

                Label {
                    visible: Settings.labelEngine >= 3 && !LocalModels.supported
                    text: qsTr("The processor of this computer cannot run the models (it lacks AVX2).")
                    color: "#e53935"
                    wrapMode: Text.WordWrap
                    font.pixelSize: 12
                    Layout.fillWidth: true
                }

                ColumnLayout {
                    visible: Settings.labelEngine === 3
                    spacing: 6
                    Layout.fillWidth: true

                    ComboBox {
                        objectName: "localModel"
                        model: LocalModels.names
                        // Names in a new language must not change the choice
                        onModelChanged: currentIndex = Qt.binding(function() { return LocalModels.current })
                        currentIndex: LocalModels.current
                        enabled: LocalModels.supported && !LocalModels.downloading
                        Accessible.name: qsTr("Model")
                        onActivated: function(index) { LocalModels.current = index }
                        Layout.fillWidth: true
                    }

                    ProgressBar {
                        visible: LocalModels.downloading || (LocalModels.partial && !LocalModels.installed)
                        value: LocalModels.progress
                        indeterminate: LocalModels.checking
                        Layout.fillWidth: true
                    }

                    RowLayout {
                        spacing: 8
                        Layout.fillWidth: true

                        Label {
                            text: LocalModels.status.length > 0 ? LocalModels.status
                                  : LocalModels.downloading ? qsTr("Downloading: %1 %").arg(Math.floor(LocalModels.progress * 100))
                                  : LocalModels.installed ? qsTr("The model is ready.")
                                  : LocalModels.partial ? qsTr("Partly downloaded: %1 %").arg(Math.floor(LocalModels.progress * 100))
                                  : qsTr("The model is not downloaded yet.")
                            textFormat: Text.PlainText
                            color: LocalModels.failed ? "#e53935" : Material.foreground
                            wrapMode: Text.WordWrap
                            font.pixelSize: 12
                            Layout.fillWidth: true
                        }

                        PushButton {
                            text: LocalModels.partial ? qsTr("Continue") : qsTr("Download")
                            visible: !LocalModels.installed && !LocalModels.downloading
                            enabled: LocalModels.supported
                            onClicked: LocalModels.download()
                        }

                        PushButton {
                            text: qsTr("Cancel")
                            visible: LocalModels.downloading
                            onClicked: LocalModels.cancel()
                        }

                        PushButton {
                            text: qsTr("Delete")
                            flat: true
                            visible: !LocalModels.downloading && (LocalModels.installed || LocalModels.partial)
                            onClicked: LocalModels.remove()
                        }
                    }
                }

                RowLayout {
                    visible: Settings.labelEngine === 1 || Settings.labelEngine === 2
                    spacing: 8
                    Layout.fillWidth: true

                    TextField {
                        id: labelKey
                        objectName: "labelKey"
                        echoMode: TextInput.Password
                        inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText
                        placeholderText: Labeler.hasKey ? qsTr("API key is saved") : qsTr("API key")
                        selectByMouse: true
                        Layout.fillWidth: true
                        onAccepted: saveKey.clicked()

                        Connections {
                            target: Settings
                            // A key typed for one service must not go to the other
                            function onLabelEngineChanged() { labelKey.clear() }
                        }
                    }

                    PushButton {
                        id: saveKey
                        text: qsTr("Save")
                        enabled: labelKey.text.trim().length > 0
                        onClicked: {
                            if (labelKey.text.trim().length === 0)
                                return
                            Labeler.setKey(labelKey.text)
                            labelKey.clear()
                        }
                    }

                    PushButton {
                        text: qsTr("Remove")
                        flat: true
                        visible: Labeler.hasKey
                        onClicked: Labeler.setKey("")
                    }
                }

                Label {
                    visible: Settings.labelEngine > 0 && text.length > 0
                    text: Labeler.status
                    textFormat: Text.PlainText
                    color: Labeler.failed ? "#e53935" : Material.foreground
                    wrapMode: Text.WordWrap
                    font.pixelSize: 12
                    Layout.fillWidth: true
                }

                RowLayout {
                    visible: (Settings.labelEngine === 1 || Settings.labelEngine === 2) && Labeler.hasKey
                    spacing: 8
                    Layout.fillWidth: true

                    Label { text: qsTr("Model") }

                    ComboBox {
                        objectName: "labelModel"
                        model: Labeler.models
                        currentIndex: Labeler.models.indexOf(Labeler.model)
                        Accessible.name: qsTr("Model")
                        onActivated: function(index) { Labeler.model = Labeler.models[index] }
                        Layout.fillWidth: true
                    }

                    PushButton {
                        text: qsTr("Load models")
                        flat: true
                        enabled: !Labeler.checking
                        onClicked: Labeler.loadModels()
                    }
                }

                Item { height: 16; Layout.fillWidth: true }
            }
        }

        Rectangle {
            height: 1
            color: Material.dividerColor
            Layout.fillWidth: true
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 12

            Item { Layout.fillWidth: true }

            PushButton {
                text: qsTr("Close")
                highlighted: true
                onClicked: dialog.close()
            }
        }
    }
}
