import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// "Mover para…", "Copiar para…", "Extrair para…": navega pelas pastas e escolhe o destino.
Popup {
    id: dlg

    property string title
    property string mode              // "move", "copy" ou "extract"
    property var paths: []            // itens envolvidos
    property var places: []           // [{name, icon, path}]
    property string current: ""       // pasta aberta; "" = lista de lugares
    property var folders: []          // subpastas da pasta aberta
    property var fileOps: null        // FileOperations (para listar subpastas)
    signal picked(string path)

    readonly property string currentName: {
        for (var i = 0; i < places.length; ++i)
            if (places[i].path === current) return places[i].name
        var parts = current.split("/")
        return parts[parts.length - 1] !== "" ? parts[parts.length - 1] : "/"
    }
    readonly property string chooseText: mode === "move" ? qsTr("Mover para «%1»")
                                         : mode === "extract" ? qsTr("Extrair em «%1»")
                                                              : qsTr("Copiar para «%1»")

    function openWith(titleText, list) {
        title = titleText
        places = list
        openFolder("")
        open()
    }

    function openFolder(path) {
        current = path
        folders = path === "" || !fileOps ? [] : fileOps.listFolders(path)
    }

    function goBack() {
        for (var i = 0; i < places.length; ++i)
            if (places[i].path === current) { openFolder(""); return }
        var idx = current.lastIndexOf("/")
        openFolder(idx <= 0 ? "/" : current.substring(0, idx))
    }

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: 400
    modal: true
    focus: true
    padding: 18
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.30); radius: Theme.radius }

    background: Rectangle {
        radius: 20
        color: Theme.menuBg
        border.color: Theme.border
    }

    contentItem: ColumnLayout {
        spacing: 10

        Text {
            text: dlg.title
            color: Theme.text
            font.pixelSize: 17
            font.weight: Font.DemiBold
            Layout.leftMargin: 4
            Layout.fillWidth: true
            elide: Text.ElideRight
        }

        // Pasta aberta + voltar
        RowLayout {
            Layout.fillWidth: true
            visible: dlg.current !== ""
            spacing: 6

            Rectangle {
                Layout.preferredWidth: 32
                Layout.preferredHeight: 32
                radius: 16
                color: backArea.containsMouse ? Theme.hover : "transparent"
                Text {
                    anchors.centerIn: parent
                    text: "\u2039"
                    font.pixelSize: 24
                    color: Theme.text
                }
                MouseArea {
                    id: backArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: dlg.goBack()
                }
            }
            Text {
                Layout.fillWidth: true
                text: dlg.current
                color: Theme.subtext
                font.pixelSize: 13
                elide: Text.ElideMiddle
            }
        }

        ListView {
            id: list
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(320, Math.max(1, count) * 42)
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
            model: dlg.current === "" ? dlg.places : dlg.folders

            delegate: Rectangle {
                required property var modelData
                width: ListView.view.width
                height: 42
                radius: Theme.itemRadius
                color: area.containsMouse ? Theme.hover : "transparent"

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 12
                    spacing: 10

                    Image {
                        source: "image://icon/" + (modelData.icon !== undefined ? modelData.icon : "folder")
                        sourceSize: Qt.size(24, 24)
                        Layout.preferredWidth: 24
                        Layout.preferredHeight: 24
                    }
                    Text {
                        text: modelData.name
                        color: Theme.text
                        font.pixelSize: 14
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                    Text {
                        text: "\u203A"
                        color: Theme.subtext
                        font.pixelSize: 18
                    }
                }

                MouseArea {
                    id: area
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: dlg.openFolder(modelData.path)
                }
            }

            Text {
                anchors.centerIn: parent
                visible: dlg.current !== "" && dlg.folders.length === 0
                text: qsTr("Nenhuma subpasta aqui")
                color: Theme.subtext
                font.pixelSize: 13
            }
        }

        Text {
            Layout.fillWidth: true
            Layout.leftMargin: 4
            visible: dlg.current === ""
            text: qsTr("Clique numa pasta para abri-la e escolher o destino.")
            color: Theme.subtext
            font.pixelSize: 12
            wrapMode: Text.WordWrap
        }

        RowLayout {
            Layout.alignment: Qt.AlignRight
            Layout.topMargin: 4
            spacing: 8
            PillButton { text: qsTr("Cancelar"); onClicked: dlg.close() }
            PillButton {
                text: dlg.chooseText.arg(dlg.currentName)
                primary: true
                visible: dlg.current !== ""
                onClicked: { var p = dlg.current; dlg.close(); dlg.picked(p) }
            }
        }
    }
}
