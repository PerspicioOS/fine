import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// "Já existe um item com esse nome": substituir, manter os dois, ignorar ou cancelar.
Popup {
    id: dlg

    property string itemName
    property string folderName
    property bool isDir: false
    property bool isExtract: false
    property bool canApplyAll: false
    property bool answered: false
    signal answer(string action, bool applyToAll)

    function ask(name, destDir, dir, extract, applyAll) {
        itemName = name
        var parts = destDir.split("/")
        folderName = parts[parts.length - 1] !== "" ? parts[parts.length - 1] : "/"
        isDir = dir
        isExtract = extract
        canApplyAll = applyAll
        answered = false
        all.checked = false
        open()
    }

    function choose(action) {
        answered = true
        close()
        answer(action, all.checked)
    }

    // Fechar de outro jeito (Esc) = cancelar
    onClosed: if (!answered) { answered = true; answer("cancel", false) }

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: 520
    modal: true
    focus: true
    padding: 22
    closePolicy: Popup.CloseOnEscape

    Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.30); radius: Theme.radius }

    background: Rectangle {
        radius: 20
        color: Theme.menuBg
        border.color: Theme.border
    }

    contentItem: ColumnLayout {
        spacing: 12

        Text {
            Layout.fillWidth: true
            text: dlg.isExtract ? qsTr("Já existe uma pasta com esse nome")
                  : dlg.isDir ? qsTr("Já existe uma pasta com esse nome")
                              : qsTr("Já existe um arquivo com esse nome")
            color: Theme.text
            font.pixelSize: 17
            font.weight: Font.DemiBold
            wrapMode: Text.WordWrap
        }

        Text {
            Layout.fillWidth: true
            text: dlg.isExtract
                  ? qsTr("A pasta «%1» já existe em «%2». Substituir extrai por cima dela, trocando os arquivos de mesmo nome.")
                        .arg(dlg.itemName).arg(dlg.folderName)
                  : dlg.isDir
                    ? qsTr("A pasta «%1» já existe em «%2». Substituir troca a pasta existente por esta.")
                          .arg(dlg.itemName).arg(dlg.folderName)
                    : qsTr("O arquivo «%1» já existe em «%2». O que você quer fazer?")
                          .arg(dlg.itemName).arg(dlg.folderName)
            color: Theme.subtext
            font.pixelSize: 13
            wrapMode: Text.WordWrap
        }

        CheckBox {
            id: all
            visible: dlg.canApplyAll
            Layout.fillWidth: true
            text: qsTr("Fazer o mesmo para os próximos")
            contentItem: Text {
                text: all.text
                color: Theme.text
                font.pixelSize: 13
                leftPadding: all.indicator.width + 8
                verticalAlignment: Text.AlignVCenter
            }
        }

        RowLayout {
            Layout.alignment: Qt.AlignRight
            Layout.topMargin: 4
            spacing: 8
            PillButton { text: qsTr("Cancelar");       onClicked: dlg.choose("cancel") }
            PillButton { text: qsTr("Ignorar");        onClicked: dlg.choose("skip") }
            PillButton { text: qsTr("Manter os dois"); onClicked: dlg.choose("keep") }
            PillButton { text: qsTr("Substituir"); primary: true; onClicked: dlg.choose("replace") }
        }
    }
}
