import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import QtQuick.Window

import org.streetpea.chiaking

Item {
    id: trophyPage

    property string selectedGroupId: "all"
    property string statusFilter: "all" // "all" | "earned" | "unearned"

    readonly property var gameInfo: Chiaki.psnSelectedGame || ({})
    readonly property var rawGroups: Chiaki.psnTitleTrophyGroups || []
    readonly property var rawTrophies: Chiaki.psnTitleTrophies || []

    readonly property var filteredTrophies: {
        const list = rawTrophies || [];
        const out = [];
        for (let i = 0; i < list.length; ++i) {
            const t = list[i];
            if (selectedGroupId !== "all" && (t.trophyGroupId || "default") !== selectedGroupId)
                continue;
            const earned = Boolean(t.earned);
            if (statusFilter === "earned" && !earned)
                continue;
            if (statusFilter === "unearned" && earned)
                continue;
            out.push(t);
        }
        return out;
    }

    readonly property int earnedCountInGroup: {
        const list = rawTrophies || [];
        let c = 0;
        for (let i = 0; i < list.length; ++i) {
            if (selectedGroupId !== "all" && (list[i].trophyGroupId || "default") !== selectedGroupId)
                continue;
            if (list[i].earned)
                c++;
        }
        return c;
    }

    readonly property int totalCountInGroup: {
        const list = rawTrophies || [];
        let c = 0;
        for (let i = 0; i < list.length; ++i) {
            if (selectedGroupId !== "all" && (list[i].trophyGroupId || "default") !== selectedGroupId)
                continue;
            c++;
        }
        return c;
    }

    function trophyGradeColor(type) {
        switch ((type || "").toLowerCase()) {
        case "platinum": return "#60a5fa";
        case "gold":     return "#fbbf24";
        case "silver":   return "#cbd5e1";
        case "bronze":   return "#d97706";
        default:         return "#9ca3af";
        }
    }

    function trophyGradeBg(type) {
        switch ((type || "").toLowerCase()) {
        case "platinum": return "#172554";
        case "gold":     return "#422006";
        case "silver":   return "#1e293b";
        case "bronze":   return "#451a03";
        default:         return "#1f2937";
        }
    }

    function trophyGradeIcon(type) {
        switch ((type || "").toLowerCase()) {
        case "platinum": return "qrc:/desktop/images/trophy-platinum.png";
        case "gold":     return "qrc:/desktop/images/trophy-gold.png";
        case "silver":   return "qrc:/desktop/images/trophy-silver.png";
        case "bronze":   return "qrc:/desktop/images/trophy-bronze.png";
        default:         return "";
        }
    }

    StackView.onActivated: {
        selectedGroupId = "all";
        statusFilter = "all";
        Qt.callLater(() => {
            if (backBtn)
                backBtn.forceActiveFocus(Qt.TabFocusReason);
        });
    }

    Keys.onEscapePressed: (event) => {
        root.closeDialog();
        event.accepted = true;
    }

    Rectangle {
        anchors.fill: parent
        color: "#030712"
    }

    Image {
        anchors.fill: parent
        source: "qrc:/desktop/images/main-bg.png"
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        smooth: true
        opacity: 0.9
    }

    Rectangle {
        anchors.fill: parent
        color: "#62040a1c"
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Top Navigation Bar
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 58
            color: "#8008132b"

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                color: "#2b4678"
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 20
                anchors.rightMargin: 20
                spacing: 12

                DesktopButton {
                    id: backBtn
                    flat: true
                    hPadding: 10
                    implicitHeight: 34
                    iconSource: "qrc:/desktop/icons/arrow-left.svg"
                    text: "返回"
                    onClicked: root.closeDialog()
                }

                Rectangle {
                    width: 1
                    height: 20
                    color: "#2b303a"
                }

                Text {
                    text: (trophyPage.gameInfo && trophyPage.gameInfo.ownerLabel)
                          ? (trophyPage.gameInfo.ownerLabel + " · 游戏成就与奖杯详情")
                          : "游戏成就与奖杯详情"
                    font.bold: true
                    font.pixelSize: 15
                    color: "#f3f4f6"
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                }

                RowLayout {
                    visible: Chiaki.psnTitleTrophyLoading
                    spacing: 8

                    DesktopLoadingDots {
                        width: 68
                        dotCount: 4
                        dotSize: 4
                        running: visible
                    }

                    Text {
                        text: "正在同步奖杯明细..."
                        font.pixelSize: 12
                        color: "#60a5fa"
                    }
                }

                DesktopButton {
                    text: "刷新奖杯"
                    iconSource: "qrc:/desktop/icons/refresh.svg"
                    enabled: !Chiaki.psnTitleTrophyLoading
                    hPadding: 10
                    implicitHeight: 30
                    onClicked: Chiaki.openGameTrophies(trophyPage.gameInfo, true)
                }
            }
        }

        // Game Overview Header Banner
        Rectangle {
            Layout.fillWidth: true
            Layout.leftMargin: 20
            Layout.rightMargin: 20
            Layout.topMargin: 16
            implicitHeight: bannerRow.implicitHeight + 28
            radius: 12
            color: "#8a0c1b3b"
            border.color: "#2d4c80"
            border.width: 1

            RowLayout {
                id: bannerRow
                anchors.fill: parent
                anchors.margins: 14
                spacing: 16

                Rectangle {
                    Layout.preferredWidth: 76
                    Layout.preferredHeight: 76
                    radius: 8
                    color: "#11141a"
                    border.color: "#2d3340"
                    border.width: 1

                    DesktopRemoteImage {
                        anchors.fill: parent
                        anchors.margins: 2
                        imageUrl: trophyPage.gameInfo.imageUrl || ""
                        fillMode: Image.PreserveAspectCrop
                    }

                    Text {
                        anchors.centerIn: parent
                        visible: !trophyPage.gameInfo.imageUrl
                        text: "游戏"
                        font.bold: true
                        font.pixelSize: 14
                        color: "#4b5563"
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Text {
                            text: trophyPage.gameInfo.name || "PlayStation 游戏"
                            font.bold: true
                            font.pixelSize: 18
                            color: "#f9fafb"
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }

                        Rectangle {
                            visible: (trophyPage.gameInfo.platform || "") !== ""
                            implicitWidth: platTxt.implicitWidth + 14
                            implicitHeight: 22
                            radius: 4
                            color: "#252b36"
                            border.color: "#363e4d"

                            Text {
                                id: platTxt
                                anchors.centerIn: parent
                                text: trophyPage.gameInfo.platform || ""
                                font.bold: true
                                font.pixelSize: 11
                                color: "#93c5fd"
                            }
                        }
                    }

                    Flow {
                        Layout.fillWidth: true
                        spacing: 16

                        Text {
                            text: "累计游玩：" + (trophyPage.gameInfo.playDurationText || "暂无数据")
                            font.pixelSize: 12
                            color: "#d1d5db"
                        }

                        Text {
                            visible: (trophyPage.gameInfo.playCount || 0) > 0
                            text: "启动次数：" + (trophyPage.gameInfo.playCount || 0) + " 次"
                            font.pixelSize: 12
                            color: "#9ca3af"
                        }

                        Text {
                            visible: (trophyPage.gameInfo.lastPlayedText || "") !== ""
                            text: "最近游玩：" + (trophyPage.gameInfo.lastPlayedText || "")
                            font.pixelSize: 12
                            color: "#9ca3af"
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12

                        Rectangle {
                            Layout.preferredWidth: 180
                            implicitHeight: 7
                            radius: 3.5
                            color: "#11141a"

                            Rectangle {
                                width: {
                                    const pct = trophyPage.totalCountInGroup > 0
                                        ? Math.round(trophyPage.earnedCountInGroup * 100 / trophyPage.totalCountInGroup)
                                        : (trophyPage.gameInfo.trophyProgress || 0);
                                    return Math.max(0, Math.min(parent.width, parent.width * pct / 100));
                                }
                                height: parent.height
                                radius: 3.5
                                color: "#0078d4"
                            }
                        }

                        Text {
                            text: {
                                if (trophyPage.totalCountInGroup > 0) {
                                    const pct = Math.round(trophyPage.earnedCountInGroup * 100 / trophyPage.totalCountInGroup);
                                    return pct + "%  (" + trophyPage.earnedCountInGroup + " / " + trophyPage.totalCountInGroup + ")";
                                }
                                return (trophyPage.gameInfo.trophyProgress || 0) + "%";
                            }
                            font.bold: true
                            font.pixelSize: 12
                            color: "#60a5fa"
                        }

                        RowLayout {
                            spacing: 12
                            visible: (trophyPage.gameInfo.definedTotal || 0) > 0 || trophyPage.rawTrophies.length > 0

                            Repeater {
                                model: [
                                    { icon: "qrc:/desktop/images/trophy-platinum.png", count: trophyPage.gameInfo.earnedPlatinum || 0, color: "#60a5fa" },
                                    { icon: "qrc:/desktop/images/trophy-gold.png",     count: trophyPage.gameInfo.earnedGold || 0,     color: "#fbbf24" },
                                    { icon: "qrc:/desktop/images/trophy-silver.png",   count: trophyPage.gameInfo.earnedSilver || 0,   color: "#cbd5e1" },
                                    { icon: "qrc:/desktop/images/trophy-bronze.png",   count: trophyPage.gameInfo.earnedBronze || 0,   color: "#d97706" }
                                ]
                                delegate: RowLayout {
                                    spacing: 4
                                    Image {
                                        source: modelData.icon
                                        Layout.preferredWidth: 16
                                        Layout.preferredHeight: 16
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
                        }
                    }
                }
            }
        }

        // Group & Status Filter Bar
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 20
            Layout.rightMargin: 20
            Layout.topMargin: 12
            spacing: 8

            DesktopButton {
                text: "全部 (" + trophyPage.totalCountInGroup + ")"
                checked: trophyPage.statusFilter === "all"
                hPadding: 12
                implicitHeight: 30
                onClicked: trophyPage.statusFilter = "all"
            }

            DesktopButton {
                text: "已解锁 (" + trophyPage.earnedCountInGroup + ")"
                checked: trophyPage.statusFilter === "earned"
                hPadding: 12
                implicitHeight: 30
                onClicked: trophyPage.statusFilter = "earned"
            }

            DesktopButton {
                text: "未解锁 (" + Math.max(0, trophyPage.totalCountInGroup - trophyPage.earnedCountInGroup) + ")"
                checked: trophyPage.statusFilter === "unearned"
                hPadding: 12
                implicitHeight: 30
                onClicked: trophyPage.statusFilter = "unearned"
            }

            Item { Layout.fillWidth: true }

            // DLC / Group switcher pills when multiple groups exist
            RowLayout {
                visible: trophyPage.rawGroups.length > 1
                spacing: 6

                DesktopButton {
                    text: "全部奖杯组"
                    checked: trophyPage.selectedGroupId === "all"
                    hPadding: 10
                    implicitHeight: 30
                    onClicked: trophyPage.selectedGroupId = "all"
                }

                Repeater {
                    model: trophyPage.rawGroups

                    delegate: DesktopButton {
                        text: modelData.trophyGroupId === "default"
                              ? "本体"
                              : (modelData.trophyGroupName || modelData.trophyGroupId)
                        checked: trophyPage.selectedGroupId === modelData.trophyGroupId
                        hPadding: 10
                        implicitHeight: 30
                        onClicked: trophyPage.selectedGroupId = modelData.trophyGroupId
                    }
                }
            }
        }

        // Initial Loading Card (prevents blank screen while fetching trophy details)
        Rectangle {
            Layout.fillWidth: true
            Layout.leftMargin: 20
            Layout.rightMargin: 20
            Layout.topMargin: 14
            visible: Chiaki.psnTitleTrophyLoading && trophyPage.rawTrophies.length === 0
            implicitHeight: 156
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
                    text: "正在加载游戏奖杯与达成详情..."
                    font.bold: true
                    font.pixelSize: 13
                    color: "#e2e8f0"
                }

                Text {
                    Layout.alignment: Qt.AlignHCenter
                    text: "正在从 PSN 同步奖杯列表与解锁率，请稍候"
                    font.pixelSize: 11
                    color: "#94a3b8"
                }
            }
        }

        // Error or Empty Message
        Rectangle {
            Layout.fillWidth: true
            Layout.leftMargin: 20
            Layout.rightMargin: 20
            Layout.topMargin: 14
            visible: !Chiaki.psnTitleTrophyLoading && trophyPage.filteredTrophies.length === 0
            implicitHeight: 110
            radius: 8
            color: "#1c2028"
            border.color: "#2b303a"

            ColumnLayout {
                anchors.centerIn: parent
                spacing: 8

                Text {
                    Layout.alignment: Qt.AlignCenter
                    text: Chiaki.psnTitleTrophyError !== ""
                          ? Chiaki.psnTitleTrophyError
                          : "当前筛选条件下没有奖杯记录"
                    font.pixelSize: 13
                    color: Chiaki.psnTitleTrophyError !== "" ? "#fca5a5" : "#9ca3af"
                }

                DesktopButton {
                    Layout.alignment: Qt.AlignCenter
                    visible: Chiaki.psnTitleTrophyError !== ""
                    text: "重新加载"
                    onClicked: Chiaki.openGameTrophies(trophyPage.gameInfo, true)
                }
            }
        }

        // Detailed Trophy List
        ListView {
            id: trophyList
            property bool uiConsumesVertArrows: true
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.leftMargin: 20
            Layout.rightMargin: 20
            Layout.topMargin: 12
            Layout.bottomMargin: 16
            clip: true
            spacing: 8
            activeFocusOnTab: true
            model: trophyPage.filteredTrophies
            boundsBehavior: Flickable.StopAtBounds

            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            Keys.onUpPressed: (event) => {
                if (currentIndex > 0) {
                    currentIndex--;
                    positionViewAtIndex(currentIndex, ListView.Contain);
                    event.accepted = true;
                } else {
                    backBtn.forceActiveFocus(Qt.TabFocusReason);
                    event.accepted = true;
                }
            }
            Keys.onDownPressed: (event) => {
                if (currentIndex + 1 < count) {
                    currentIndex++;
                    positionViewAtIndex(currentIndex, ListView.Contain);
                }
                event.accepted = true;
            }

            delegate: Rectangle {
                id: trophyRow
                width: trophyList.width
                implicitHeight: Math.max(78, infoCol.implicitHeight + 22)
                radius: 10
                readonly property bool isCurrent: trophyList.activeFocus && trophyList.currentIndex === index
                readonly property bool isHiddenTrophy: Boolean(modelData.trophyHidden)
                scale: isCurrent ? 1.01 : 1.0
                Behavior on scale { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }
                color: modelData.earned
                       ? (rowHover.hovered || isCurrent ? "#9e142a56" : "#860d1c3c")
                       : (rowHover.hovered || isCurrent ? "#880f1d38" : "#6c09142a")
                border.width: isCurrent ? 2 : 1
                border.color: isCurrent
                              ? "#bae6fd"
                              : (modelData.earned ? "#2f4e82" : "#22365c")

                HoverHandler { id: rowHover }

                RowLayout {
                    anchors.fill: parent
                    anchors.margins: 11
                    spacing: 14

                    // Trophy Icon
                    Rectangle {
                        Layout.preferredWidth: 54
                        Layout.preferredHeight: 54
                        radius: 6
                        color: "#101318"
                        border.color: modelData.earned ? trophyPage.trophyGradeColor(modelData.trophyType) : "#262b35"
                        border.width: 1

                        Image {
                            anchors.fill: parent
                            anchors.margins: 4
                            visible: trophyRow.isHiddenTrophy
                            source: "qrc:/desktop/images/trophy-hidden.png"
                            fillMode: Image.PreserveAspectFit
                            smooth: true
                            opacity: modelData.earned ? 1.0 : 0.65
                        }

                        DesktopRemoteImage {
                            anchors.fill: parent
                            anchors.margins: 2
                            imageUrl: trophyRow.isHiddenTrophy ? "" : (modelData.trophyIconUrl || "")
                            fillMode: Image.PreserveAspectFit
                            imageOpacity: modelData.earned ? 1.0 : 0.42
                            visible: !trophyRow.isHiddenTrophy
                        }
                    }

                    // Name, Description, Rarity
                    ColumnLayout {
                        id: infoCol
                        Layout.fillWidth: true
                        spacing: 4

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            Image {
                                source: trophyPage.trophyGradeIcon(modelData.trophyType)
                                Layout.preferredWidth: 18
                                Layout.preferredHeight: 18
                                fillMode: Image.PreserveAspectFit
                                smooth: true
                                visible: source !== ""
                            }

                            Text {
                                text: trophyRow.isHiddenTrophy ? "隐藏奖杯" : (modelData.trophyName || "未命名奖杯")
                                font.bold: true
                                font.pixelSize: 14
                                color: modelData.earned ? "#f9fafb" : "#cbd5e1"
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }

                            Rectangle {
                                visible: trophyRow.isHiddenTrophy
                                implicitWidth: hidTxt.implicitWidth + 10
                                implicitHeight: 19
                                radius: 4
                                color: "#27272a"

                                Text {
                                    id: hidTxt
                                    anchors.centerIn: parent
                                    text: "隐藏"
                                    font.pixelSize: 10
                                    color: "#a1a1aa"
                                }
                            }
                        }

                        Text {
                            Layout.fillWidth: true
                            text: trophyRow.isHiddenTrophy ? "隐藏奖杯" : (modelData.trophyDetail || "暂无说明")
                            wrapMode: Text.WordWrap
                            font.pixelSize: 12
                            color: modelData.earned ? "#d1d5db" : "#8b949e"
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 14

                            Text {
                                visible: (modelData.trophyEarnedRate || "") !== ""
                                text: "全球解锁率：" + modelData.trophyEarnedRate + "%"
                                      + ((modelData.rarityLabel || "") !== "" ? (" · " + modelData.rarityLabel) : "")
                                font.pixelSize: 11
                                color: "#9ca3af"
                            }

                            Item { Layout.fillWidth: true }

                            Text {
                                text: modelData.earned
                                      ? ("已解锁 · " + (modelData.earnedDateText || ""))
                                      : "未解锁"
                                font.bold: Boolean(modelData.earned)
                                font.pixelSize: 11
                                color: modelData.earned ? "#34d399" : "#6b7280"
                            }
                        }
                    }
                }
            }
        }
    }
}
