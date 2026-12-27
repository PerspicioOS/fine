import QtQuick
import QtQuick.Controls
import Perspicio.UI

Rectangle {
    id: root
    property string path
    property bool editing: false
    signal navigate(string address)
    signal finishedEditing()
    // The read-only breadcrumbs share the toolbar search field's surface.
    implicitHeight: Theme.searchHeight
    radius: Theme.searchRadius
    color: editing ? "transparent" : Theme.fieldBg
    function edit() { editing = true; field.text = path; field.forceActiveFocus(); field.selectAll() }
    function endEdit() { editing = false; finishedEditing() }
    onPathChanged: if (!editing) Qt.callLater(scrollEnd)
    onEditingChanged: if (!editing) Qt.callLater(scrollEnd)
    function scrollEnd() { crumb.contentX = Math.max(0, crumb.contentWidth - crumb.width) }
    // The parent tap handler only edits in free space. Segment handlers
    // keep their own clicks (and a drag still scrolls a long breadcrumb).
    TapHandler {
        enabled: !root.editing
        acceptedButtons: Qt.LeftButton
        gesturePolicy: TapHandler.DragThreshold
        onTapped: point => {
            const p = point.position
            const inCrumbs = crumbs.mapFromItem(root, p.x, p.y)
            for (let i = 0; i < segments.count; ++i) {
                const part = segments.itemAt(i)
                if (part && inCrumbs.x >= part.x && inCrumbs.x < part.x + part.width
                        && inCrumbs.y >= part.y && inCrumbs.y < part.y + part.height
                        && p.x >= crumb.x && p.x < crumb.x + crumb.width) return
            }
            // Complete this pointer event before showing the editor; otherwise
            // the same release can clear the initial text selection.
            Qt.callLater(root.edit)
        }
    }
    Flickable {
        id: crumb
        visible: !root.editing
        anchors.fill: parent
        anchors.leftMargin: 6
        anchors.rightMargin: 6
        contentWidth: crumbs.width
        contentHeight: height
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        onWidthChanged: Qt.callLater(root.scrollEnd)
        Row {
            id: crumbs
            anchors.verticalCenter: parent.verticalCenter
            spacing: 2
            Repeater {
                id: segments
                model: root.path === "/" ? [""] : root.path.split("/")
                delegate: Rectangle {
                    id: part
                    objectName: "finePathSegment"
                    required property int index
                    required property string modelData
                    readonly property string address: index === 0 ? "/" : root.path.split("/").slice(0,index+1).join("/")
                    width: Math.min(160, label.implicitWidth + 16)
                    height: root.height - 4
                    radius: Math.min(Theme.itemRadius, height / 2)
                    color: hover.hovered || activeFocus ? Theme.hover : "transparent"
                    activeFocusOnTab: true
                    Accessible.role: Accessible.Button
                    Accessible.name: address
                    Accessible.onPressAction: root.navigate(address)
                    Text {
                        id: label
                        anchors.fill: parent
                        anchors.leftMargin: 8
                        anchors.rightMargin: 8
                        verticalAlignment: Text.AlignVCenter
                        text: part.index === 0 ? "/" : part.modelData
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        color: Theme.text
                        font.pixelSize: Theme.fontSmall
                    }
                    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
                    TapHandler { onTapped: root.navigate(part.address) }
                    Keys.onReturnPressed: root.navigate(address)
                    Keys.onSpacePressed: root.navigate(address)
                    ToolTip.visible: hover.hovered
                    ToolTip.text: address
                }
            }
        }
        Component.onCompleted: Qt.callLater(root.scrollEnd)
    }
    SearchField {
        id: field
        objectName: "fineLocationEditor"
        anchors.fill: parent
        visible: root.editing
        placeholderText: qsTr("Caminho da pasta")
        onAccepted: root.navigate(text)
        Keys.onEscapePressed: event => { root.endEdit(); event.accepted = true }
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.RightButton
            onClicked: {
                field.forceActiveFocus()
                addressMenu.popup()
            }
        }
        GlassMenu {
            id: addressMenu
            objectName: "fineAddressMenu"
            onClosed: if (root.editing) field.forceActiveFocus()
            GlassMenuItem { text: qsTr("Recortar"); enabled: field.selectedText.length > 0; onTriggered: field.cut() }
            GlassMenuItem { text: qsTr("Copiar"); enabled: field.selectedText.length > 0; onTriggered: field.copy() }
            GlassMenuItem { text: qsTr("Colar"); enabled: field.canPaste; onTriggered: field.paste() }
            GlassMenuSeparator {}
            GlassMenuItem { text: qsTr("Selecionar tudo"); enabled: field.length > 0; onTriggered: field.selectAll() }
        }
    }
}
