import QtQuick
import QtQuick.Layouts
import QtQuick.Controls

import org.streetpea.chiaking

FocusScope {
    id: friendPage
    focus: true

    property string gameFilter: "all" // all | platinum
    property string gameSearch: ""

    readonly property var friendSummary: Chiaki.psnFriendProfile && Chiaki.psnFriendProfile.onlineId
                                         ? Chiaki.psnFriendProfile
                                         : (Chiaki.psnSelectedFriend || {})
    readonly property bool isOnline: Boolean(friendSummary.isOnline)
    readonly property string playingGame: friendSummary.playingGame || ""
    readonly property bool canJoin: Boolean(Chiaki.psnSelectedFriend && Chiaki.psnSelectedFriend.canJoin)
    readonly property string platform: friendSummary.platform || ""

    readonly property var filteredGames: {
        const list = Chiaki.psnFriendGames || [];
        const q = gameSearch.trim().toLowerCase();
        let out = [];
        for (let i = 0; i < list.length; ++i) {
            const g = list[i];
            if (gameFilter === "platinum" && (g.earnedPlatinum || 0) <= 0)
                continue;
            if (q !== "" && (g.name || "").toLowerCase().indexOf(q) < 0)
                continue;
            out.push(g);
        }
        return out;
    }

    function openFriendGameTrophies(gameItem) {
        let g = Object.assign({}, gameItem);
        g.ownerLabel = friendPage.friendSummary.onlineId || "";
        Chiaki.openGameTrophies(g);
        root.showGameTrophiesDialog();
    }

    StackView.onActivated: {
        gameFilter = "all";
        gameSearch = "";
        Qt.callLater(() => {
            if (backBtn)
                backBtn.forceActiveFocus(Qt.TabFocusReason);
        });
    }

    Keys.onEscapePressed: (event) => {
        root.closeDialog();
        event.accepted = true;
    }

    // PlayStation Midnight Blue Gradient Background
    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#050b18" }
            GradientStop { position: 0.5; color: "#0a1733" }
            GradientStop { position: 1.0; color: "#061026" }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Top Bar
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 56
            color: "#b008132b"

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                color: "#22375f"
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 18
                anchors.rightMargin: 18
                spacing: 12

                DesktopButton {
                    id: backBtn
                    text: "返回"
                    iconSource: "qrc:/desktop/icons/arrow-left.svg"
                    hPadding: 12
                    implicitHeight: 34
                    onClicked: root.closeDialog()
                }

                Rectangle {
                    width: 1
                    height: 20
                    color: "#294170"
                }

                Text {
                    text: (friendPage.friendSummary.onlineId || "好友") + " · 个人资料与游戏奖杯"
                    font.bold: true
                    font.pixelSize: 15
                    color: "#f3f4f6"
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                }

                Text {
                    visible: Chiaki.psnFriendProfileLoading
                    text: "正在同步资料与奖杯..."
                    font.pixelSize: 12
                    color: "#60a5fa"
                }

                DesktopButton {
                    text: "刷新"
                    iconSource: "qrc:/desktop/icons/refresh.svg"
                    enabled: !Chiaki.psnFriendProfileLoading
                    hPadding: 12
                    implicitHeight: 32
                    onClicked: Chiaki.openFriendProfile(Chiaki.psnSelectedFriend, true)
                }
            }
        }

        // Scrollable Body
        Flickable {
            id: profileFlick
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: width
            contentHeight: profileCol.implicitHeight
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
                    const maxY = Math.max(0, profileFlick.contentHeight - profileFlick.height);
                    if (maxY <= 0)
                        return;
                    const dy = wheel.pixelDelta.y !== 0 ? wheel.pixelDelta.y : (wheel.angleDelta.y / 120.0) * 96;
                    profileFlick.contentY = Math.max(0, Math.min(maxY, profileFlick.contentY - dy));
                    wheel.accepted = true;
                }
            }

            ColumnLayout {
                id: profileCol
                width: profileFlick.width
                spacing: 14

                Item { implicitHeight: 4 }

                // ========================================================
                // Friend Profile Hero Card
                // ========================================================
                Rectangle {
                    Layout.fillWidth: true
                    Layout.leftMargin: 20
                    Layout.rightMargin: 20
                    implicitHeight: heroRow.implicitHeight + 32
                    radius: 14
                    gradient: Gradient {
                        GradientStop { position: 0.0; color: "#a8112550" }
                        GradientStop { position: 1.0; color: "#9009142c" }
                    }
                    border.color: friendPage.canJoin ? "#22d3ee" : (friendPage.isOnline ? "#2e5cab" : "#243b6b")
                    border.width: 1

                    RowLayout {
                        id: heroRow
                        anchors.fill: parent
                        anchors.margins: 16
                        spacing: 16

                        // Avatar + Online Dot
                        Item {
                            Layout.preferredWidth: 78
                            Layout.preferredHeight: 78
                            Layout.alignment: Qt.AlignTop

                            Rectangle {
                                anchors.fill: parent
                                radius: 14
                                color: "#09142b"
                                border.width: 2
                                border.color: friendPage.isOnline ? "#22c55e" : "#334155"
                                clip: true

                                DesktopRemoteImage {
                                    id: heroAvatarImg
                                    anchors.fill: parent
                                    decodeWidth: 160
                                    decodeHeight: 160
                                    imageUrl: friendPage.friendSummary.avatarUrl || ""
                                    fillMode: Image.PreserveAspectCrop
                                }

                                Text {
                                    anchors.centerIn: parent
                                    visible: heroAvatarImg.status !== Image.Ready && !heroAvatarImg.loadingActive
                                    text: (friendPage.friendSummary.onlineId || "?").substring(0, 1).toUpperCase()
                                    font.bold: true
                                    font.pixelSize: 28
                                    color: "#93c5fd"
                                }
                            }

                            Rectangle {
                                width: 16
                                height: 16
                                radius: 8
                                anchors.right: parent.right
                                anchors.bottom: parent.bottom
                                color: friendPage.isOnline ? "#22c55e" : "#64748b"
                                border.width: 2
                                border.color: "#09142b"
                            }
                        }

                        // Profile Details
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 7

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8

                                Text {
                                    text: friendPage.friendSummary.onlineId || "未知玩家"
                                    font.bold: true
                                    font.pixelSize: 20
                                    color: "#ffffff"
                                }

                                Image {
                                    visible: Boolean(friendPage.friendSummary.isPlus)
                                    source: "qrc:/desktop/icons/playstation-plus.svg"
                                    sourceSize.width: 17
                                    sourceSize.height: 17
                                    Layout.preferredWidth: 17
                                    Layout.preferredHeight: 17
                                    smooth: true
                                }

                                Rectangle {
                                    visible: Boolean(friendPage.friendSummary.isOfficiallyVerified)
                                    implicitWidth: verTxt.implicitWidth + 10
                                    implicitHeight: 20
                                    radius: 4
                                    color: "#1e3a8a"
                                    border.width: 1
                                    border.color: "#60a5fa"

                                    Text {
                                        id: verTxt
                                        anchors.centerIn: parent
                                        text: "官方认证"
                                        font.bold: true
                                        font.pixelSize: 10
                                        color: "#bfdbfe"
                                    }
                                }

                                Rectangle {
                                    visible: friendPage.platform !== ""
                                    implicitWidth: heroPlatTxt.implicitWidth + 10
                                    implicitHeight: 20
                                    radius: 4
                                    color: "#223b6e"

                                    Text {
                                        id: heroPlatTxt
                                        anchors.centerIn: parent
                                        text: friendPage.platform
                                        font.bold: true
                                        font.pixelSize: 10
                                        color: "#dbeafe"
                                    }
                                }

                                Rectangle {
                                    implicitWidth: statusPillTxt.implicitWidth + 12
                                    implicitHeight: 20
                                    radius: 10
                                    color: friendPage.canJoin ? "#0e4d5e"
                                           : (friendPage.playingGame !== "" ? "#163b6e"
                                              : (friendPage.isOnline ? "#133a2a" : "#1e293b"))

                                    Text {
                                        id: statusPillTxt
                                        anchors.centerIn: parent
                                        text: friendPage.canJoin ? "可加入对局"
                                              : (friendPage.playingGame !== "" ? "游戏中"
                                                 : (friendPage.isOnline ? "在线" : "离线"))
                                        font.bold: true
                                        font.pixelSize: 10
                                        color: friendPage.canJoin ? "#5eead4"
                                               : (friendPage.playingGame !== "" ? "#38bdf8"
                                                  : (friendPage.isOnline ? "#4ade80" : "#94a3b8"))
                                    }
                                }

                                Item { Layout.fillWidth: true }
                            }

                            // Real name / Languages / Account ID
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 14
                                visible: (friendPage.friendSummary.realName || "") !== ""
                                         || (friendPage.friendSummary.languagesText || "") !== ""
                                         || (!Chiaki.settings.streamerMode && (friendPage.friendSummary.accountId || "") !== "")

                                Text {
                                    visible: (friendPage.friendSummary.realName || "") !== ""
                                    text: "真实姓名：" + (friendPage.friendSummary.realName || "")
                                    font.pixelSize: 12
                                    color: "#cbd5e1"
                                }

                                Text {
                                    visible: (friendPage.friendSummary.languagesText || "") !== ""
                                    text: "常用语言：" + (friendPage.friendSummary.languagesText || "")
                                    font.pixelSize: 12
                                    color: "#94a3b8"
                                }

                                Text {
                                    visible: !Chiaki.settings.streamerMode && (friendPage.friendSummary.accountId || "") !== ""
                                    text: "PSN ID：" + (friendPage.friendSummary.accountId || "")
                                    font.pixelSize: 11
                                    color: "#64748b"
                                }
                            }

                            // Bio (About Me)
                            Text {
                                Layout.fillWidth: true
                                visible: (friendPage.friendSummary.aboutMe || "") !== ""
                                text: friendPage.friendSummary.aboutMe || ""
                                wrapMode: Text.WordWrap
                                font.pixelSize: 12
                                color: "#dbeafe"
                            }

                            // Current Activity / Last Online Strip
                            Rectangle {
                                Layout.fillWidth: true
                                implicitHeight: Math.max(46, actRow.implicitHeight + 14)
                                radius: 10
                                color: "#80071226"
                                border.width: 1
                                border.color: "#1e3766"

                                RowLayout {
                                    id: actRow
                                    anchors.fill: parent
                                    anchors.margins: 8
                                    spacing: 10

                                    Rectangle {
                                        visible: friendPage.playingGame !== ""
                                        Layout.preferredWidth: 36
                                        Layout.preferredHeight: 36
                                        radius: 6
                                        color: "#09142b"
                                        border.color: "#2b4675"
                                        clip: true

                                        DesktopRemoteImage {
                                            id: heroGameImg
                                            anchors.fill: parent
                                            decodeWidth: 80
                                            decodeHeight: 80
                                            imageUrl: friendPage.friendSummary.gameIconUrl || ""
                                            fillMode: Image.PreserveAspectCrop
                                        }

                                        Text {
                                            anchors.centerIn: parent
                                            visible: heroGameImg.status !== Image.Ready && !heroGameImg.loadingActive
                                            text: friendPage.playingGame.substring(0, 2).toUpperCase()
                                            font.bold: true
                                            font.pixelSize: 11
                                            color: "#93c5fd"
                                        }
                                    }

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 2

                                        Text {
                                            Layout.fillWidth: true
                                            text: friendPage.playingGame !== ""
                                                  ? ("正在游玩：" + friendPage.playingGame)
                                                  : (friendPage.isOnline
                                                     ? "当前在线空闲"
                                                     : ((friendPage.friendSummary.lastOnlineText || "") !== ""
                                                        ? ("最后在线：" + friendPage.friendSummary.lastOnlineText)
                                                        : "当前离线"))
                                            font.bold: friendPage.playingGame !== ""
                                            font.pixelSize: 12
                                            color: friendPage.playingGame !== "" ? "#f8fafc" : "#94a3b8"
                                            elide: Text.ElideRight
                                        }

                                        Text {
                                            Layout.fillWidth: true
                                            visible: (friendPage.friendSummary.gameStatus || "") !== ""
                                            text: friendPage.friendSummary.gameStatus || ""
                                            font.pixelSize: 11
                                            color: "#7dd3fc"
                                            elide: Text.ElideRight
                                        }
                                    }

                                    DesktopButton {
                                        visible: friendPage.playingGame !== ""
                                        text: "PS 商店"
                                        iconSource: "qrc:/desktop/icons/store.svg"
                                        hPadding: 10
                                        implicitHeight: 30
                                        font.pixelSize: 12
                                        onClicked: Chiaki.jumpToPsnStoreForGame({
                                            name: friendPage.playingGame,
                                            titleId: friendPage.friendSummary.gameTitleId || "",
                                            imageUrl: friendPage.friendSummary.gameIconUrl || ""
                                        })
                                    }

                                    DesktopButton {
                                        visible: friendPage.canJoin
                                        text: "加入并串流"
                                        iconSource: "qrc:/desktop/icons/play.svg"
                                        highlighted: true
                                        hPadding: 12
                                        implicitHeight: 30
                                        font.pixelSize: 12
                                        enabled: !Chiaki.psnJoinInProgress
                                        onClicked: Chiaki.joinFriendGame(Chiaki.psnSelectedFriend, true)
                                    }

                                    DesktopButton {
                                        visible: friendPage.canJoin
                                        text: "仅通知 PS5 加入"
                                        hPadding: 10
                                        implicitHeight: 30
                                        font.pixelSize: 12
                                        enabled: !Chiaki.psnJoinInProgress
                                        onClicked: Chiaki.joinFriendGame(Chiaki.psnSelectedFriend, false)
                                    }
                                }
                            }

                            // Trophy Summary Bar
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 12
                                visible: !Chiaki.psnFriendTrophiesPrivate
                                         && ((Chiaki.psnFriendTrophySummary.trophyLevel || 0) > 0
                                             || (Chiaki.psnFriendTrophySummary.total || 0) > 0)

                                Rectangle {
                                    implicitWidth: fLvlTxt.implicitWidth + 14
                                    implicitHeight: 22
                                    radius: 11
                                    color: "#0e3b73"
                                    border.color: "#38bdf8"
                                    border.width: 1

                                    Text {
                                        id: fLvlTxt
                                        anchors.centerIn: parent
                                        text: "奖杯等级 " + (Chiaki.psnFriendTrophySummary.trophyLevel || 0)
                                              + " (" + (Chiaki.psnFriendTrophySummary.progress || 0) + "%)"
                                        font.bold: true
                                        font.pixelSize: 11
                                        color: "#ffffff"
                                    }
                                }

                                Repeater {
                                    model: [
                                        { icon: "qrc:/desktop/images/trophy-platinum.png", count: Chiaki.psnFriendTrophySummary.platinum || 0, color: "#60a5fa" },
                                        { icon: "qrc:/desktop/images/trophy-gold.png",     count: Chiaki.psnFriendTrophySummary.gold || 0,     color: "#fbbf24" },
                                        { icon: "qrc:/desktop/images/trophy-silver.png",   count: Chiaki.psnFriendTrophySummary.silver || 0,   color: "#cbd5e1" },
                                        { icon: "qrc:/desktop/images/trophy-bronze.png",   count: Chiaki.psnFriendTrophySummary.bronze || 0,   color: "#d97706" }
                                    ]
                                    delegate: RowLayout {
                                        spacing: 4
                                        Image {
                                            source: modelData.icon
                                            Layout.preferredWidth: 15
                                            Layout.preferredHeight: 15
                                            fillMode: Image.PreserveAspectFit
                                            smooth: true
                                        }
                                        Text {
                                            text: String(modelData.count)
                                            font.bold: true
                                            font.pixelSize: 12
                                            color: modelData.color
                                        }
                                    }
                                }

                                Text {
                                    text: "共 " + (Chiaki.psnFriendTrophySummary.total || 0) + " 个奖杯"
                                    font.pixelSize: 11
                                    color: "#94a3b8"
                                }
                            }
                        }
                    }
                }

                // Join Feedback Banner (when triggered from profile hero card)
                Rectangle {
                    Layout.fillWidth: true
                    Layout.leftMargin: 20
                    Layout.rightMargin: 20
                    visible: Chiaki.psnJoinStatusMessage !== ""
                    implicitHeight: profJoinRow.implicitHeight + 16
                    radius: 10
                    color: Chiaki.psnJoinStatusError ? "#88321922" : "#880f2e4f"
                    border.width: 1
                    border.color: Chiaki.psnJoinStatusError ? "#b91c1c" : "#2563eb"

                    RowLayout {
                        id: profJoinRow
                        anchors.fill: parent
                        anchors.margins: 8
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

                // Error Banner
                Rectangle {
                    Layout.fillWidth: true
                    Layout.leftMargin: 20
                    Layout.rightMargin: 20
                    visible: Chiaki.psnFriendProfileError !== ""
                    implicitHeight: profErrRow.implicitHeight + 18
                    radius: 10
                    color: "#882b1d22"
                    border.color: "#991b1b"

                    RowLayout {
                        id: profErrRow
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 10

                        Text {
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            text: "拉取好友资料失败：" + Chiaki.psnFriendProfileError
                            font.pixelSize: 12
                            color: "#fca5a5"
                        }

                        DesktopButton {
                            text: "重试"
                            implicitHeight: 28
                            onClicked: Chiaki.openFriendProfile(Chiaki.psnSelectedFriend, true)
                        }
                    }
                }

                // Trophy Privacy Card
                Rectangle {
                    Layout.fillWidth: true
                    Layout.leftMargin: 20
                    Layout.rightMargin: 20
                    visible: !Chiaki.psnFriendProfileLoading && Chiaki.psnFriendTrophiesPrivate
                             && Chiaki.psnFriendGames.length === 0
                    implicitHeight: 110
                    radius: 12
                    color: "#800a1632"
                    border.color: "#2b4678"
                    border.width: 1

                    ColumnLayout {
                        anchors.centerIn: parent
                        spacing: 6

                        Text {
                            Layout.alignment: Qt.AlignCenter
                            text: "好友已设置奖杯隐私保护"
                            font.bold: true
                            font.pixelSize: 14
                            color: "#e2e8f0"
                        }

                        Text {
                            Layout.alignment: Qt.AlignCenter
                            text: "由于对方的 PSN 隐私设置限制，无法查看其奖杯等级与游戏记录。"
                            font.pixelSize: 12
                            color: "#94a3b8"
                        }
                    }
                }

                // Achievements Section Header + Filters
                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 20
                    Layout.rightMargin: 20
                    spacing: 10
                    visible: !Chiaki.psnFriendTrophiesPrivate || Chiaki.psnFriendGames.length > 0

                    Text {
                        text: "TA 的游戏奖杯 (" + Chiaki.psnFriendGames.length + ")"
                        font.bold: true
                        font.pixelSize: 15
                        color: "#ffffff"
                    }

                    DesktopButton {
                        text: "全部"
                        checked: friendPage.gameFilter === "all"
                        hPadding: 12
                        implicitHeight: 28
                        font.pixelSize: 12
                        onClicked: friendPage.gameFilter = "all"
                    }

                    DesktopButton {
                        text: "已白金"
                        checked: friendPage.gameFilter === "platinum"
                        hPadding: 12
                        implicitHeight: 28
                        font.pixelSize: 12
                        onClicked: friendPage.gameFilter = "platinum"
                    }

                    Item { Layout.fillWidth: true }

                    TextField {
                        visible: Chiaki.psnFriendGames.length > 0
                        Layout.preferredWidth: 220
                        implicitHeight: 30
                        placeholderText: "搜索好友游玩的游戏..."
                        text: friendPage.gameSearch
                        onTextChanged: friendPage.gameSearch = text
                        activeFocusOnTab: true
                        font.pixelSize: 12
                        color: "#f3f4f6"
                        placeholderTextColor: "#64748b"
                        leftPadding: 10
                        rightPadding: 10
                        background: Rectangle {
                            radius: 8
                            color: "#990d1b36"
                            border.width: activeFocus ? 2 : 1
                            border.color: activeFocus ? "#7dd3fc" : "#2d4c80"
                        }
                    }
                }

                // Games Loading Card
                Rectangle {
                    Layout.fillWidth: true
                    Layout.leftMargin: 20
                    Layout.rightMargin: 20
                    visible: Chiaki.psnFriendProfileLoading && Chiaki.psnFriendGames.length === 0
                    implicitHeight: 150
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
                            text: "正在加载好友的奖杯与游戏列表..."
                            font.bold: true
                            font.pixelSize: 13
                            color: "#e2e8f0"
                        }
                    }
                }

                // Empty Games State
                Text {
                    Layout.fillWidth: true
                    Layout.leftMargin: 20
                    Layout.rightMargin: 20
                    visible: !Chiaki.psnFriendProfileLoading && !Chiaki.psnFriendTrophiesPrivate
                             && Chiaki.psnFriendProfileError === "" && friendPage.filteredGames.length === 0
                    text: Chiaki.psnFriendGames.length === 0
                          ? "该好友暂无公开的游戏奖杯记录。"
                          : "没有符合当前筛选条件的游戏。"
                    font.pixelSize: 12
                    color: "#94a3b8"
                }

                // Friend Game Achievement Cards Grid
                Flow {
                    id: friendGamesFlow
                    Layout.fillWidth: true
                    Layout.leftMargin: 20
                    Layout.rightMargin: 20
                    spacing: 12
                    visible: friendPage.filteredGames.length > 0

                    readonly property int cols: width >= 940 ? 3 : (width >= 580 ? 2 : 1)
                    readonly property real cardWidth: Math.max(260, Math.floor((width - spacing * (cols - 1)) / cols))

                    Repeater {
                        model: friendPage.filteredGames

                        delegate: Rectangle {
                            id: fgCard
                            required property var modelData
                            width: friendGamesFlow.cardWidth
                            implicitHeight: 112
                            radius: 12
                            color: fgHover.hovered || activeFocus ? "#9e142954" : "#800b1733"
                            border.width: activeFocus ? 2 : 1
                            border.color: activeFocus ? "#bae6fd" : (fgHover.hovered ? "#38bdf8" : "#243b6b")
                            activeFocusOnTab: true
                            scale: activeFocus ? 1.015 : (fgHover.hovered ? 1.008 : 1.0)
                            Behavior on scale { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }

                            HoverHandler { id: fgHover; cursorShape: Qt.PointingHandCursor }

                            MouseArea {
                                anchors.fill: parent
                                onClicked: friendPage.openFriendGameTrophies(fgCard.modelData)
                            }

                            Keys.onReturnPressed: (event) => {
                                friendPage.openFriendGameTrophies(fgCard.modelData);
                                event.accepted = true;
                            }
                            Keys.onSpacePressed: (event) => {
                                friendPage.openFriendGameTrophies(fgCard.modelData);
                                event.accepted = true;
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.margins: 12
                                spacing: 12

                                Rectangle {
                                    Layout.preferredWidth: 72
                                    Layout.preferredHeight: 72
                                    radius: 8
                                    color: "#070f21"
                                    border.color: "#2b4675"
                                    clip: true

                                    DesktopRemoteImage {
                                        anchors.fill: parent
                                        anchors.margins: 1
                                        decodeWidth: 160
                                        decodeHeight: 160
                                        imageUrl: fgCard.modelData.imageUrl || ""
                                        fillMode: Image.PreserveAspectCrop
                                    }
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    spacing: 5

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 6

                                        Text {
                                            Layout.fillWidth: true
                                            text: fgCard.modelData.name || "未知游戏"
                                            font.bold: true
                                            font.pixelSize: 13
                                            color: "#ffffff"
                                            elide: Text.ElideRight
                                        }

                                        Rectangle {
                                            visible: (fgCard.modelData.platform || "") !== ""
                                            implicitWidth: fgPlatTxt.implicitWidth + 8
                                            implicitHeight: 17
                                            radius: 4
                                            color: "#1e3a6e"

                                            Text {
                                                id: fgPlatTxt
                                                anchors.centerIn: parent
                                                text: fgCard.modelData.platform || ""
                                                font.bold: true
                                                font.pixelSize: 9
                                                color: "#93c5fd"
                                            }
                                        }

                                        Rectangle {
                                            implicitWidth: fgStoreTxt.implicitWidth + 10
                                            implicitHeight: 17
                                            radius: 4
                                            color: fgStoreHover.hovered ? "#1d4ed8" : "#152b54"
                                            border.width: 1
                                            border.color: fgStoreHover.hovered ? "#60a5fa" : "#2d4c80"

                                            HoverHandler { id: fgStoreHover; cursorShape: Qt.PointingHandCursor }
                                            MouseArea {
                                                anchors.fill: parent
                                                onClicked: Chiaki.jumpToPsnStoreForGame(fgCard.modelData)
                                            }

                                            Text {
                                                id: fgStoreTxt
                                                anchors.centerIn: parent
                                                text: "PS 商店"
                                                font.bold: true
                                                font.pixelSize: 9
                                                color: "#bae6fd"
                                            }
                                        }
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        visible: (fgCard.modelData.playDurationSeconds || 0) > 0
                                                 || (fgCard.modelData.playCount || 0) > 0
                                                 || (fgCard.modelData.lastPlayedText || "") !== ""
                                        text: {
                                            const hasPlay = (fgCard.modelData.playDurationSeconds || 0) > 0 || (fgCard.modelData.playCount || 0) > 0;
                                            let parts = [];
                                            if (hasPlay && (fgCard.modelData.playDurationText || "") !== "")
                                                parts.push(fgCard.modelData.playDurationText);
                                            if ((fgCard.modelData.playCount || 0) > 0)
                                                parts.push(fgCard.modelData.playCount + " 次");
                                            if ((fgCard.modelData.lastPlayedText || "") !== "")
                                                parts.push((hasPlay ? "" : "更新 ") + fgCard.modelData.lastPlayedText);
                                            return parts.join(" · ");
                                        }
                                        font.pixelSize: 11
                                        color: "#94a3b8"
                                        elide: Text.ElideRight
                                    }

                                    RowLayout {
                                        visible: Boolean(fgCard.modelData.hasTrophies)
                                        Layout.fillWidth: true
                                        spacing: 8

                                        Text {
                                            text: (fgCard.modelData.earnedTotal || 0) + " / " + (fgCard.modelData.definedTotal || 0)
                                                  + " · " + (fgCard.modelData.trophyProgress || 0) + "%"
                                            font.bold: true
                                            font.pixelSize: 11
                                            color: "#7dd3fc"
                                        }

                                        Item { Layout.fillWidth: true }

                                        Repeater {
                                            model: [
                                                { icon: "qrc:/desktop/images/trophy-platinum.png", count: fgCard.modelData.earnedPlatinum || 0, color: "#60a5fa" },
                                                { icon: "qrc:/desktop/images/trophy-gold.png",     count: fgCard.modelData.earnedGold || 0,     color: "#fbbf24" },
                                                { icon: "qrc:/desktop/images/trophy-silver.png",   count: fgCard.modelData.earnedSilver || 0,   color: "#cbd5e1" },
                                                { icon: "qrc:/desktop/images/trophy-bronze.png",   count: fgCard.modelData.earnedBronze || 0,   color: "#d97706" }
                                            ]
                                            delegate: RowLayout {
                                                visible: modelData.count > 0
                                                spacing: 2
                                                Image {
                                                    source: modelData.icon
                                                    Layout.preferredWidth: 12
                                                    Layout.preferredHeight: 12
                                                    fillMode: Image.PreserveAspectFit
                                                    smooth: true
                                                }
                                                Text {
                                                    text: String(modelData.count)
                                                    font.bold: true
                                                    font.pixelSize: 10
                                                    color: modelData.color
                                                }
                                            }
                                        }
                                    }

                                    Rectangle {
                                        visible: Boolean(fgCard.modelData.hasTrophies)
                                        Layout.fillWidth: true
                                        implicitHeight: 5
                                        radius: 2.5
                                        color: "#09142b"

                                        Rectangle {
                                            width: Math.max(0, Math.min(parent.width, parent.width * (fgCard.modelData.trophyProgress || 0) / 100))
                                            height: parent.height
                                            radius: 2.5
                                            color: (fgCard.modelData.trophyProgress || 0) >= 100 ? "#34d399" : "#0ea5e9"
                                        }
                                    }

                                    Text {
                                        visible: !Boolean(fgCard.modelData.hasTrophies)
                                        text: "暂无关联奖杯组"
                                        font.pixelSize: 11
                                        color: "#64748b"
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
