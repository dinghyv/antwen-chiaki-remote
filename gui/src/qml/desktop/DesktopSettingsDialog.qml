import QtQuick
import QtQuick.Layouts
import QtQuick.Controls

import org.streetpea.chiaking

Item {
    id: settingsRoot
    property int initialTabIndex: 0
    property int currentTab: 0
    property var loadedTabs: [0]
    property bool pendingContentFocus: false

    onCurrentTabChanged: {
        pendingContentFocus = false;
        if (loadedTabs.indexOf(currentTab) < 0)
            loadedTabs = loadedTabs.concat([currentTab]);
        Qt.callLater(() => { settingsScroll.contentItem.contentY = 0; });
    }

    // Follow form order: spatial distance can skip narrower controls in rows
    // that also contain an action button (for example the renderer backend).
    function contentControls(item, result) {
        if (!item || !item.visible || !item.enabled || item.opacity <= 0.01)
            return;
        if (item.activeFocusOnTab && item.width > 0 && item.height > 0) {
            result.push(item);
            return;
        }
        for (let child of item.children)
            contentControls(child, result);
    }

    function focusContentItem(item) {
        item.forceActiveFocus(Qt.TabFocusReason);
        const flick = settingsScroll.contentItem;
        const pt = item.mapToItem(flick.contentItem, 0, 0);
        const maxY = Math.max(0, flick.contentHeight - flick.height);
        if (pt.y < flick.contentY + 24)
            flick.contentY = Math.max(0, pt.y - 24);
        else if (pt.y + item.height > flick.contentY + flick.height - 24)
            flick.contentY = Math.min(maxY, pt.y + item.height - flick.height + 24);
    }

    function enterContent() {
        const controls = [];
        contentControls(settingsForm, controls);
        pendingContentFocus = controls.length === 0;
        if (controls.length)
            focusContentItem(controls[0]);
    }

    function moveContentFocus(step) {
        const controls = [];
        contentControls(settingsForm, controls);
        for (let i = 0; i < controls.length; ++i) {
            if (containsActiveFocus(controls[i])) {
                focusContentItem(controls[Math.max(0, Math.min(controls.length - 1, i + step))]);
                return;
            }
        }
        enterContent();
    }

    function containsActiveFocus(item) {
        if (item.activeFocus)
            return true;
        for (let child of item.children) {
            if (containsActiveFocus(child))
                return true;
        }
        return false;
    }

    function returnToCategory() {
        pendingContentFocus = false;
        const category = catRepeater.itemAt(currentTab);
        if (category)
            category.forceActiveFocus(Qt.TabFocusReason);
    }

    function pageLoaded() {
        if (pendingContentFocus)
            Qt.callLater(enterContent);
    }

    Component.onCompleted: {
        currentTab = initialTabIndex;
    }

    StackView.onActivated: {
        backBtn.forceActiveFocus(Qt.TabFocusReason);
    }

    Keys.onEscapePressed: root.closeDialog()

    readonly property var categoryModel: [
        { title: "常规与窗口", icon: "qrc:/desktop/icons/settings.svg" },
        { title: "画质与码率", icon: "qrc:/desktop/icons/sliders.svg" },
        { title: "解码与渲染", icon: "qrc:/desktop/icons/monitor.svg" },
        { title: "音频与麦克风", icon: "qrc:/desktop/icons/volume.svg" },
        { title: "手柄与键鼠", icon: "qrc:/desktop/icons/gamepad.svg" },
        { title: "公网穿透", icon: "qrc:/desktop/icons/globe.svg" },
        { title: "PSN 账号", icon: "qrc:/desktop/icons/user.svg" }
    ]

    function resIndex(val) {
        if (val === 1) return 0;
        if (val === 2) return 1;
        if (val === 3) return 2;
        return 3; // 1080p = 4
    }

    function indexToRes(idx) {
        return idx + 1;
    }

    // Reusable Settings Section Card & Form Row components inside this file
    component SectionCard: Rectangle {
        default property alias body: innerCol.data
        property string title: ""
        Layout.fillWidth: true
        implicitWidth: Math.max(460, outerCol.implicitWidth + 32)
        implicitHeight: outerCol.implicitHeight + 32
        radius: 12
        color: "#860b1834"
        border.color: "#294678"
        border.width: 1

        ColumnLayout {
            id: outerCol
            anchors.fill: parent
            anchors.margins: 16
            spacing: 12

            Text {
                visible: title !== ""
                text: title
                font.bold: true
                font.pixelSize: 13
                color: "#f3f4f6"
            }

            Rectangle {
                visible: title !== ""
                Layout.fillWidth: true
                implicitHeight: 1
                color: "#2d333f"
            }

            ColumnLayout {
                id: innerCol
                Layout.fillWidth: true
                spacing: 12
            }
        }
    }

    component SettingRow: RowLayout {
        default property alias control: rightBox.data
        property string label: ""
        property string hint: ""
        Layout.fillWidth: true
        spacing: 20

        ColumnLayout {
            Layout.fillWidth: true
            Layout.minimumWidth: 160
            spacing: 2

            Text {
                Layout.fillWidth: true
                text: label
                font.pixelSize: 13
                color: "#e2e8f0"
                wrapMode: Text.WordWrap
                renderType: Text.NativeRendering
            }

            Text {
                visible: hint !== ""
                Layout.fillWidth: true
                text: hint
                font.pixelSize: 11
                color: "#64748b"
                wrapMode: Text.WordWrap
                renderType: Text.NativeRendering
            }
        }

        RowLayout {
            id: rightBox
            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
            Layout.preferredWidth: 300
            Layout.minimumWidth: 280
            Layout.maximumWidth: 320
            spacing: 8
        }
    }

    Rectangle {
        anchors.fill: parent
        color: "#030712"
    }

    Image {
        anchors.fill: parent
        source: "qrc:/desktop/images/main-bg.png"
        sourceSize: Qt.size(1280, 720)
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        smooth: true
        opacity: 0.9
    }

    Rectangle {
        anchors.fill: parent
        color: "#55040a1c"
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // ============================================================
        // Left Category Sidebar (PS5 Frosted Nav)
        // ============================================================
        Rectangle {
            Layout.fillHeight: true
            Layout.preferredWidth: 214
            color: "#7207132c"
            clip: true

            Image {
                anchors.fill: parent
                source: "qrc:/desktop/images/sidebar-bg.png"
                sourceSize: Qt.size(480, 854)
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
                smooth: true
                opacity: 0.85
            }

            Rectangle {
                anchors.fill: parent
                color: "#58071128"
            }

            Rectangle {
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                width: 1
                color: "#2b4678"
            }

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 12
                spacing: 4

                DesktopButton {
                    id: backBtn
                    Layout.fillWidth: true
                    flat: true
                    hPadding: 10
                    implicitHeight: 34
                    iconSource: "qrc:/desktop/icons/arrow-left.svg"
                    text: "返回"
                    onClicked: root.closeDialog()
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 1
                    color: "#2b303a"
                    Layout.topMargin: 4
                    Layout.bottomMargin: 6
                }

                Repeater {
                    id: catRepeater
                    model: categoryModel

                    delegate: Rectangle {
                        id: catItem
                        objectName: "settingsCategory" + index
                        property bool uiConsumesVertArrows: true
                        property bool uiConsumesHorizArrows: true
                        Layout.fillWidth: true
                        implicitHeight: 40
                        radius: 10
                        activeFocusOnTab: true
                        scale: activeFocus ? 1.02 : (catHover.hovered ? 1.01 : 1.0)
                        Behavior on scale { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
                        color: settingsRoot.currentTab === index
                               ? "#9614366e"
                               : (catHover.hovered ? "#48142b52" : "transparent")
                        border.width: activeFocus ? 2 : (settingsRoot.currentTab === index ? 1 : 0)
                        border.color: activeFocus ? "#bae6fd" : (settingsRoot.currentTab === index ? "#4ca6ff" : "transparent")

                        Keys.onReturnPressed: (event) => {
                            settingsRoot.currentTab = index;
                            settingsRoot.enterContent();
                            event.accepted = true;
                        }
                        Keys.onSpacePressed: (event) => {
                            settingsRoot.currentTab = index;
                            settingsRoot.enterContent();
                            event.accepted = true;
                        }
                        Keys.onRightPressed: (event) => {
                            settingsRoot.currentTab = index;
                            settingsRoot.enterContent();
                            event.accepted = true;
                        }
                        Keys.onLeftPressed: (event) => { event.accepted = true; }
                        Keys.onUpPressed: (event) => {
                            if (index > 0) {
                                settingsRoot.currentTab = index - 1;
                                const prev = catRepeater.itemAt(index - 1);
                                if (prev)
                                    prev.forceActiveFocus(Qt.TabFocusReason);
                            } else {
                                backBtn.forceActiveFocus(Qt.TabFocusReason);
                            }
                            event.accepted = true;
                        }
                        Keys.onDownPressed: (event) => {
                            if (index + 1 < categoryModel.length) {
                                settingsRoot.currentTab = index + 1;
                                const next = catRepeater.itemAt(index + 1);
                                if (next)
                                    next.forceActiveFocus(Qt.TabFocusReason);
                            }
                            event.accepted = true;
                        }

                        HoverHandler { id: catHover }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: settingsRoot.currentTab = index
                        }

                        Rectangle {
                            visible: settingsRoot.currentTab === index
                            width: 3
                            height: 20
                            radius: 2
                            color: "#0078d4"
                            anchors.left: parent.left
                            anchors.leftMargin: 3
                            anchors.verticalCenter: parent.verticalCenter
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 14
                            anchors.rightMargin: 10
                            spacing: 10

                            Image {
                                source: modelData.icon
                                sourceSize: Qt.size(16, 16)
                                Layout.preferredWidth: 16
                                Layout.preferredHeight: 16
                                opacity: settingsRoot.currentTab === index ? 1.0 : 0.72
                            }

                            Text {
                                text: modelData.title
                                font.bold: settingsRoot.currentTab === index
                                font.pixelSize: 13
                                color: settingsRoot.currentTab === index ? "#f9fafb" : "#cbd5e1"
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                            }
                        }
                    }
                }

                Item { Layout.fillHeight: true }
            }
        }

        // ============================================================
        // Right Content Pane
        // ============================================================
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            color: "transparent"

            ScrollView {
                id: settingsScroll
                property bool uiConsumesVertArrows: true
                Keys.onUpPressed: (event) => {
                    settingsRoot.moveContentFocus(-1);
                    event.accepted = true;
                }
                Keys.onDownPressed: (event) => {
                    settingsRoot.moveContentFocus(1);
                    event.accepted = true;
                }
                Keys.onEscapePressed: (event) => {
                    settingsRoot.returnToCategory();
                    event.accepted = true;
                }
                anchors.fill: parent
                clip: true
                contentWidth: availableWidth
                contentHeight: settingsForm.implicitHeight
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                ScrollBar.vertical.policy: ScrollBar.AsNeeded

                ColumnLayout {
                    id: settingsForm
                    width: Math.max(460, Math.min(settingsScroll.availableWidth - 48, 820))
                    x: Math.max(24, Math.round((settingsScroll.availableWidth - width) / 2))
                    spacing: 16

                    Item { implicitHeight: 6 }

                    Text {
                        text: categoryModel[settingsRoot.currentTab].title
                        font.bold: true
                        font.pixelSize: 18
                        color: "#f9fafb"
                    }

                    // ------------------------------------------------------------
                    // Tab 0: General & Window
                    // ------------------------------------------------------------
                    ColumnLayout {
                        Layout.fillWidth: true
                        visible: settingsRoot.currentTab === 0
                        spacing: 16

                        SectionCard {
                            title: "窗口与行为"

                            SettingRow {
                                label: "串流断开时操作"
                                DesktopComboBox {
                                    Layout.fillWidth: true
                                    model: ["保持主机开机", "自动休眠主机", "每次断开时询问"]
                                    currentIndex: Chiaki.settings.disconnectAction
                                    onActivated: Chiaki.settings.disconnectAction = currentIndex
                                }
                            }

                            SettingRow {
                                label: "串流窗口显示模式"
                                DesktopComboBox {
                                    Layout.fillWidth: true
                                    model: ["按串流分辨率调整", "自定义固定尺寸", "可自由拖动缩放窗口", "全屏模式", "画面缩放填充 (Zoom)", "画面拉伸铺满 (Stretch)"]
                                    currentIndex: Chiaki.settings.windowType
                                    onActivated: Chiaki.settings.windowType = currentIndex
                                }
                            }

                            SettingRow {
                                visible: Chiaki.settings.windowType === 1
                                label: "自定义窗口宽度"
                                hint: "设为 0 表示默认 (1920)；范围 0 - 9999 px"
                                DesktopSpinBox {
                                    Layout.fillWidth: true
                                    from: 0
                                    to: 9999
                                    stepSize: 10
                                    suffix: "px"
                                    zeroText: "1920 (默认)"
                                    value: Chiaki.settings.customResolutionWidth
                                    onValueModified: (v) => Chiaki.settings.customResolutionWidth = v
                                }
                            }

                            SettingRow {
                                visible: Chiaki.settings.windowType === 1
                                label: "自定义窗口高度"
                                hint: "设为 0 表示默认 (1080)；范围 0 - 9999 px"
                                DesktopSpinBox {
                                    Layout.fillWidth: true
                                    from: 0
                                    to: 9999
                                    stepSize: 10
                                    suffix: "px"
                                    zeroText: "1080 (默认)"
                                    value: Chiaki.settings.customResolutionHeight
                                    onValueModified: (v) => Chiaki.settings.customResolutionHeight = v
                                }
                            }

                            SettingRow {
                                label: "双击画面切换全屏"
                                Item { Layout.fillWidth: true }
                                DesktopSwitch {
                                    checked: Chiaki.settings.fullscreenDoubleClick
                                    onToggled: Chiaki.settings.fullscreenDoubleClick = checked
                                }
                            }

                            SettingRow {
                                label: "串流时隐藏鼠标指针"
                                Item { Layout.fillWidth: true }
                                DesktopSwitch {
                                    checked: Chiaki.settings.hideCursor
                                    onToggled: Chiaki.settings.hideCursor = checked
                                }
                            }

                            SettingRow {
                                label: "串流内显示网络与帧率状态栏"
                                Item { Layout.fillWidth: true }
                                DesktopSwitch {
                                    checked: Chiaki.settings.showStreamStats
                                    onToggled: Chiaki.settings.showStreamStats = checked
                                }
                            }

                            SettingRow {
                                label: "主播隐私模式"
                                hint: "隐藏账号 ID 与主机敏感信息"
                                Item { Layout.fillWidth: true }
                                DesktopSwitch {
                                    checked: Chiaki.settings.streamerMode
                                    onToggled: Chiaki.settings.streamerMode = checked
                                }
                            }
                        }

                        SectionCard {
                            title: "日志与排查"

                            SettingRow {
                                label: "开启详细调试日志 (Verbose)"
                                Item { Layout.fillWidth: true }
                                DesktopSwitch {
                                    checked: Chiaki.settings.logVerbose
                                    onToggled: Chiaki.settings.logVerbose = checked
                                }
                            }

                            SettingRow {
                                label: "日志脱敏处理"
                                Item { Layout.fillWidth: true }
                                DesktopSwitch {
                                    checked: Chiaki.settings.logSanitize
                                    onToggled: Chiaki.settings.logSanitize = checked
                                }
                            }

                            SettingRow {
                                label: "日志存储路径"
                                Text {
                                    Layout.fillWidth: true
                                    text: Chiaki.settings.logDirectory
                                    font.pixelSize: 12
                                    color: "#94a3b8"
                                    wrapMode: Text.WrapAnywhere
                                }
                            }
                        }
                    }

                    // ------------------------------------------------------------
                    // Tab 1: Stream Quality (PS5 & PS4) [Lazy Loaded]
                    // ------------------------------------------------------------
                    Loader {
                        Layout.fillWidth: true
                        active: settingsRoot.loadedTabs.indexOf(1) >= 0
                        asynchronous: true
                        onLoaded: settingsRoot.pageLoaded()
                        visible: settingsRoot.currentTab === 1
                        sourceComponent: Component {
                            ColumnLayout {
                                width: parent ? parent.width : 760
                                spacing: 16

                        SectionCard {
                            title: "PS5 局域网串流参数"

                            SettingRow {
                                label: "分辨率"
                                DesktopComboBox {
                                    Layout.fillWidth: true
                                    model: ["360p", "540p", "720p", "1080p"]
                                    currentIndex: resIndex(Chiaki.settings.resolutionLocalPS5)
                                    onActivated: Chiaki.settings.resolutionLocalPS5 = indexToRes(currentIndex)
                                }
                            }

                            SettingRow {
                                label: "帧率"
                                DesktopComboBox {
                                    Layout.fillWidth: true
                                    model: ["30 FPS", "60 FPS"]
                                    currentIndex: Chiaki.settings.fpsLocalPS5 === 30 ? 0 : 1
                                    onActivated: Chiaki.settings.fpsLocalPS5 = (currentIndex === 0 ? 30 : 60)
                                }
                            }

                            SettingRow {
                                label: "视频编码 (PS5)"
                                DesktopComboBox {
                                    Layout.fillWidth: true
                                    model: ["H.264 (兼容性最佳)", "H.265 (HEVC 推荐)", "H.265 HDR"]
                                    currentIndex: Chiaki.settings.codecLocalPS5
                                    onActivated: Chiaki.settings.codecLocalPS5 = currentIndex
                                }
                            }

                            SettingRow {
                                label: "目标码率"
                                hint: "设为 0 表示自动；局域网推荐 15000 - 40000 kbps"
                                DesktopSpinBox {
                                    Layout.fillWidth: true
                                    from: 0
                                    to: 100000
                                    stepSize: 2500
                                    suffix: "kbps"
                                    zeroText: "自动"
                                    value: Chiaki.settings.bitrateLocalPS5
                                    onValueModified: (v) => Chiaki.settings.bitrateLocalPS5 = v
                                }
                            }
                        }

                        SectionCard {
                            title: "PS5 公网 / 云主机远程串流参数"

                            SettingRow {
                                label: "分辨率"
                                DesktopComboBox {
                                    Layout.fillWidth: true
                                    model: ["360p", "540p", "720p", "1080p"]
                                    currentIndex: resIndex(Chiaki.settings.resolutionRemotePS5)
                                    onActivated: Chiaki.settings.resolutionRemotePS5 = indexToRes(currentIndex)
                                }
                            }

                            SettingRow {
                                label: "帧率"
                                DesktopComboBox {
                                    Layout.fillWidth: true
                                    model: ["30 FPS", "60 FPS"]
                                    currentIndex: Chiaki.settings.fpsRemotePS5 === 30 ? 0 : 1
                                    onActivated: Chiaki.settings.fpsRemotePS5 = (currentIndex === 0 ? 30 : 60)
                                }
                            }

                            SettingRow {
                                label: "视频编码 (PS5)"
                                DesktopComboBox {
                                    Layout.fillWidth: true
                                    model: ["H.264 (兼容性最佳)", "H.265 (HEVC 推荐)", "H.265 HDR"]
                                    currentIndex: Chiaki.settings.codecRemotePS5
                                    onActivated: Chiaki.settings.codecRemotePS5 = currentIndex
                                }
                            }

                            SettingRow {
                                label: "远程目标码率"
                                hint: "设为 0 表示自动；公网串流推荐 12000 - 30000 kbps"
                                DesktopSpinBox {
                                    Layout.fillWidth: true
                                    from: 0
                                    to: 100000
                                    stepSize: 2000
                                    suffix: "kbps"
                                    zeroText: "自动"
                                    value: Chiaki.settings.bitrateRemotePS5
                                    onValueModified: (v) => Chiaki.settings.bitrateRemotePS5 = v
                                }
                            }
                        }

                        SectionCard {
                            title: "PS4 串流参数（本地 / 远程）"

                            SettingRow {
                                label: "PS4 本地分辨率 / 帧率"
                                DesktopComboBox {
                                    Layout.fillWidth: true
                                    model: ["360p", "540p", "720p", "1080p"]
                                    currentIndex: resIndex(Chiaki.settings.resolutionLocalPS4)
                                    onActivated: Chiaki.settings.resolutionLocalPS4 = indexToRes(currentIndex)
                                }
                                DesktopComboBox {
                                    Layout.preferredWidth: 110
                                    implicitWidth: 110
                                    model: ["30 FPS", "60 FPS"]
                                    currentIndex: Chiaki.settings.fpsLocalPS4 === 30 ? 0 : 1
                                    onActivated: Chiaki.settings.fpsLocalPS4 = (currentIndex === 0 ? 30 : 60)
                                }
                            }

                            SettingRow {
                                label: "PS4 远程分辨率 / 帧率"
                                DesktopComboBox {
                                    Layout.fillWidth: true
                                    model: ["360p", "540p", "720p", "1080p"]
                                    currentIndex: resIndex(Chiaki.settings.resolutionRemotePS4)
                                    onActivated: Chiaki.settings.resolutionRemotePS4 = indexToRes(currentIndex)
                                }
                                DesktopComboBox {
                                    Layout.preferredWidth: 110
                                    implicitWidth: 110
                                    model: ["30 FPS", "60 FPS"]
                                    currentIndex: Chiaki.settings.fpsRemotePS4 === 30 ? 0 : 1
                                    onActivated: Chiaki.settings.fpsRemotePS4 = (currentIndex === 0 ? 30 : 60)
                                }
                            }
                        }
                    }
                        }
                    }

                    // ------------------------------------------------------------
                    // Tab 2: Hardware Decode & Renderer [Lazy Loaded]
                    // ------------------------------------------------------------
                    Loader {
                        Layout.fillWidth: true
                        active: settingsRoot.loadedTabs.indexOf(2) >= 0
                        asynchronous: true
                        onLoaded: settingsRoot.pageLoaded()
                        visible: settingsRoot.currentTab === 2
                        sourceComponent: Component {
                            ColumnLayout {
                                width: parent ? parent.width : 760
                                spacing: 16

                        SectionCard {
                            title: "硬件解码器与渲染管线"

                            SettingRow {
                                label: "硬件解码器 (FFmpeg)"
                                DesktopComboBox {
                                    Layout.fillWidth: true
                                    model: Chiaki.settings.availableDecoders
                                    currentIndex: Math.max(0, Chiaki.settings.availableDecoders.indexOf(Chiaki.settings.decoder))
                                    onActivated: Chiaki.settings.decoder = currentText
                                }
                            }

                            SettingRow {
                                label: "渲染后端"
                                hint: "切换后端后需重启应用生效"
                                DesktopComboBox {
                                    Layout.fillWidth: true
                                    model: ["Vulkan (推荐 · 支持零拷贝)", "OpenGL"]
                                    currentIndex: Chiaki.settings.rendererBackend
                                    onActivated: Chiaki.settings.rendererBackend = currentIndex
                                }
                                DesktopButton {
                                    text: "重启"
                                    hPadding: 12
                                    onClicked: {
                                        if (Chiaki.settings.restartApplication())
                                            Qt.quit();
                                    }
                                }
                            }

                            SettingRow {
                                label: "libplacebo 画质预设"
                                DesktopComboBox {
                                    Layout.fillWidth: true
                                    model: ["性能优先 (Fast)", "默认均衡 (Default)", "高质量 (High Quality)", "高质量空间锐化", "极致高质量空间增强", "自定义"]
                                    currentIndex: Chiaki.settings.videoPreset
                                    onActivated: Chiaki.settings.videoPreset = currentIndex
                                }
                            }

                            SettingRow {
                                label: "零拷贝解码输出 (Zero-Copy)"
                                Item { Layout.fillWidth: true }
                                DesktopSwitch {
                                    checked: Chiaki.settings.useZeroCopy
                                    onToggled: Chiaki.settings.useZeroCopy = checked
                                }
                            }

                            SettingRow {
                                label: "一键高刷插帧 / 帧平滑"
                                hint: {
                                    if (Chiaki.window.directFrameMappingActive !== Chiaki.settings.directFrameMapping)
                                        return "设置已修改，需点击右侧「重启」后生效";
                                    if (!Chiaki.settings.directFrameMapping && Chiaki.settings.placeboFrameMixer !== 0) {
                                        return Chiaki.settings.placeboFrameMixer === 5
                                            ? "已开启 C2 运动补偿真帧生成 · 支持 30fps 去重与高刷补帧（切换开关需重启生效）"
                                            : "已开启 · 高刷屏幕上自动混合相邻帧平滑画面（切换开关需重启应用生效）";
                                    }
                                    return "已关闭 · 当前为最低延迟原帧直出模式（切换开关需重启应用生效）";
                                }
                                Item { Layout.fillWidth: true }
                                DesktopSwitch {
                                    checked: !Chiaki.settings.directFrameMapping && Chiaki.settings.placeboFrameMixer !== 0
                                    onToggled: {
                                        if (checked) {
                                            Chiaki.settings.directFrameMapping = false;
                                            if (Chiaki.settings.placeboFrameMixer === 0)
                                                Chiaki.settings.placeboFrameMixer = 5; // MotionComp (C2)
                                        } else {
                                            Chiaki.settings.directFrameMapping = true;
                                            Chiaki.settings.placeboFrameMixer = 0; // None
                                        }
                                        if (Chiaki.window.directFrameMappingActive !== Chiaki.settings.directFrameMapping) {
                                            root.showConfirmDialog(
                                                "需要重启应用",
                                                "切换高刷插帧开关需要重启应用才能生效，是否立即重启？",
                                                () => {
                                                    if (Chiaki.settings.restartApplication())
                                                        Qt.quit();
                                                }
                                            );
                                        }
                                    }
                                }
                                DesktopButton {
                                    text: "重启"
                                    hPadding: 12
                                    onClicked: {
                                        if (Chiaki.settings.restartApplication())
                                            Qt.quit();
                                    }
                                }
                            }

                            SettingRow {
                                label: "插帧平滑算法"
                                hint: (!Chiaki.settings.directFrameMapping && Chiaki.settings.placeboFrameMixer !== 0)
                                    ? "串流中按 Ctrl+O 可实时切换对比（推荐 C2 运动补偿，支持 30fps 游戏）"
                                    : "开启上方「一键高刷插帧 / 帧平滑」后可选择算法"
                                DesktopComboBox {
                                    Layout.fillWidth: true
                                    model: ["Oversample (锐利低模糊)", "Hermite (混合 · 平衡)", "Linear (柔和)", "Cubic (高平滑)", "运动补偿插帧 (C2 · 真帧生成)"]
                                    enabled: !Chiaki.settings.directFrameMapping && Chiaki.settings.placeboFrameMixer !== 0
                                    currentIndex: (Chiaki.settings.placeboFrameMixer === 0 || Chiaki.settings.directFrameMapping)
                                        ? 4
                                        : Math.max(0, Math.min(4, Chiaki.settings.placeboFrameMixer - 1))
                                    onActivated: Chiaki.settings.placeboFrameMixer = currentIndex + 1
                                }
                            }

                            SettingRow {
                                label: "垂直同步 (VSync)"
                                Item { Layout.fillWidth: true }
                                DesktopSwitch {
                                    checked: Chiaki.settings.vSyncEnabled
                                    onToggled: Chiaki.settings.vSyncEnabled = checked
                                }
                            }

                            SettingRow {
                                label: "纠错失败自动请求 I 帧"
                                hint: "丢包时快速请求关键帧，减轻连续花屏"
                                Item { Layout.fillWidth: true }
                                DesktopSwitch {
                                    checked: Chiaki.settings.iDROnFECFailureEnabled
                                    onToggled: Chiaki.settings.iDROnFECFailureEnabled = checked
                                }
                            }
                        }

                        RowLayout {
                            spacing: 12
                            DesktopButton {
                                text: "高级显示与色调映射设置"
                                onClicked: root.showDisplaySettingsDialog()
                            }
                            DesktopButton {
                                text: "libplacebo 着色器详细参数"
                                onClicked: root.showPlaceboSettingsDialog()
                            }
                        }
                    }
                        }
                    }

                    // ------------------------------------------------------------
                    // Tab 3: Audio & Mic [Lazy Loaded]
                    // ------------------------------------------------------------
                    Loader {
                        Layout.fillWidth: true
                        active: settingsRoot.loadedTabs.indexOf(3) >= 0
                        asynchronous: true
                        onLoaded: settingsRoot.pageLoaded()
                        visible: settingsRoot.currentTab === 3
                        sourceComponent: Component {
                            ColumnLayout {
                                width: parent ? parent.width : 760
                                spacing: 16

                        SectionCard {
                            title: "音频与麦克风设备"

                            SettingRow {
                                label: "串流主音量 (" + Chiaki.settings.audioVolume + "%)"
                                Slider {
                                    property bool uiConsumesHorizArrows: true
                                    Layout.fillWidth: true
                                    from: 0
                                    to: 100
                                    stepSize: 1
                                    value: Chiaki.settings.audioVolume
                                    onMoved: Chiaki.settings.audioVolume = value
                                }
                            }

                            SettingRow {
                                label: "音频缓冲区大小"
                                hint: "设为 0 表示自动缓冲"
                                DesktopSpinBox {
                                    Layout.fillWidth: true
                                    from: 0
                                    to: 20480
                                    stepSize: 480
                                    suffix: "帧"
                                    zeroText: "自动"
                                    value: Chiaki.settings.audioBufferSize
                                    onValueModified: (v) => Chiaki.settings.audioBufferSize = v
                                }
                            }

                            SettingRow {
                                label: "音频输出设备"
                                DesktopComboBox {
                                    Layout.fillWidth: true
                                    model: Chiaki.settings.availableAudioOutDevices
                                    currentIndex: Math.max(0, Chiaki.settings.availableAudioOutDevices.indexOf(Chiaki.settings.audioOutDevice))
                                    onActivated: Chiaki.settings.audioOutDevice = currentText
                                }
                            }

                            SettingRow {
                                label: "麦克风输入设备"
                                DesktopComboBox {
                                    Layout.fillWidth: true
                                    model: Chiaki.settings.availableAudioInDevices
                                    currentIndex: Math.max(0, Chiaki.settings.availableAudioInDevices.indexOf(Chiaki.settings.audioInDevice))
                                    onActivated: Chiaki.settings.audioInDevice = currentText
                                }
                            }

                            SettingRow {
                                label: "开播时默认取消麦克风静音"
                                Item { Layout.fillWidth: true }
                                DesktopSwitch {
                                    checked: Chiaki.settings.startMicUnmuted
                                    onToggled: Chiaki.settings.startMicUnmuted = checked
                                }
                            }
                        }
                    }
                        }
                    }

                    // ------------------------------------------------------------
                    // Tab 4: Controller & Keyboard/Mouse [Lazy Loaded]
                    // ------------------------------------------------------------
                    Loader {
                        Layout.fillWidth: true
                        active: settingsRoot.loadedTabs.indexOf(4) >= 0
                        asynchronous: true
                        onLoaded: settingsRoot.pageLoaded()
                        visible: settingsRoot.currentTab === 4
                        sourceComponent: Component {
                            ColumnLayout {
                                width: parent ? parent.width : 760
                                spacing: 16

                        SectionCard {
                            title: "输入、手柄与键鼠控制"

                            SettingRow {
                                label: "启用键盘映射到 DualSense 按键"
                                Item { Layout.fillWidth: true }
                                DesktopSwitch {
                                    checked: Chiaki.settings.keyboardEnabled
                                    onToggled: Chiaki.settings.keyboardEnabled = checked
                                }
                            }

                            SettingRow {
                                label: "启用鼠标模拟触摸板点击与滑动"
                                Item { Layout.fillWidth: true }
                                DesktopSwitch {
                                    checked: Chiaki.settings.mouseTouchEnabled
                                    onToggled: Chiaki.settings.mouseTouchEnabled = checked
                                }
                            }

                            SettingRow {
                                label: "窗口失焦时仍允许手柄后台控制"
                                Item { Layout.fillWidth: true }
                                DesktopSwitch {
                                    checked: Chiaki.settings.allowJoystickBackgroundEvents
                                    onToggled: Chiaki.settings.allowJoystickBackgroundEvents = checked
                                }
                            }

                            SettingRow {
                                label: "手柄震动 / 触觉反馈强度"
                                DesktopComboBox {
                                    Layout.fillWidth: true
                                    model: ["关闭", "极弱", "较弱", "标准", "较强", "极强"]
                                    currentIndex: Chiaki.settings.rumbleHapticsIntensity
                                    onActivated: Chiaki.settings.rumbleHapticsIntensity = currentIndex
                                }
                            }

                            SettingRow {
                                label: "按物理布局而非字母识别按键"
                                Item { Layout.fillWidth: true }
                                DesktopSwitch {
                                    checked: Chiaki.settings.buttonsByPosition
                                    onToggled: Chiaki.settings.buttonsByPosition = checked
                                }
                            }
                        }

                        DesktopButton {
                            text: "配置手柄与键盘按键映射"
                            highlighted: true
                            onClicked: root.showControllerMappingDialog()
                        }
                    }
                        }
                    }

                    // ------------------------------------------------------------
                    // Tab 5: Holepunch & Network [Lazy Loaded]
                    // ------------------------------------------------------------
                    Loader {
                        Layout.fillWidth: true
                        active: settingsRoot.loadedTabs.indexOf(5) >= 0
                        asynchronous: true
                        onLoaded: settingsRoot.pageLoaded()
                        visible: settingsRoot.currentTab === 5
                        sourceComponent: Component {
                            ColumnLayout {
                                width: parent ? parent.width : 760
                                spacing: 16

                        SectionCard {
                            title: "PSN 公网打洞穿透与网络阈值"

                            SettingRow {
                                label: "启用对称 NAT 端口猜测穿透"
                                Item { Layout.fillWidth: true }
                                DesktopSwitch {
                                    checked: Chiaki.settings.portGuessingEnabled
                                    onToggled: Chiaki.settings.portGuessingEnabled = checked
                                }
                            }

                            SettingRow {
                                label: "猜测探测端口步数"
                                DesktopSpinBox {
                                    Layout.fillWidth: true
                                    from: 1
                                    to: 1000
                                    value: Chiaki.settings.portGuessCount
                                    onValueModified: (v) => Chiaki.settings.portGuessCount = v
                                }
                            }

                            SettingRow {
                                label: "猜测并发 Socket 数"
                                DesktopSpinBox {
                                    Layout.fillWidth: true
                                    from: 1
                                    to: 1000
                                    value: Chiaki.settings.portGuessSocketCount
                                    onValueModified: (v) => Chiaki.settings.portGuessSocketCount = v
                                }
                            }

                            SettingRow {
                                label: "断续丢包告警阈值"
                                DesktopSpinBox {
                                    Layout.fillWidth: true
                                    from: 1
                                    to: 100
                                    suffix: "%"
                                    value: Chiaki.settings.wifiDroppedNotif
                                    onValueModified: (v) => Chiaki.settings.wifiDroppedNotif = v
                                }
                            }
                        }
                    }
                        }
                    }

                    // ------------------------------------------------------------
                    // Tab 6: PSN Multi-Account Overview [Lazy Loaded]
                    // ------------------------------------------------------------
                    Loader {
                        Layout.fillWidth: true
                        active: settingsRoot.loadedTabs.indexOf(6) >= 0
                        asynchronous: true
                        onLoaded: settingsRoot.pageLoaded()
                        visible: settingsRoot.currentTab === 6
                        sourceComponent: Component {
                            ColumnLayout {
                                width: parent ? parent.width : 760
                                spacing: 14

                        RowLayout {
                            Layout.fillWidth: true

                            Text {
                                Layout.fillWidth: true
                                text: "已登录并保存的所有 PSN 账号可在此随时切换或清除，不影响主程序视频与手柄配置。"
                                wrapMode: Text.WordWrap
                                font.pixelSize: 13
                                color: "#94a3b8"
                            }

                            DesktopButton {
                                text: "+ 添加新 PSN 账号"
                                highlighted: true
                                onClicked: Chiaki.openWebView2Login(true, true)
                            }
                        }

                        Repeater {
                            model: Chiaki.psnAccounts

                            delegate: Rectangle {
                                Layout.fillWidth: true
                                implicitHeight: 68
                                radius: 10
                                color: modelData.is_active ? "#182f4c" : "#141b27"
                                border.color: modelData.is_active ? "#00a7ff" : "#222f43"

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.margins: 12
                                    spacing: 12

                                    Rectangle {
                                        implicitWidth: 38
                                        implicitHeight: 38
                                        radius: 8
                                        color: modelData.is_active ? "#0078d4" : "#252c3a"

                                        DesktopRemoteImage {
                                            id: settingsAcctAvatar
                                            anchors.fill: parent
                                            anchors.margins: 1
                                            decodeWidth: 80
                                            decodeHeight: 80
                                            imageUrl: modelData.avatar_url || ""
                                            fillMode: Image.PreserveAspectCrop
                                        }

                                        Text {
                                            anchors.centerIn: parent
                                            visible: settingsAcctAvatar.status !== Image.Ready && !settingsAcctAvatar.loadingActive
                                            text: (modelData.online_id && modelData.online_id.length > 0)
                                                  ? modelData.online_id.charAt(0).toUpperCase()
                                                  : "P"
                                            font.bold: true
                                            font.pixelSize: 14
                                            color: "#ffffff"
                                        }
                                    }

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 2

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 6

                                            Text {
                                                text: (modelData.online_id || modelData.account_id)
                                                      + (modelData.region !== "" ? "  [" + modelData.region + "]" : "")
                                                font.bold: true
                                                font.pixelSize: 14
                                                color: "#f8fafc"
                                                elide: Text.ElideRight
                                            }

                                            Image {
                                                visible: Boolean(modelData.is_plus)
                                                source: "qrc:/desktop/icons/playstation-plus.svg"
                                                sourceSize: Qt.size(16, 16)
                                                Layout.preferredWidth: 16
                                                Layout.preferredHeight: 16
                                            }

                                            Text {
                                                visible: (modelData.online_status || "") !== ""
                                                text: modelData.online_status === "online" ? "· 在线" : "· 离线"
                                                font.pixelSize: 11
                                                color: modelData.online_status === "online" ? "#34d399" : "#9ca3af"
                                            }

                                            Item { Layout.fillWidth: true }
                                        }

                                        Text {
                                            text: "账号 ID：" + modelData.account_id
                                                  + (modelData.expiry !== "" ? "   ·   凭证有效期至：" + modelData.expiry : "")
                                            font.pixelSize: 11
                                            color: "#94a3b8"
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                        }
                                    }

                                    DesktopButton {
                                        visible: !modelData.is_active
                                        text: "设为当前"
                                        onClicked: Chiaki.switchPsnAccount(modelData.account_id)
                                    }

                                    Text {
                                        visible: modelData.is_active
                                        text: "● 当前使用"
                                        font.bold: true
                                        font.pixelSize: 12
                                        color: "#34d399"
                                    }

                                    DesktopButton {
                                        text: "删除"
                                        onClicked: Chiaki.removePsnAccount(modelData.account_id)
                                    }
                                }
                            }
                        }
                    }
                        }
                    }

                    Item { implicitHeight: 30 }
                }
            }
        }
    }
}
