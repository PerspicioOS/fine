import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Perspicio.UI

GlassDialog {
    id: dlg
    property string path
    property string kind
    property bool answered: false
    signal answer(string action)
    width: Math.min(560, parent.width - 32)
    closePolicy: Popup.CloseOnEscape
    function ask(p, t) { path = p; kind = t; answered = false; open() }
    function choose(action) { answered = true; close(); answer(action) }
    onClosed: if (!answered) { answered = true; answer("cancel") }
    contentItem: ColumnLayout {
        spacing: 12
        Text { Layout.fillWidth: true; text: qsTr("Arquivo especial não suportado"); color: Theme.text; font.pixelSize: Theme.fontTitle; font.weight: Font.DemiBold; wrapMode: Text.WordWrap }
        Text { Layout.fillWidth: true; text: dlg.kind; textFormat: Text.PlainText; color: Theme.text; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap }
        ScrollView {
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(120, Math.max(44, pathLabel.contentHeight + 12))
            clip: true
            TextArea { id: pathLabel; text: dlg.path; readOnly: true; selectByMouse: true; textFormat: TextEdit.PlainText; color: Theme.subtext; font.pixelSize: Theme.fontSmall; wrapMode: TextEdit.WrapAnywhere; background: null }
        }
        Text { Layout.fillWidth: true; text: qsTr("Ignorar deixa a cópia incompleta. O arquivo original será preservado."); color: Theme.subtext; font.pixelSize: Theme.fontSmall; wrapMode: Text.WordWrap }
        RowLayout {
            Layout.alignment: Qt.AlignRight
            spacing: 8
            PillButton { text: qsTr("Cancelar"); onClicked: dlg.choose("cancel") }
            PillButton { text: qsTr("Ignorar"); onClicked: dlg.choose("skip") }
            PillButton { text: qsTr("Ignorar todos"); onClicked: dlg.choose("skipAll") }
        }
    }
}
