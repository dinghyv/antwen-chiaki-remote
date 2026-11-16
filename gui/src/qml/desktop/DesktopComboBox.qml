import QtQuick
import QtQuick.Controls
import QtQuick.Window

FocusScope {
    id: combo
    objectName: "desktopComboBox"
    property var model: []
    property int currentIndex: 0
    property int highlightedIndex: currentIndex
    property bool expanded: false
    property real popupX: 0
    property real popupY: 0
    property real popupW: 280
    property real popupH: 140
    readonly property var hostWindow: Window.window
    readonly property string currentText: (model && currentIndex >= 0 && currentIndex < model.length)
                                          ? String(model[currentIndex]) : ""
    signal activated(int index)

    implicitWidth: 280
    implicitHeight: 36
    activeFocusOnTab: true

    function openPopup() {
        if (!model || model.length === 0)
            return;
        highlightedIndex = (currentIndex >= 0 && currentIndex < model.length) ? currentIndex : 0;

        const win = combo.hostWindow;
        if (!win || !overlayHost.parent)
            return;
        const winW = overlayHost.width;
        const winH = overlayHost.height;
        const pt = combo.mapToItem(overlayHost, 0, 0);
        const pw = Math.max(combo.width, 280);
        const estH = Math.min(model.length * 34 + 10, 300);

        popupW = pw;
        popupH = Math.max(44, estH);
        popupX = Math.max(8, Math.min(pt.x, winW - pw - 8));
        popupY = (pt.y + combo.height + 4 + popupH <= winH - 8)
                 ? (pt.y + combo.height + 4)
                 : Math.max(8, pt.y - 4 - popupH);

        expanded = true;
        Qt.callLater(() => {
            dropdownList.forceActiveFocus(Qt.TabFocusReason);
            dropdownList.positionViewAtIndex(combo.highlightedIndex, ListView.Contain);
        });
    }

    function closePopup() {
        expanded = false;
        if (combo.visible && combo.enabled)
            combo.forceActiveFocus(Qt.TabFocusReason);
    }

    onVisibleChanged: { if (!visible) expanded = false; }
    onEnabledChanged: { if (!enabled) expanded = false; }

    function selectIndex(idx) {
        if (!model || idx < 0 || idx >= model.length)
            return;
        currentIndex = idx;
        activated(idx);
        closePopup();
    }

    Keys.onPressed: (event) => {
        if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
            if (!expanded)
                openPopup();
            else
                selectIndex(highlightedIndex);
            event.accepted = true;
        } else if (expanded && event.key === Qt.Key_Escape) {
            closePopup();
            event.accepted = true;
        }
    }

    Rectangle {
        id: box
        anchors.fill: parent
        radius: 8
        color: hoverHandler.hovered || combo.expanded ? "#1d2738" : "#161e2c"
        border.width: (combo.activeFocus && !combo.expanded) || combo.expanded ? 2 : 1
        border.color: (combo.activeFocus || combo.expanded) ? "#00a7ff" : (hoverHandler.hovered ? "#3b4d6b" : "#29364d")

        HoverHandler {
            id: hoverHandler
            cursorShape: Qt.PointingHandCursor
        }

        MouseArea {
            anchors.fill: parent
            onClicked: {
                if (combo.expanded)
                    combo.closePopup();
                else
                    combo.openPopup();
            }
        }

        Text {
            anchors.left: parent.left
            anchors.right: arrowTxt.left
            anchors.verticalCenter: parent.verticalCenter
            anchors.leftMargin: 12
            anchors.rightMargin: 8
            text: combo.currentText
            font.pixelSize: 13
            color: combo.enabled ? "#f1f5f9" : "#64748b"
            elide: Text.ElideRight
            renderType: Text.NativeRendering
        }

        Text {
            id: arrowTxt
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.rightMargin: 12
            text: combo.expanded ? "▴" : "▾"
            font.pixelSize: 12
            color: "#94a3b8"
        }
    }

    Item {
        id: overlayHost
        parent: combo.hostWindow ? combo.hostWindow.contentItem : null
        x: 0
        y: 0
        // A render-control window's contentItem can still have a zero size.
        width: combo.hostWindow ? combo.hostWindow.width : 0
        height: combo.hostWindow ? combo.hostWindow.height : 0
        visible: combo.expanded && combo.visible && combo.enabled
        z: 9999

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            onPressed: combo.closePopup()
        }

        Rectangle {
            id: popupCard
            x: combo.popupX
            y: combo.popupY
            width: combo.popupW
            height: combo.popupH
            radius: 8
            color: "#1a2230"
            border.color: "#38bdf8"
            border.width: 1

            ListView {
                id: dropdownList
                objectName: "desktopComboBoxList"
                property bool uiConsumesAllArrows: true
                anchors.fill: parent
                anchors.margins: 5
                clip: true
                model: combo.model
                currentIndex: combo.highlightedIndex
                boundsBehavior: Flickable.StopAtBounds

                Keys.onPressed: (event) => {
                    if (event.key === Qt.Key_Up) {
                        if (combo.highlightedIndex > 0)
                            combo.highlightedIndex--;
                        dropdownList.positionViewAtIndex(combo.highlightedIndex, ListView.Contain);
                        event.accepted = true;
                    } else if (event.key === Qt.Key_Down) {
                        if (combo.model && combo.highlightedIndex + 1 < combo.model.length)
                            combo.highlightedIndex++;
                        dropdownList.positionViewAtIndex(combo.highlightedIndex, ListView.Contain);
                        event.accepted = true;
                    } else if (event.key === Qt.Key_Left || event.key === Qt.Key_Right) {
                        event.accepted = true;
                    } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                        combo.selectIndex(combo.highlightedIndex);
                        event.accepted = true;
                    } else if (event.key === Qt.Key_Escape) {
                        combo.closePopup();
                        event.accepted = true;
                    }
                }

                delegate: Rectangle {
                    width: dropdownList.width
                    height: 34
                    radius: 5
                    color: combo.highlightedIndex === index
                           ? "#1e3a5f"
                           : (itemHover.hovered ? "#253042" : "transparent")

                    HoverHandler {
                        id: itemHover
                        cursorShape: Qt.PointingHandCursor
                    }

                    MouseArea {
                        anchors.fill: parent
                        onClicked: combo.selectIndex(index)
                    }

                    Text {
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        text: modelData !== undefined ? String(modelData) : ""
                        font.pixelSize: 13
                        font.bold: combo.currentIndex === index
                        color: combo.currentIndex === index ? "#38bdf8" : "#e5e7eb"
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideRight
                        renderType: Text.NativeRendering
                    }
                }
            }
        }
    }
}
