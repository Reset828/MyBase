import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "."

Rectangle {
    id: browser

    property alias searchText: search.text
    property var notesModel: null
    property bool filtered: false
    property bool busy: false
    property string searchError: ""
    signal retryRequested()
    property int selectedRow: -1

    signal selectionRequested(int row)
    signal noteRequested(int row)
    signal resetRequested()
    signal newRequested()

    function focusSearch() {
        search.forceActiveFocus()
        search.selectAll()
    }

    function revealSelection() {
        if (selectedRow >= 0 && selectedRow < notes.count)
            notes.positionViewAtIndex(selectedRow, ListView.Contain)
    }

    onSelectedRowChanged: Qt.callLater(revealSelection)
    implicitWidth: 286
    implicitHeight: 480
    color: Theme.paper

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 18
            Layout.rightMargin: 10
            Layout.preferredHeight: 56
            spacing: 8

            Text {
                text: browser.filtered ? qsTr("筛选结果") : qsTr("全部笔记")
                font.family: Theme.font
                font.pixelSize: 16
                font.weight: Font.DemiBold
                color: Theme.ink
            }
            Rectangle {
                implicitWidth: Math.max(24, countLabel.implicitWidth + 12)
                implicitHeight: 21
                radius: height / 2
                color: Theme.selected
                visible: !browser.busy
                Text {
                    id: countLabel
                    anchors.centerIn: parent
                    text: notes.count
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                    color: Theme.accent
                }
            }
            BusyIndicator {
                Layout.preferredWidth: 20
                Layout.preferredHeight: 20
                visible: browser.busy
                running: visible
                palette.dark: Theme.accent
            }
            Item { Layout.fillWidth: true }
            ActionButton {
                text: browser.filtered ? qsTr("清除筛选") : qsTr("新建笔记")
                icon.source: browser.filtered ? "art/clear.svg" : "art/plus.svg"
                display: AbstractButton.IconOnly
                onClicked: browser.filtered ? browser.resetRequested() : browser.newRequested()
            }
        }

        TextField {
            id: search
            Layout.fillWidth: true
            Layout.leftMargin: 14
            Layout.rightMargin: 14
            Layout.bottomMargin: 12
            Layout.preferredHeight: 38
            font.family: Theme.font
            font.pixelSize: 13
            placeholderText: qsTr("搜索笔记")
            Accessible.name: placeholderText
            placeholderTextColor: Theme.muted
            color: Theme.ink
            selectionColor: Theme.selected
            selectedTextColor: Theme.ink
            selectByMouse: true
            leftPadding: 36
            rightPadding: shortcut.visible ? 60 : 32
            onAccepted: {
                if (!browser.busy && notes.count > 0)
                    browser.noteRequested(0)
            }
            Keys.onDownPressed: {
                if (!browser.busy && notes.count > 0) {
                    notes.forceActiveFocus()
                    browser.selectionRequested(0)
                }
            }
            Keys.onEscapePressed: clear()
            Keys.onShortcutOverride: function(event) {
                // 在搜索框内按 Delete 只删除字符。
                if (event.key === Qt.Key_Delete)
                    event.accepted = true
            }
            background: Rectangle {
                radius: 8
                color: search.activeFocus ? Theme.paper : Theme.panel
                border.color: search.activeFocus ? Theme.accent : Theme.line
            }
            Image {
                anchors.left: parent.left
                anchors.leftMargin: 11
                anchors.verticalCenter: parent.verticalCenter
                source: "art/search.svg"
                sourceSize: Qt.size(17, 17)
            }
            Text {
                id: shortcut
                anchors.right: parent.right
                anchors.rightMargin: 12
                anchors.verticalCenter: parent.verticalCenter
                visible: !search.activeFocus && !search.length && search.width >= 182
                text: "Ctrl+K"
                color: Theme.muted
                font.pixelSize: 12
            }
            ActionButton {
                anchors.right: parent.right
                anchors.rightMargin: 4
                anchors.verticalCenter: parent.verticalCenter
                visible: search.length > 0
                width: 28
                height: 28
                horizontalPadding: 6
                icon.width: 16
                icon.height: 16
                icon.source: "art/clear.svg"
                text: qsTr("清空搜索")
                display: AbstractButton.IconOnly
                onClicked: {
                    search.clear()
                    search.forceActiveFocus()
                }
            }
        }

        Item {
            Layout.fillHeight: true
            Layout.fillWidth: true
            ListView {
                id: notes
                anchors.fill: parent
                clip: true
                model: browser.notesModel
                enabled: !browser.busy
                opacity: enabled ? 1 : 0.55
                boundsBehavior: Flickable.StopAtBounds
                spacing: 3
                activeFocusOnTab: count > 0
                keyNavigationEnabled: false
                currentIndex: browser.selectedRow
                Keys.onDownPressed: browser.selectionRequested(browser.selectedRow + 1)
                Keys.onUpPressed: browser.selectionRequested(Math.max(0, browser.selectedRow - 1))
                Keys.onReturnPressed: browser.noteRequested(browser.selectedRow)
                Keys.onEnterPressed: browser.noteRequested(browser.selectedRow)
                Keys.onEscapePressed: browser.focusSearch()
                ScrollBar.vertical: ScrollBar { palette.mid: "#A7BCB6" }

                delegate: ItemDelegate {
                    id: entry

                    required property int index
                    required property string title
                    required property string timestamp
                    required property string detail
                    readonly property bool selected: entry.index === browser.selectedRow

                    x: 9
                    width: notes.width - 18
                    height: entry.detail.length > 0 ? 88 : 66
                    hoverEnabled: true
                    focusPolicy: Qt.NoFocus
                    Accessible.name: entry.title
                    onClicked: {
                        notes.forceActiveFocus(Qt.MouseFocusReason)
                        browser.noteRequested(entry.index)
                    }

                    background: Rectangle {
                        radius: 9
                        color: entry.selected || entry.down ? Theme.selected : entry.hovered ? Theme.hover : Theme.paper
                        border.width: notes.activeFocus && entry.selected ? 1 : 0
                        border.color: Theme.accent
                        Rectangle {
                            anchors.left: parent.left
                            anchors.verticalCenter: parent.verticalCenter
                            visible: entry.selected
                            height: 26
                            width: 3
                            radius: 1.5
                            color: Theme.accent
                        }
                    }
                    padding: 12
                    contentItem: ColumnLayout {
                        spacing: 3
                        RowLayout {
                            spacing: 8
                            Image {
                                source: "art/note.svg"
                                sourceSize: Qt.size(17, 17)
                            }
                            Text {
                                Layout.fillWidth: true
                                text: entry.title
                                textFormat: Text.PlainText
                                elide: Text.ElideRight
                                maximumLineCount: 1
                                color: entry.selected ? Theme.accent : Theme.ink
                                font.family: Theme.font
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                            }
                        }
                        Text {
                            Layout.leftMargin: 25
                            Layout.fillWidth: true
                            text: entry.timestamp
                            elide: Text.ElideRight
                            font.pixelSize: 12
                            color: Theme.muted
                        }
                        RowLayout {
                            Layout.leftMargin: 25
                            visible: !browser.busy && entry.detail.length > 0
                            spacing: 5
                            Image {
                                visible: !browser.filtered
                                source: "art/tag.svg"
                                sourceSize: Qt.size(13, 13)
                            }
                            Text {
                                Layout.fillWidth: true
                                text: entry.detail
                                textFormat: Text.PlainText
                                elide: Text.ElideRight
                                maximumLineCount: 1
                                color: browser.filtered ? Theme.muted : Theme.accent
                                font.family: Theme.font
                                font.pixelSize: 12
                            }
                        }
                    }
                }
            }

            ColumnLayout {
                anchors.horizontalCenter: parent.horizontalCenter
                y: Math.min(56, parent.height * 0.12)
                width: parent.width - 32
                visible: !browser.busy && notes.count === 0
                spacing: 9
                Image {
                    Layout.alignment: Qt.AlignHCenter
                    source: browser.filtered ? "art/search.svg" : "art/note.svg"
                    sourceSize: Qt.size(30, 30)
                    opacity: 0.6
                }
                Text {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    horizontalAlignment: Text.AlignHCenter
                    text: browser.searchError || (browser.filtered ? qsTr("没有匹配的笔记") : qsTr("还没有笔记"))
                    font.family: Theme.font
                    font.pixelSize: 13
                    color: Theme.muted
                }
                ActionButton {
                    Layout.alignment: Qt.AlignHCenter
                    visible: browser.filtered
                    text: browser.searchError ? qsTr("重新检索") : qsTr("清除筛选")
                    outlined: true
                    onClicked: browser.searchError ? browser.retryRequested() : browser.resetRequested()
                }
            }
        }
    }
}
