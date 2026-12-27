import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Perspicio.UI

RowLayout {
    id: root
    property var tabs
    signal activated(int index)
    signal closed(int index)
    signal added()
    spacing: Theme.toolbarSpacing
    Flickable {
        id: scroll
        Layout.fillWidth: true
        Layout.preferredHeight: Theme.toolbarButtonSize + 4
        contentWidth: row.width
        contentHeight: height
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        Row {
            id: row
            anchors.verticalCenter: parent.verticalCenter
            spacing: 4
            Repeater {
                id: rep
                model: root.tabs.items
                delegate: Rectangle {
                    id: tab
                    required property int index
                    required property var modelData
                    width: Math.min(180, Math.max(104, label.implicitWidth + 48))
                    height: Theme.toolbarButtonSize
                    radius: Theme.itemRadius
                    color: index === root.tabs.index ? Theme.selected : hover.hovered ? Theme.hover : "transparent"
                    activeFocusOnTab: true
                    Accessible.role: Accessible.PageTab
                    Accessible.name: modelData.path
                    Accessible.onPressAction: root.activated(index)
                    Keys.onReturnPressed: root.activated(index)
                    Keys.onSpacePressed: root.activated(index)
                    HoverHandler { id: hover }
                    TapHandler { onTapped: root.activated(tab.index) }
                    ToolTip.visible: hover.hovered
                    ToolTip.text: modelData.path
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        spacing: 0
                        Text {
                            id: label
                            Layout.fillWidth: true
                            text: tab.modelData.name
                            textFormat: Text.PlainText
                            color: Theme.text
                            elide: Text.ElideRight
                            font.pixelSize: Theme.fontBody
                        }
                        ToolbarButton {
                            glyph: "×"
                            accessibleName: qsTr("Fechar aba")
                            visible: root.tabs.count > 1
                            onClicked: root.closed(tab.index)
                        }
                    }
                }
            }
        }
        function reveal() {
            var t = rep.itemAt(root.tabs.index)
            if (!t) return
            if (t.x < contentX) contentX = t.x
            else if (t.x + t.width > contentX + width) contentX = Math.max(0, t.x + t.width - width)
        }
        Connections { target: root.tabs; function onCurrentChanged() { Qt.callLater(scroll.reveal) } }
    }
    ToolbarButton { glyph: "+"; accessibleName: qsTr("Nova aba"); enabled: root.tabs.count < 32; onClicked: root.added() }
}
