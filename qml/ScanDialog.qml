import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import BreezeMail.Core

// Scans pages and hands them over as one PDF document. The pages are in memory only.
Dialog {
    id: dialog
    objectName: "scanDialog"

    readonly property int pageCount: Scanner.previews.length

    // The user wants to attach the pages
    signal attachRequested()

    function scan() {
        Scanner.scan(device.currentIndex, source.currentIndex, color.currentIndex === 0, [150, 300, 600][quality.currentIndex])
    }

    title: qsTr("Scan")
    parent: Overlay.overlay
    anchors.centerIn: parent
    modal: true
    width: 560
    // A click beside the dialog must not throw pages away
    closePolicy: Popup.CloseOnEscape
    onClosed: Scanner.discard()

    ColumnLayout {
        width: parent.width
        spacing: 8

        GridLayout {
            columns: 2
            columnSpacing: 16
            enabled: !Scanner.scanning
            Layout.fillWidth: true

            Label { text: qsTr("Scanner") }

            ComboBox {
                id: device
                model: Scanner.deviceNames
                Layout.fillWidth: true
            }

            Label { text: qsTr("Paper") }

            // In the order of ScanJob::Source
            ComboBox {
                id: source
                model: [qsTr("Automatic"), qsTr("On the glass"), qsTr("Document feeder (all pages)")]
                Layout.fillWidth: true
            }

            Label { text: qsTr("Colour") }

            ComboBox {
                id: color
                model: [qsTr("Colour"), qsTr("Shades of gray")]
                Layout.fillWidth: true
            }

            Label { text: qsTr("Quality") }

            ComboBox {
                id: quality
                model: [qsTr("Small (150 dpi)"), qsTr("Normal (300 dpi)"), qsTr("Fine (600 dpi)")]
                currentIndex: 1
                Layout.fillWidth: true
            }
        }

        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: 220

            ListView {
                anchors.fill: parent
                visible: !Scanner.scanning
                orientation: ListView.Horizontal
                spacing: 10
                clip: true
                model: Scanner.previews
                ScrollBar.horizontal: ScrollBar {}

                delegate: Rectangle {
                    id: page

                    required property string modelData
                    required property int index

                    width: picture.width + 2
                    height: 202
                    color: "white"
                    border.color: Material.dividerColor

                    Image {
                        id: picture
                        x: 1
                        y: 1
                        height: 200
                        width: implicitHeight > 0 ? 200 * implicitWidth / implicitHeight : 141
                        source: page.modelData
                        mipmap: true
                    }

                    Rectangle {
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: 4
                        width: 28
                        height: 28
                        radius: 8
                        color: "#c0323a42"

                        IconButton {
                            anchors.fill: parent
                            glyph: "\uE711"
                            glyphColor: "white"
                            hint: qsTr("Remove page %1").arg(page.index + 1)
                            onClicked: Scanner.removePage(page.index)
                        }
                    }
                }
            }

            BusyIndicator {
                anchors.centerIn: parent
                running: Scanner.scanning
                visible: running
            }

            Label {
                anchors.centerIn: parent
                width: parent.width
                visible: !Scanner.scanning && dialog.pageCount === 0
                text: qsTr("Put the paper into the scanner and press Scan.")
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                opacity: 0.6
            }
        }

        Label {
            text: Scanner.scanning ? qsTr("Scanning...")
                                   : (Scanner.error.length > 0 ? Scanner.error
                                                               : qsTr("%n page(s)", "", dialog.pageCount))
            textFormat: Text.PlainText
            color: !Scanner.scanning && Scanner.error.length > 0 ? (Settings.darkMode ? "#ef9a9a" : "#c62828") : Material.foreground
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }
    }

    footer: RowLayout {
        spacing: 8

        PushButton {
            text: dialog.pageCount > 0 ? qsTr("Scan more") : qsTr("Scan")
            highlighted: dialog.pageCount === 0
            enabled: !Scanner.scanning && Scanner.available
            Layout.leftMargin: 16
            Layout.bottomMargin: 12
            onClicked: dialog.scan()
        }

        Item { Layout.fillWidth: true }

        PushButton {
            text: qsTr("Attach")
            highlighted: true
            visible: dialog.pageCount > 0
            enabled: !Scanner.scanning
            Layout.bottomMargin: 12
            onClicked: dialog.attachRequested()
        }

        PushButton {
            text: qsTr("Cancel")
            Layout.bottomMargin: 12
            Layout.rightMargin: 16
            onClicked: dialog.close()
        }
    }
}
