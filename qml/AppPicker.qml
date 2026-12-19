import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// "Abrir com > Outro aplicativo…": lista todos os aplicativos instalados.
Popup {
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

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: 400
    height: Math.min(520, (parent ? parent.height : 520) - 60)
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
            text: qsTr("Abrir «%1» com…").arg(dlg.fileName)
            color: Theme.text
            font.pixelSize: 17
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
            font.pixelSize: 14
            leftPadding: 12
            background: Rectangle { radius: 10; color: Theme.fieldBg }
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
                        source: "image://icon/" + modelData.icon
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
                font.pixelSize: 13
            }
        }

        CheckBox {
            id: always
            text: qsTr("Sempre usar este aplicativo para este tipo de arquivo")
            font.pixelSize: 13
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
