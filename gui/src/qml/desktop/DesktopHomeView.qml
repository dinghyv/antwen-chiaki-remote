import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import QtQuick.Window

import org.streetpea.chiaking

Item {
    id: homeView

    property bool psnLoginPending: false
    property string psnStatusText: ""
    property bool psnStatusError: false
    property bool showHiddenSection: false
    property int menuHostIndex: -1
    property var menuHostData: null
    property real menuX: 0
    property real menuY: 0
    property Item savedFocusItem: null

    function openHostMenu(hostIdx, hostData, btnItem) {
        if (menuHostIndex === hostIdx) {
            closeHostMenu();
            return;
        }
        const pt = btnItem.mapToItem(homeView, btnItem.width, btnItem.height + 4);
        menuHostIndex = hostIdx;
        menuHostData = hostData;
        menuX = Math.max(12, Math.min(pt.x - hostPopupMenu.width, homeView.width - hostPopupMenu.width - 12));
        menuY = Math.max(12, Math.min(pt.y, homeView.height - hostPopupMenu.height - 12));
        Qt.callLater(() => {
            const firstItem = hostPopupMenu.nextItemInFocusChain(true);
            if (firstItem && firstItem.parent === menuCol)
                firstItem.forceActiveFocus(Qt.TabFocusReason);
        });
    }

    function closeHostMenu() {
        menuHostIndex = -1;
        menuHostData = null;
    }

    Keys.onEscapePressed: (event) => {
        if (menuHostIndex >= 0) {
            closeHostMenu();
            event.accepted = true;
        }
    }

    StackView.onDeactivating: {
        closeHostMenu();
        if (Window.window && Window.window.activeFocusItem)
            savedFocusItem = Window.window.activeFocusItem;
    }

    StackView.onActivated: {
        if (savedFocusItem && savedFocusItem.visible && savedFocusItem.enabled) {
            savedFocusItem.forceActiveFocus(Qt.TabFocusReason);
        } else {
            let first = homeView.nextItemInFocusChain(true);
            if (first)
                first.forceActiveFocus(Qt.TabFocusReason);
        }
    }

    onVisibleChanged: {
        if (!visible)
            closeHostMenu();
    }

    Component.onCompleted: {
        if (Chiaki.psnAccounts.length > 0 && !Chiaki.updatingPsnHosts)
            Chiaki.refreshPsnHosts();
    }

    Connections {
        target: Chiaki

        function onWebView2LoginUrlCaptured(url, tokenMode) {
            homeView.psnStatusText = "正在验证 PSN 授权并同步账号信息...";
            homeView.psnStatusError = false;
        }

        function onWebView2LoginCancelled(tokenMode) {
            homeView.psnLoginPending = false;
            homeView.psnStatusText = "";
        }

        function onWebView2LoginFailed(err, tokenMode) {
            homeView.psnLoginPending = false;
            homeView.psnStatusText = "登录失败：" + err;
            homeView.psnStatusError = true;
        }

        function onPsnLoginAccountIdDone(accountId) {
            homeView.psnLoginPending = false;
            homeView.psnStatusText = "";
        }

        function onPsnLoginAccountIdError(err) {
            homeView.psnLoginPending = false;
            homeView.psnStatusText = "PSN 校验失败：" + err;
            homeView.psnStatusError = true;
        }
    }

    function startPsnSignIn() {
        if (Qt.platform.os === "windows") {
            psnStatusError = false;
            psnStatusText = "请在弹出的 PlayStation 窗口中完成登录...";
            psnLoginPending = Chiaki.openWebView2Login(true, true);
            if (!psnLoginPending) {
                psnStatusError = true;
                psnStatusText = "无法启动 WebView2 登录窗口。";
            }
        } else {
            root.showPSNTokenDialog(Chiaki.psnQrLoginUrl(), false);
        }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // ============================================================
        // Left Sidebar: Restrained PSN Account Switcher
        // ============================================================
        Rectangle {
            Layout.fillHeight: true
            Layout.preferredWidth: 232
            color: "#1c1f26"

            Rectangle {
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                width: 1
                color: "#2b303a"
            }

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 12
                spacing: 10

                // Header
                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 4
                    spacing: 6

                    Text {
                        text: "PSN 账号"
                        font.bold: true
                        font.pixelSize: 13
                        color: "#9ca3af"
                        Layout.fillWidth: true
                    }

                    DesktopButton {
                        flat: true
                        hPadding: 6
                        vPadding: 6
                        implicitWidth: 28
                        implicitHeight: 28
                        iconSource: "qrc:/desktop/icons/plus.svg"
                        iconSize: 15
                        enabled: !homeView.psnLoginPending
                        ToolTip.visible: hovered
                        ToolTip.text: "添加 PSN 账号"
                        onClicked: homeView.startPsnSignIn()
                    }
                }

                // Account List
                ScrollView {
                    id: acctScroll
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    contentWidth: availableWidth
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                    ColumnLayout {
                        width: acctScroll.availableWidth
                        spacing: 4

                        Rectangle {
                            Layout.fillWidth: true
                            visible: Chiaki.psnAccounts.length === 0
                            implicitHeight: emptyCol.implicitHeight + 20
                            radius: 6
                            color: "#22262e"
                            border.color: "#2e3440"
                            border.width: 1

                            ColumnLayout {
                                id: emptyCol
                                anchors.fill: parent
                                anchors.margins: 10
                                spacing: 8

                                Text {
                                    Layout.fillWidth: true
                                    text: "未登录 PSN 账号"
                                    font.pixelSize: 12
                                    color: "#9ca3af"
                                    horizontalAlignment: Text.AlignHCenter
                                }

                                DesktopButton {
                                    Layout.fillWidth: true
                                    highlighted: true
                                    text: "登录 PSN"
                                    iconSource: "qrc:/desktop/icons/plus.svg"
                                    onClicked: homeView.startPsnSignIn()
                                }
                            }
                        }

                        Repeater {
                            model: Chiaki.psnAccounts

                            delegate: Rectangle {
                                id: acctDelegate
                                Layout.fillWidth: true
                                implicitHeight: 50
                                radius: 6
                                activeFocusOnTab: true
                                color: modelData.is_active
                                       ? "#262b35"
                                       : (acctHover.hovered ? "#22262f" : "transparent")
                                border.width: activeFocus ? 2 : 0
                                border.color: "#38bdf8"

                                Keys.onReturnPressed: (event) => {
                                    if (!modelData.is_active)
                                        Chiaki.switchPsnAccount(modelData.account_id);
                                    else
                                        Chiaki.refreshPsnHosts();
                                    event.accepted = true;
                                }
                                Keys.onSpacePressed: (event) => {
                                    if (!modelData.is_active)
                                        Chiaki.switchPsnAccount(modelData.account_id);
                                    else
                                        Chiaki.refreshPsnHosts();
                                    event.accepted = true;
                                }

                                HoverHandler { id: acctHover }

                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        if (!modelData.is_active)
                                            Chiaki.switchPsnAccount(modelData.account_id);
                                        else
                                            Chiaki.refreshPsnHosts();
                                    }
                                }

                                // Thin left accent indicator
                                Rectangle {
                                    visible: modelData.is_active
                                    width: 3
                                    height: 24
                                    radius: 2
                                    color: "#0078d4"
                                    anchors.left: parent.left
                                    anchors.leftMargin: 3
                                    anchors.verticalCenter: parent.verticalCenter
                                }

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 12
                                    anchors.rightMargin: 6
                                    spacing: 8

                                    Rectangle {
                                        implicitWidth: 28
                                        implicitHeight: 28
                                        radius: 14
                                        color: modelData.is_active ? "#0078d4" : "#2f3542"

                                        Text {
                                            anchors.centerIn: parent
                                            text: (modelData.online_id && modelData.online_id.length > 0)
                                                  ? modelData.online_id.charAt(0).toUpperCase()
                                                  : "P"
                                            font.bold: true
                                            font.pixelSize: 12
                                            color: "#ffffff"
                                        }
                                    }

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 1

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 4

                                            Text {
                                                text: modelData.online_id || ("账号 " + modelData.account_id)
                                                font.bold: modelData.is_active
                                                font.pixelSize: 13
                                                color: modelData.is_active ? "#f9fafb" : "#d1d5db"
                                                elide: Text.ElideRight
                                                Layout.fillWidth: true
                                            }

                                            Text {
                                                visible: modelData.region !== ""
                                                text: modelData.region
                                                font.pixelSize: 10
                                                color: "#9ca3af"
                                            }
                                        }

                                        Text {
                                            text: modelData.is_active
                                                  ? (modelData.is_expired ? "凭证待刷新" : "当前账号")
                                                  : "点击切换"
                                            font.pixelSize: 11
                                            color: modelData.is_active
                                                   ? (modelData.is_expired ? "#f59e0b" : "#34d399")
                                                   : "#6b7280"
                                            Layout.fillWidth: true
                                            elide: Text.ElideRight
                                        }
                                    }

                                    DesktopButton {
                                        visible: acctHover.hovered || modelData.is_active
                                        flat: true
                                        hPadding: 4
                                        vPadding: 4
                                        implicitWidth: 24
                                        implicitHeight: 24
                                        iconSource: "qrc:/desktop/icons/close.svg"
                                        iconSize: 13
                                        ToolTip.visible: hovered
                                        ToolTip.text: "移除此账号"
                                        onClicked: {
                                            const aid = modelData.account_id;
                                            const oid = modelData.online_id || aid;
                                            root.showConfirmDialog(
                                                "移除 PSN 账号",
                                                "确定要从列表移除 “%1” 吗？".arg(oid),
                                                () => Chiaki.removePsnAccount(aid)
                                            );
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // Compact Login Feedback
                Rectangle {
                    Layout.fillWidth: true
                    visible: homeView.psnStatusText !== ""
                    implicitHeight: statusCol.implicitHeight + 14
                    radius: 6
                    color: homeView.psnStatusError ? "#361d23" : "#1f2937"
                    border.color: homeView.psnStatusError ? "#ef4444" : "#374151"
                    border.width: 1

                    ColumnLayout {
                        id: statusCol
                        anchors.fill: parent
                        anchors.margins: 7
                        spacing: 6

                        Text {
                            Layout.fillWidth: true
                            text: homeView.psnStatusText
                            wrapMode: Text.WordWrap
                            font.pixelSize: 11
                            color: homeView.psnStatusError ? "#fca5a5" : "#d1d5db"
                        }

                        DesktopButton {
                            visible: homeView.psnLoginPending
                            text: "取消"
                            Layout.fillWidth: true
                            implicitHeight: 26
                            onClicked: {
                                Chiaki.cancelWebView2Login();
                                homeView.psnLoginPending = false;
                                homeView.psnStatusText = "";
                            }
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    height: 1
                    color: "#2b303a"
                }

                // Bottom Status & Profile Switcher
                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 4
                    spacing: 8

                    Image {
                        source: "qrc:/desktop/icons/gamepad.svg"
                        sourceSize: Qt.size(16, 16)
                        Layout.preferredWidth: 16
                        Layout.preferredHeight: 16
                        opacity: Chiaki.controllers.length > 0 ? 1.0 : 0.55
                    }

                    Text {
                        Layout.fillWidth: true
                        text: Chiaki.controllers.length > 0
                              ? (Chiaki.controllers.length + " 个手柄已连接")
                              : "键鼠控制"
                        font.pixelSize: 12
                        color: Chiaki.controllers.length > 0 ? "#d1d5db" : "#6b7280"
                        elide: Text.ElideRight
                    }

                    DesktopButton {
                        flat: true
                        hPadding: 8
                        vPadding: 4
                        implicitHeight: 26
                        font.pixelSize: 11
                        text: Chiaki.settings.currentProfile === "" ? "默认配置" : Chiaki.settings.currentProfile
                        ToolTip.visible: hovered
                        ToolTip.text: "切换配置文件"
                        onClicked: root.showProfileDialog()
                    }
                }
            }
        }

        // ============================================================
        // Right Main Area: Clean Windows Client Layout
        // ============================================================
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            color: "#181a1f"

            ColumnLayout {
                anchors.fill: parent
                spacing: 0

                // Top Toolbar
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 54
                    color: "#1c1f26"

                    Rectangle {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        height: 1
                        color: "#2b303a"
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 20
                        anchors.rightMargin: 20
                        spacing: 8

                        Text {
                            text: "主机列表"
                            font.bold: true
                            font.pixelSize: 16
                            color: "#f3f4f6"
                        }

                        Text {
                            visible: Chiaki.updatingPsnHosts
                            text: "同步中..."
                            font.pixelSize: 12
                            color: "#60a5fa"
                        }

                        Item { Layout.fillWidth: true }

                        DesktopButton {
                            text: Chiaki.discoveryEnabled ? "局域网发现: 开" : "局域网发现: 关"
                            checked: Chiaki.discoveryEnabled
                            hPadding: 10
                            onClicked: Chiaki.discoveryEnabled = !Chiaki.discoveryEnabled
                        }

                        DesktopButton {
                            text: "刷新"
                            iconSource: "qrc:/desktop/icons/refresh.svg"
                            enabled: !Chiaki.updatingPsnHosts && Chiaki.psnAccounts.length > 0
                            hPadding: 10
                            onClicked: Chiaki.refreshPsnHosts()
                        }

                        DesktopButton {
                            text: "添加 IP"
                            iconSource: "qrc:/desktop/icons/plus.svg"
                            hPadding: 10
                            onClicked: root.showManualHostDialog()
                        }

                        DesktopButton {
                            text: "设置"
                            iconSource: "qrc:/desktop/icons/settings.svg"
                            hPadding: 12
                            onClicked: root.showSettingsDialog(0)
                        }
                    }
                }

                // Console Grid
                ScrollView {
                    id: homeScroll
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    contentWidth: availableWidth
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                    ColumnLayout {
                        width: homeScroll.availableWidth
                        spacing: 16

                        Item { implicitHeight: 6 }

                        // Empty Console State
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.leftMargin: 20
                            Layout.rightMargin: 20
                            visible: Chiaki.hosts.filter(h => h.display).length === 0
                            implicitHeight: 190
                            radius: 8
                            color: "#22262e"
                            border.color: "#2f3542"
                            border.width: 1

                            ColumnLayout {
                                anchors.centerIn: parent
                                width: Math.min(parent.width - 40, 440)
                                spacing: 10

                                Text {
                                    Layout.alignment: Qt.AlignCenter
                                    text: "未检测到 PlayStation 主机"
                                    font.bold: true
                                    font.pixelSize: 15
                                    color: "#f3f4f6"
                                }

                                Text {
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignHCenter
                                    wrapMode: Text.WordWrap
                                    font.pixelSize: 12
                                    color: "#9ca3af"
                                    text: Chiaki.psnAccounts.length === 0
                                          ? "可在左侧登录 PSN 账号自动查找云主机，或点击右上角“添加 IP”手动输入。"
                                          : "请确认主机已开机或处于待机并开启远程游玩，也可以手动添加主机 IP。"
                                }

                                RowLayout {
                                    Layout.alignment: Qt.AlignCenter
                                    spacing: 10

                                    DesktopButton {
                                        visible: Chiaki.psnAccounts.length === 0
                                        text: "登录 PSN"
                                        highlighted: true
                                        onClicked: homeView.startPsnSignIn()
                                    }

                                    DesktopButton {
                                        text: "添加 IP"
                                        onClicked: root.showManualHostDialog()
                                    }
                                }
                            }
                        }

                        Flow {
                            id: cardFlow
                            Layout.fillWidth: true
                            Layout.leftMargin: 20
                            Layout.rightMargin: 20
                            spacing: 14

                            property int cardWidth: {
                                const avail = Math.max(340, cardFlow.width);
                                const cols = Math.max(1, Math.min(3, Math.floor((avail + spacing) / (340 + spacing))));
                                return Math.floor((avail - spacing * (cols - 1)) / cols);
                            }

                            Repeater {
                                model: Chiaki.hosts

                                delegate: Rectangle {
                                    id: hostCard
                                    readonly property bool isCloud: !modelData.discovered && !modelData.manual && (modelData.duid || "") !== ""
                                    readonly property bool isOnline: (modelData.state || "") === "ready"
                                    readonly property bool isStandby: (modelData.state || "") === "standby"
                                    readonly property string hostApp: modelData.app || ""
                                    readonly property string hostMac: modelData.mac || ""
                                    readonly property string hostAddr: modelData.address || ""
                                    readonly property string hostTypeLabel: modelData.ps5 === false ? "PS4" : "PS5"

                                    visible: modelData.display
                                    width: visible ? cardFlow.cardWidth : 0
                                    height: visible ? 142 : 0
                                    radius: 8
                                    color: cardHover.hovered ? "#272b34" : "#22262e"
                                    border.color: cardHover.hovered ? "#3f4756" : "#2e3440"
                                    border.width: 1

                                    HoverHandler { id: cardHover }

                                    ColumnLayout {
                                        anchors.fill: parent
                                        anchors.margins: 14
                                        spacing: 12

                                        // Header Row
                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 10

                                            Image {
                                                Layout.preferredWidth: 38
                                                Layout.preferredHeight: 38
                                                sourceSize: Qt.size(38, 38)
                                                source: modelData.ps5 === false
                                                        ? "qrc:/desktop/icons/ps4-logo.svg"
                                                        : "qrc:/desktop/icons/ps5-logo.svg"
                                            }

                                            ColumnLayout {
                                                Layout.fillWidth: true
                                                spacing: 2

                                                RowLayout {
                                                    Layout.fillWidth: true
                                                    spacing: 8

                                                    Text {
                                                        text: modelData.name || hostCard.hostAddr || "PlayStation 主机"
                                                        font.bold: true
                                                        font.pixelSize: 15
                                                        color: "#f9fafb"
                                                        elide: Text.ElideRight
                                                        Layout.fillWidth: true
                                                    }

                                                    RowLayout {
                                                        spacing: 5
                                                        Rectangle {
                                                            implicitWidth: 6
                                                            implicitHeight: 6
                                                            radius: 3
                                                            color: hostCard.isOnline ? "#34d399" : (hostCard.isStandby ? "#fbbf24" : "#60a5fa")
                                                        }
                                                        Text {
                                                            text: hostCard.isOnline ? "在线" : (hostCard.isStandby ? "待机" : (hostCard.isCloud ? "云端" : "就绪"))
                                                            font.pixelSize: 12
                                                            color: "#9ca3af"
                                                        }
                                                    }
                                                }

                                                Text {
                                                    text: {
                                                        if (hostCard.hostApp !== "")
                                                            return "正在运行：" + hostCard.hostApp;
                                                        if (hostCard.isCloud)
                                                            return "PSN 云主机" + (modelData.registered ? "" : " · 首次连接自动配对");
                                                        if (modelData.manual)
                                                            return "手动主机 · " + hostCard.hostAddr;
                                                        return "局域网 · " + hostCard.hostAddr;
                                                    }
                                                    font.pixelSize: 12
                                                    color: hostCard.hostApp !== "" ? "#60a5fa" : "#9ca3af"
                                                    elide: Text.ElideRight
                                                    Layout.fillWidth: true
                                                }
                                            }
                                        }

                                        Item { Layout.fillHeight: true }

                                        // Bottom Actions
                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 8

                                            DesktopButton {
                                                Layout.fillWidth: true
                                                implicitHeight: 34
                                                highlighted: true
                                                customBg: hostCard.isStandby ? "#b45309" : "#0078d4"
                                                borderColor: hostCard.isStandby ? "#d97706" : "#2b88d8"
                                                iconSource: "qrc:/desktop/icons/play.svg"
                                                iconSize: 13
                                                text: hostCard.isStandby ? "唤醒并连接" : "连接"
                                                onClicked: Chiaki.connectToHost(index, modelData.name)
                                            }

                                            DesktopButton {
                                                visible: hostCard.isCloud || (modelData.discovered && modelData.registered)
                                                implicitHeight: 34
                                                hPadding: 12
                                                iconSource: "qrc:/desktop/icons/power.svg"
                                                iconSize: 14
                                                text: "唤醒"
                                                ToolTip.visible: hovered
                                                ToolTip.text: "发送开机唤醒"
                                                onClicked: Chiaki.wakeUpHost(index, modelData.name)
                                            }

                                            DesktopButton {
                                                id: moreBtn
                                                visible: modelData.registered || modelData.manual || modelData.discovered
                                                implicitHeight: 34
                                                implicitWidth: 34
                                                hPadding: 0
                                                iconSource: "qrc:/desktop/icons/more.svg"
                                                iconSize: 15
                                                ToolTip.visible: hovered
                                                ToolTip.text: "更多操作"
                                                onClicked: homeView.openHostMenu(index, modelData, moreBtn)
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // Hidden Hosts Drawer
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.leftMargin: 20
                            Layout.rightMargin: 20
                            visible: Chiaki.hiddenHosts.length > 0
                            spacing: 8

                            DesktopButton {
                                flat: true
                                text: (homeView.showHiddenSection ? "▼ " : "▶ ") + "已隐藏的主机 (" + Chiaki.hiddenHosts.length + ")"
                                onClicked: homeView.showHiddenSection = !homeView.showHiddenSection
                            }

                            Flow {
                                Layout.fillWidth: true
                                visible: homeView.showHiddenSection
                                spacing: 8

                                Repeater {
                                    model: Chiaki.hiddenHosts

                                    delegate: Rectangle {
                                        height: 34
                                        width: hidRow.implicitWidth + 16
                                        radius: 6
                                        color: "#22262e"
                                        border.color: "#2e3440"

                                        RowLayout {
                                            id: hidRow
                                            anchors.centerIn: parent
                                            spacing: 8

                                            Text {
                                                text: modelData.name + " (" + modelData.mac + ")"
                                                font.pixelSize: 12
                                                color: "#d1d5db"
                                            }

                                            DesktopButton {
                                                text: "恢复显示"
                                                flat: true
                                                implicitHeight: 26
                                                onClicked: Chiaki.unhideHost(modelData.mac)
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        Item { implicitHeight: 20 }
                    }
                }
            }
        }
    }

    // Reliable click-outside overlay for Host Card Action Menu
    MouseArea {
        anchors.fill: parent
        z: 99
        visible: homeView.menuHostIndex >= 0
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onPressed: homeView.closeHostMenu()
    }

    Rectangle {
        id: hostPopupMenu
        z: 100
        visible: homeView.menuHostIndex >= 0 && homeView.menuHostData !== null
        x: homeView.menuX
        y: homeView.menuY
        width: 164
        height: menuCol.implicitHeight + 10
        radius: 6
        color: "#22262e"
        border.color: "#363d4a"
        border.width: 1

        ColumnLayout {
            id: menuCol
            anchors.fill: parent
            anchors.margins: 5
            spacing: 2

            DesktopButton {
                id: menuPinBtn
                property bool uiConsumesVertArrows: true
                Layout.fillWidth: true
                flat: true
                hPadding: 10
                implicitHeight: 32
                visible: homeView.menuHostData ? Boolean(homeView.menuHostData.registered) : false
                text: "设置主机 PIN 码"
                Keys.onDownPressed: (event) => {
                    if (menuHideBtn.visible) menuHideBtn.forceActiveFocus(Qt.TabFocusReason);
                    else if (menuDelBtn.visible) menuDelBtn.forceActiveFocus(Qt.TabFocusReason);
                    event.accepted = true;
                }
                Keys.onUpPressed: (event) => { event.accepted = true; }
                onClicked: {
                    const idx = homeView.menuHostIndex;
                    homeView.closeHostMenu();
                    root.showConsolePinDialog(idx);
                }
            }

            DesktopButton {
                id: menuHideBtn
                property bool uiConsumesVertArrows: true
                Layout.fillWidth: true
                flat: true
                hPadding: 10
                implicitHeight: 32
                visible: homeView.menuHostData ? (Boolean(homeView.menuHostData.discovered) && !Boolean(homeView.menuHostData.manual)) : false
                text: "隐藏此主机"
                Keys.onUpPressed: (event) => {
                    if (menuPinBtn.visible) menuPinBtn.forceActiveFocus(Qt.TabFocusReason);
                    event.accepted = true;
                }
                Keys.onDownPressed: (event) => {
                    if (menuDelBtn.visible) menuDelBtn.forceActiveFocus(Qt.TabFocusReason);
                    event.accepted = true;
                }
                onClicked: {
                    const d = homeView.menuHostData;
                    homeView.closeHostMenu();
                    Chiaki.hideHost(d.mac || "", d.name);
                }
            }

            DesktopButton {
                id: menuDelBtn
                property bool uiConsumesVertArrows: true
                Layout.fillWidth: true
                flat: true
                hPadding: 10
                implicitHeight: 32
                visible: homeView.menuHostData ? Boolean(homeView.menuHostData.manual) : false
                text: "删除手动主机"
                Keys.onUpPressed: (event) => {
                    if (menuHideBtn.visible) menuHideBtn.forceActiveFocus(Qt.TabFocusReason);
                    else if (menuPinBtn.visible) menuPinBtn.forceActiveFocus(Qt.TabFocusReason);
                    event.accepted = true;
                }
                Keys.onDownPressed: (event) => { event.accepted = true; }
                onClicked: {
                    const idx = homeView.menuHostIndex;
                    const name = homeView.menuHostData.name;
                    homeView.closeHostMenu();
                    root.showConfirmDialog(
                        "删除手动主机",
                        "确定要删除手动添加的主机 “%1” 吗？".arg(name),
                        () => Chiaki.deleteHost(idx)
                    );
                }
            }
        }
    }
}
