import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Janelinha para digitar um nome (renomear, nova pasta).
Popup {
    id: dlg

    property string title
    property string okText: qsTr("OK")
    property string mode          // definido por quem chama ("rename" ou "folder")
    property string target        // caminho do item que está sendo renomeado
    property bool selectBaseOnly: true
    signal submitted(string value)

    function openWith(titleText, initial, okLabel, isFolder) {
        title = titleText
        okText = okLabel
        selectBaseOnly = !isFolder
        field.text = initial
        open()
    }

    function submit() {
        var v = field.text.trim()
        if (v.length === 0)
            return
        close()
        submitted(v)
    }

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: 380
    modal: true
    focus: true
    padding: 22
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.30); radius: Theme.radius }

    background: Rectangle {
        radius: 20
        color: Theme.menuBg
        border.color: Theme.border
    }

    onOpened: {
        field.forceActiveFocus()
        var dot = field.text.lastIndexOf(".")
        field.select(0, (selectBaseOnly && dot > 0) ? dot : field.text.length)
    }

    contentItem: ColumnLayout {
        spacing: 14

        Text {
            text: dlg.title
            color: Theme.text
            font.pixelSize: 17
            font.weight: Font.DemiBold
        }

        TextField {
            id: field
            Layout.fillWidth: true
            Layout.preferredHeight: 42
            color: Theme.text
            font.pixelSize: 14
            selectByMouse: true
            leftPadding: 14
            background: Rectangle {
                radius: 14
                color: Theme.fieldBg
                border.width: 2
                border.color: field.activeFocus ? Theme.accent : "transparent"
            }
            onAccepted: dlg.submit()
        }

        RowLayout {
            Layout.alignment: Qt.AlignRight
            spacing: 8
            PillButton { text: qsTr("Cancelar"); onClicked: dlg.close() }
            PillButton { text: dlg.okText; primary: true; onClicked: dlg.submit() }
        }
    }
}
