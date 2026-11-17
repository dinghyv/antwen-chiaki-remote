import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import org.streetpea.chiaking

FocusScope {
    id: page
    property Item restoreFocusItem: null
    property alias mainItem: form
    property bool uiConsumesVertArrows: true

    function focusInitialItem() { primaries.forceActiveFocus(Qt.TabFocusReason); }
    StackView.onActivated: focusInitialItem()
    function containsFocus(item) {
        if (item.activeFocus)
            return true;
        for (let child of item.children) {
            if (containsFocus(child))
                return true;
        }
        return false;
    }
    function collectControls(item, items) {
        if (!item.visible || !item.enabled)
            return;
        if (item.activeFocusOnTab) {
            items.push(item);
            return;
        }
        for (let child of item.children)
            collectControls(child, items);
    }
    function moveFocus(step) {
        const items = [];
        collectControls(form, items);
        for (let i = 0; i < items.length; ++i) {
            if (containsFocus(items[i])) {
                const next = items[Math.max(0, Math.min(items.length - 1, i + step))];
                next.forceActiveFocus(Qt.TabFocusReason);
                const flick = scroll.contentItem;
                const pt = next.mapToItem(flick.contentItem, 0, 0);
                if (pt.y < flick.contentY)
                    flick.contentY = Math.max(0, pt.y - 16);
                else if (pt.y + next.height > flick.contentY + flick.height)
                    flick.contentY = Math.max(0, Math.min(flick.contentHeight - flick.height, pt.y + next.height - flick.height + 16));
                return;
            }
        }
        focusInitialItem();
    }
    Keys.onEscapePressed: (event) => { root.closeDialog(); event.accepted = true; }
    Keys.onUpPressed: (event) => { moveFocus(-1); event.accepted = true; }
    Keys.onDownPressed: (event) => { moveFocus(1); event.accepted = true; }

    Rectangle { anchors.fill: parent; color: "#99040a14" }
    MouseArea { anchors.fill: parent; onClicked: root.closeDialog() }

    Rectangle {
        id: panel
        anchors.centerIn: parent
        width: Math.max(320, Math.min(page.width - 40, 880))
        height: Math.min(page.height - 32, 650)
        radius: 14
        color: "#111b2b"
        border.color: "#304764"
        MouseArea { anchors.fill: parent }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 24
            spacing: 18
            RowLayout {
                Layout.fillWidth: true
                ColumnLayout {
                    Layout.fillWidth: true
                    Text { text: "显示与色彩"; color: "#f1f5f9"; font.pixelSize: 22; font.bold: true }
                    Text { text: "调整串流输出，修改实时生效"; color: "#94a3b8"; font.pixelSize: 12 }
                }
                DesktopButton { text: "返回  B / Esc"; onClicked: root.closeDialog() }
            }
            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: "#29394e" }
            ScrollView {
                id: scroll
                Keys.onUpPressed: (event) => { page.moveFocus(-1); event.accepted = true; }
                Keys.onDownPressed: (event) => { page.moveFocus(1); event.accepted = true; }
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                contentWidth: availableWidth
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                ColumnLayout {
                    id: form
                    width: scroll.availableWidth
                    spacing: 18

                    Text { text: "色彩空间"; color: "#38bdf8"; font.bold: true; font.pixelSize: 13 }
                    Text { text: "目标色域"; color: "#e2e8f0"; font.pixelSize: 13 }
                    DesktopComboBox {
                        id: primaries
                        Layout.fillWidth: true
                        model: ["自动（推荐）", "BT.601 NTSC", "BT.601 PAL", "BT.709", "BT.470 M", "EBU 3213", "BT.2020", "Apple RGB", "Adobe RGB", "ProPhoto RGB", "CIE 1931", "DCI-P3", "Display P3 / D65", "Panasonic V-Gamut", "Sony S-Gamut", "Film / Illuminant C", "ACES AP0", "ACES AP1"]
                        currentIndex: Chiaki.settings.displayTargetPrim
                        onActivated: Chiaki.settings.displayTargetPrim = currentIndex
                    }
                    Text { text: "传递曲线 / HDR"; color: "#e2e8f0"; font.pixelSize: 13 }
                    DesktopComboBox {
                        Layout.fillWidth: true
                        model: ["自动（推荐）", "BT.1886（SDR）", "sRGB（SDR）", "线性", "Gamma 1.8", "Gamma 2.0", "Gamma 2.2", "Gamma 2.4", "Gamma 2.6", "Gamma 2.8", "ProPhoto RGB", "Digital Cinema", "PQ / HDR10", "HLG", "Panasonic V-Log", "Sony S-Log1", "Sony S-Log2"]
                        currentIndex: Chiaki.settings.displayTargetTrc
                        onActivated: Chiaki.settings.displayTargetTrc = currentIndex
                    }
                    Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: "#29394e" }
                    Text { text: "亮度与对比度"; color: "#38bdf8"; font.bold: true; font.pixelSize: 13 }
                    RowLayout {
                        Layout.fillWidth: true
                        Text { text: "峰值亮度"; color: "#e2e8f0"; Layout.preferredWidth: 120 }
                        DesktopComboBox {
                            Layout.fillWidth: true
                            model: ["自动（推荐）", "指定亮度"]
                            currentIndex: Chiaki.settings.displayTargetPeak === 0 ? 0 : 1
                            onActivated: Chiaki.settings.displayTargetPeak = currentIndex === 0 ? 0 : 1000
                        }
                    }
                    DesktopSpinBox {
                        Layout.fillWidth: true
                        visible: Chiaki.settings.displayTargetPeak > 0
                        from: 10; to: 10000; stepSize: 10; suffix: " nits"
                        value: Chiaki.settings.displayTargetPeak
                        onValueModified: (newValue) => Chiaki.settings.displayTargetPeak = newValue
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Text { text: "目标对比度"; color: "#e2e8f0"; Layout.preferredWidth: 120 }
                        DesktopComboBox {
                            Layout.fillWidth: true
                            model: ["自动（推荐）", "无限对比度 / OLED", "指定对比度"]
                            currentIndex: Chiaki.settings.displayTargetContrast === 0 ? 0 : (Chiaki.settings.displayTargetContrast === -1 ? 1 : 2)
                            onActivated: Chiaki.settings.displayTargetContrast = currentIndex === 0 ? 0 : (currentIndex === 1 ? -1 : 1000)
                        }
                    }
                    DesktopSpinBox {
                        Layout.fillWidth: true
                        visible: Chiaki.settings.displayTargetContrast > 0
                        from: 10; to: 1000000; stepSize: 1000
                        value: Chiaki.settings.displayTargetContrast
                        onValueModified: (newValue) => Chiaki.settings.displayTargetContrast = newValue
                    }
                    Text {
                        Layout.fillWidth: true
                        text: "不确定显示器参数时，保持自动即可。HDR 输出需要显示器与 Windows 同时启用 HDR。"
                        color: "#94a3b8"; font.pixelSize: 12; wrapMode: Text.WordWrap
                    }
                    DesktopButton {
                        text: "恢复自动"
                        onClicked: {
                            Chiaki.settings.displayTargetPrim = 0;
                            Chiaki.settings.displayTargetTrc = 0;
                            Chiaki.settings.displayTargetPeak = 0;
                            Chiaki.settings.displayTargetContrast = 0;
                        }
                    }
                }
            }
        }
    }
}
