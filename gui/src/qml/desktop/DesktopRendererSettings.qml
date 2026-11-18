import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Basic as Basic
import QtQuick.Layouts
import org.streetpea.chiaking
import "DesktopRendererFields.js" as Fields

FocusScope {
    id: page
    property int currentCategory: 0
    property Item restoreFocusItem: null
    property alias mainItem: content
    readonly property var groups: Fields.groups(Chiaki.settings, Chiaki.window)
    property bool uiConsumesVertArrows: true
    property string documentationUrl: ""
    readonly property var labels: ({
        "Plane Downscaler": "平面缩小算法", "Anti-ringing Strength": "抗振铃强度",
        "Enable Deinterlace": "启用去隔行", "HDR Peak Detection Enabled": "启用 HDR 峰值检测",
        "Peak Smoothing Period": "峰值平滑周期", "Peak Percentile": "峰值百分位",
        "Allow Delayed Peak": "允许峰值延迟", "LUT 3D Size I": "三维 LUT · 亮度尺寸",
        "LUT 3D Size C": "三维 LUT · 色度尺寸", "LUT 3D Size h": "三维 LUT · 色相尺寸",
        "LUT 3D Tricubic Enabled": "三维 LUT 三次插值", "Gamut Expansion Enabled": "扩展色域",
        "Slope Tuning": "斜率调节", "Slope Offset": "斜率偏移",
        "Inverse Tone-mapping Enabled": "反向色调映射", "Tone-mapping Metadata": "色调映射元数据"
    })

    function collect(item, result) {
        if (!item.visible || !item.enabled || item.width <= 0 || item.height <= 0)
            return;
        if (item.activeFocusOnTab) { result.push(item); return; }
        for (let child of item.children) collect(child, result);
    }
    function containsFocus(item) {
        if (item.activeFocus) return true;
        for (let child of item.children) if (containsFocus(child)) return true;
        return false;
    }
    function focusControl(item) {
        item.forceActiveFocus(Qt.TabFocusReason);
        const flick = scroll.contentItem;
        const pt = item.mapToItem(flick.contentItem, 0, 0);
        if (pt.y < flick.contentY + 16) flick.contentY = Math.max(0, pt.y - 16);
        else if (pt.y + item.height > flick.contentY + flick.height - 16)
            flick.contentY = Math.max(0, Math.min(flick.contentHeight - flick.height, pt.y + item.height - flick.height + 16));
    }
    function focusInitialItem() {
        const items = []; collect(content, items);
        if (items.length) focusControl(items[0]);
        else focusCategory();
    }
    function focusCategory() { categoryRepeater.itemAt(currentCategory).forceActiveFocus(Qt.TabFocusReason); }
    function moveFocus(step) {
        const items = []; collect(content, items);
        for (let i = 0; i < items.length; ++i) {
            if (containsFocus(items[i])) {
                focusControl(items[Math.max(0, Math.min(items.length - 1, i + step))]);
                return;
            }
        }
        focusInitialItem();
    }
    onCurrentCategoryChanged: Qt.callLater(() => { scroll.contentItem.contentY = 0; });
    StackView.onActivated: focusCategory()
    Keys.onEscapePressed: (event) => { root.closeDialog(); event.accepted = true; }
    Keys.onPressed: (event) => {
        if (event.key === Qt.Key_PageUp || event.key === Qt.Key_PageDown) {
            currentCategory = Math.max(0, Math.min(groups.length - 1, currentCategory + (event.key === Qt.Key_PageDown ? 1 : -1)));
            focusCategory(); event.accepted = true;
        }
    }

    Rectangle { anchors.fill: parent; color: "#99040a14" }
    MouseArea { anchors.fill: parent; onClicked: root.closeDialog() }
    Rectangle {
        id: panel
        anchors.centerIn: parent
        width: Math.max(360, Math.min(page.width - 32, 1120))
        height: Math.max(240, Math.min(page.height - 32, 760))
        color: "#111b2b"; radius: 14; border.color: "#304764"
        MouseArea { anchors.fill: parent }
        ColumnLayout {
            anchors.fill: parent; anchors.margins: 22; spacing: 18
            Item {
                Layout.fillWidth: true
                implicitHeight: 56
                ColumnLayout {
                    anchors.left: parent.left
                    anchors.right: headerBackButton.left
                    anchors.verticalCenter: parent.verticalCenter
                    Text { text: "渲染参数"; color: "#f1f5f9"; font.pixelSize: 22; font.bold: true }
                    Text { text: "libplacebo · 参数自动保存，实时应用于串流画面"; color: "#94a3b8"; font.pixelSize: 12 }
                }
                DesktopButton {
                    id: headerBackButton
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    text: "返回  B / Esc"; onClicked: root.closeDialog()
                }
            }
            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: "#29394e" }
            RowLayout {
                Layout.fillWidth: true; Layout.fillHeight: true; spacing: 24
                ScrollView {
                    Layout.preferredWidth: panel.width < 650 ? 154 : 200
                    Layout.fillHeight: true; clip: true
                    contentWidth: availableWidth
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                    ColumnLayout {
                        width: parent.width; spacing: 4
                        Repeater {
                            id: categoryRepeater
                            model: page.groups
                            delegate: DesktopButton {
                                required property var modelData
                                required property int index
                                objectName: "rendererCategory" + index
                                Layout.fillWidth: true; implicitHeight: 38
                                flat: true; highlighted: page.currentCategory === index
                                property bool uiConsumesAllArrows: true
                                text: modelData.title
                                onClicked: { page.currentCategory = index; Qt.callLater(page.focusInitialItem); }
                                Keys.onUpPressed: (event) => {
                                    page.currentCategory = Math.max(0, index - 1); page.focusCategory(); event.accepted = true;
                                }
                                Keys.onDownPressed: (event) => {
                                    page.currentCategory = Math.min(page.groups.length - 1, index + 1); page.focusCategory(); event.accepted = true;
                                }
                                Keys.onRightPressed: (event) => { page.focusInitialItem(); event.accepted = true; }
                                Keys.onLeftPressed: (event) => { event.accepted = true; }
                            }
                        }
                    }
                }
                Rectangle { Layout.fillHeight: true; implicitWidth: 1; color: "#29394e" }
                ScrollView {
                    id: scroll
                    Layout.fillWidth: true; Layout.fillHeight: true; clip: true
                    contentWidth: availableWidth
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                    Keys.onUpPressed: (event) => { page.moveFocus(-1); event.accepted = true; }
                    Keys.onDownPressed: (event) => { page.moveFocus(1); event.accepted = true; }
                    Keys.onEscapePressed: (event) => { page.focusCategory(); event.accepted = true; }
                    ColumnLayout {
                        id: content
                        width: Math.max(200, scroll.width - 16); spacing: 18
                        Text { text: page.groups[page.currentCategory].title; color: "#38bdf8"; font.pixelSize: 18; font.bold: true }
                        Text {
                            Layout.fillWidth: true
                            text: "选择“自定义”预设后可编辑细项。默认值和参数原名显示在每项下方。"
                            color: "#94a3b8"; font.pixelSize: 12; wrapMode: Text.WordWrap
                            visible: page.currentCategory > 0
                        }
                        ColumnLayout {
                            visible: page.currentCategory === 0
                            Layout.fillWidth: true; spacing: 18
                            Text {
                                Layout.fillWidth: true
                                text: "配置文件包含完整的渲染参数。导入后，预设与对应细项会同步更新。"
                                color: "#cbd5e1"; wrapMode: Text.WordWrap; font.pixelSize: 13
                            }
                            DesktopButton { text: "导出渲染配置"; onClicked: Chiaki.settings.exportPlaceboSettings() }
                            DesktopButton { text: "导入渲染配置"; onClicked: Chiaki.settings.importPlaceboSettings() }
                            DesktopButton { text: "打开参数文档"; onClicked: page.documentationUrl = Chiaki.openPlaceboOptionsLink() }
                            TextField {
                                Layout.fillWidth: true; visible: page.documentationUrl.length > 0
                                text: page.documentationUrl; readOnly: true; selectByMouse: true
                                echoMode: Chiaki.settings.streamerMode ? TextInput.Password : TextInput.Normal
                                placeholderText: "文档链接"
                            }
                        }
                        Repeater {
                            model: page.groups[page.currentCategory].fields
                            delegate: ColumnLayout {
                                id: row
                                required property var modelData
                                Layout.fillWidth: true; spacing: 7
                                visible: modelData.shown()
                                Text {
                                    Layout.fillWidth: true
                                    color: row.modelData.editable() ? "#e2e8f0" : "#64748b"
                                    font.pixelSize: 13
                                    text: page.labels[row.modelData.title] || row.modelData.title
                                    wrapMode: Text.WordWrap
                                }
                                Loader {
                                    Layout.fillWidth: true
                                    property var field: row.modelData
                                    sourceComponent: field.kind === "choice" ? choiceEditor : (field.kind === "toggle" ? toggleEditor : numberEditor)
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: typeof row.modelData.hint === "function" ? row.modelData.hint() : row.modelData.hint
                                    color: row.modelData.editable() ? "#8191a9" : "#94a3b8"
                                    font.pixelSize: 11; wrapMode: Text.WordWrap
                                }
                                Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: "#213047" }
                            }
                        }
                        Item { implicitHeight: 12 }
                    }
                }
            }
        }
    }

    Component {
        id: choiceEditor
        DesktopComboBox {
            property var spec: parent.field
            objectName: spec.key
            model: spec.options; currentIndex: spec.read(); enabled: spec.editable()
            onActivated: spec.write(currentIndex)
        }
    }
    Component {
        id: toggleEditor
        Item {
            property var spec: parent.field
            implicitHeight: 24
            enabled: spec.editable()
            DesktopSwitch {
                width: 46; height: 24
                objectName: parent.spec.key
                checked: parent.spec.read()
                onToggled: parent.spec.write(checked)
            }
        }
    }
    Component {
        id: numberEditor
        RowLayout {
            id: numberRow
            property var spec: parent.field
            readonly property int decimals: Math.max(0, Math.round(-Math.log10(spec.step)))
            readonly property real fieldValue: Number(numberRow.spec.read())
            onFieldValueChanged: {
                if (!parameterSlider.pressed && Math.abs(parameterSlider.value - fieldValue) > 1e-6)
                    parameterSlider.value = fieldValue;
            }
            enabled: spec.editable(); spacing: 12
            opacity: enabled ? 1.0 : 0.45
            Basic.Slider {
                id: parameterSlider
                Layout.fillWidth: true; activeFocusOnTab: true
                property bool uiConsumesHorizArrows: true
                objectName: numberRow.spec.key
                from: numberRow.spec.minimum; to: numberRow.spec.maximum; stepSize: numberRow.spec.step
                snapMode: Slider.SnapAlways
                value: numberRow.spec.read(); onMoved: numberRow.spec.write(value)
                background: Rectangle {
                    x: parameterSlider.leftPadding
                    y: parameterSlider.topPadding + (parameterSlider.availableHeight - height) / 2
                    width: parameterSlider.availableWidth; implicitHeight: 4; height: 4; radius: 2; color: "#30445f"
                    Rectangle { width: parameterSlider.visualPosition * parent.width; height: 4; radius: 2; color: numberRow.enabled ? "#00a7ff" : "#475569" }
                }
                handle: Rectangle {
                    x: parameterSlider.leftPadding + parameterSlider.visualPosition * (parameterSlider.availableWidth - width)
                    y: parameterSlider.topPadding + (parameterSlider.availableHeight - height) / 2
                    implicitWidth: 16; implicitHeight: 16; radius: 8; color: numberRow.enabled ? "#38bdf8" : "#64748b"
                    border.width: parameterSlider.activeFocus ? 2 : 0; border.color: "#e0f2fe"
                }
            }
            Basic.TextField {
                id: numericText
                Layout.preferredWidth: 100
                selectByMouse: true
                color: "#f1f5f9"; font.pixelSize: 13
                padding: 8; selectionColor: "#0078d4"
                background: Rectangle {
                    implicitHeight: 36; radius: 6; color: "#161e2c"
                    border.color: numericText.activeFocus ? "#38bdf8" : "#30445f"
                    border.width: numericText.activeFocus ? 2 : 1
                }
                text: Number(numberRow.spec.read()).toFixed(numberRow.decimals)
                validator: DoubleValidator { bottom: numberRow.spec.minimum; top: numberRow.spec.maximum; decimals: numberRow.decimals; locale: "C"; notation: DoubleValidator.StandardNotation }
                onEditingFinished: {
                    if (acceptableInput) numberRow.spec.write(Number(text));
                    text = Qt.binding(() => Number(numberRow.spec.read()).toFixed(numberRow.decimals));
                }
            }
        }
    }
}
