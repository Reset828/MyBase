import QtQuick 2.15
import QtQuick.Layouts 1.15
import "."

Rectangle {
    id: page

    signal newRequested()
    signal templateRequested()
    signal workOrdersRequested()

    color: Theme.paper
    implicitWidth: 640
    implicitHeight: 460

    ColumnLayout {
        anchors.centerIn: parent
        anchors.verticalCenterOffset: -Math.min(30, page.height * 0.035)
        width: Math.min(440, page.width - 40)
        spacing: 0

        Image {
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredWidth: Math.min(320, page.width - 60)
            Layout.preferredHeight: Math.min(190, page.height * 0.38)
            Layout.bottomMargin: 18
            visible: page.height >= 340
            source: "art/maintenance.svg"
            sourceSize: Qt.size(640, 380)
            fillMode: Image.PreserveAspectFit
        }
        Text {
            Layout.alignment: Qt.AlignHCenter
            text: qsTr("设备运维与知识库")
            font.family: Theme.font
            font.pixelSize: 24
            font.weight: Font.DemiBold
            color: Theme.ink
        }
        Text {
            Layout.fillWidth: true
            Layout.topMargin: 10
            text: qsTr("通过工单登记故障、跟进维修。\n复核通过后，处理方案会自动保存为案例笔记。")
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            font.family: Theme.font
            font.pixelSize: 14
            color: Theme.muted
        }
        RowLayout {
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: 26
            spacing: 8
            ActionButton {
                text: qsTr("故障工单")
                hint: qsTr("打开故障工单 (Ctrl+1)")
                icon.source: "art/workorders.svg"
                primary: true
                onClicked: page.workOrdersRequested()
            }
            ActionButton {
                text: qsTr("新建笔记")
                hint: qsTr("新建笔记 (Ctrl+N)")
                icon.source: "art/plus.svg"
                outlined: true
                onClicked: page.newRequested()
            }
            ActionButton {
                text: qsTr("从模板新建")
                icon.source: "art/template.svg"
                onClicked: page.templateRequested()
            }
        }
    }
}
