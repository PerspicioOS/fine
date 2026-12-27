import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Perspicio.UI

// "Abrir com > Outro aplicativo…": lista todos os aplicativos instalados.
GlassDialog {
    id: dlg

    property var paths: []
    property string fileName
    property var apps: []                 // [{id, name, icon}]
    signal picked(string appId, bool makeDefault)

    function openWith(name, list) {
        fileName = name
        apps = list
        search.text = ""
        always.checked = false
        open()
        search.forceActiveFocus()
    }

    readonly property var shown: {
        var q = search.text.trim().toLowerCase()
        if (q === "") return apps
        return apps.filter(function (a) { return a.name.toLowerCase().indexOf(q) >= 0 })
    }

    width: 400
    height: Math.min(520, (parent ? parent.height : 520) - 60)
    padding: 18

    contentItem: ColumnLayout {
        spacing: 10

        Text {
            textFormat: Text.PlainText
            text: qsTr("Abrir «%1» com…").arg(dlg.fileName)
            color: Theme.text
            font.pixelSize: Theme.fontTitle
            font.weight: Font.DemiBold
            Layout.leftMargin: 4
            Layout.fillWidth: true
            elide: Text.ElideRight
        }

        TextField {
            id: search
            Layout.fillWidth: true
            placeholderText: qsTr("Procurar aplicativo")
            color: Theme.text
            font.pixelSize: Theme.fontBody
            leftPadding: 12
            background: Rectangle { radius: Theme.itemRadius; color: Theme.fieldBg }
        }

        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: dlg.shown
            currentIndex: -1
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}

            delegate: Rectangle {
                required property var modelData
                required property int index
                width: ListView.view.width
                height: 40
                radius: Theme.itemRadius
                color: index === list.currentIndex ? Theme.selected
                       : (area.containsMouse ? Theme.hover : "transparent")

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    spacing: 10
                    Image {
                        source: "image://icon/" + modelData.icon + "?fineRevision=" + fineIcons.revision
                        sourceSize: Qt.size(24, 24)
                        Layout.preferredWidth: 24
                        Layout.preferredHeight: 24
                    }
                    Text {
                        textFormat: Text.PlainText
                        text: modelData.name
                        color: Theme.text
                        font.pixelSize: Theme.fontBody
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                }
                MouseArea {
                    id: area
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: list.currentIndex = index
                    onDoubleClicked: { list.currentIndex = index; dlg.choose() }
                }
            }

            Text {
                anchors.centerIn: parent
                visible: dlg.shown.length === 0
                text: qsTr("Nenhum aplicativo encontrado")
                color: Theme.subtext
                font.pixelSize: Theme.fontSmall
            }
        }

        CheckBox {
            id: always
            text: qsTr("Sempre usar este aplicativo para este tipo de arquivo")
            font.pixelSize: Theme.fontSmall
            contentItem: Text {
                text: always.text
                color: Theme.text
                font: always.font
                leftPadding: always.indicator.width + 8
                verticalAlignment: Text.AlignVCenter
                wrapMode: Text.WordWrap
            }
            Layout.fillWidth: true
        }

        RowLayout {
            Layout.alignment: Qt.AlignRight
            spacing: 8
            PillButton { text: qsTr("Cancelar"); onClicked: dlg.close() }
            PillButton {
                text: qsTr("Abrir")
                primary: true
                enabled: list.currentIndex >= 0
                onClicked: dlg.choose()
            }
        }
    }

    function choose() {
        var i = list.currentIndex
        if (i < 0 || i >= shown.length) return
        var app = shown[i]
        close()
        picked(app.id, always.checked)
    }
}
