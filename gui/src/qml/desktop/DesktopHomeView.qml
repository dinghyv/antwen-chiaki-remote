import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import QtQuick.Window

import org.streetpea.chiaking

Item {
    id: homeView

    property int activeNavTab: 0 // 0: 主机列表, 1: 游玩历史与成就, 2: 好友动态, 3: PS 商店, 4: 账户与同步
    Connections {
        target: Chiaki
        function onOpenPsnStoreRequested() {
            homeView.switchNavTab(3);
        }
    }
    property bool psnLoginPending: false
    property string psnStatusText: ""
    property bool psnStatusError: false
    property bool showHiddenSection: false
    property bool showNpssoBox: false
    property bool accountMenuOpen: false
    property real sidebarWidth: 274
    property string historyPlatformFilter: "ALL" // ALL | PS5 | PS4
    property string historySortBy: "recent" // recent | playtime
    readonly property int historyPageSize: 30
    property int historyPage: 1
    onHistoryPlatformFilterChanged: { historyPage = 1; if (homeScroll && homeScroll.contentItem) homeScroll.contentItem.contentY = 0; }
    onHistorySortByChanged: { historyPage = 1; if (homeScroll && homeScroll.contentItem) homeScroll.contentItem.contentY = 0; }
    property string friendsFilter: "ALL" // ALL | ONLINE | IN_GAME | JOINABLE
    property string friendsSearch: ""
    readonly property int friendsPageSize: 30
    property int friendsPage: 1
    onFriendsFilterChanged: { friendsPage = 1; if (friendsFlick) friendsFlick.contentY = 0; }
    onFriendsSearchChanged: { friendsPage = 1; if (friendsFlick) friendsFlick.contentY = 0; }
    property int menuHostIndex: -1
    property var menuHostData: null
    property real menuX: 0
    property real menuY: 0
    property Item savedFocusItem: null

    readonly property bool hasRegisteredStreamHost: {
        const list = Chiaki.hosts || [];
        for (let i = 0; i < list.length; ++i) {
            if (list[i].registered && list[i].display)
                return true;
        }
        return false;
    }

    readonly property int joinableFriendsCount: {
        const src = Chiaki.psnFriends || [];
        let cnt = 0;
        for (let i = 0; i < src.length; ++i) {
            if (src[i].canJoin)
                cnt++;
        }
        return cnt;
    }

    readonly property var activeAccount: {
        const list = Chiaki.psnAccounts || [];
        for (let i = 0; i < list.length; ++i) {
            if (list[i].is_active)
                return list[i];
        }
        return list.length > 0 ? list[0] : null;
    }

    readonly property var recentPlayedGames: (Chiaki.psnPlayHistory || []).slice(0, 6)

    readonly property var filteredHistoryGames: {
        const src = (Chiaki.psnPlayHistory || []).slice();
        const out = [];
        for (let i = 0; i < src.length; ++i) {
            const g = src[i];
            if (historyPlatformFilter !== "ALL") {
                const p = (g.platform || "").toUpperCase();
                if (!p.includes(historyPlatformFilter))
                    continue;
            }
            out.push(g);
        }
        if (historySortBy === "playtime") {
            out.sort((a, b) => (b.playDurationSeconds || 0) - (a.playDurationSeconds || 0));
        }
        return out;
    }

    readonly property int historyTotalPages: Math.max(1, Math.ceil(filteredHistoryGames.length / historyPageSize))
    readonly property int historyCurrentPage: Math.min(Math.max(1, historyPage), historyTotalPages)
    readonly property var pagedHistoryGames: {
        const src = filteredHistoryGames;
        const start = (historyCurrentPage - 1) * historyPageSize;
        return src.slice(start, start + historyPageSize);
    }

    function setHistoryPage(pageNum) {
        const clamped = Math.min(Math.max(1, pageNum), historyTotalPages);
        if (historyPage !== clamped) {
            historyPage = clamped;
            if (homeScroll && homeScroll.contentItem)
                homeScroll.contentItem.contentY = 0;
        }
    }

    readonly property var filteredFriends: {
        const src = Chiaki.psnFriends || [];
        const q = friendsSearch.trim().toLowerCase();
        const out = [];
        for (let i = 0; i < src.length; ++i) {
            const f = src[i];
            if (friendsFilter === "ONLINE" && !f.isOnline)
                continue;
            if (friendsFilter === "IN_GAME" && (!f.isOnline || !(f.playingGame || "")))
                continue;
            if (friendsFilter === "JOINABLE" && !f.canJoin)
                continue;
            if (q !== "") {
                const oid = (f.onlineId || "").toLowerCase();
                const pg = (f.playingGame || "").toLowerCase();
                if (!oid.includes(q) && !pg.includes(q))
                    continue;
            }
            out.push(f);
        }
        return out;
    }

    readonly property int friendsTotalPages: Math.max(1, Math.ceil(filteredFriends.length / friendsPageSize))
    readonly property int friendsCurrentPage: Math.min(Math.max(1, friendsPage), friendsTotalPages)
    readonly property var pagedFriends: {
        const src = filteredFriends;
        const start = (friendsCurrentPage - 1) * friendsPageSize;
        return src.slice(start, start + friendsPageSize);
    }

    function setFriendsPage(pageNum) {
        const clamped = Math.min(Math.max(1, pageNum), friendsTotalPages);
        if (friendsPage !== clamped) {
            friendsPage = clamped;
            if (friendsFlick)
                friendsFlick.contentY = 0;
        }
    }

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

    function toggleAccountMenu() {
        accountMenuOpen = !accountMenuOpen;
        if (accountMenuOpen) {
            Qt.callLater(() => {
                const first = acctSwitcherPopup.nextItemInFocusChain(true);
                if (first)
                    first.forceActiveFocus(Qt.TabFocusReason);
            });
        } else {
            bottomAccountCard.forceActiveFocus(Qt.TabFocusReason);
        }
    }

    function closeAccountMenu() {
        if (!accountMenuOpen)
            return;
        accountMenuOpen = false;
        bottomAccountCard.forceActiveFocus(Qt.TabFocusReason);
    }

    function switchNavTab(tabIndex) {
        if (activeNavTab === tabIndex)
            return;
        activeNavTab = tabIndex;
        pageAppearAnim.restart();
        if (tabIndex === 2)
            Chiaki.refreshPsnFriends(false);
        else if (tabIndex === 3 && !Chiaki.psnStoreDetailOpen && (Chiaki.psnStoreQuery || "") === "")
            Chiaki.loadPsnStoreHome(false);
    }

    Keys.onEscapePressed: (event) => {
        if (menuHostIndex >= 0) {
            closeHostMenu();
            event.accepted = true;
        } else if (accountMenuOpen) {
            closeAccountMenu();
            event.accepted = true;
        }
    }

    StackView.onDeactivating: {
        closeHostMenu();
        accountMenuOpen = false;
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
        if (!visible) {
            closeHostMenu();
            accountMenuOpen = false;
        }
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
        accountMenuOpen = false;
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

    // ====================================================================
    // Cosmic PlayStation Backdrop with subtle PS5 breathing & parallax
    // ====================================================================
    Item {
        anchors.fill: parent
        clip: true

        Rectangle {
            anchors.fill: parent
            color: "#030712"
        }

        Image {
            id: mainBgImage
            anchors.fill: parent
            anchors.margins: -18
            source: "qrc:/desktop/images/main-bg.png"
            sourceSize: Qt.size(1280, 720)
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            smooth: true

            x: -18 - homeView.activeNavTab * 10
            Behavior on x { NumberAnimation { duration: 480; easing.type: Easing.OutCubic } }
        }

        // Subtle atmospheric dimming overlay so glass cards stay legible
        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#55040a1a" }
                GradientStop { position: 0.5; color: "#38050d24" }
                GradientStop { position: 1.0; color: "#66020612" }
            }
        }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // ============================================================
        // Left Sidebar: PS5 Frosted Panel + Nav + Bottom Account Card
        // ============================================================
        Item {
            id: sidebarPanel
            Layout.fillHeight: true
            Layout.preferredWidth: Math.max(244, Math.min(430, Math.round(homeView.sidebarWidth)))
            clip: true
            z: 20

            Image {
                anchors.fill: parent
                anchors.margins: -8
                source: "qrc:/desktop/images/sidebar-bg.png"
                sourceSize: Qt.size(480, 854)
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
                smooth: true
                opacity: 0.92
            }

            Rectangle {
                anchors.fill: parent
                color: "#52071128"
            }

            // Draggable vertical divider
            Rectangle {
                id: sidebarDivider
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                width: splitterDrag.pressed || splitterHover.hovered ? 2 : 1
                color: splitterDrag.pressed || splitterHover.hovered ? "#38bdf8" : "#2e4674"
                opacity: splitterDrag.pressed || splitterHover.hovered ? 1.0 : 0.65
                z: 10

                MouseArea {
                    id: splitterDrag
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: 8
                    cursorShape: Qt.SplitHCursor
                    hoverEnabled: true
                    property real pressGlobalX: 0
                    property real startWidth: 274

                    HoverHandler {
                        id: splitterHover
                        cursorShape: Qt.SplitHCursor
                    }

                    onPressed: (mouse) => {
                        pressGlobalX = mapToItem(homeView, mouse.x, 0).x;
                        startWidth = homeView.sidebarWidth;
                    }

                    onPositionChanged: (mouse) => {
                        if (!pressed)
                            return;
                        const curX = mapToItem(homeView, mouse.x, 0).x;
                        const maxAllowed = Math.min(430, Math.max(280, homeView.width * 0.44));
                        homeView.sidebarWidth = Math.max(244, Math.min(maxAllowed, startWidth + (curX - pressGlobalX)));
                    }
                }
            }

            ColumnLayout {
                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 16
                anchors.topMargin: 18
                anchors.bottomMargin: 12
                spacing: 14

                // Top Brand Header
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    Image {
                        source: "qrc:/desktop/images/antwen-logo.png"
                        fillMode: Image.PreserveAspectFit
                        smooth: true
                        Layout.preferredWidth: 28
                        Layout.preferredHeight: 28
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 1

                        Text {
                            text: "Antwen Remote"
                            font.bold: true
                            font.pixelSize: 14
                            color: "#ffffff"
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }

                        Text {
                            text: "远程畅玩 · 主机管理 · 游戏奖杯"
                            font.pixelSize: 10
                            color: "#93c5fd"
                            opacity: 0.8
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 1
                    color: "#22375f"
                }

                // Navigation Tabs
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    Repeater {
                        model: [
                            { title: "主机列表", icon: "qrc:/desktop/icons/gamepad.svg", tabIdx: 0 },
                            { title: "游玩历史与奖杯", icon: "qrc:/desktop/icons/history.svg", tabIdx: 1 },
                            { title: "好友动态", icon: "qrc:/desktop/icons/globe.svg", tabIdx: 2 },
                            { title: "PS 商店", icon: "qrc:/desktop/icons/store.svg", tabIdx: 3 },
                            { title: "账户与同步", icon: "qrc:/desktop/icons/user.svg", tabIdx: 4 }
                        ]

                        delegate: Rectangle {
                            id: navItem
                            readonly property bool selected: homeView.activeNavTab === modelData.tabIdx
                            Layout.fillWidth: true
                            implicitHeight: 42
                            radius: 10
                            activeFocusOnTab: true
                            transformOrigin: Item.Center

                            scale: navPress ? 0.97 : (activeFocus ? 1.025 : (navHover.hovered ? 1.015 : 1.0))
                            property bool navPress: false
                            Behavior on scale { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

                            gradient: selected ? navActiveGrad : null
                            color: selected ? "#0070f3" : (navHover.hovered ? "#2c1e3a6e" : "transparent")
                            border.width: activeFocus ? 2 : (selected ? 1 : 0)
                            border.color: activeFocus ? "#bae6fd" : (selected ? "#4ca6ff" : "transparent")

                            Gradient {
                                id: navActiveGrad
                                orientation: Gradient.Horizontal
                                GradientStop { position: 0.0; color: "#b0154896" }
                                GradientStop { position: 0.6; color: "#90123878" }
                                GradientStop { position: 1.0; color: "#500c244f" }
                            }

                            HoverHandler { id: navHover; cursorShape: Qt.PointingHandCursor }

                            MouseArea {
                                anchors.fill: parent
                                onPressed: navItem.navPress = true
                                onReleased: navItem.navPress = false
                                onCanceled: navItem.navPress = false
                                onClicked: homeView.switchNavTab(modelData.tabIdx)
                            }

                            Keys.onReturnPressed: (event) => {
                                homeView.switchNavTab(modelData.tabIdx);
                                event.accepted = true;
                            }
                            Keys.onSpacePressed: (event) => {
                                homeView.switchNavTab(modelData.tabIdx);
                                event.accepted = true;
                            }

                            // Active blue accent bar
                            Rectangle {
                                visible: navItem.selected
                                width: 3
                                height: 22
                                radius: 1.5
                                color: "#38bdf8"
                                anchors.left: parent.left
                                anchors.leftMargin: 6
                                anchors.verticalCenter: parent.verticalCenter
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 16
                                anchors.rightMargin: 12
                                spacing: 10

                                Image {
                                    source: modelData.icon
                                    sourceSize: Qt.size(17, 17)
                                    Layout.preferredWidth: 17
                                    Layout.preferredHeight: 17
                                    opacity: navItem.selected ? 1.0 : 0.72
                                }

                                Text {
                                    text: modelData.title
                                    font.bold: navItem.selected
                                    font.pixelSize: 13
                                    color: navItem.selected ? "#ffffff" : "#cbd5e1"
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                }

                                Rectangle {
                                    visible: modelData.tabIdx === 2 && Chiaki.psnFriendsOnlineCount > 0
                                    implicitWidth: onlineBadgeTxt.implicitWidth + 12
                                    implicitHeight: 18
                                    radius: 9
                                    color: "#166534"
                                    border.color: "#22c55e"
                                    border.width: 1

                                    Text {
                                        id: onlineBadgeTxt
                                        anchors.centerIn: parent
                                        text: Chiaki.psnFriendsOnlineCount + " 在线"
                                        font.bold: true
                                        font.pixelSize: 10
                                        color: "#dcfce7"
                                    }
                                }
                            }
                        }
                    }

                    Rectangle {
                        id: settingsNavItem
                        Layout.fillWidth: true
                        implicitHeight: 42
                        radius: 10
                        activeFocusOnTab: true
                        transformOrigin: Item.Center

                        property bool navPress: false
                        scale: navPress ? 0.97 : (activeFocus ? 1.025 : (settingsNavHover.hovered ? 1.015 : 1.0))
                        Behavior on scale { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

                        color: settingsNavHover.hovered ? "#2c1e3a6e" : "transparent"
                        border.width: activeFocus ? 2 : 0
                        border.color: activeFocus ? "#bae6fd" : "transparent"

                        HoverHandler { id: settingsNavHover; cursorShape: Qt.PointingHandCursor }

                        MouseArea {
                            anchors.fill: parent
                            onPressed: settingsNavItem.navPress = true
                            onReleased: settingsNavItem.navPress = false
                            onCanceled: settingsNavItem.navPress = false
                            onClicked: root.showSettingsDialog(0)
                        }

                        Keys.onReturnPressed: (event) => {
                            root.showSettingsDialog(0);
                            event.accepted = true;
                        }
                        Keys.onSpacePressed: (event) => {
                            root.showSettingsDialog(0);
                            event.accepted = true;
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 16
                            anchors.rightMargin: 12
                            spacing: 10

                            Image {
                                source: "qrc:/desktop/icons/settings.svg"
                                sourceSize: Qt.size(17, 17)
                                Layout.preferredWidth: 17
                                Layout.preferredHeight: 17
                                opacity: 0.72
                            }

                            Text {
                                text: "设置"
                                font.pixelSize: 13
                                color: "#cbd5e1"
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                            }
                        }
                    }
                }

                // Middle PlayStation Shapes Watermark (breathing softly like PS5)
                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    Image {
                        anchors.centerIn: parent
                        source: "qrc:/desktop/icons/ps-shapes.svg"
                        sourceSize: Qt.size(116, 28)
                        width: 116
                        height: 28
                        visible: parent.height > 44

                        SequentialAnimation on opacity {
                            running: homeView.visible && parent.height > 44
                            loops: Animation.Infinite
                            NumberAnimation { from: 0.16; to: 0.34; duration: 2800; easing.type: Easing.InOutSine }
                            NumberAnimation { from: 0.34; to: 0.16; duration: 2800; easing.type: Easing.InOutSine }
                        }
                    }
                }

                // Compact Login Feedback Banner
                Rectangle {
                    Layout.fillWidth: true
                    visible: homeView.psnStatusText !== ""
                    implicitHeight: statusCol.implicitHeight + 14
                    radius: 8
                    color: homeView.psnStatusError ? "#60361d23" : "#70112242"
                    border.color: homeView.psnStatusError ? "#ef4444" : "#3b82f6"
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
                            color: homeView.psnStatusError ? "#fca5a5" : "#dbeafe"
                        }

                        DesktopButton {
                            visible: homeView.psnLoginPending
                            text: "取消"
                            Layout.fillWidth: true
                            implicitHeight: 28
                            onClicked: {
                                Chiaki.cancelWebView2Login();
                                homeView.psnLoginPending = false;
                                homeView.psnStatusText = "";
                            }
                        }
                    }
                }

                // ========================================================
                // Bottom PSN Account Card (per user request: moved to bottom)
                // ========================================================
                DesktopButton {
                    visible: Chiaki.psnAccounts.length === 0
                    Layout.fillWidth: true
                    highlighted: true
                    implicitHeight: 40
                    text: "登录 PSN 账号"
                    iconSource: "qrc:/desktop/icons/plus.svg"
                    onClicked: homeView.startPsnSignIn()
                }

                Rectangle {
                    id: bottomAccountCard
                    visible: Chiaki.psnAccounts.length > 0 && homeView.activeAccount !== null
                    Layout.fillWidth: true
                    implicitHeight: 62
                    radius: 12
                    activeFocusOnTab: true
                    transformOrigin: Item.Center
                    scale: activeFocus ? 1.02 : (acctCardHover.hovered ? 1.01 : 1.0)
                    Behavior on scale { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

                    color: acctCardHover.hovered || homeView.accountMenuOpen ? "#aa15284c" : "#880e1c38"
                    border.width: activeFocus ? 2 : 1
                    border.color: activeFocus ? "#bae6fd" : (homeView.accountMenuOpen ? "#38bdf8" : "#2d4b7c")

                    HoverHandler { id: acctCardHover; cursorShape: Qt.PointingHandCursor }

                    MouseArea {
                        anchors.fill: parent
                        onClicked: homeView.toggleAccountMenu()
                    }

                    Keys.onReturnPressed: (event) => {
                        homeView.toggleAccountMenu();
                        event.accepted = true;
                    }
                    Keys.onSpacePressed: (event) => {
                        homeView.toggleAccountMenu();
                        event.accepted = true;
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 10

                        Rectangle {
                            implicitWidth: 38
                            implicitHeight: 38
                            radius: 8
                            color: "#0078d4"
                            border.width: 1
                            border.color: "#38bdf8"

                            DesktopRemoteImage {
                                id: bottomAvatarImg
                                anchors.fill: parent
                                anchors.margins: 1
                                decodeWidth: 96
                                decodeHeight: 96
                                imageUrl: homeView.activeAccount ? (homeView.activeAccount.avatar_url || "") : ""
                                fillMode: Image.PreserveAspectCrop
                            }

                            Text {
                                anchors.centerIn: parent
                                visible: bottomAvatarImg.status !== Image.Ready && !bottomAvatarImg.loadingActive
                                text: homeView.activeAccount && homeView.activeAccount.online_id
                                      ? homeView.activeAccount.online_id.charAt(0).toUpperCase()
                                      : "P"
                                font.bold: true
                                font.pixelSize: 14
                                color: "#ffffff"
                            }

                            Rectangle {
                                visible: homeView.activeAccount && (homeView.activeAccount.online_status || "") !== ""
                                width: 10
                                height: 10
                                radius: 5
                                anchors.right: parent.right
                                anchors.bottom: parent.bottom
                                anchors.rightMargin: -2
                                anchors.bottomMargin: -2
                                border.width: 2
                                border.color: "#0d1a36"
                                color: homeView.activeAccount && homeView.activeAccount.online_status === "online"
                                       ? "#22c55e"
                                       : "#6b7280"
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 5

                                Text {
                                    text: homeView.activeAccount
                                          ? (homeView.activeAccount.online_id || ("账号 " + homeView.activeAccount.account_id))
                                          : ""
                                    font.bold: true
                                    font.pixelSize: 13
                                    color: "#ffffff"
                                    elide: Text.ElideRight
                                    Layout.maximumWidth: Math.max(70, sidebarPanel.width - 154
                                        - (bottomPlusBadge.visible ? 20 : 0)
                                        - (bottomRegionTxt.visible ? bottomRegionTxt.implicitWidth + 8 : 0))
                                }

                                Image {
                                    id: bottomPlusBadge
                                    visible: homeView.activeAccount ? Boolean(homeView.activeAccount.is_plus) : false
                                    source: "qrc:/desktop/icons/playstation-plus.svg"
                                    sourceSize: Qt.size(15, 15)
                                    Layout.preferredWidth: 15
                                    Layout.preferredHeight: 15
                                }

                                Item { Layout.fillWidth: true }

                                Text {
                                    id: bottomRegionTxt
                                    visible: homeView.activeAccount && (homeView.activeAccount.region || "") !== ""
                                    text: homeView.activeAccount ? (homeView.activeAccount.region || "") : ""
                                    font.pixelSize: 10
                                    color: "#93c5fd"
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 4

                                Text {
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                    font.pixelSize: 11
                                    text: {
                                        if (!homeView.activeAccount)
                                            return "";
                                        if (homeView.activeAccount.is_expired)
                                            return "凭证待刷新 · 点击切换";
                                        const st = homeView.activeAccount.online_status || "";
                                        const pg = homeView.activeAccount.playing_game || "";
                                        if (st === "online")
                                            return pg !== "" ? ("● 在线 · " + pg) : "● 当前在线 · 切换账户";
                                        if (st === "offline")
                                            return "● 离线 · 点击切换账户";
                                        return "● 当前账户 · 点击切换";
                                    }
                                    color: {
                                        if (!homeView.activeAccount)
                                            return "#9ca3af";
                                        if (homeView.activeAccount.is_expired)
                                            return "#fbbf24";
                                        if ((homeView.activeAccount.online_status || "") === "online")
                                            return "#34d399";
                                        return "#93c5fd";
                                    }
                                }

                                Text {
                                    text: homeView.accountMenuOpen ? "▾" : "▴"
                                    font.pixelSize: 11
                                    color: "#93c5fd"
                                }
                            }
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 1
                    color: "#22375f"
                }

                // Bottom Status & Profile Switcher
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Image {
                        source: "qrc:/desktop/icons/gamepad.svg"
                        sourceSize: Qt.size(16, 16)
                        Layout.preferredWidth: 16
                        Layout.preferredHeight: 16
                        opacity: Chiaki.controllers.length > 0 ? 1.0 : 0.6
                    }

                    Text {
                        Layout.fillWidth: true
                        text: Chiaki.controllers.length > 0
                              ? (Chiaki.controllers.length + " 个手柄已连接")
                              : "键鼠控制"
                        font.pixelSize: 11
                        color: Chiaki.controllers.length > 0 ? "#e2e8f0" : "#94a3b8"
                        elide: Text.ElideRight
                    }

                    DesktopButton {
                        flat: true
                        hPadding: 8
                        vPadding: 4
                        implicitHeight: 26
                        font.pixelSize: 11
                        text: Chiaki.settings.currentProfile === "" ? "默认设置" : Chiaki.settings.currentProfile
                        ToolTip.visible: hovered
                        ToolTip.text: "切换配置文件"
                        onClicked: root.showProfileDialog()
                    }
                }
            }
        }

        // ============================================================
        // Right Main Area: PS5 Cosmic Workspace
        // ============================================================
        Item {
            id: rightWorkspace
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true

            ParallelAnimation {
                id: pageAppearAnim
                NumberAnimation { target: contentContainer; property: "opacity"; from: 0.0; to: 1.0; duration: 240; easing.type: Easing.OutCubic }
                NumberAnimation { target: contentContainer; property: "y"; from: 12; to: 0; duration: 240; easing.type: Easing.OutCubic }
            }

            ColumnLayout {
                id: contentContainer
                width: parent.width
                height: parent.height
                spacing: 0

                // Top Toolbar Header
                Item {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 62

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 24
                        anchors.rightMargin: 24
                        spacing: 12

                        Image {
                            source: homeView.activeNavTab === 0
                                    ? "qrc:/desktop/icons/ps5-logo.svg"
                                    : (homeView.activeNavTab === 1
                                       ? "qrc:/desktop/icons/trophy.svg"
                                       : (homeView.activeNavTab === 2
                                          ? "qrc:/desktop/icons/globe.svg"
                                          : (homeView.activeNavTab === 3 ? "qrc:/desktop/icons/store.svg" : "qrc:/desktop/icons/user.svg")))
                            fillMode: Image.PreserveAspectFit
                            smooth: true
                            Layout.preferredWidth: 24
                            Layout.preferredHeight: 24
                        }

                        Text {
                            text: homeView.activeNavTab === 0
                                  ? "主机列表"
                                  : (homeView.activeNavTab === 1
                                     ? "游玩历史与奖杯"
                                     : (homeView.activeNavTab === 2
                                        ? "好友动态"
                                        : (homeView.activeNavTab === 3 ? "PS 商店" : "账户与同步")))
                            font.bold: true
                            font.pixelSize: 20
                            color: "#ffffff"
                        }

                        Text {
                            visible: Chiaki.updatingPsnHosts && homeView.activeNavTab === 0
                            text: "正在同步主机..."
                            font.pixelSize: 12
                            color: "#60a5fa"
                        }

                        Item { Layout.fillWidth: true }

                        DesktopButton {
                            visible: homeView.activeNavTab === 0
                            text: Chiaki.discoveryEnabled ? "局域网发现: 开" : "局域网发现: 关"
                            checked: Chiaki.discoveryEnabled
                            hPadding: 14
                            onClicked: Chiaki.discoveryEnabled = !Chiaki.discoveryEnabled
                        }

                        DesktopButton {
                            visible: homeView.activeNavTab === 0
                            text: "刷新"
                            iconSource: "qrc:/desktop/icons/refresh.svg"
                            enabled: !Chiaki.updatingPsnHosts
                            hPadding: 14
                            onClicked: Chiaki.refreshAllHosts()
                        }

                        DesktopButton {
                            visible: homeView.activeNavTab === 0
                            text: "添加 IP"
                            iconSource: "qrc:/desktop/icons/plus.svg"
                            hPadding: 14
                            onClicked: root.showManualHostDialog()
                        }
                    }

                    Rectangle {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        anchors.leftMargin: 24
                        anchors.rightMargin: 24
                        height: 1
                        color: "#353b5f"
                    }
                }

                // ========================================================
                // Tab 0 & Tab 1 Shared Scroll Area (clean conditional visibility)
                // ========================================================
                ScrollView {
                    id: homeScroll
                    visible: homeView.activeNavTab === 0 || homeView.activeNavTab === 1
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    contentWidth: availableWidth
                    contentHeight: homeCol.implicitHeight
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                    ScrollBar.vertical.policy: ScrollBar.AsNeeded

                    ColumnLayout {
                        id: homeCol
                        width: Math.max(320, homeScroll.width - 12)
                        spacing: 18

                        Item { implicitHeight: 2 }

                        // Scanning / Syncing Console Loading State (Tab 0 only)
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.leftMargin: 24
                            Layout.rightMargin: 24
                            visible: homeView.activeNavTab === 0
                                     && Chiaki.hosts.filter(h => h.display).length === 0
                                     && Chiaki.updatingPsnHosts
                            implicitHeight: 160
                            radius: 14
                            color: "#800a1632"
                            border.color: "#2b4678"
                            border.width: 1

                            ColumnLayout {
                                anchors.centerIn: parent
                                spacing: 12

                                DesktopLoadingDots {
                                    Layout.alignment: Qt.AlignHCenter
                                    width: 240
                                    dotCount: 5
                                    dotSize: 7
                                    running: visible
                                }

                                Text {
                                    Layout.alignment: Qt.AlignCenter
                                    text: "正在扫描局域网并同步 PlayStation 主机..."
                                    font.bold: true
                                    font.pixelSize: 14
                                    color: "#e2e8f0"
                                }
                            }
                        }

                        // Empty Console State (Tab 0 only)
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.leftMargin: 24
                            Layout.rightMargin: 24
                            visible: homeView.activeNavTab === 0
                                     && Chiaki.hosts.filter(h => h.display).length === 0
                                     && !Chiaki.updatingPsnHosts
                            implicitHeight: 180
                            radius: 14
                            color: "#800a1632"
                            border.color: "#2b4678"
                            border.width: 1

                            ColumnLayout {
                                anchors.centerIn: parent
                                width: Math.min(parent.width - 40, 460)
                                spacing: 10

                                Text {
                                    Layout.alignment: Qt.AlignCenter
                                    text: "未检测到 PlayStation 主机"
                                    font.bold: true
                                    font.pixelSize: 15
                                    color: "#f8fafc"
                                }

                                Text {
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignHCenter
                                    wrapMode: Text.WordWrap
                                    font.pixelSize: 12
                                    color: "#94a3b8"
                                    text: Chiaki.psnAccounts.length === 0
                                          ? "可在左下角登录 PSN 账号自动查找云主机，或点击右上角“添加 IP”手动输入。"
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

                        // ================================================
                        // PS5 / PS4 Console Showcase Cards (Tab 0)
                        // ================================================
                        Flow {
                            id: cardFlow
                            visible: homeView.activeNavTab === 0
                            Layout.fillWidth: true
                            Layout.leftMargin: 24
                            Layout.rightMargin: 24
                            spacing: 16

                            property int cardWidth: {
                                const avail = Math.max(380, cardFlow.width);
                                const cols = Math.max(1, Math.min(2, Math.floor((avail + spacing) / (410 + spacing))));
                                return Math.floor((avail - spacing * (cols - 1)) / cols);
                            }

                            Repeater {
                                model: Chiaki.hosts

                                delegate: Item {
                                    id: hostCardWrapper
                                    readonly property bool isCloud: !modelData.discovered && !modelData.manual && (modelData.duid || "") !== ""
                                    readonly property bool isOnline: (modelData.state || "") === "ready"
                                    readonly property bool isStandby: (modelData.state || "") === "standby"
                                    readonly property string hostApp: modelData.app || ""
                                    readonly property string hostAddr: modelData.address || ""
                                    readonly property bool isActiveCard: cardHover.hovered || connectBtn.activeFocus || moreBtn.activeFocus

                                    visible: modelData.display
                                    width: visible ? cardFlow.cardWidth : 0
                                    height: visible ? 162 : 0
                                    transformOrigin: Item.Center
                                    scale: isActiveCard ? 1.016 : 1.0
                                    Behavior on scale { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }

                                    HoverHandler { id: cardHover }

                                    // Outer border + clipped PS5/PS4 hardware backdrop
                                    Rectangle {
                                        id: hostCardSurface
                                        anchors.fill: parent
                                        radius: 14
                                        color: "#06122c"
                                        border.width: hostCardWrapper.isActiveCard ? 1.5 : 1
                                        border.color: hostCardWrapper.isActiveCard ? "#60a5fa" : "#284576"
                                        clip: true

                                        Image {
                                            anchors.fill: parent
                                            source: modelData.ps5 === false
                                                    ? "qrc:/desktop/images/host-card-ps4.png"
                                                    : "qrc:/desktop/images/host-card-ps5.png"
                                            sourceSize: Qt.size(720, 360)
                                            fillMode: Image.PreserveAspectCrop
                                            asynchronous: true
                                            smooth: true
                                            scale: hostCardWrapper.isActiveCard ? 1.04 : 1.0
                                            Behavior on scale { NumberAnimation { duration: 280; easing.type: Easing.OutCubic } }
                                        }

                                        // Left-to-right readability scrim
                                        Rectangle {
                                            anchors.fill: parent
                                            gradient: Gradient {
                                                orientation: Gradient.Horizontal
                                                GradientStop { position: 0.0; color: "#c2040d22" }
                                                GradientStop { position: 0.56; color: "#6806122b" }
                                                GradientStop { position: 1.0; color: "#12040d22" }
                                            }
                                        }

                                        // PS5 diagonal glossy sheen sweep on focus/hover
                                        Rectangle {
                                            id: cardSheen
                                            width: 140
                                            height: parent.height * 2
                                            y: -parent.height * 0.5
                                            x: hostCardWrapper.isActiveCard ? parent.width + 60 : -180
                                            rotation: 22
                                            opacity: hostCardWrapper.isActiveCard ? 0.16 : 0.0
                                            gradient: Gradient {
                                                orientation: Gradient.Horizontal
                                                GradientStop { position: 0.0; color: "#00ffffff" }
                                                GradientStop { position: 0.5; color: "#ffffffff" }
                                                GradientStop { position: 1.0; color: "#00ffffff" }
                                            }
                                            Behavior on x { NumberAnimation { duration: 420; easing.type: Easing.OutCubic } }
                                            Behavior on opacity { NumberAnimation { duration: 220 } }
                                        }
                                    }

                                    // Card Foreground Content
                                    ColumnLayout {
                                        anchors.fill: parent
                                        anchors.margins: 18
                                        spacing: 12

                                        RowLayout {
                                            Layout.fillWidth: true
                                            Layout.rightMargin: Math.min(115, hostCardWrapper.width * 0.24)
                                            spacing: 12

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
                                                spacing: 3

                                                RowLayout {
                                                    Layout.fillWidth: true
                                                    spacing: 10

                                                    Text {
                                                        text: modelData.name || hostCardWrapper.hostAddr || "PlayStation 主机"
                                                        font.bold: true
                                                        font.pixelSize: 17
                                                        color: "#ffffff"
                                                        elide: Text.ElideRight
                                                        Layout.fillWidth: true
                                                    }

                                                    RowLayout {
                                                        spacing: 5
                                                        Rectangle {
                                                            implicitWidth: 7
                                                            implicitHeight: 7
                                                            radius: 3.5
                                                            color: hostCardWrapper.isOnline ? "#34d399" : (hostCardWrapper.isStandby ? "#fbbf24" : "#38bdf8")
                                                        }
                                                        Text {
                                                            text: hostCardWrapper.isOnline ? "在线" : (hostCardWrapper.isStandby ? "待机" : (hostCardWrapper.isCloud ? "云端" : "就绪"))
                                                            font.pixelSize: 12
                                                            color: "#e2e8f0"
                                                        }
                                                    }
                                                }

                                                Text {
                                                    text: {
                                                        if (hostCardWrapper.hostApp !== "")
                                                            return "正在运行：" + hostCardWrapper.hostApp;
                                                        if (hostCardWrapper.isCloud)
                                                            return "PSN 云主机" + (modelData.registered ? "" : " · 首次连接自动配对");
                                                        if (modelData.manual)
                                                            return "手动主机 · " + hostCardWrapper.hostAddr;
                                                        return "局域网 · " + hostCardWrapper.hostAddr;
                                                    }
                                                    font.pixelSize: 12
                                                    color: hostCardWrapper.hostApp !== "" ? "#7dd3fc" : "#94a3b8"
                                                    elide: Text.ElideRight
                                                    Layout.fillWidth: true
                                                }
                                            }
                                        }

                                        Item { Layout.fillHeight: true }

                                        // Bottom Actions Row (keeps right hardware showcase clear)
                                        RowLayout {
                                            Layout.fillWidth: true
                                            Layout.rightMargin: Math.min(82, hostCardWrapper.width * 0.16)
                                            spacing: 10

                                            DesktopButton {
                                                id: connectBtn
                                                Layout.fillWidth: true
                                                implicitHeight: 38
                                                highlighted: !hostCardWrapper.isStandby
                                                customBg: hostCardWrapper.isStandby ? "#b45309" : "transparent"
                                                borderColor: hostCardWrapper.isStandby ? "#f59e0b" : "#38bdf8"
                                                iconSource: "qrc:/desktop/icons/play.svg"
                                                iconSize: 13
                                                text: hostCardWrapper.isStandby ? "唤醒并连接" : "连接"
                                                onClicked: Chiaki.connectToHost(index, modelData.name)
                                            }


                                            DesktopButton {
                                                id: moreBtn
                                                visible: modelData.registered || modelData.manual || modelData.discovered
                                                implicitHeight: 38
                                                implicitWidth: 38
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

                        // Hidden Hosts Drawer (Tab 0)
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.leftMargin: 24
                            Layout.rightMargin: 24
                            visible: homeView.activeNavTab === 0 && Chiaki.hiddenHosts.length > 0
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
                                        height: 36
                                        width: hidRow.implicitWidth + 16
                                        radius: 8
                                        color: "#880f1d3a"
                                        border.color: "#2b4678"

                                        RowLayout {
                                            id: hidRow
                                            anchors.centerIn: parent
                                            spacing: 8

                                            Text {
                                                text: modelData.name + " (" + modelData.mac + ")"
                                                font.pixelSize: 12
                                                color: "#e2e8f0"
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

                        // ====================================================
                        // Play History & Trophies Section (Tab 0 & Tab 1)
                        // ====================================================
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.leftMargin: 24
                            Layout.rightMargin: 24
                            visible: Chiaki.psnAccounts.length > 0 && (homeView.activeNavTab === 0 || homeView.activeNavTab === 1)
                            spacing: 14

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 12

                                Image {
                                    source: homeView.activeNavTab === 0
                                            ? "qrc:/desktop/icons/history.svg"
                                            : "qrc:/desktop/icons/trophy.svg"
                                    sourceSize: Qt.size(19, 19)
                                    Layout.preferredWidth: 19
                                    Layout.preferredHeight: 19
                                }

                                Text {
                                    text: homeView.activeNavTab === 0 ? "最近游玩" : "全部游玩记录"
                                    font.bold: true
                                    font.pixelSize: 16
                                    color: "#ffffff"
                                }

                                Rectangle {
                                    visible: homeView.activeNavTab === 1 && (Chiaki.psnTrophySummary.trophyLevel || 0) > 0
                                    implicitWidth: sumRow.implicitWidth + 18
                                    implicitHeight: 26
                                    radius: 13
                                    color: "#900e1d3b"
                                    border.color: "#2d4c80"

                                    RowLayout {
                                        id: sumRow
                                        anchors.centerIn: parent
                                        spacing: 10

                                        Rectangle {
                                            implicitWidth: lvTxt.implicitWidth + 12
                                            implicitHeight: 18
                                            radius: 9
                                            color: "#0070f3"

                                            Text {
                                                id: lvTxt
                                                anchors.centerIn: parent
                                                text: "等级 " + (Chiaki.psnTrophySummary.trophyLevel || 0)
                                                      + " (" + (Chiaki.psnTrophySummary.progress || 0) + "%)"
                                                font.bold: true
                                                font.pixelSize: 10
                                                color: "#ffffff"
                                            }
                                        }

                                        Repeater {
                                            model: [
                                                { icon: "qrc:/desktop/images/trophy-platinum.png", count: Chiaki.psnTrophySummary.platinum || 0, color: "#7dd3fc" },
                                                { icon: "qrc:/desktop/images/trophy-gold.png",     count: Chiaki.psnTrophySummary.gold || 0,     color: "#fbbf24" },
                                                { icon: "qrc:/desktop/images/trophy-silver.png",   count: Chiaki.psnTrophySummary.silver || 0,   color: "#e2e8f0" },
                                                { icon: "qrc:/desktop/images/trophy-bronze.png",   count: Chiaki.psnTrophySummary.bronze || 0,   color: "#f59e0b" }
                                            ]
                                            delegate: RowLayout {
                                                spacing: 3
                                                Image {
                                                    source: modelData.icon
                                                    Layout.preferredWidth: 14
                                                    Layout.preferredHeight: 14
                                                    fillMode: Image.PreserveAspectFit
                                                    smooth: true
                                                }
                                                Text {
                                                    text: String(modelData.count)
                                                    font.bold: true
                                                    font.pixelSize: 11
                                                    color: modelData.color
                                                }
                                            }
                                        }
                                    }
                                }

                                Item { Layout.fillWidth: true }

                                Text {
                                    visible: Chiaki.psnHistoryLoading
                                    text: "正在同步游玩记录..."
                                    font.pixelSize: 12
                                    color: "#60a5fa"
                                }

                                DesktopButton {
                                    visible: homeView.activeNavTab === 0 && homeView.recentPlayedGames.length > 0
                                    flat: true
                                    text: "全部奖杯与历史 →"
                                    hPadding: 10
                                    implicitHeight: 30
                                    onClicked: homeView.switchNavTab(1)
                                }

                                DesktopButton {
                                    text: "刷新记录"
                                    iconSource: "qrc:/desktop/icons/refresh.svg"
                                    enabled: !Chiaki.psnHistoryLoading
                                    hPadding: 14
                                    implicitHeight: 32
                                    onClicked: Chiaki.refreshPsnPlayHistory(true)
                                }
                            }

                            // Extra Filter Bar when inside dedicated Tab 1
                            RowLayout {
                                visible: homeView.activeNavTab === 1 && Chiaki.psnPlayHistory.length > 0
                                Layout.fillWidth: true
                                spacing: 8

                                DesktopButton {
                                    text: "全部平台"
                                    checked: homeView.historyPlatformFilter === "ALL"
                                    implicitHeight: 30
                                    onClicked: homeView.historyPlatformFilter = "ALL"
                                }
                                DesktopButton {
                                    text: "PS5 游戏"
                                    checked: homeView.historyPlatformFilter === "PS5"
                                    implicitHeight: 30
                                    onClicked: homeView.historyPlatformFilter = "PS5"
                                }
                                DesktopButton {
                                    text: "PS4 游戏"
                                    checked: homeView.historyPlatformFilter === "PS4"
                                    implicitHeight: 30
                                    onClicked: homeView.historyPlatformFilter = "PS4"
                                }

                                Item { Layout.fillWidth: true }

                                DesktopButton {
                                    text: "按最近游玩"
                                    checked: homeView.historySortBy === "recent"
                                    implicitHeight: 30
                                    onClicked: homeView.historySortBy = "recent"
                                }
                                DesktopButton {
                                    text: "按总时长"
                                    checked: homeView.historySortBy === "playtime"
                                    implicitHeight: 30
                                    onClicked: homeView.historySortBy = "playtime"
                                }
                            }

                            // Authorization prompt card
                            Rectangle {
                                Layout.fillWidth: true
                                visible: Chiaki.psnHistoryNeedsAuth && !Chiaki.psnHistoryLoading
                                implicitHeight: authCol.implicitHeight + 24
                                radius: 12
                                color: "#880e1c38"
                                border.color: "#2d4c80"
                                border.width: 1

                                ColumnLayout {
                                    id: authCol
                                    anchors.fill: parent
                                    anchors.margins: 14
                                    spacing: 10

                                    Text {
                                        Layout.fillWidth: true
                                        wrapMode: Text.WordWrap
                                        text: "当前账号尚未授权“游玩历史与奖杯”读取权限。重新登录一次即可自动同步（之后将持久保存并自动续期），也可手动粘贴 64 位授权码（NPSSO）。"
                                        font.pixelSize: 12
                                        color: "#cbd5e1"
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        visible: Chiaki.psnHistoryError !== ""
                                        wrapMode: Text.WordWrap
                                        text: Chiaki.psnHistoryError
                                        font.pixelSize: 11
                                        color: "#fca5a5"
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 8

                                        DesktopButton {
                                            visible: Qt.platform.os === "windows"
                                            text: "重新登录以自动获取"
                                            highlighted: true
                                            implicitHeight: 32
                                            onClicked: homeView.startPsnSignIn()
                                        }

                                        DesktopButton {
                                            text: homeView.showNpssoBox ? "收起授权码输入" : "手动粘贴 NPSSO"
                                            implicitHeight: 32
                                            onClicked: homeView.showNpssoBox = !homeView.showNpssoBox
                                        }

                                        DesktopButton {
                                            flat: true
                                            text: "打开获取授权码页面"
                                            implicitHeight: 32
                                            onClicked: Chiaki.openNpssoLink()
                                        }
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        visible: homeView.showNpssoBox
                                        spacing: 8

                                        TextField {
                                            id: npssoField
                                            Layout.fillWidth: true
                                            implicitHeight: 34
                                            placeholderText: "粘贴 64 位 npsso 或 ssocookie 返回的 JSON"
                                            echoMode: TextInput.Password
                                            font.pixelSize: 12
                                            color: "#f3f4f6"
                                            background: Rectangle {
                                                radius: 8
                                                color: "#091327"
                                                border.color: npssoField.activeFocus ? "#38bdf8" : "#2d4c80"
                                            }
                                            Keys.onReturnPressed: Chiaki.authorizePsnHistoryWithNpsso(npssoField.text)
                                        }

                                        DesktopButton {
                                            text: "确认授权"
                                            highlighted: true
                                            implicitHeight: 34
                                            onClicked: Chiaki.authorizePsnHistoryWithNpsso(npssoField.text)
                                        }
                                    }
                                }
                            }

                            // History Loading Card (prevents blank content while fetching play history)
                            Rectangle {
                                Layout.fillWidth: true
                                visible: !Chiaki.psnHistoryNeedsAuth && Chiaki.psnHistoryLoading
                                         && (homeView.activeNavTab === 0 ? homeView.recentPlayedGames.length : homeView.filteredHistoryGames.length) === 0
                                implicitHeight: 152
                                radius: 12
                                color: "#800a1632"
                                border.color: "#2b4678"
                                border.width: 1

                                ColumnLayout {
                                    anchors.centerIn: parent
                                    spacing: 12

                                    DesktopLoadingDots {
                                        Layout.alignment: Qt.AlignHCenter
                                        width: 240
                                        dotCount: 5
                                        dotSize: 7
                                        running: visible
                                    }

                                    Text {
                                        Layout.alignment: Qt.AlignHCenter
                                        text: "正在加载游玩历史与奖杯..."
                                        font.bold: true
                                        font.pixelSize: 13
                                        color: "#e2e8f0"
                                    }

                                    Text {
                                        Layout.alignment: Qt.AlignHCenter
                                        text: "正在从 PSN 拉取最近游玩记录与奖杯进度，请稍候"
                                        font.pixelSize: 11
                                        color: "#94a3b8"
                                    }
                                }
                            }

                            // Non-auth error banner
                            Rectangle {
                                Layout.fillWidth: true
                                visible: !Chiaki.psnHistoryNeedsAuth && !Chiaki.psnHistoryLoading
                                         && Chiaki.psnHistoryError !== "" && Chiaki.psnPlayHistory.length === 0
                                implicitHeight: errHistRow.implicitHeight + 20
                                radius: 10
                                color: "#882b1d22"
                                border.color: "#991b1b"

                                RowLayout {
                                    id: errHistRow
                                    anchors.fill: parent
                                    anchors.margins: 10
                                    spacing: 10

                                    Text {
                                        Layout.fillWidth: true
                                        wrapMode: Text.WordWrap
                                        text: "拉取游玩记录失败：" + Chiaki.psnHistoryError
                                        font.pixelSize: 12
                                        color: "#fca5a5"
                                    }

                                    DesktopButton {
                                        text: "重试"
                                        implicitHeight: 28
                                        onClicked: Chiaki.refreshPsnPlayHistory(true)
                                    }
                                }
                            }

                            Text {
                                Layout.fillWidth: true
                                visible: !Chiaki.psnHistoryNeedsAuth && !Chiaki.psnHistoryLoading
                                         && Chiaki.psnHistoryError === ""
                                         && (homeView.activeNavTab === 0 ? homeView.recentPlayedGames.length : homeView.filteredHistoryGames.length) === 0
                                text: homeView.activeNavTab === 0
                                      ? "暂无最近游玩记录（可点击右上角“刷新记录”尝试重新拉取）。"
                                      : "暂无游玩历史记录（可点击右上角“刷新记录”尝试重新拉取）。"
                                font.pixelSize: 12
                                color: "#94a3b8"
                            }

                            // Game History Cards Grid (deterministic Grid layout avoids Qt Flow polish loops)
                            Grid {
                                id: historyFlow
                                Layout.fillWidth: true
                                visible: (homeView.activeNavTab === 0 ? homeView.recentPlayedGames.length : homeView.filteredHistoryGames.length) > 0

                                readonly property int spacing: 14
                                readonly property int cols: {
                                    const avail = Math.max(300, historyFlow.width);
                                    return Math.max(1, Math.min(3, Math.floor((avail + spacing) / (300 + spacing))));
                                }
                                readonly property int cardWidth: {
                                    const avail = Math.max(300, historyFlow.width);
                                    return Math.floor((avail - spacing * (cols - 1)) / cols);
                                }
                                readonly property int cardHeight: homeView.activeNavTab === 0 ? 94 : 116
                                readonly property int rowCount: cols > 0 ? Math.ceil(historyRep.count / cols) : 0

                                columns: cols
                                columnSpacing: spacing
                                rowSpacing: spacing
                                Layout.preferredHeight: rowCount > 0 ? (rowCount * cardHeight + (rowCount - 1) * spacing) : 0

                                Repeater {
                                    id: historyRep
                                    model: homeView.activeNavTab === 0 ? homeView.recentPlayedGames : homeView.pagedHistoryGames

                                    delegate: Item {
                                        id: gameCard
                                        width: historyFlow.cardWidth
                                        height: historyFlow.cardHeight
                                        activeFocusOnTab: true
                                        transformOrigin: Item.Center

                                        scale: gamePressed ? 0.975 : (activeFocus ? 1.024 : (gameHover.hovered ? 1.014 : 1.0))
                                        property bool gamePressed: false
                                        Behavior on scale { NumberAnimation { duration: 170; easing.type: Easing.OutCubic } }

                                        function openDetails() {
                                            Chiaki.openGameTrophies(modelData);
                                            root.showGameTrophiesDialog();
                                        }

                                        HoverHandler { id: gameHover; cursorShape: Qt.PointingHandCursor }

                                        MouseArea {
                                            anchors.fill: parent
                                            onPressed: gameCard.gamePressed = true
                                            onReleased: gameCard.gamePressed = false
                                            onCanceled: gameCard.gamePressed = false
                                            onClicked: gameCard.openDetails()
                                        }

                                        Keys.onReturnPressed: (event) => {
                                            gameCard.openDetails();
                                            event.accepted = true;
                                        }
                                        Keys.onSpacePressed: (event) => {
                                            gameCard.openDetails();
                                            event.accepted = true;
                                        }


                                        Rectangle {
                                            anchors.fill: parent
                                            radius: 12
                                            color: gameCard.activeFocus || gameHover.hovered ? "#a8142b57" : "#820b1834"
                                            border.width: gameCard.activeFocus ? 2 : 1
                                            border.color: gameCard.activeFocus ? "#bae6fd" : (gameHover.hovered ? "#4ca6ff" : "#274372")
                                            clip: true

                                            // Glossy light sheen sweep on focus/hover
                                            Rectangle {
                                                width: 110
                                                height: parent.height * 2
                                                y: -parent.height * 0.5
                                                x: (gameCard.activeFocus || gameHover.hovered) ? parent.width + 40 : -150
                                                rotation: 20
                                                opacity: (gameCard.activeFocus || gameHover.hovered) ? 0.12 : 0.0
                                                gradient: Gradient {
                                                    orientation: Gradient.Horizontal
                                                    GradientStop { position: 0.0; color: "#00ffffff" }
                                                    GradientStop { position: 0.5; color: "#ffffffff" }
                                                    GradientStop { position: 1.0; color: "#00ffffff" }
                                                }
                                                Behavior on x { NumberAnimation { duration: 380; easing.type: Easing.OutCubic } }
                                                Behavior on opacity { NumberAnimation { duration: 200 } }
                                            }

                                            RowLayout {
                                                anchors.fill: parent
                                                anchors.margins: 12
                                                spacing: 12

                                                Rectangle {
                                                    Layout.preferredWidth: homeView.activeNavTab === 0 ? 66 : 74
                                                    Layout.preferredHeight: homeView.activeNavTab === 0 ? 66 : 74
                                                    radius: 8
                                                    color: "#070f21"
                                                    border.color: "#2b4675"
                                                    clip: true

                                                    DesktopRemoteImage {
                                                        anchors.fill: parent
                                                        anchors.margins: 1
                                                        decodeWidth: 160
                                                        decodeHeight: 160
                                                        imageUrl: modelData.imageUrl || ""
                                                        fillMode: Image.PreserveAspectCrop
                                                    }
                                                }

                                                ColumnLayout {
                                                    Layout.fillWidth: true
                                                    Layout.fillHeight: true
                                                    spacing: 4

                                                    RowLayout {
                                                        Layout.fillWidth: true
                                                        spacing: 6

                                                        Text {
                                                            text: modelData.name || "未命名游戏"
                                                            font.bold: true
                                                            font.pixelSize: 13
                                                            color: "#ffffff"
                                                            elide: Text.ElideRight
                                                            Layout.fillWidth: true
                                                        }

                                                        Rectangle {
                                                            visible: (modelData.platform || "") !== ""
                                                            implicitWidth: gPlat.implicitWidth + 12
                                                            implicitHeight: 19
                                                            radius: 9.5
                                                            color: (modelData.platform || "").indexOf("5") >= 0 ? "#0070f3" : "#1e3a6d"

                                                            Text {
                                                                id: gPlat
                                                                anchors.centerIn: parent
                                                                text: modelData.platform || ""
                                                                font.bold: true
                                                                font.pixelSize: 10
                                                                color: "#ffffff"
                                                            }
                                                        }

                                                        Rectangle {
                                                            visible: homeView.activeNavTab === 1
                                                            implicitWidth: gStoreLbl.implicitWidth + 12
                                                            implicitHeight: 19
                                                            radius: 9.5
                                                            color: gStoreHover.hovered ? "#1d4ed8" : "#162d57"
                                                            border.width: 1
                                                            border.color: gStoreHover.hovered ? "#60a5fa" : "#2d4c80"

                                                            HoverHandler { id: gStoreHover; cursorShape: Qt.PointingHandCursor }
                                                            MouseArea {
                                                                anchors.fill: parent
                                                                onClicked: Chiaki.jumpToPsnStoreForGame(modelData)
                                                            }

                                                            Text {
                                                                id: gStoreLbl
                                                                anchors.centerIn: parent
                                                                text: "PS 商店"
                                                                font.bold: true
                                                                font.pixelSize: 10
                                                                color: "#bae6fd"
                                                            }
                                                        }
                                                    }

                                                    Text {
                                                        Layout.fillWidth: true
                                                        text: "游玩时长：" + (modelData.playDurationText || "暂无")
                                                        font.pixelSize: 11
                                                        color: "#cbd5e1"
                                                        elide: Text.ElideRight
                                                    }

                                                    Text {
                                                        visible: (modelData.lastPlayedText || "") !== ""
                                                        Layout.fillWidth: true
                                                        text: modelData.lastPlayedText || ""
                                                        font.pixelSize: 11
                                                        color: "#94a3b8"
                                                        elide: Text.ElideRight
                                                    }

                                                    Item { Layout.fillHeight: true }

                                                    ColumnLayout {
                                                        Layout.fillWidth: true
                                                        spacing: 4
                                                        visible: homeView.activeNavTab === 1 && Boolean(modelData.hasTrophies)

                                                        RowLayout {
                                                            Layout.fillWidth: true
                                                            spacing: 6

                                                            Text {
                                                                text: "奖杯 " + (modelData.trophyProgress || 0) + "%  ("
                                                                      + (modelData.earnedTotal || 0) + "/" + (modelData.definedTotal || 0) + ")"
                                                                font.pixelSize: 11
                                                                color: "#7dd3fc"
                                                            }

                                                            Item { Layout.fillWidth: true }

                                                            RowLayout {
                                                                visible: (modelData.earnedPlatinum || 0) > 0
                                                                spacing: 3
                                                                Image {
                                                                    source: "qrc:/desktop/images/trophy-platinum.png"
                                                                    Layout.preferredWidth: 13
                                                                    Layout.preferredHeight: 13
                                                                    fillMode: Image.PreserveAspectFit
                                                                    smooth: true
                                                                }
                                                                Text {
                                                                    text: String(modelData.earnedPlatinum)
                                                                    font.bold: true
                                                                    font.pixelSize: 10
                                                                    color: "#60a5fa"
                                                                }
                                                            }
                                                        }

                                                        Rectangle {
                                                            Layout.fillWidth: true
                                                            implicitHeight: 5
                                                            radius: 2.5
                                                            color: "#09142b"

                                                            Rectangle {
                                                                width: Math.max(0, Math.min(parent.width, parent.width * (modelData.trophyProgress || 0) / 100))
                                                                height: parent.height
                                                                radius: 2.5
                                                                color: "#0ea5e9"
                                                            }
                                                        }
                                                    }

                                                    Text {
                                                        visible: homeView.activeNavTab === 1 && !modelData.hasTrophies
                                                        text: "点击查看游戏奖杯详情 →"
                                                        font.pixelSize: 11
                                                        color: "#93c5fd"
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }

                            // History Pagination Bar (Tab 1, 30 per page)
                            RowLayout {
                                Layout.fillWidth: true
                                visible: homeView.activeNavTab === 1 && homeView.filteredHistoryGames.length > 0
                                spacing: 10

                                Text {
                                    text: {
                                        const total = homeView.filteredHistoryGames.length;
                                        const start = (homeView.historyCurrentPage - 1) * homeView.historyPageSize + 1;
                                        const end = Math.min(total, homeView.historyCurrentPage * homeView.historyPageSize);
                                        return "显示第 " + start + "-" + end + " 款，共 " + total + " 款 · 第 "
                                               + homeView.historyCurrentPage + " / " + homeView.historyTotalPages + " 页（每页 30 款）";
                                    }
                                    font.pixelSize: 12
                                    color: "#94a3b8"
                                    Layout.fillWidth: true
                                }

                                DesktopButton {
                                    visible: homeView.historyTotalPages > 1
                                    text: "首页"
                                    enabled: homeView.historyCurrentPage > 1
                                    implicitHeight: 30
                                    hPadding: 12
                                    onClicked: homeView.setHistoryPage(1)
                                }

                                DesktopButton {
                                    visible: homeView.historyTotalPages > 1
                                    text: "上一页"
                                    enabled: homeView.historyCurrentPage > 1
                                    implicitHeight: 30
                                    hPadding: 14
                                    onClicked: homeView.setHistoryPage(homeView.historyCurrentPage - 1)
                                }

                                DesktopButton {
                                    visible: homeView.historyTotalPages > 1
                                    text: "下一页"
                                    enabled: homeView.historyCurrentPage < homeView.historyTotalPages
                                    implicitHeight: 30
                                    hPadding: 14
                                    onClicked: homeView.setHistoryPage(homeView.historyCurrentPage + 1)
                                }

                                DesktopButton {
                                    visible: homeView.historyTotalPages > 1
                                    text: "末页"
                                    enabled: homeView.historyCurrentPage < homeView.historyTotalPages
                                    implicitHeight: 30
                                    hPadding: 12
                                    onClicked: homeView.setHistoryPage(homeView.historyTotalPages)
                                }
                            }
                        }

                        Item { implicitHeight: 20 }
                    }
                }

                // ========================================================
                // Tab 2: PSN Friends & Live Activity View
                // ========================================================
                Flickable {
                    id: friendsFlick
                    visible: homeView.activeNavTab === 2
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    contentWidth: width
                    contentHeight: friendsCol.implicitHeight
                    flickableDirection: Flickable.VerticalFlick
                    boundsBehavior: Flickable.StopAtBounds
                    interactive: true

                    ScrollBar.vertical: ScrollBar {
                        policy: ScrollBar.AsNeeded
                    }

                    WheelHandler {
                        target: null
                        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                        onWheel: (wheel) => {
                            const maxY = Math.max(0, friendsFlick.contentHeight - friendsFlick.height);
                            if (maxY <= 0)
                                return;
                            const dy = wheel.pixelDelta.y !== 0 ? wheel.pixelDelta.y : (wheel.angleDelta.y / 120.0) * 96;
                            friendsFlick.contentY = Math.max(0, Math.min(maxY, friendsFlick.contentY - dy));
                            wheel.accepted = true;
                        }
                    }

                    ColumnLayout {
                        id: friendsCol
                        width: friendsFlick.width
                        spacing: 16

                        Item { implicitHeight: 4 }

                        // Header & Refresh
                        RowLayout {
                            Layout.fillWidth: true
                            Layout.leftMargin: 24
                            Layout.rightMargin: 24
                            spacing: 12

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2

                                Text {
                                    text: "好友状态与实时动态"
                                    font.bold: true
                                    font.pixelSize: 16
                                    color: "#ffffff"
                                }

                                Text {
                                    Layout.fillWidth: true
                                    text: Chiaki.psnFriends.length > 0
                                          ? ("共 " + Chiaki.psnFriends.length + " 位好友 · " + Chiaki.psnFriendsOnlineCount + " 位当前在线")
                                          : "查看 PSN 好友在线状态与正在游玩的游戏动态"
                                    font.pixelSize: 12
                                    color: "#94a3b8"
                                    elide: Text.ElideRight
                                }
                            }

                            Text {
                                visible: Chiaki.psnFriendsLoading
                                text: "正在同步好友动态..."
                                font.pixelSize: 12
                                color: "#60a5fa"
                            }

                            DesktopButton {
                                text: "刷新好友"
                                iconSource: "qrc:/desktop/icons/refresh.svg"
                                enabled: !Chiaki.psnFriendsLoading
                                hPadding: 14
                                implicitHeight: 32
                                onClicked: Chiaki.refreshPsnFriends(true)
                            }
                        }

                        // Filter & Search Bar
                        RowLayout {
                            visible: Chiaki.psnFriends.length > 0
                            Layout.fillWidth: true
                            Layout.leftMargin: 24
                            Layout.rightMargin: 24
                            spacing: 8

                            DesktopButton {
                                text: "全部 (" + Chiaki.psnFriends.length + ")"
                                checked: homeView.friendsFilter === "ALL"
                                implicitHeight: 30
                                onClicked: homeView.friendsFilter = "ALL"
                            }
                            DesktopButton {
                                text: "在线 (" + Chiaki.psnFriendsOnlineCount + ")"
                                checked: homeView.friendsFilter === "ONLINE"
                                implicitHeight: 30
                                onClicked: homeView.friendsFilter = "ONLINE"
                            }
                            DesktopButton {
                                text: "正在游玩"
                                checked: homeView.friendsFilter === "IN_GAME"
                                implicitHeight: 30
                                onClicked: homeView.friendsFilter = "IN_GAME"
                            }
                            DesktopButton {
                                visible: homeView.joinableFriendsCount > 0 || homeView.friendsFilter === "JOINABLE"
                                text: "可加入 (" + homeView.joinableFriendsCount + ")"
                                checked: homeView.friendsFilter === "JOINABLE"
                                implicitHeight: 30
                                onClicked: homeView.friendsFilter = "JOINABLE"
                            }

                            Item { Layout.fillWidth: true }

                            TextField {
                                id: friendSearchField
                                Layout.preferredWidth: 240
                                implicitHeight: 32
                                placeholderText: "搜索好友 ID 或游戏名称..."
                                text: homeView.friendsSearch
                                onTextChanged: homeView.friendsSearch = text
                                activeFocusOnTab: true
                                font.pixelSize: 12
                                color: "#f3f4f6"
                                placeholderTextColor: "#64748b"
                                leftPadding: 12
                                rightPadding: 28
                                background: Rectangle {
                                    radius: 8
                                    color: "#990d1b36"
                                    border.width: friendSearchField.activeFocus ? 2 : 1
                                    border.color: friendSearchField.activeFocus ? "#7dd3fc" : "#2d4c80"
                                }
                            }
                        }

                        // Join Game Command Feedback Banner
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.leftMargin: 24
                            Layout.rightMargin: 24
                            visible: Chiaki.psnJoinStatusMessage !== ""
                            implicitHeight: joinBannerRow.implicitHeight + 18
                            radius: 10
                            color: Chiaki.psnJoinStatusError ? "#88321922" : "#880f2e4f"
                            border.width: 1
                            border.color: Chiaki.psnJoinStatusError ? "#b91c1c" : "#2563eb"

                            RowLayout {
                                id: joinBannerRow
                                anchors.fill: parent
                                anchors.margins: 10
                                spacing: 10

                                DesktopLoadingDots {
                                    visible: Chiaki.psnJoinInProgress
                                    width: 64
                                    dotCount: 4
                                    dotSize: 4
                                    running: visible
                                }

                                Text {
                                    Layout.fillWidth: true
                                    wrapMode: Text.WordWrap
                                    text: Chiaki.psnJoinStatusMessage
                                    font.pixelSize: 12
                                    color: Chiaki.psnJoinStatusError ? "#fca5a5" : "#bae6fd"
                                }

                                DesktopButton {
                                    visible: !Chiaki.psnJoinInProgress
                                    text: "关闭"
                                    flat: true
                                    implicitHeight: 26
                                    hPadding: 10
                                    onClicked: Chiaki.clearPsnJoinStatus()
                                }
                            }
                        }

                        // Auth Prompt Card
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.leftMargin: 24
                            Layout.rightMargin: 24
                            visible: Chiaki.psnFriendsNeedsAuth && !Chiaki.psnFriendsLoading
                            implicitHeight: friendAuthCol.implicitHeight + 24
                            radius: 12
                            color: "#880e1c38"
                            border.color: "#2d4c80"
                            border.width: 1

                            ColumnLayout {
                                id: friendAuthCol
                                anchors.fill: parent
                                anchors.margins: 14
                                spacing: 10

                                Text {
                                    Layout.fillWidth: true
                                    wrapMode: Text.WordWrap
                                    text: "当前账号尚未授权“好友列表与实时动态”读取权限。重新登录一次即可自动同步（与游玩历史共用授权凭证并持久保存），也可手动粘贴 64 位授权码（NPSSO）。"
                                    font.pixelSize: 12
                                    color: "#cbd5e1"
                                }

                                Text {
                                    Layout.fillWidth: true
                                    visible: Chiaki.psnFriendsError !== ""
                                    wrapMode: Text.WordWrap
                                    text: Chiaki.psnFriendsError
                                    font.pixelSize: 11
                                    color: "#fca5a5"
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 8

                                    DesktopButton {
                                        visible: Qt.platform.os === "windows"
                                        text: "重新登录以自动获取"
                                        highlighted: true
                                        implicitHeight: 32
                                        onClicked: homeView.startPsnSignIn()
                                    }

                                    DesktopButton {
                                        text: homeView.showNpssoBox ? "收起授权码输入" : "手动粘贴 NPSSO"
                                        implicitHeight: 32
                                        onClicked: homeView.showNpssoBox = !homeView.showNpssoBox
                                    }

                                    DesktopButton {
                                        flat: true
                                        text: "打开获取授权码页面"
                                        implicitHeight: 32
                                        onClicked: Chiaki.openNpssoLink()
                                    }
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    visible: homeView.showNpssoBox
                                    spacing: 8

                                    TextField {
                                        id: friendsNpssoField
                                        Layout.fillWidth: true
                                        implicitHeight: 34
                                        placeholderText: "粘贴 64 位 npsso 或 ssocookie 返回的 JSON"
                                        echoMode: TextInput.Password
                                        font.pixelSize: 12
                                        color: "#f3f4f6"
                                        background: Rectangle {
                                            radius: 8
                                            color: "#091327"
                                            border.width: friendsNpssoField.activeFocus ? 2 : 1
                                            border.color: friendsNpssoField.activeFocus ? "#7dd3fc" : "#2d4c80"
                                        }
                                        Keys.onReturnPressed: Chiaki.authorizePsnHistoryWithNpsso(friendsNpssoField.text)
                                    }

                                    DesktopButton {
                                        text: "确认授权"
                                        highlighted: true
                                        implicitHeight: 34
                                        onClicked: Chiaki.authorizePsnHistoryWithNpsso(friendsNpssoField.text)
                                    }
                                }
                            }
                        }

                        // Friends Loading Card (prevents blank page while fetching friends)
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.leftMargin: 24
                            Layout.rightMargin: 24
                            visible: !Chiaki.psnFriendsNeedsAuth && Chiaki.psnFriendsLoading
                                     && Chiaki.psnFriends.length === 0
                            implicitHeight: 164
                            radius: 12
                            color: "#800a1632"
                            border.color: "#2b4678"
                            border.width: 1

                            ColumnLayout {
                                anchors.centerIn: parent
                                spacing: 12

                                DesktopLoadingDots {
                                    Layout.alignment: Qt.AlignHCenter
                                    width: 240
                                    dotCount: 5
                                    dotSize: 7
                                    running: visible
                                }

                                Text {
                                    Layout.alignment: Qt.AlignHCenter
                                    text: "正在加载好友在线状态与实时动态..."
                                    font.bold: true
                                    font.pixelSize: 13
                                    color: "#e2e8f0"
                                }

                                Text {
                                    Layout.alignment: Qt.AlignHCenter
                                    text: "正在从 PSN 同步全部好友信息与游玩状态，请稍候"
                                    font.pixelSize: 11
                                    color: "#94a3b8"
                                }
                            }
                        }

                        // Error Banner
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.leftMargin: 24
                            Layout.rightMargin: 24
                            visible: !Chiaki.psnFriendsNeedsAuth && !Chiaki.psnFriendsLoading
                                     && Chiaki.psnFriendsError !== "" && Chiaki.psnFriends.length === 0
                            implicitHeight: errFriendRow.implicitHeight + 20
                            radius: 10
                            color: "#882b1d22"
                            border.color: "#991b1b"

                            RowLayout {
                                id: errFriendRow
                                anchors.fill: parent
                                anchors.margins: 10
                                spacing: 10

                                Text {
                                    Layout.fillWidth: true
                                    wrapMode: Text.WordWrap
                                    text: "拉取好友列表失败：" + Chiaki.psnFriendsError
                                    font.pixelSize: 12
                                    color: "#fca5a5"
                                }

                                DesktopButton {
                                    text: "重试"
                                    implicitHeight: 28
                                    onClicked: Chiaki.refreshPsnFriends(true)
                                }
                            }
                        }

                        // Empty State
                        Text {
                            Layout.fillWidth: true
                            Layout.leftMargin: 24
                            Layout.rightMargin: 24
                            visible: !Chiaki.psnFriendsNeedsAuth && !Chiaki.psnFriendsLoading
                                     && Chiaki.psnFriendsError === "" && homeView.filteredFriends.length === 0
                            text: Chiaki.psnFriends.length === 0
                                  ? "暂无好友或未能拉取到好友动态（可点击右上角“刷新好友”重试）。"
                                  : "没有符合当前筛选条件的好友。"
                            font.pixelSize: 12
                            color: "#94a3b8"
                        }

                        // Friends Grid
                        Flow {
                            id: friendsFlow
                            Layout.fillWidth: true
                            Layout.leftMargin: 24
                            Layout.rightMargin: 24
                            spacing: 14

                            readonly property int columnsCount: width >= 980 ? 3 : (width >= 600 ? 2 : 1)
                            readonly property real cardWidth: Math.max(260, Math.floor((width - spacing * (columnsCount - 1)) / columnsCount))

                            Repeater {
                                model: homeView.pagedFriends

                                delegate: Item {
                                    id: friendCard
                                    required property var modelData
                                    required property int index

                                    width: friendsFlow.cardWidth
                                    height: 138
                                    activeFocusOnTab: true

                                    readonly property bool isOnline: Boolean(modelData.isOnline)
                                    readonly property string playingGame: modelData.playingGame || ""
                                    readonly property string gameStatus: modelData.gameStatus || ""
                                    readonly property string platform: modelData.platform || ""
                                    readonly property bool hasSession: Boolean(modelData.hasSession)
                                    readonly property bool canJoin: Boolean(modelData.canJoin)
                                    readonly property bool sessionFull: Boolean(modelData.sessionFull)
                                    readonly property bool isHighlighted: friendHover.hovered || friendCard.activeFocus

                                    scale: friendCard.activeFocus ? 1.015 : (friendHover.hovered ? 1.008 : 1.0)
                                    Behavior on scale { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

                                    Keys.onReturnPressed: (event) => {
                                        Chiaki.openFriendProfile(friendCard.modelData);
                                        root.showFriendProfileDialog();
                                        event.accepted = true;
                                    }
                                    Keys.onSpacePressed: (event) => {
                                        Chiaki.openFriendProfile(friendCard.modelData);
                                        root.showFriendProfileDialog();
                                        event.accepted = true;
                                    }

                                    HoverHandler { id: friendHover; cursorShape: Qt.PointingHandCursor }

                                    Rectangle {
                                        anchors.fill: parent
                                        radius: 12
                                        color: friendCard.isHighlighted ? "#cc152a54" : "#990d1b36"
                                        border.width: friendCard.activeFocus ? 2 : 1
                                        border.color: friendCard.activeFocus ? "#7dd3fc"
                                                      : (friendCard.canJoin ? "#0ea5e9"
                                                         : (friendCard.playingGame !== "" ? "#2b5b9e"
                                                            : (friendCard.isOnline ? "#1f4f5c" : "#1a2f52")))
                                        Behavior on color { ColorAnimation { duration: 150 } }
                                        Behavior on border.color { ColorAnimation { duration: 150 } }

                                        MouseArea {
                                            anchors.fill: parent
                                            onClicked: {
                                                Chiaki.openFriendProfile(friendCard.modelData);
                                                root.showFriendProfileDialog();
                                            }
                                        }

                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.margins: 14
                                            spacing: 12

                                            // Avatar with online indicator dot
                                            Item {
                                                Layout.preferredWidth: 48
                                                Layout.preferredHeight: 48
                                                Layout.alignment: Qt.AlignTop

                                                Rectangle {
                                                    anchors.fill: parent
                                                    radius: 24
                                                    color: "#09142b"
                                                    border.width: 1
                                                    border.color: friendCard.isOnline ? "#22c55e" : "#334155"
                                                    clip: true

                                                    DesktopRemoteImage {
                                                        id: friendAvatarImg
                                                        anchors.fill: parent
                                                        decodeWidth: 96
                                                        decodeHeight: 96
                                                        imageUrl: friendCard.modelData.avatarUrl || ""
                                                        fillMode: Image.PreserveAspectCrop
                                                    }

                                                    Text {
                                                        anchors.centerIn: parent
                                                        visible: friendAvatarImg.status !== Image.Ready && !friendAvatarImg.loadingActive
                                                        text: (friendCard.modelData.onlineId || "?").substring(0, 1).toUpperCase()
                                                        font.bold: true
                                                        font.pixelSize: 18
                                                        color: "#93c5fd"
                                                    }
                                                }

                                                Rectangle {
                                                    width: 13
                                                    height: 13
                                                    radius: 6.5
                                                    anchors.right: parent.right
                                                    anchors.bottom: parent.bottom
                                                    color: friendCard.isOnline ? "#22c55e" : "#64748b"
                                                    border.width: 2
                                                    border.color: "#0b1730"
                                                }
                                            }

                                            // Right Info Column
                                            ColumnLayout {
                                                Layout.fillWidth: true
                                                Layout.fillHeight: true
                                                spacing: 5

                                                // Top ID + PS Plus + Platform + Status Pill
                                                RowLayout {
                                                    Layout.fillWidth: true
                                                    spacing: 6

                                                    Text {
                                                        text: friendCard.modelData.onlineId || "未知玩家"
                                                        font.bold: true
                                                        font.pixelSize: 14
                                                        color: friendCard.isOnline ? "#ffffff" : "#cbd5e1"
                                                        elide: Text.ElideRight
                                                        Layout.maximumWidth: 155
                                                    }

                                                    Image {
                                                        visible: Boolean(friendCard.modelData.isPlus)
                                                        source: "qrc:/desktop/icons/playstation-plus.svg"
                                                        sourceSize.width: 15
                                                        sourceSize.height: 15
                                                        Layout.preferredWidth: 15
                                                        Layout.preferredHeight: 15
                                                        smooth: true
                                                    }

                                                    Rectangle {
                                                        visible: friendCard.platform !== ""
                                                        implicitWidth: platTxt.implicitWidth + 10
                                                        implicitHeight: 18
                                                        radius: 4
                                                        color: "#223b6e"

                                                        Text {
                                                            id: platTxt
                                                            anchors.centerIn: parent
                                                            text: friendCard.platform
                                                            font.bold: true
                                                            font.pixelSize: 10
                                                            color: "#93c5fd"
                                                        }
                                                    }

                                                    Item { Layout.fillWidth: true }

                                                    Rectangle {
                                                        implicitWidth: statTxt.implicitWidth + 12
                                                        implicitHeight: 20
                                                        radius: 10
                                                        color: friendCard.canJoin ? "#0e4d5e"
                                                               : (friendCard.playingGame !== "" ? "#163b6e"
                                                                  : (friendCard.isOnline ? "#133a2a" : "#1e293b"))

                                                        Text {
                                                            id: statTxt
                                                            anchors.centerIn: parent
                                                            text: friendCard.canJoin ? "可加入"
                                                                  : (friendCard.playingGame !== "" ? "游戏中"
                                                                     : (friendCard.isOnline ? "在线" : "离线"))
                                                            font.bold: true
                                                            font.pixelSize: 10
                                                            color: friendCard.canJoin ? "#5eead4"
                                                                   : (friendCard.playingGame !== "" ? "#38bdf8"
                                                                      : (friendCard.isOnline ? "#4ade80" : "#94a3b8"))
                                                        }
                                                    }
                                                }

                                                // Game / Presence Detail
                                                RowLayout {
                                                    Layout.fillWidth: true
                                                    spacing: 8

                                                    Rectangle {
                                                        visible: friendCard.playingGame !== ""
                                                        Layout.preferredWidth: 44
                                                        Layout.preferredHeight: 44
                                                        radius: 8
                                                        color: "#09142b"
                                                        border.width: 1
                                                        border.color: friendGameIconImg.status === Image.Ready ? "#254980" : "#2e5cab"
                                                        clip: true

                                                        DesktopRemoteImage {
                                                            id: friendGameIconImg
                                                            anchors.fill: parent
                                                            decodeWidth: 96
                                                            decodeHeight: 96
                                                            imageUrl: friendCard.modelData.gameIconUrl || ""
                                                            fillMode: Image.PreserveAspectCrop
                                                        }

                                                        // Stylized gradient monogram fallback when game artwork is unavailable
                                                        Rectangle {
                                                            anchors.fill: parent
                                                            visible: friendGameIconImg.status !== Image.Ready && !friendGameIconImg.loadingActive
                                                            gradient: Gradient {
                                                                GradientStop { position: 0.0; color: "#1d4ed8" }
                                                                GradientStop { position: 1.0; color: "#0b1c3d" }
                                                            }

                                                            Text {
                                                                anchors.centerIn: parent
                                                                anchors.verticalCenterOffset: -2
                                                                text: friendCard.playingGame.trim().substring(0, 2).toUpperCase()
                                                                font.bold: true
                                                                font.pixelSize: 14
                                                                color: "#e0f2fe"
                                                            }

                                                            Image {
                                                                anchors.right: parent.right
                                                                anchors.bottom: parent.bottom
                                                                anchors.margins: 3
                                                                source: "qrc:/desktop/icons/gamepad.svg"
                                                                sourceSize.width: 11
                                                                sourceSize.height: 11
                                                                opacity: 0.75
                                                            }
                                                        }
                                                    }

                                                    ColumnLayout {
                                                        Layout.fillWidth: true
                                                        spacing: 2

                                                        Text {
                                                            Layout.fillWidth: true
                                                            text: friendCard.playingGame !== ""
                                                                  ? ("正在游玩：" + friendCard.playingGame)
                                                                  : (friendCard.isOnline
                                                                     ? "在线空闲"
                                                                     : (friendCard.modelData.lastOnlineText !== ""
                                                                        ? ("上次在线：" + friendCard.modelData.lastOnlineText)
                                                                        : "当前离线"))
                                                            font.pixelSize: 12
                                                            font.bold: friendCard.playingGame !== ""
                                                            color: friendCard.playingGame !== "" ? "#e2e8f0" : "#94a3b8"
                                                            elide: Text.ElideRight
                                                        }

                                                        Text {
                                                            Layout.fillWidth: true
                                                            visible: friendCard.gameStatus !== ""
                                                            text: friendCard.gameStatus
                                                            font.pixelSize: 11
                                                            color: "#7dd3fc"
                                                            elide: Text.ElideRight
                                                        }
                                                    }
                                                }

                                                Item { Layout.fillHeight: true }

                                                // Multiplayer Session Pill & Join Actions
                                                RowLayout {
                                                    Layout.fillWidth: true
                                                    visible: friendCard.hasSession
                                                    spacing: 6

                                                    Rectangle {
                                                        implicitWidth: sessBadgeTxt.implicitWidth + 10
                                                        implicitHeight: 20
                                                        radius: 5
                                                        color: friendCard.canJoin ? "#0d3b46"
                                                               : (friendCard.sessionFull ? "#3b2c13" : "#17253e")

                                                        Text {
                                                            id: sessBadgeTxt
                                                            anchors.centerIn: parent
                                                            text: {
                                                                const cur = friendCard.modelData.sessionPlayers || 0;
                                                                const max = friendCard.modelData.sessionMaxPlayers || 0;
                                                                const cap = max > 0 ? (cur + "/" + max + "人") : (cur > 0 ? (cur + "人") : "对局");
                                                                if (friendCard.canJoin) return "多人 " + cap;
                                                                if (friendCard.sessionFull) return "已满 " + cap;
                                                                return "私密对局 " + cap;
                                                            }
                                                            font.pixelSize: 10
                                                            font.bold: true
                                                            color: friendCard.canJoin ? "#5eead4"
                                                                   : (friendCard.sessionFull ? "#fbbf24" : "#94a3b8")
                                                        }
                                                    }

                                                    Item { Layout.fillWidth: true }

                                                    DesktopButton {
                                                        visible: friendCard.canJoin
                                                        text: "加入游戏"
                                                        highlighted: true
                                                        enabled: !Chiaki.psnJoinInProgress
                                                        implicitHeight: 26
                                                        hPadding: 10
                                                        onClicked: Chiaki.joinFriendGame(friendCard.modelData, false)
                                                    }

                                                    DesktopButton {
                                                        visible: friendCard.canJoin && homeView.hasRegisteredStreamHost
                                                        text: "加入并串流"
                                                        enabled: !Chiaki.psnJoinInProgress
                                                        implicitHeight: 26
                                                        hPadding: 10
                                                        onClicked: Chiaki.joinFriendGame(friendCard.modelData, true)
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // Friends Pagination Bar (30 per page)
                        RowLayout {
                            Layout.fillWidth: true
                            Layout.leftMargin: 24
                            Layout.rightMargin: 24
                            visible: homeView.filteredFriends.length > 0
                            spacing: 10

                            Text {
                                text: {
                                    const total = homeView.filteredFriends.length;
                                    const start = (homeView.friendsCurrentPage - 1) * homeView.friendsPageSize + 1;
                                    const end = Math.min(total, homeView.friendsCurrentPage * homeView.friendsPageSize);
                                    return "显示第 " + start + "-" + end + " 位，共 " + total + " 位 · 第 "
                                           + homeView.friendsCurrentPage + " / " + homeView.friendsTotalPages + " 页（每页 30 位）";
                                }
                                font.pixelSize: 12
                                color: "#94a3b8"
                                Layout.fillWidth: true
                            }

                            DesktopButton {
                                visible: homeView.friendsTotalPages > 1
                                text: "首页"
                                enabled: homeView.friendsCurrentPage > 1
                                implicitHeight: 30
                                hPadding: 12
                                onClicked: homeView.setFriendsPage(1)
                            }

                            DesktopButton {
                                visible: homeView.friendsTotalPages > 1
                                text: "上一页"
                                enabled: homeView.friendsCurrentPage > 1
                                implicitHeight: 30
                                hPadding: 14
                                onClicked: homeView.setFriendsPage(homeView.friendsCurrentPage - 1)
                            }

                            DesktopButton {
                                visible: homeView.friendsTotalPages > 1
                                text: "下一页"
                                enabled: homeView.friendsCurrentPage < homeView.friendsTotalPages
                                implicitHeight: 30
                                hPadding: 14
                                onClicked: homeView.setFriendsPage(homeView.friendsCurrentPage + 1)
                            }

                            DesktopButton {
                                visible: homeView.friendsTotalPages > 1
                                text: "末页"
                                enabled: homeView.friendsCurrentPage < homeView.friendsTotalPages
                                implicitHeight: 30
                                hPadding: 12
                                onClicked: homeView.setFriendsPage(homeView.friendsTotalPages)
                            }
                        }

                        Item { implicitHeight: 24 }
                    }
                }

                // ========================================================
                // Tab 3: PS Store View (Lazy-loaded on demand)
                // ========================================================
                Loader {
                    id: storeViewLoader
                    visible: homeView.activeNavTab === 3
                    active: homeView.activeNavTab === 3
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    source: "DesktopPsStoreView.qml"
                }

                // ========================================================
                // Tab 4: PSN Accounts & Sync Management View
                // ========================================================
                ScrollView {
                    id: accountsScroll
                    visible: homeView.activeNavTab === 4
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    contentWidth: availableWidth
                    contentHeight: accountsCol.implicitHeight
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                    ScrollBar.vertical.policy: ScrollBar.AsNeeded

                    ColumnLayout {
                        id: accountsCol
                        width: accountsScroll.availableWidth
                        spacing: 16

                        Item { implicitHeight: 4 }

                        RowLayout {
                            Layout.fillWidth: true
                            Layout.leftMargin: 24
                            Layout.rightMargin: 24
                            spacing: 12

                            Text {
                                Layout.fillWidth: true
                                text: "管理已登录的 PSN 账号、会员状态与游玩历史同步凭证。"
                                font.pixelSize: 13
                                color: "#94a3b8"
                                wrapMode: Text.WordWrap
                            }

                            DesktopButton {
                                text: "+ 添加 PSN 账号"
                                highlighted: true
                                onClicked: homeView.startPsnSignIn()
                            }
                        }

                        Repeater {
                            model: Chiaki.psnAccounts

                            delegate: Rectangle {
                                Layout.fillWidth: true
                                Layout.leftMargin: 24
                                Layout.rightMargin: 24
                                implicitHeight: 82
                                radius: 12
                                color: modelData.is_active ? "#96153060" : "#7a0c1936"
                                border.width: modelData.is_active ? 1.5 : 1
                                border.color: modelData.is_active ? "#38bdf8" : "#274372"

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.margins: 14
                                    spacing: 14

                                    Rectangle {
                                        implicitWidth: 48
                                        implicitHeight: 48
                                        radius: 10
                                        color: "#0070f3"
                                        border.color: "#38bdf8"
                                        border.width: 1

                                        DesktopRemoteImage {
                                            id: tab2AvImg
                                            anchors.fill: parent
                                            anchors.margins: 1
                                            decodeWidth: 96
                                            decodeHeight: 96
                                            imageUrl: modelData.avatar_url || ""
                                            fillMode: Image.PreserveAspectCrop
                                        }

                                        Text {
                                            anchors.centerIn: parent
                                            visible: tab2AvImg.status !== Image.Ready && !tab2AvImg.loadingActive
                                            text: (modelData.online_id && modelData.online_id.length > 0)
                                                  ? modelData.online_id.charAt(0).toUpperCase()
                                                  : "P"
                                            font.bold: true
                                            font.pixelSize: 16
                                            color: "#ffffff"
                                        }
                                    }

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 3

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 6

                                            Text {
                                                text: (modelData.online_id || modelData.account_id)
                                                      + (modelData.region !== "" ? "  [" + modelData.region + "]" : "")
                                                font.bold: true
                                                font.pixelSize: 15
                                                color: "#ffffff"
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
                                                font.pixelSize: 12
                                                color: modelData.online_status === "online" ? "#34d399" : "#94a3b8"
                                            }
                                        }

                                        Text {
                                            text: "账号 ID：" + modelData.account_id
                                                  + (modelData.expiry !== "" ? "   ·   凭证有效期至：" + modelData.expiry : "")
                                                  + (modelData.has_app_auth ? "   ·   已同步历史权限" : "   ·   未同步历史权限")
                                            font.pixelSize: 11
                                            color: "#94a3b8"
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                        }
                                    }

                                    DesktopButton {
                                        visible: !modelData.is_active
                                        text: "切换为此账号"
                                        highlighted: true
                                        onClicked: Chiaki.switchPsnAccount(modelData.account_id)
                                    }

                                    DesktopButton {
                                        visible: modelData.is_active
                                        text: "刷新数据"
                                        onClicked: {
                                            Chiaki.refreshPsnHosts();
                                            Chiaki.refreshPsnPlayHistory(true);
                                        }
                                    }

                                    DesktopButton {
                                        text: "移除"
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

                        Item { implicitHeight: 20 }
                    }
                }
            }
        }
    }

    // ====================================================================
    // Bottom Account Switcher Upward Popover Drawer
    // ====================================================================
    MouseArea {
        anchors.fill: parent
        z: 95
        visible: homeView.accountMenuOpen
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onPressed: homeView.closeAccountMenu()
    }

    Rectangle {
        id: acctSwitcherPopup
        z: 100
        visible: homeView.accountMenuOpen
        x: 16
        y: Math.max(16, homeView.height - height - 118)
        width: Math.max(242, sidebarPanel.width - 32)
        height: acctPopCol.implicitHeight + 16
        radius: 12
        color: "#f00b1834"
        border.color: "#3b82f6"
        border.width: 1

        opacity: visible ? 1.0 : 0.0
        scale: visible ? 1.0 : 0.96
        transformOrigin: Item.BottomLeft
        Behavior on opacity { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }
        Behavior on scale { NumberAnimation { duration: 170; easing.type: Easing.OutCubic } }

        ColumnLayout {
            id: acctPopCol
            anchors.fill: parent
            anchors.margins: 8
            spacing: 4

            Text {
                Layout.fillWidth: true
                Layout.leftMargin: 6
                Layout.topMargin: 2
                Layout.bottomMargin: 2
                text: "切换 PSN 账户"
                font.bold: true
                font.pixelSize: 11
                color: "#93c5fd"
            }

            Repeater {
                model: Chiaki.psnAccounts

                delegate: Rectangle {
                    id: popAcctRow
                    Layout.fillWidth: true
                    implicitHeight: 46
                    radius: 8
                    activeFocusOnTab: true
                    color: modelData.is_active
                           ? "#90173a75"
                           : (popRowHover.hovered ? "#70142a52" : "transparent")
                    border.width: activeFocus ? 2 : 0
                    border.color: "#bae6fd"

                    HoverHandler { id: popRowHover; cursorShape: Qt.PointingHandCursor }

                    MouseArea {
                        anchors.fill: parent
                        onClicked: {
                            if (!modelData.is_active)
                                Chiaki.switchPsnAccount(modelData.account_id);
                            homeView.closeAccountMenu();
                        }
                    }

                    Keys.onReturnPressed: (event) => {
                        if (!modelData.is_active)
                            Chiaki.switchPsnAccount(modelData.account_id);
                        homeView.closeAccountMenu();
                        event.accepted = true;
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 8
                        anchors.rightMargin: 6
                        spacing: 8

                        Rectangle {
                            implicitWidth: 28
                            implicitHeight: 28
                            radius: 6
                            color: "#0070f3"

                            DesktopRemoteImage {
                                id: popAv
                                anchors.fill: parent
                                anchors.margins: 1
                                decodeWidth: 64
                                decodeHeight: 64
                                imageUrl: modelData.avatar_url || ""
                                fillMode: Image.PreserveAspectCrop
                            }

                            Text {
                                anchors.centerIn: parent
                                visible: popAv.status !== Image.Ready && !popAv.loadingActive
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
                                    font.pixelSize: 12
                                    color: "#ffffff"
                                    elide: Text.ElideRight
                                    Layout.maximumWidth: Math.max(60, acctSwitcherPopup.width - 135)
                                }

                                Image {
                                    visible: Boolean(modelData.is_plus)
                                    source: "qrc:/desktop/icons/playstation-plus.svg"
                                    sourceSize: Qt.size(13, 13)
                                    Layout.preferredWidth: 13
                                    Layout.preferredHeight: 13
                                }
                            }

                            Text {
                                text: modelData.is_active ? "当前使用中" : "点击切换账号"
                                font.pixelSize: 10
                                color: modelData.is_active ? "#34d399" : "#94a3b8"
                            }
                        }

                        DesktopButton {
                            flat: true
                            hPadding: 4
                            vPadding: 4
                            implicitWidth: 24
                            implicitHeight: 24
                            iconSource: "qrc:/desktop/icons/close.svg"
                            iconSize: 12
                            ToolTip.visible: hovered
                            ToolTip.text: "移除此账号"
                            onClicked: {
                                const aid = modelData.account_id;
                                const oid = modelData.online_id || aid;
                                homeView.closeAccountMenu();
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

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 1
                color: "#223966"
            }

            DesktopButton {
                Layout.fillWidth: true
                highlighted: true
                implicitHeight: 34
                text: "添加新 PSN 账号"
                iconSource: "qrc:/desktop/icons/plus.svg"
                onClicked: homeView.startPsnSignIn()
            }
        }
    }

    // ====================================================================
    // Host Card Action Menu Popup
    // ====================================================================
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
        width: 170
        height: menuCol.implicitHeight + 12
        radius: 10
        color: "#ee0b1834"
        border.color: "#3b82f6"
        border.width: 1

        ColumnLayout {
            id: menuCol
            anchors.fill: parent
            anchors.margins: 6
            spacing: 4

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
