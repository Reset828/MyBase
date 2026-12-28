import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "."

Rectangle {
    id: bar

    property bool hasSelection: false
    property bool sidebarsHidden: false
    readonly property bool compact: width < 940

    signal toggleSidebarsRequested()
    signal workOrdersRequested()
    signal newRequested()
    signal encryptRequested()
    signal deleteRequested()
    signal vaultRequested()
    signal trashRequested()

    implicitWidth: 1000
    implicitHeight: 64
    color: Theme.paper

    component Divider: Rectangle {
        Layout.preferredHeight: 22
        Layout.preferredWidth: 1
        Layout.leftMargin: 8
        Layout.rightMargin: 8
        color: Theme.line
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 20
        anchors.rightMargin: 20
        spacing: 4

        Image {
            source: "art/mark.svg"
            sourceSize: Qt.size(34, 34)
        }
        Text {
            visible: bar.width >= 640
            Layout.leftMargin: 5
            Layout.rightMargin: 8
            text: bar.compact ? "维序" : Qt.application.displayName
            font.family: "Segoe UI"
            font.pixelSize: 21
            font.weight: Font.DemiBold
            color: Theme.ink
        }
        Divider {}
        ActionButton {
            text: bar.sidebarsHidden ? qsTr("显示侧栏") : qsTr("隐藏侧栏")
            display: AbstractButton.IconOnly
            icon.source: "art/sidebar.svg"
            onClicked: bar.toggleSidebarsRequested()
        }
        ActionButton {
            text: qsTr("故障工单")
            hint: qsTr("打开故障工单 (Ctrl+1)")
            icon.source: "art/workorders.svg"
            outlined: true
            display: bar.width < 680 ? AbstractButton.IconOnly : AbstractButton.TextBesideIcon
            onClicked: bar.workOrdersRequested()
        }
        Item { Layout.fillWidth: true }
        ActionButton {
            enabled: bar.hasSelection
            text: qsTr("加密")
            hint: qsTr("加密所选笔记 (Ctrl+E)")
            icon.source: "art/lock.svg"
            display: bar.compact ? AbstractButton.IconOnly : AbstractButton.TextBesideIcon
            onClicked: bar.encryptRequested()
        }
        ActionButton {
            enabled: bar.hasSelection
            text: qsTr("删除")
            hint: qsTr("移到回收站 (Delete)")
            destructive: true
            icon.source: "art/delete.svg"
            display: bar.compact ? AbstractButton.IconOnly : AbstractButton.TextBesideIcon
            onClicked: bar.deleteRequested()
        }
        Divider {}
        ActionButton {
            text: qsTr("加密笔记")
            hint: qsTr("打开加密笔记列表 (Ctrl+U)")
            icon.source: "art/vault.svg"
            display: bar.compact ? AbstractButton.IconOnly : AbstractButton.TextBesideIcon
            onClicked: bar.vaultRequested()
        }
        ActionButton {
            text: qsTr("回收站")
            icon.source: "art/trash.svg"
            display: bar.compact ? AbstractButton.IconOnly : AbstractButton.TextBesideIcon
            onClicked: bar.trashRequested()
        }
        ActionButton {
            Layout.leftMargin: 12
            text: qsTr("新建笔记")
            hint: qsTr("新建笔记 (Ctrl+N)")
            primary: true
            icon.source: "art/plus.svg"
            onClicked: bar.newRequested()
        }
    }

    Rectangle {
        anchors.bottom: parent.bottom
        width: parent.width
        height: 1
        color: Theme.line
    }
}
