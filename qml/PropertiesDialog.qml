import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Fine
import Perspicio.UI

GlassDialog {
    id: dialog
    width: Math.min(520, parent.width - 32)
    readonly property alias details: inspector.details
    readonly property alias loading: inspector.loading
    function inspect(paths) {
        inspector.inspect(paths)
        open()
    }
    onClosed: inspector.cancel()
    FileProperties { id: inspector }
    contentItem: ColumnLayout {
        spacing: 12
        Text {
            Layout.fillWidth: true
            text: qsTr("Propriedades")
            color: Theme.text
            font.pixelSize: Theme.fontTitle
            font.weight: Font.DemiBold
        }
        ScrollView {
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(320, Math.max(64, fields.implicitHeight + 8))
            contentWidth: availableWidth
            clip: true
            ColumnLayout {
                id: fields
                width: parent ? parent.width : dialog.width - 48
                spacing: 7
                Repeater {
                    model: [
                        { label: qsTr("Nome"), key: "name" },
                        { label: qsTr("Tipo"), key: "type" },
                        { label: qsTr("Localização"), key: "location" },
                        { label: qsTr("Tamanho"), key: "size" },
                        { label: qsTr("Criação"), key: "created" },
                        { label: qsTr("Modificação"), key: "modified" },
                        { label: qsTr("Último acesso"), key: "accessed" },
                        { label: qsTr("Permissões"), key: "permissions" }
                    ]
                    delegate: RowLayout {
                        required property var modelData
                        visible: !dialog.details.error
                        Layout.fillWidth: true
                        spacing: 12
                        Text {
                            Layout.preferredWidth: 104
                            Layout.alignment: Qt.AlignTop
                            text: modelData.label
                            color: Theme.subtext
                            font.pixelSize: Theme.fontSmall
                        }
                        TextEdit {
                            Layout.fillWidth: true
                            text: dialog.details[modelData.key] || "—"
                            textFormat: TextEdit.PlainText
                            color: Theme.text
                            font.pixelSize: Theme.fontBody
                            wrapMode: TextEdit.WrapAnywhere
                            selectByMouse: true
                            readOnly: true
                            activeFocusOnTab: false
                        }
                    }
                }
                Text {
                    Layout.fillWidth: true
                    visible: !!dialog.details.error
                    text: dialog.details.error || ""
                    textFormat: Text.PlainText
                    wrapMode: Text.WordWrap
                    color: Theme.text
                    font.pixelSize: Theme.fontBody
                }
                Text {
                    Layout.fillWidth: true
                    visible: !!dialog.details.partial
                    text: qsTr("Tamanho parcial: %1 entrada(s) não puderam ser incluídas.").arg(dialog.details.skipped || 0)
                    wrapMode: Text.WordWrap
                    color: Theme.subtext
                    font.pixelSize: Theme.fontSmall
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Text {
                Layout.fillWidth: true
                visible: dialog.loading
                text: qsTr("Calculando…")
                color: Theme.subtext
                font.pixelSize: Theme.fontSmall
            }
            Item { Layout.fillWidth: true; visible: !dialog.loading }
            PillButton {
                text: qsTr("Fechar")
                primary: true
                onClicked: dialog.close()
            }
        }
    }
}
