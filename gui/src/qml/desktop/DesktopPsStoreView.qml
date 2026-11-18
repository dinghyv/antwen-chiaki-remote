import QtQuick
import QtQuick.Layouts
import QtQuick.Controls

import org.streetpea.chiaking

Item {
    id: storeRoot

    property int selectedWorldTabIdx: 0
    property bool showOtherStores: false
    property bool showAllGlobalPrices: false

    Component.onCompleted: {
        if (!Chiaki.psnStoreDetailOpen && (Chiaki.psnStoreQuery || "") === "")
            Chiaki.loadPsnStoreHome(false);
    }

    Connections {
        target: Chiaki
        function onPsnStoreChanged() {
            if ((Chiaki.psnStoreQuery || "") !== "" && searchField.text !== Chiaki.psnStoreQuery && !searchField.activeFocus) {
                searchField.text = Chiaki.psnStoreQuery;
            }
            if ((Chiaki.psnStoreQuery || "") === "" && !searchField.activeFocus && searchField.text !== "") {
                searchField.text = "";
            }
            storeRoot.showOtherStores = false;
            storeRoot.showAllGlobalPrices = false;
        }
    }

    function submitSearch() {
        const q = searchField.text.trim();
        if (q.length > 0)
            Chiaki.searchPsnStore(q, Chiaki.psnStoreRegion);
        else
            Chiaki.clearPsnStoreSearch();
    }

    function formatCount(n) {
        const v = Number(n || 0);
        if (v >= 10000)
            return (v / 10000).toFixed(1) + " 万";
        return String(v);
    }

    function tierBgColor(tier) {
        if (tier === "t1") return "#0d2b24";
        if (tier === "t2") return "#0d2242";
        return "#111b36";
    }

    function tierBorderColor(tier) {
        if (tier === "t1") return "#10b981";
        if (tier === "t2") return "#38bdf8";
        return "#274372";
    }

    function displayTitle(item) {
        if (!item)
            return "";
        const cid = item.conceptId || "";
        if (cid !== "" && Chiaki.psnStoreZhTitles && Chiaki.psnStoreZhTitles[cid])
            return Chiaki.psnStoreZhTitles[cid];
        return item.title || "";
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: 24
        anchors.rightMargin: 24
        anchors.topMargin: 10
        anchors.bottomMargin: 14
        spacing: 12

        // ============================================================
        // Top Search & Store Selector Bar (Home & Search pages only)
        // ============================================================
        Rectangle {
            Layout.fillWidth: true
            visible: !Chiaki.psnStoreDetailOpen && (Chiaki.psnStoreSubPage || "") === ""
            implicitHeight: topBarCol.implicitHeight + 20
            radius: 14
            color: "#800a1632"
            border.color: "#2b4678"
            border.width: 1

            ColumnLayout {
                id: topBarCol
                anchors.fill: parent
                anchors.margins: 10
                spacing: 8

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    DesktopButton {
                        visible: (Chiaki.psnStoreQuery || "") !== ""
                        text: "返回"
                        iconSource: "qrc:/desktop/icons/arrow-left.svg"
                        implicitHeight: 36
                        hPadding: 12
                        onClicked: Chiaki.clearPsnStoreSearch()
                    }

                    TextField {
                        id: searchField
                        Layout.fillWidth: true
                        implicitHeight: 36
                        text: Chiaki.psnStoreQuery || ""
                        color: "#f8fafc"
                        font.pixelSize: 13
                        leftPadding: 14
                        rightPadding: 14
                        selectByMouse: true
                        background: Rectangle {
                            radius: 9
                            color: "#09132b"
                            border.width: searchField.activeFocus ? 1.5 : 1
                            border.color: searchField.activeFocus ? "#38bdf8" : "#274372"
                        }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.leftMargin: 14
                            anchors.rightMargin: 14
                            visible: searchField.text.length === 0
                            text: "搜索 PlayStation 商店游戏（仅支持英文名，例如：Grand Theft Auto V、Elden Ring、Persona）"
                            font.pixelSize: 13
                            color: "#64748b"
                            elide: Text.ElideRight
                        }
                        Keys.onReturnPressed: storeRoot.submitSearch()
                        Keys.onEnterPressed: storeRoot.submitSearch()
                    }

                    DesktopButton {
                        visible: searchField.text.trim().length > 0 || (Chiaki.psnStoreQuery || "") !== ""
                        text: "清空"
                        flat: true
                        implicitHeight: 36
                        hPadding: 10
                        onClicked: {
                            searchField.text = "";
                            Chiaki.clearPsnStoreSearch();
                        }
                    }

                    DesktopButton {
                        text: Chiaki.psnStoreSearching ? "搜索中..." : "搜索"
                        highlighted: true
                        enabled: !Chiaki.psnStoreSearching && searchField.text.trim().length > 0
                        implicitHeight: 36
                        hPadding: 18
                        onClicked: storeRoot.submitSearch()
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Text {
                        text: "当前商店区服:"
                        font.pixelSize: 12
                        color: "#94a3b8"
                    }

                    Repeater {
                        model: [
                            { code: "HK", label: "港服 HK" },
                            { code: "TW", label: "台服 TW" },
                            { code: "US", label: "美服 US" },
                            { code: "JP", label: "日服 JP" },
                            { code: "GB", label: "英服 GB" }
                        ]
                        delegate: DesktopButton {
                            required property var modelData
                            text: modelData.label
                            checked: Chiaki.psnStoreRegion === modelData.code
                            implicitHeight: 27
                            hPadding: 11
                            font.pixelSize: 11
                            onClicked: Chiaki.setPsnStoreRegion(modelData.code)
                        }
                    }

                    Item { Layout.fillWidth: true }

                    DesktopButton {
                        visible: !Chiaki.psnStoreDetailOpen && (Chiaki.psnStoreQuery || "") === ""
                        text: "刷新榜单"
                        iconSource: "qrc:/desktop/icons/refresh.svg"
                        enabled: !Chiaki.psnStoreHomeLoading
                        implicitHeight: 27
                        hPadding: 11
                        font.pixelSize: 11
                        onClicked: Chiaki.loadPsnStoreHome(true)
                    }
                }

                // Store Feature Entry Buttons (shown below search bar on Store Home)
                Flow {
                    Layout.fillWidth: true
                    visible: (Chiaki.psnStoreQuery || "") === ""
                    spacing: 8

                    Repeater {
                        model: [
                            { key: "top-downloads", label: "热门下载榜" },
                            { key: "deals",         label: "优惠折扣" },
                            { key: "compare",       label: "游戏对比" },
                            { key: "top-rated",     label: "高分排行" },
                            { key: "best-sellers",  label: "畅销榜单" },
                            { key: "sony",          label: "Sony 财报数据" }
                        ]
                        delegate: DesktopButton {
                            required property var modelData
                            text: modelData.label
                            implicitHeight: 30
                            hPadding: 14
                            font.pixelSize: 12
                            onClicked: Chiaki.openPsnStoreSubPage(modelData.key, {})
                        }
                    }
                }
            }
        }

        // ============================================================
        // VIEW 1: Store Home Page (like https://ps-store-db.live/)
        // ============================================================
        Flickable {
            id: homeScroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: !Chiaki.psnStoreDetailOpen && (Chiaki.psnStoreSubPage || "") === "" && (Chiaki.psnStoreQuery || "") === ""
            clip: true
            contentWidth: width
            contentHeight: storeHomeCol.implicitHeight
            flickableDirection: Flickable.VerticalFlick
            boundsBehavior: Flickable.StopAtBounds

            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            readonly property var h: Chiaki.psnStoreHome || ({})
            readonly property var worldRegs: h.worldRegions || []
            readonly property var activeWorldReg: worldRegs.length > storeRoot.selectedWorldTabIdx
                                                  ? worldRegs[storeRoot.selectedWorldTabIdx]
                                                  : (worldRegs.length > 0 ? worldRegs[0] : ({ games: [] }))

            ColumnLayout {
                id: storeHomeCol
                width: homeScroll.width - 10
                spacing: 18

                // Loading Home Card
                Rectangle {
                    Layout.fillWidth: true
                    visible: Chiaki.psnStoreHomeLoading && (homeScroll.h.worldRegions || []).length === 0
                    implicitHeight: 190
                    radius: 14
                    color: "#800a1632"
                    border.color: "#2b4678"

                    ColumnLayout {
                        anchors.centerIn: parent
                        spacing: 12

                        DesktopLoadingDots {
                            Layout.alignment: Qt.AlignHCenter
                            Layout.preferredWidth: 220
                            dotCount: 5
                            dotSize: 7
                            running: visible
                        }

                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            text: "正在加载 PlayStation Store 全球畅销榜与本周特惠..."
                            font.bold: true
                            font.pixelSize: 14
                            color: "#e2e8f0"
                        }
                    }
                }

                // Error Banner
                Rectangle {
                    Layout.fillWidth: true
                    visible: !Chiaki.psnStoreHomeLoading && Chiaki.psnStoreHomeError !== "" && (homeScroll.h.worldRegions || []).length === 0
                    implicitHeight: 110
                    radius: 12
                    color: "#77281620"
                    border.color: "#b91c1c"

                    ColumnLayout {
                        anchors.centerIn: parent
                        spacing: 10
                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            text: "加载 PS Store 首页数据失败：" + Chiaki.psnStoreHomeError
                            font.pixelSize: 13
                            color: "#fca5a5"
                        }
                        DesktopButton {
                            Layout.alignment: Qt.AlignHCenter
                            text: "重新加载"
                            highlighted: true
                            onClicked: Chiaki.loadPsnStoreHome(true)
                        }
                    }
                }

                // Section 1: Spotlight Featured Cards (Lead + Monthly + Doors)
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: (homeScroll.h.spotlights || []).length > 0
                    spacing: 10

                    RowLayout {
                        Layout.fillWidth: true
                        Text {
                            text: "商店精选聚焦"
                            font.bold: true
                            font.pixelSize: 16
                            color: "#ffffff"
                            Layout.fillWidth: true
                        }
                        Text {
                            visible: (homeScroll.h.fetchedAtText || "") !== ""
                            text: "数据更新：" + (homeScroll.h.fetchedAtText || "")
                            font.pixelSize: 11
                            color: "#64748b"
                        }
                    }

                    Flow {
                        id: spotFlow
                        Layout.fillWidth: true
                        spacing: 12
                        readonly property int cols: width >= 960 ? 4 : (width >= 620 ? 2 : 1)
                        readonly property real cardW: Math.max(210, Math.floor((width - spacing * (cols - 1)) / cols))

                        Repeater {
                            model: homeScroll.h.spotlights || []
                            delegate: Rectangle {
                                id: spCard
                                required property var modelData
                                width: spotFlow.cardW
                                height: 116
                                radius: 12
                                color: spHover.hovered ? "#96142c5c" : "#800a1838"
                                border.color: spHover.hovered ? "#38bdf8" : "#264275"
                                border.width: 1
                                clip: true

                                HoverHandler { id: spHover; cursorShape: Qt.PointingHandCursor }
                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: Chiaki.openPsnStoreGame(spCard.modelData, false)
                                }

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.margins: 10
                                    spacing: 12

                                    Rectangle {
                                        Layout.preferredWidth: 88
                                        Layout.preferredHeight: 88
                                        radius: 8
                                        color: "#070f21"
                                        border.color: "#2b4675"
                                        clip: true

                                        DesktopRemoteImage {
                                            anchors.fill: parent
                                            anchors.margins: 1
                                            decodeWidth: 192
                                            decodeHeight: 192
                                            cache: false
                                            imageUrl: spCard.modelData.coverUrl || ""
                                            fillMode: Image.PreserveAspectCrop
                                        }
                                    }

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        Layout.fillHeight: true
                                        spacing: 4

                                        Text {
                                            visible: (spCard.modelData.kicker || "") !== ""
                                            text: spCard.modelData.kicker || ""
                                            font.bold: true
                                            font.pixelSize: 10
                                            color: "#38bdf8"
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                        }

                                        Text {
                                            text: storeRoot.displayTitle(spCard.modelData)
                                            font.bold: true
                                            font.pixelSize: 13
                                            color: "#ffffff"
                                            wrapMode: Text.WordWrap
                                            maximumLineCount: 2
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                        }

                                        Item { Layout.fillHeight: true }

                                        Text {
                                            visible: (spCard.modelData.badge || "") !== ""
                                            text: spCard.modelData.badge || ""
                                            font.pixelSize: 11
                                            color: "#86efac"
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // Section 2: What the world is buying (Global & Regional Top Charts)
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: homeScroll.worldRegs.length > 0
                    spacing: 10

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10

                        Text {
                            text: "全球畅销榜"
                            font.bold: true
                            font.pixelSize: 16
                            color: "#ffffff"
                        }

                        Item { Layout.fillWidth: true }

                        Flow {
                            spacing: 6
                            Repeater {
                                model: homeScroll.worldRegs
                                delegate: DesktopButton {
                                    required property var modelData
                                    required property int index
                                    text: modelData.label || ""
                                    checked: storeRoot.selectedWorldTabIdx === index
                                    implicitHeight: 26
                                    hPadding: 10
                                    font.pixelSize: 11
                                    onClicked: storeRoot.selectedWorldTabIdx = index
                                }
                            }
                        }
                    }

                    Flow {
                        id: worldFlow
                        Layout.fillWidth: true
                        spacing: 10
                        readonly property int cols: width >= 1040 ? 6 : (width >= 720 ? 4 : 2)
                        readonly property real cardW: Math.max(145, Math.floor((width - spacing * (cols - 1)) / cols))

                        Repeater {
                            model: homeScroll.activeWorldReg.games || []
                            delegate: Rectangle {
                                id: wgCard
                                required property var modelData
                                width: worldFlow.cardW
                                height: worldFlow.cardW + 46
                                radius: 10
                                color: wgHover.hovered ? "#96142c5c" : "#780b1834"
                                border.color: wgHover.hovered ? "#38bdf8" : "#233d6b"
                                border.width: 1
                                clip: true

                                HoverHandler { id: wgHover; cursorShape: Qt.PointingHandCursor }
                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: Chiaki.openPsnStoreGame(wgCard.modelData, false)
                                }

                                ColumnLayout {
                                    anchors.fill: parent
                                    anchors.margins: 8
                                    spacing: 6

                                    Item {
                                        Layout.fillWidth: true
                                        Layout.fillHeight: true

                                        DesktopRemoteImage {
                                            anchors.fill: parent
                                            decodeWidth: 280
                                            decodeHeight: 280
                                            cache: false
                                            imageUrl: wgCard.modelData.coverUrl || ""
                                            fillMode: Image.PreserveAspectCrop
                                        }

                                        Rectangle {
                                            anchors.left: parent.left
                                            anchors.top: parent.top
                                            anchors.margins: 5
                                            implicitWidth: rkBadge.implicitWidth + 10
                                            implicitHeight: 20
                                            radius: 5
                                            color: "#cc061128"
                                            border.color: (wgCard.modelData.rank || 99) <= 3 ? "#f59e0b" : "#38bdf8"

                                            Text {
                                                id: rkBadge
                                                anchors.centerIn: parent
                                                text: "#" + (wgCard.modelData.rank || "")
                                                font.bold: true
                                                font.pixelSize: 11
                                                color: (wgCard.modelData.rank || 99) <= 3 ? "#fcd34d" : "#f8fafc"
                                            }
                                        }
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        text: storeRoot.displayTitle(wgCard.modelData)
                                        font.bold: true
                                        font.pixelSize: 12
                                        color: "#f1f5f9"
                                        elide: Text.ElideRight
                                    }
                                }
                            }
                        }
                    }
                }

                // Section 3: 2-Column Regional Best Sellers + Regional Best Deals
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 14
                    visible: (homeScroll.h.localBestSellers || []).length > 0 || (homeScroll.h.localBestDeals || []).length > 0

                    // Left: What {Store} is buying
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignTop
                        implicitHeight: localBuyCol.implicitHeight + 24
                        radius: 12
                        color: "#7a0a1632"
                        border.color: "#243d6b"

                        ColumnLayout {
                            id: localBuyCol
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 8

                            Text {
                                text: "本区热销榜 · " + (homeScroll.h.storeRegionLabel || Chiaki.psnStoreRegion)
                                font.bold: true
                                font.pixelSize: 14
                                color: "#ffffff"
                            }

                            Repeater {
                                model: homeScroll.h.localBestSellers || []
                                delegate: Rectangle {
                                    id: lbRow
                                    required property var modelData
                                    Layout.fillWidth: true
                                    implicitHeight: 54
                                    radius: 8
                                    color: lbHover.hovered ? "#96152f63" : "#660c1a3a"
                                    border.color: lbHover.hovered ? "#38bdf8" : "#1d3259"

                                    HoverHandler { id: lbHover; cursorShape: Qt.PointingHandCursor }
                                    MouseArea {
                                        anchors.fill: parent
                                        onClicked: Chiaki.openPsnStoreGame(lbRow.modelData, false)
                                    }

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.margins: 8
                                        spacing: 10

                                        Text {
                                            Layout.preferredWidth: 24
                                            text: String(lbRow.modelData.rank || "")
                                            horizontalAlignment: Text.AlignHCenter
                                            font.bold: true
                                            font.pixelSize: 13
                                            color: (lbRow.modelData.rank || 99) <= 3 ? "#fbbf24" : "#94a3b8"
                                        }

                                        Rectangle {
                                            Layout.preferredWidth: 38
                                            Layout.preferredHeight: 38
                                            radius: 6
                                            color: "#070e1f"
                                            clip: true
                                            DesktopRemoteImage {
                                                anchors.fill: parent
                                                decodeWidth: 96
                                                decodeHeight: 96
                                                cache: false
                                                imageUrl: lbRow.modelData.coverUrl || ""
                                                fillMode: Image.PreserveAspectCrop
                                            }
                                        }

                                        Text {
                                            Layout.fillWidth: true
                                            text: storeRoot.displayTitle(lbRow.modelData)
                                            font.bold: true
                                            font.pixelSize: 12
                                            color: "#f8fafc"
                                            elide: Text.ElideRight
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // Right: Best deals in {Store} this week
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignTop
                        implicitHeight: localDealCol.implicitHeight + 24
                        radius: 12
                        color: "#7a0a1632"
                        border.color: "#243d6b"

                        ColumnLayout {
                            id: localDealCol
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 8

                            Text {
                                text: "本周最佳特惠 · " + (homeScroll.h.storeRegionLabel || Chiaki.psnStoreRegion)
                                font.bold: true
                                font.pixelSize: 14
                                color: "#ffffff"
                            }

                            Repeater {
                                model: homeScroll.h.localBestDeals || []
                                delegate: Rectangle {
                                    id: ldRow
                                    required property var modelData
                                    Layout.fillWidth: true
                                    implicitHeight: 54
                                    radius: 8
                                    color: ldHover.hovered ? "#96152f63" : "#660c1a3a"
                                    border.color: ldHover.hovered ? "#22c55e" : "#1d3259"

                                    HoverHandler { id: ldHover; cursorShape: Qt.PointingHandCursor }
                                    MouseArea {
                                        anchors.fill: parent
                                        onClicked: Chiaki.openPsnStoreGame(ldRow.modelData, false)
                                    }

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.margins: 8
                                        spacing: 10

                                        Rectangle {
                                            Layout.preferredWidth: 38
                                            Layout.preferredHeight: 38
                                            radius: 6
                                            color: "#070e1f"
                                            clip: true
                                            DesktopRemoteImage {
                                                anchors.fill: parent
                                                decodeWidth: 96
                                                decodeHeight: 96
                                                cache: false
                                                imageUrl: ldRow.modelData.coverUrl || ""
                                                fillMode: Image.PreserveAspectCrop
                                            }
                                        }

                                        Text {
                                            Layout.fillWidth: true
                                            text: storeRoot.displayTitle(ldRow.modelData)
                                            font.bold: true
                                            font.pixelSize: 12
                                            color: "#f8fafc"
                                            elide: Text.ElideRight
                                        }

                                        Text {
                                            visible: (ldRow.modelData.priceText || "") !== ""
                                            text: ldRow.modelData.priceText || ""
                                            font.bold: true
                                            font.pixelSize: 12
                                            color: "#f8fafc"
                                        }

                                        Rectangle {
                                            visible: (ldRow.modelData.discountText || "") !== ""
                                            implicitWidth: dealPct.implicitWidth + 10
                                            implicitHeight: 20
                                            radius: 5
                                            color: "#14532d"
                                            border.color: "#22c55e"

                                            Text {
                                                id: dealPct
                                                anchors.centerIn: parent
                                                text: ldRow.modelData.discountText || ""
                                                font.bold: true
                                                font.pixelSize: 11
                                                color: "#86efac"
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // Section 4: Top Rated in 2026
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: (homeScroll.h.topRated || []).length > 0
                    spacing: 10

                    Text {
                        text: "2026 高分口碑佳作榜"
                        font.bold: true
                        font.pixelSize: 16
                        color: "#ffffff"
                    }

                    Flow {
                        id: ratedFlow
                        Layout.fillWidth: true
                        spacing: 10
                        readonly property int cols: width >= 1000 ? 5 : (width >= 680 ? 3 : 2)
                        readonly property real cardW: Math.max(165, Math.floor((width - spacing * (cols - 1)) / cols))

                        Repeater {
                            model: homeScroll.h.topRated || []
                            delegate: Rectangle {
                                id: trCard
                                required property var modelData
                                width: ratedFlow.cardW
                                height: ratedFlow.cardW + 56
                                radius: 10
                                color: trHover.hovered ? "#96142c5c" : "#780b1834"
                                border.color: trHover.hovered ? "#fbbf24" : "#233d6b"
                                border.width: 1
                                clip: true

                                HoverHandler { id: trHover; cursorShape: Qt.PointingHandCursor }
                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: Chiaki.openPsnStoreGame(trCard.modelData, false)
                                }

                                ColumnLayout {
                                    anchors.fill: parent
                                    anchors.margins: 8
                                    spacing: 5

                                    DesktopRemoteImage {
                                        Layout.fillWidth: true
                                        Layout.fillHeight: true
                                        decodeWidth: 320
                                        decodeHeight: 320
                                        cache: false
                                        imageUrl: trCard.modelData.coverUrl || ""
                                        fillMode: Image.PreserveAspectCrop
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        text: storeRoot.displayTitle(trCard.modelData)
                                        font.bold: true
                                        font.pixelSize: 12
                                        color: "#f1f5f9"
                                        elide: Text.ElideRight
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 6
                                        Text {
                                            text: trCard.modelData.ratingText || ""
                                            font.bold: true
                                            font.pixelSize: 11
                                            color: "#fbbf24"
                                        }
                                        Text {
                                            text: trCard.modelData.reviewsText || ""
                                            font.pixelSize: 10
                                            color: "#94a3b8"
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                Item { implicitHeight: 20 }
            }
        }

        // ============================================================
        // VIEW 2: Search Results Card Grid Page
        // ============================================================
        Flickable {
            id: searchScroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: !Chiaki.psnStoreDetailOpen && (Chiaki.psnStoreSubPage || "") === "" && (Chiaki.psnStoreQuery || "") !== ""
            clip: true
            contentWidth: width
            contentHeight: searchCol.implicitHeight
            flickableDirection: Flickable.VerticalFlick
            boundsBehavior: Flickable.StopAtBounds

            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            ColumnLayout {
                id: searchCol
                width: searchScroll.width - 10
                spacing: 14

                RowLayout {
                    Layout.fillWidth: true
                    Text {
                        text: "搜索结果：“" + (Chiaki.psnStoreQuery || "") + "”"
                        font.bold: true
                        font.pixelSize: 16
                        color: "#ffffff"
                        Layout.fillWidth: true
                    }
                    Text {
                        visible: !Chiaki.psnStoreSearching && Chiaki.psnStoreResults.length > 0
                        text: "共 " + Chiaki.psnStoreResults.length + " 款 · 点击任意游戏卡片进入完整详情页"
                        font.pixelSize: 12
                        color: "#7dd3fc"
                    }
                }

                // Loading Card
                Rectangle {
                    Layout.fillWidth: true
                    visible: Chiaki.psnStoreSearching
                    implicitHeight: 180
                    radius: 14
                    color: "#800a1632"
                    border.color: "#2b4678"

                    ColumnLayout {
                        anchors.centerIn: parent
                        spacing: 12
                        DesktopLoadingDots {
                            Layout.alignment: Qt.AlignHCenter
                            Layout.preferredWidth: 220
                            dotCount: 5
                            dotSize: 7
                            running: visible
                        }
                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            text: "正在检索 PlayStation 商店游戏..."
                            font.bold: true
                            font.pixelSize: 14
                            color: "#e2e8f0"
                        }
                    }
                }

                // Error Card
                Text {
                    visible: !Chiaki.psnStoreSearching && Chiaki.psnStoreSearchError !== ""
                    text: "搜索失败：" + Chiaki.psnStoreSearchError
                    font.pixelSize: 13
                    color: "#fca5a5"
                }

                // Empty State
                Text {
                    visible: !Chiaki.psnStoreSearching && Chiaki.psnStoreSearchError === "" && Chiaki.psnStoreResults.length === 0
                    text: "未找到与“" + (Chiaki.psnStoreQuery || "") + "”匹配的商店游戏。当前搜索仅支持英文原名（如 Persona、Elden Ring）。"
                    font.pixelSize: 13
                    color: "#94a3b8"
                }

                // Results Grid
                Flow {
                    id: searchGrid
                    Layout.fillWidth: true
                    visible: !Chiaki.psnStoreSearching && Chiaki.psnStoreResults.length > 0
                    spacing: 12
                    readonly property int cols: width >= 1040 ? 5 : (width >= 740 ? 3 : 2)
                    readonly property real cardW: Math.max(175, Math.floor((width - spacing * (cols - 1)) / cols))

                    Repeater {
                        model: Chiaki.psnStoreResults
                        delegate: Rectangle {
                            id: srCard
                            required property var modelData
                            width: searchGrid.cardW
                            height: searchGrid.cardW + 68
                            radius: 12
                            color: srHover.hovered ? "#96142c5c" : "#800a1838"
                            border.color: srHover.hovered ? "#38bdf8" : "#254173"
                            border.width: 1
                            clip: true

                            HoverHandler { id: srHover; cursorShape: Qt.PointingHandCursor }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: Chiaki.openPsnStoreGame(srCard.modelData, false)
                            }

                            ColumnLayout {
                                anchors.fill: parent
                                anchors.margins: 10
                                spacing: 8

                                Item {
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true

                                    DesktopRemoteImage {
                                        anchors.fill: parent
                                        decodeWidth: 320
                                        decodeHeight: 320
                                        cache: false
                                        imageUrl: srCard.modelData.coverUrl || ""
                                        fillMode: Image.PreserveAspectCrop
                                    }

                                    Rectangle {
                                        visible: Boolean(srCard.modelData.onSale) && (srCard.modelData.discountPercent || 0) > 0
                                        anchors.right: parent.right
                                        anchors.top: parent.top
                                        anchors.margins: 6
                                        implicitWidth: srDiscTxt.implicitWidth + 10
                                        implicitHeight: 20
                                        radius: 5
                                        color: "#cc14532d"
                                        border.color: "#22c55e"

                                        Text {
                                            id: srDiscTxt
                                            anchors.centerIn: parent
                                            text: "-" + (srCard.modelData.discountPercent || 0) + "%"
                                            font.bold: true
                                            font.pixelSize: 11
                                            color: "#86efac"
                                        }
                                    }
                                }

                                Text {
                                    Layout.fillWidth: true
                                    text: storeRoot.displayTitle(srCard.modelData)
                                    font.bold: true
                                    font.pixelSize: 13
                                    color: "#ffffff"
                                    elide: Text.ElideRight
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 6
                                    Text {
                                        text: "#" + (srCard.modelData.conceptId || "")
                                        font.pixelSize: 11
                                        color: "#64748b"
                                        Layout.fillWidth: true
                                    }

                                    // Base price strikethrough when on sale
                                    Text {
                                        visible: Boolean(srCard.modelData.onSale) && (srCard.modelData.basePriceText || "") !== ""
                                        text: srCard.modelData.basePriceText || ""
                                        font.pixelSize: 11
                                        font.strikeout: true
                                        color: "#64748b"
                                    }

                                    // Current / discounted / regular / unavailable price
                                    Text {
                                        readonly property bool onSaleFlag: Boolean(srCard.modelData.onSale)
                                        readonly property bool isFreeFlag: Boolean(srCard.modelData.isFree)
                                        readonly property bool resolvedFlag: Boolean(srCard.modelData.priceResolved)
                                        readonly property string curPrice: srCard.modelData.localPriceText || srCard.modelData.basePriceText || ""

                                        text: isFreeFlag
                                              ? "免费游玩"
                                              : (curPrice !== "" ? curPrice : (resolvedFlag ? "暂无定价" : "查价中..."))
                                        font.bold: curPrice !== "" || isFreeFlag
                                        font.pixelSize: 12
                                        color: (onSaleFlag || isFreeFlag)
                                               ? "#4ade80"
                                               : (curPrice !== "" ? "#f1f5f9" : "#64748b")
                                    }
                                }
                            }
                        }
                    }
                }

                Item { implicitHeight: 20 }
            }
        }

        // ============================================================
        // VIEW 2.5: Store SubPages (Top Downloads / Deals / Compare / Top Rated / Best Sellers / Sony Biz)
        // ============================================================
        Loader {
            id: subPageLoader
            Layout.fillWidth: true
            Layout.fillHeight: true
            readonly property bool activeSub: !Chiaki.psnStoreDetailOpen && (Chiaki.psnStoreSubPage || "") !== ""
            active: activeSub
            visible: activeSub
            source: "DesktopPsStoreSubPages.qml"
        }

        // ============================================================
        // VIEW 3: Dedicated Full-Page Game Detail View (no search bar)
        // ============================================================
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: Chiaki.psnStoreDetailOpen
            spacing: 10

            // Compact Detail Navigation Header (Return + Game Title + Store Switcher)
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: detHdrRow.implicitHeight + 16
                radius: 12
                color: "#800a1632"
                border.color: "#2b4678"
                border.width: 1

                RowLayout {
                    id: detHdrRow
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 10

                    DesktopButton {
                        text: "返回"
                        iconSource: "qrc:/desktop/icons/arrow-left.svg"
                        implicitHeight: 34
                        hPadding: 12
                        onClicked: Chiaki.closePsnStoreDetail()
                    }

                    Text {
                        text: Chiaki.psnStoreDetail.title || Chiaki.psnStoreSelectedGame.title || "游戏详情"
                        font.bold: true
                        font.pixelSize: 15
                        color: "#ffffff"
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }

                    RowLayout {
                        spacing: 4
                        Repeater {
                            model: ["HK", "TW", "US", "JP", "GB"]
                            delegate: DesktopButton {
                                required property string modelData
                                text: modelData
                                checked: Chiaki.psnStoreRegion === modelData
                                implicitHeight: 28
                                hPadding: 9
                                font.pixelSize: 11
                                onClicked: Chiaki.setPsnStoreRegion(modelData)
                            }
                        }
                    }
                }
            }

            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                // Loading Detail
                Rectangle {
                    anchors.fill: parent
                    visible: Chiaki.psnStoreDetailLoading
                    radius: 14
                    color: "#800a1632"
                    border.color: "#2b4678"

                    ColumnLayout {
                        anchors.centerIn: parent
                        spacing: 12

                        DesktopLoadingDots {
                            Layout.alignment: Qt.AlignHCenter
                            Layout.preferredWidth: 240
                            dotCount: 5
                            dotSize: 7
                            running: visible
                        }

                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            text: "正在同步商店详情、全球销量排名、价格历史与全区服售价..."
                            font.bold: true
                            font.pixelSize: 14
                            color: "#e2e8f0"
                        }

                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            text: Chiaki.psnStoreSelectedGame.title || ""
                            font.pixelSize: 12
                            color: "#94a3b8"
                        }
                    }
                }

                // Detail Error
                Rectangle {
                    anchors.fill: parent
                    visible: !Chiaki.psnStoreDetailLoading && Chiaki.psnStoreDetailError !== ""
                    radius: 14
                    color: "#800a1632"
                    border.color: "#b91c1c"

                    ColumnLayout {
                        anchors.centerIn: parent
                        spacing: 12

                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            text: "加载游戏详情失败：" + Chiaki.psnStoreDetailError
                            font.pixelSize: 13
                            color: "#fca5a5"
                        }

                        RowLayout {
                            Layout.alignment: Qt.AlignHCenter
                            spacing: 10
                            DesktopButton {
                                text: "重新加载"
                                highlighted: true
                                onClicked: Chiaki.openPsnStoreGame(Chiaki.psnStoreSelectedGame, true)
                            }
                            DesktopButton {
                                text: "返回"
                                onClicked: Chiaki.closePsnStoreDetail()
                            }
                        }
                    }
                }

                // Full Game Detail Content (lazy-destroyed when detail view closes)
                Loader {
                    id: detailContentLoader
                    anchors.fill: parent
                    readonly property bool readyToShow: Chiaki.psnStoreDetailOpen
                                                        && !Chiaki.psnStoreDetailLoading
                                                        && Chiaki.psnStoreDetailError === ""
                                                        && (Chiaki.psnStoreDetail.conceptId || "") !== ""
                    active: readyToShow
                    visible: readyToShow
                    sourceComponent: detailContentComponent
                }

            Component {
                id: detailContentComponent
                Flickable {
                    id: detailFlick
                    clip: true
                    contentWidth: width
                    contentHeight: detailMainCol.implicitHeight
                    flickableDirection: Flickable.VerticalFlick
                    boundsBehavior: Flickable.StopAtBounds

                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                    readonly property var d: Chiaki.psnStoreDetail || ({})
                    readonly property var ph: d.priceHistory || ({})

                ColumnLayout {
                    id: detailMainCol
                    width: detailFlick.width - 10
                    spacing: 16

                    // 1. Hero Card (Banner + Cover + Title + Developer/Publisher + Tags + Actions)
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: heroInnerCol.implicitHeight + 32
                        radius: 14
                        color: "#8a0c1b3b"
                        border.color: "#2d4c80"
                        border.width: 1
                        clip: true

                        DesktopRemoteImage {
                            anchors.fill: parent
                            visible: (detailFlick.d.bannerUrl || "") !== ""
                            decodeWidth: 960
                            decodeHeight: 540
                            cache: false
                            imageUrl: detailFlick.d.bannerUrl || ""
                            fillMode: Image.PreserveAspectCrop
                            opacity: 0.22
                        }

                        Rectangle {
                            anchors.fill: parent
                            gradient: Gradient {
                                orientation: Gradient.Horizontal
                                GradientStop { position: 0.0; color: "#eb091633" }
                                GradientStop { position: 1.0; color: "#bf091633" }
                            }
                        }

                        ColumnLayout {
                            id: heroInnerCol
                            anchors.fill: parent
                            anchors.margins: 16
                            spacing: 14

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 18

                                Rectangle {
                                    Layout.preferredWidth: 144
                                    Layout.preferredHeight: 144
                                    radius: 12
                                    color: "#070f21"
                                    border.color: "#38bdf8"
                                    border.width: 1.5
                                    clip: true

                                    DesktopRemoteImage {
                                        anchors.fill: parent
                                        anchors.margins: 2
                                        decodeWidth: 300
                                        decodeHeight: 300
                                        cache: false
                                        imageUrl: detailFlick.d.coverUrl || ""
                                        fillMode: Image.PreserveAspectCrop
                                    }
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 8

                                    Text {
                                        Layout.fillWidth: true
                                        text: detailFlick.d.title || "PlayStation 游戏"
                                        font.bold: true
                                        font.pixelSize: 22
                                        color: "#ffffff"
                                        wrapMode: Text.WordWrap
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        visible: (detailFlick.d.psdbTitle || "") !== "" && detailFlick.d.psdbTitle !== detailFlick.d.title
                                        text: detailFlick.d.psdbTitle || ""
                                        font.pixelSize: 13
                                        color: "#94a3b8"
                                        elide: Text.ElideRight
                                    }

                                    Flow {
                                        Layout.fillWidth: true
                                        spacing: 8

                                        Rectangle {
                                            visible: (detailFlick.d.platformsText || "") !== ""
                                            implicitWidth: heroPlat.implicitWidth + 14
                                            implicitHeight: 22
                                            radius: 5
                                            color: "#1e3a6e"
                                            border.color: "#38bdf8"
                                            Text {
                                                id: heroPlat
                                                anchors.centerIn: parent
                                                text: detailFlick.d.platformsText || ""
                                                font.bold: true
                                                font.pixelSize: 11
                                                color: "#bae6fd"
                                            }
                                        }

                                        Rectangle {
                                            visible: (detailFlick.d.classificationLabel || "") !== ""
                                            implicitWidth: heroCls.implicitWidth + 14
                                            implicitHeight: 22
                                            radius: 5
                                            color: "#172544"
                                            border.color: "#334d80"
                                            Text {
                                                id: heroCls
                                                anchors.centerIn: parent
                                                text: detailFlick.d.classificationLabel || ""
                                                font.pixelSize: 11
                                                color: "#cbd5e1"
                                            }
                                        }

                                        Repeater {
                                            model: detailFlick.d.psdbTags || []
                                            delegate: Rectangle {
                                                id: tagPill
                                                required property string modelData
                                                implicitWidth: tagTxt.implicitWidth + 12
                                                implicitHeight: 22
                                                radius: 5
                                                color: "#0e1c3a"
                                                border.color: "#274372"
                                                Text {
                                                    id: tagTxt
                                                    anchors.centerIn: parent
                                                    text: tagPill.modelData
                                                    font.pixelSize: 11
                                                    color: "#cbd5e1"
                                                }
                                            }
                                        }
                                    }

                                    Flow {
                                        Layout.fillWidth: true
                                        spacing: 18

                                        Text {
                                            visible: (detailFlick.d.developer || "") !== ""
                                            text: "开发商：" + (detailFlick.d.developer || "")
                                            font.pixelSize: 12
                                            color: "#cbd5e1"
                                        }
                                        Text {
                                            visible: (detailFlick.d.publisherName || "") !== ""
                                            text: "发行商：" + (detailFlick.d.publisherName || "")
                                            font.pixelSize: 12
                                            color: "#cbd5e1"
                                        }
                                        Text {
                                            visible: (detailFlick.d.releaseDate || "") !== ""
                                            text: "发售日：" + (detailFlick.d.releaseDate || "")
                                            font.pixelSize: 12
                                            color: "#94a3b8"
                                        }
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 10

                                        DesktopButton {
                                            text: "在 PlayStation Store 购买 / 查看"
                                            highlighted: true
                                            implicitHeight: 31
                                            hPadding: 14
                                            font.pixelSize: 12
                                            onClicked: Chiaki.openExternalUrl(detailFlick.d.storeUrl || "")
                                        }

                                        DesktopButton {
                                            text: "查看奖杯展示"
                                            iconSource: "qrc:/desktop/icons/trophy.svg"
                                            implicitHeight: 31
                                            hPadding: 12
                                            font.pixelSize: 12
                                            onClicked: Chiaki.openPsnStoreGameTrophies(detailFlick.d)
                                        }
                                    }
                                }
                            }

                            // Responsive Wrapping Metrics Grid: Price | Rating | Chart Stats (never overlaps on resize)
                            Flow {
                                id: metricsFlow
                                Layout.fillWidth: true
                                spacing: 10
                                readonly property int totalCards: 2 + (detailFlick.d.chartStats || []).length
                                readonly property int cols: width >= 940 ? Math.min(totalCards, 4) : (width >= 600 ? 3 : 2)
                                readonly property real cardW: Math.max(165, Math.floor((width - spacing * (cols - 1)) / cols))

                                // Current Region Price Card
                                Rectangle {
                                    width: metricsFlow.cardW
                                    height: 96
                                    radius: 10
                                    color: "#8807122b"
                                    border.color: Boolean(detailFlick.d.isOnSale) ? "#22c55e" : "#274372"

                                    ColumnLayout {
                                        anchors.fill: parent
                                        anchors.margins: 12
                                        spacing: 4

                                        Text {
                                            Layout.fillWidth: true
                                            text: "当前价格 · " + (detailFlick.d.storeRegionLabel || Chiaki.psnStoreRegion)
                                            font.pixelSize: 11
                                            color: "#94a3b8"
                                            elide: Text.ElideRight
                                        }

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 6
                                            Text {
                                                text: Boolean(detailFlick.d.isFree)
                                                      ? "免费游玩"
                                                      : ((detailFlick.d.discountedPrice || detailFlick.d.basePrice || "") !== ""
                                                         ? (detailFlick.d.discountedPrice || detailFlick.d.basePrice)
                                                         : "暂无直购定价")
                                                font.bold: true
                                                font.pixelSize: 19
                                                color: Boolean(detailFlick.d.isOnSale) || Boolean(detailFlick.d.isFree) ? "#4ade80" : "#ffffff"
                                                elide: Text.ElideRight
                                            }
                                            Text {
                                                visible: Boolean(detailFlick.d.isOnSale) && (detailFlick.d.basePrice || "") !== ""
                                                text: detailFlick.d.basePrice || ""
                                                font.pixelSize: 11
                                                font.strikeout: true
                                                color: "#64748b"
                                            }
                                            Rectangle {
                                                visible: Boolean(detailFlick.d.isOnSale) && (detailFlick.d.discountPercent || 0) > 0
                                                implicitWidth: dp2.implicitWidth + 10
                                                implicitHeight: 19
                                                radius: 4
                                                color: "#14532d"
                                                border.color: "#22c55e"
                                                Text {
                                                    id: dp2
                                                    anchors.centerIn: parent
                                                    text: "-" + (detailFlick.d.discountPercent || 0) + "%"
                                                    font.bold: true
                                                    font.pixelSize: 11
                                                    color: "#86efac"
                                                }
                                            }
                                        }

                                        Text {
                                            readonly property string usdStr: (!Boolean(detailFlick.d.isFree) && (detailFlick.d.currentStoreUsdText || "") !== "")
                                                                           ? ("折合 " + detailFlick.d.currentStoreUsdText)
                                                                           : ""
                                            readonly property string endStr: (Boolean(detailFlick.d.isOnSale) && (detailFlick.d.discountEndText || "") !== "")
                                                                           ? ("优惠截止：" + (detailFlick.d.discountEndText || "")
                                                                              + ((detailFlick.d.discountCountdown || "") !== "" ? ("（" + detailFlick.d.discountCountdown + "）") : ""))
                                                                           : ""
                                            visible: usdStr !== "" || endStr !== ""
                                            text: usdStr !== "" && endStr !== ""
                                                  ? (usdStr + " · " + endStr)
                                                  : (usdStr !== "" ? usdStr : endStr)
                                            font.pixelSize: 11
                                            color: endStr !== "" ? "#86efac" : "#cbd5e1"
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                        }
                                    }
                                }

                                // Rating Card
                                Rectangle {
                                    width: metricsFlow.cardW
                                    height: 96
                                    radius: 10
                                    color: "#8807122b"
                                    border.color: "#274372"

                                    ColumnLayout {
                                        anchors.fill: parent
                                        anchors.margins: 12
                                        spacing: 4

                                        Text {
                                            Layout.fillWidth: true
                                            text: "PlayStation 玩家评分"
                                            font.pixelSize: 11
                                            color: "#94a3b8"
                                            elide: Text.ElideRight
                                        }

                                        RowLayout {
                                            spacing: 4
                                            Text {
                                                text: (detailFlick.d.averageRating || 0) > 0
                                                      ? ("★ " + Number(detailFlick.d.averageRating).toFixed(2))
                                                      : "暂无评分"
                                                font.bold: true
                                                font.pixelSize: 19
                                                color: "#fbbf24"
                                            }
                                            Text {
                                                visible: (detailFlick.d.averageRating || 0) > 0
                                                text: "/ 5"
                                                font.pixelSize: 12
                                                color: "#94a3b8"
                                            }
                                        }

                                        Text {
                                            Layout.fillWidth: true
                                            text: (detailFlick.d.totalRatingsCount || 0) > 0
                                                  ? (storeRoot.formatCount(detailFlick.d.totalRatingsCount) + " 条玩家评价")
                                                  : "评价样本不足"
                                            font.pixelSize: 11
                                            color: "#cbd5e1"
                                            elide: Text.ElideRight
                                        }
                                    }
                                }

                                // Chart Status & Top 10 stats
                                Repeater {
                                    model: detailFlick.d.chartStats || []
                                    delegate: Rectangle {
                                        id: csCard
                                        required property var modelData
                                        width: metricsFlow.cardW
                                        height: 96
                                        radius: 10
                                        color: "#8807122b"
                                        border.color: "#274372"

                                        ColumnLayout {
                                            anchors.fill: parent
                                            anchors.margins: 12
                                            spacing: 5
                                            Text {
                                                Layout.fillWidth: true
                                                text: csCard.modelData.label || ""
                                                font.pixelSize: 11
                                                color: "#94a3b8"
                                                elide: Text.ElideRight
                                            }
                                            Text {
                                                Layout.fillWidth: true
                                                text: csCard.modelData.value || ""
                                                font.bold: true
                                                font.pixelSize: 15
                                                color: "#38bdf8"
                                                wrapMode: Text.WordWrap
                                                maximumLineCount: 2
                                                elide: Text.ElideRight
                                            }
                                        }
                                    }
                                }
                            }

                            // Official sales line (e.g. Take-Two 230M shipped)
                            Text {
                                Layout.fillWidth: true
                                visible: (detailFlick.d.officialSales || "") !== ""
                                text: "官方公开销量：" + (detailFlick.d.officialSales || "")
                                font.pixelSize: 12
                                color: "#93c5fd"
                                wrapMode: Text.WordWrap
                            }
                        }
                    }

                    // 3. Where it sells & All Store Chart Rankings (Featured + Other stores)
                    Rectangle {
                        Layout.fillWidth: true
                        visible: (detailFlick.d.regionSummaryTiles || []).length > 0
                                 || (detailFlick.d.featuredStores || []).length > 0
                                 || (detailFlick.d.otherStores || []).length > 0
                        implicitHeight: sellCol.implicitHeight + 24
                        radius: 12
                        color: "#7a0a1632"
                        border.color: "#243d6b"

                        ColumnLayout {
                            id: sellCol
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 12

                            Text {
                                text: "全球各区服销量排名表现"
                                font.bold: true
                                font.pixelSize: 14
                                color: "#ffffff"
                            }

                            Text {
                                Layout.fillWidth: true
                                visible: (detailFlick.d.whereItSellsLine || "") !== ""
                                text: detailFlick.d.whereItSellsLine || ""
                                font.pixelSize: 12
                                color: "#7dd3fc"
                                wrapMode: Text.WordWrap
                            }

                            // Continent Heatmap Tiles
                            Flow {
                                id: contFlow
                                Layout.fillWidth: true
                                visible: (detailFlick.d.regionSummaryTiles || []).length > 0
                                spacing: 10
                                readonly property int cols: width >= 900 ? 6 : (width >= 560 ? 3 : 2)
                                readonly property real tileW: Math.max(145, Math.floor((width - spacing * (cols - 1)) / cols))

                                Repeater {
                                    model: detailFlick.d.regionSummaryTiles || []
                                    delegate: Rectangle {
                                        id: rgTile
                                        required property var modelData
                                        width: contFlow.tileW
                                        implicitHeight: rgTileCol.implicitHeight + 18
                                        radius: 10
                                        color: storeRoot.tierBgColor(rgTile.modelData.tier || "t3")
                                        border.color: storeRoot.tierBorderColor(rgTile.modelData.tier || "t3")
                                        border.width: 1

                                        ColumnLayout {
                                            id: rgTileCol
                                            anchors.fill: parent
                                            anchors.margins: 9
                                            spacing: 3

                                            Text {
                                                Layout.fillWidth: true
                                                text: rgTile.modelData.name || ""
                                                font.bold: true
                                                font.pixelSize: 11
                                                color: "#e2e8f0"
                                                elide: Text.ElideRight
                                            }
                                            RowLayout {
                                                spacing: 6
                                                Text {
                                                    text: rgTile.modelData.rankText || ""
                                                    font.bold: true
                                                    font.pixelSize: 16
                                                    color: "#ffffff"
                                                }
                                                Text {
                                                    text: rgTile.modelData.sublabel || ""
                                                    font.pixelSize: 10
                                                    color: "#94a3b8"
                                                }
                                            }
                                            Text {
                                                Layout.fillWidth: true
                                                visible: (rgTile.modelData.topStores || "") !== ""
                                                text: rgTile.modelData.topStores || ""
                                                font.pixelSize: 10
                                                color: "#93c5fd"
                                                elide: Text.ElideRight
                                            }
                                        }
                                    }
                                }
                            }

                            // Featured Stores
                            Text {
                                visible: (detailFlick.d.featuredStores || []).length > 0
                                text: "重点关注区服排名"
                                font.bold: true
                                font.pixelSize: 12
                                color: "#94a3b8"
                            }

                            Flow {
                                id: featFlow
                                Layout.fillWidth: true
                                visible: (detailFlick.d.featuredStores || []).length > 0
                                spacing: 8
                                readonly property int cols: width >= 940 ? 5 : (width >= 640 ? 3 : 2)
                                readonly property real cellW: Math.max(165, Math.floor((width - spacing * (cols - 1)) / cols))

                                Repeater {
                                    model: detailFlick.d.featuredStores || []
                                    delegate: Rectangle {
                                        id: fCell
                                        required property var modelData
                                        width: featFlow.cellW
                                        height: 36
                                        radius: 8
                                        color: storeRoot.tierBgColor(fCell.modelData.tier || "t3")
                                        border.color: storeRoot.tierBorderColor(fCell.modelData.tier || "t3")

                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.leftMargin: 10
                                            anchors.rightMargin: 10
                                            spacing: 6

                                            Text {
                                                text: fCell.modelData.storeCode || ""
                                                font.bold: true
                                                font.pixelSize: 10
                                                color: "#94a3b8"
                                            }
                                            Text {
                                                Layout.fillWidth: true
                                                text: fCell.modelData.storeName || ""
                                                font.pixelSize: 11
                                                color: "#f1f5f9"
                                                elide: Text.ElideRight
                                            }
                                            Text {
                                                visible: (fCell.modelData.moveDir || "") === "up" || (fCell.modelData.moveDir || "") === "down"
                                                text: (fCell.modelData.moveDir === "up" ? "▲" : "▼") + (fCell.modelData.moveDelta || "")
                                                font.bold: true
                                                font.pixelSize: 10
                                                color: fCell.modelData.moveDir === "up" ? "#4ade80" : "#f87171"
                                            }
                                            Text {
                                                text: fCell.modelData.rank || ""
                                                font.bold: true
                                                font.pixelSize: 12
                                                color: "#ffffff"
                                            }
                                        }
                                    }
                                }
                            }

                            // Other Stores Toggle + Grid
                            RowLayout {
                                Layout.fillWidth: true
                                visible: (detailFlick.d.otherStores || []).length > 0
                                Text {
                                    text: "其他国家 / 地区榜单 (" + (detailFlick.d.otherStores || []).length + " 个区服)"
                                    font.bold: true
                                    font.pixelSize: 12
                                    color: "#94a3b8"
                                    Layout.fillWidth: true
                                }
                                DesktopButton {
                                    text: storeRoot.showOtherStores ? "收起" : "展开全部区服排名"
                                    flat: true
                                    implicitHeight: 26
                                    hPadding: 10
                                    font.pixelSize: 11
                                    onClicked: storeRoot.showOtherStores = !storeRoot.showOtherStores
                                }
                            }

                            Flow {
                                id: otherFlow
                                Layout.fillWidth: true
                                visible: storeRoot.showOtherStores && (detailFlick.d.otherStores || []).length > 0
                                spacing: 8
                                readonly property int cols: width >= 940 ? 5 : (width >= 640 ? 3 : 2)
                                readonly property real cellW: Math.max(165, Math.floor((width - spacing * (cols - 1)) / cols))

                                Repeater {
                                    model: detailFlick.d.otherStores || []
                                    delegate: Rectangle {
                                        id: oCell
                                        required property var modelData
                                        width: otherFlow.cellW
                                        height: 36
                                        radius: 8
                                        color: storeRoot.tierBgColor(oCell.modelData.tier || "t3")
                                        border.color: storeRoot.tierBorderColor(oCell.modelData.tier || "t3")

                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.leftMargin: 10
                                            anchors.rightMargin: 10
                                            spacing: 6

                                            Text {
                                                text: oCell.modelData.storeCode || ""
                                                font.bold: true
                                                font.pixelSize: 10
                                                color: "#94a3b8"
                                            }
                                            Text {
                                                Layout.fillWidth: true
                                                text: oCell.modelData.storeName || ""
                                                font.pixelSize: 11
                                                color: "#f1f5f9"
                                                elide: Text.ElideRight
                                            }
                                            Text {
                                                visible: (oCell.modelData.moveDir || "") === "up" || (oCell.modelData.moveDir || "") === "down"
                                                text: (oCell.modelData.moveDir === "up" ? "▲" : "▼") + (oCell.modelData.moveDelta || "")
                                                font.bold: true
                                                font.pixelSize: 10
                                                color: oCell.modelData.moveDir === "up" ? "#4ade80" : "#f87171"
                                            }
                                            Text {
                                                text: oCell.modelData.rank || ""
                                                font.bold: true
                                                font.pixelSize: 12
                                                color: "#ffffff"
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // 4. Price History Trend Chart & Steps (from ps-store-db)
                    Rectangle {
                        Layout.fillWidth: true
                        visible: (detailFlick.ph.svgPath || "") !== "" || (detailFlick.ph.steps || []).length > 0
                        implicitHeight: phCol.implicitHeight + 24
                        radius: 12
                        color: "#7a0a1632"
                        border.color: "#243d6b"

                        ColumnLayout {
                            id: phCol
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 10

                            RowLayout {
                                Layout.fillWidth: true
                                Text {
                                    text: "价格历史趋势（" + (detailFlick.d.storeRegionLabel || Chiaki.psnStoreRegion) + "）"
                                    font.bold: true
                                    font.pixelSize: 14
                                    color: "#ffffff"
                                    Layout.fillWidth: true
                                }
                                Text {
                                    visible: (detailFlick.ph.summary || "") !== ""
                                    text: detailFlick.ph.summary || ""
                                    font.pixelSize: 11
                                    color: "#7dd3fc"
                                }
                            }

                            // Price History Step Line Chart rendered in QML Canvas with Y & X Date Axes + Hover Tooltip
                            Rectangle {
                                id: phChartBox
                                Layout.fillWidth: true
                                visible: (detailFlick.ph.chartPoints || []).length > 0 || (detailFlick.ph.svgPath || "") !== ""
                                implicitHeight: 224
                                radius: 10
                                color: "#071026"
                                border.color: "#1e3763"

                                property int hoveredNodeIndex: -1
                                property int hoveredStepIndex: -1
                                readonly property var chartNodes: detailFlick.ph.chartNodes || []
                                readonly property int activeNodeIndex: {
                                    if (hoveredNodeIndex >= 0 && hoveredNodeIndex < chartNodes.length)
                                        return hoveredNodeIndex;
                                    if (hoveredStepIndex >= 0) {
                                        for (let i = 0; i < chartNodes.length; ++i) {
                                            const si = chartNodes[i].stepIndex;
                                            if (si !== undefined && si === hoveredStepIndex)
                                                return i;
                                        }
                                    }
                                    return -1;
                                }
                                readonly property var activeNode: (activeNodeIndex >= 0 && activeNodeIndex < chartNodes.length)
                                                                  ? chartNodes[activeNodeIndex] : null

                                Text {
                                    id: phHiLbl
                                    anchors.left: parent.left
                                    anchors.top: parent.top
                                    anchors.margins: 10
                                    text: "区间最高：" + (detailFlick.ph.yHigh || "") + "  ·  移动鼠标到折线节点可查看各日期价格"
                                    font.bold: true
                                    font.pixelSize: 11
                                    color: "#cbd5e1"
                                }

                                Text {
                                    anchors.right: parent.right
                                    anchors.top: parent.top
                                    anchors.margins: 10
                                    text: "绿色背景区间 = 打折促销期 · 蓝线 = 售价趋势"
                                    font.pixelSize: 10
                                    color: "#4ade80"
                                }

                                // Left Y-Axis Price Scale Labels aligned to 10/120, 60/120, 110/120 grid lines
                                Item {
                                    id: phYAxisCol
                                    anchors.left: parent.left
                                    anchors.leftMargin: 10
                                    anchors.top: priceCanvas.top
                                    anchors.bottom: priceCanvas.bottom
                                    width: 68

                                    readonly property var yTicks: detailFlick.ph.yTicks || [detailFlick.ph.yHigh || "", "", detailFlick.ph.yLow || ""]

                                    Repeater {
                                        model: phYAxisCol.yTicks
                                        delegate: Item {
                                            required property string modelData
                                            required property int index
                                            readonly property real normY: index === 0 ? (10.0 / 120.0) : (index === 1 ? (60.0 / 120.0) : (110.0 / 120.0))
                                            visible: modelData !== ""
                                            x: 0
                                            y: Math.round(normY * phYAxisCol.height - height * 0.5)
                                            width: phYAxisCol.width
                                            height: 16

                                            Text {
                                                anchors.left: parent.left
                                                anchors.right: yTickMark.left
                                                anchors.rightMargin: 4
                                                anchors.verticalCenter: parent.verticalCenter
                                                horizontalAlignment: Text.AlignRight
                                                text: modelData
                                                font.pixelSize: 10
                                                font.bold: index !== 1
                                                color: index === 2 ? "#4ade80" : (index === 0 ? "#e2e8f0" : "#94a3b8")
                                                elide: Text.ElideLeft
                                            }

                                            Rectangle {
                                                id: yTickMark
                                                anchors.right: parent.right
                                                anchors.verticalCenter: parent.verticalCenter
                                                width: 4
                                                height: 1
                                                color: "#475569"
                                            }
                                        }
                                    }

                                    // Vertical Y-axis spine line
                                    Rectangle {
                                        anchors.right: parent.right
                                        anchors.top: parent.top
                                        anchors.bottom: parent.bottom
                                        width: 1
                                        color: "#28406d"
                                    }
                                }

                                Canvas {
                                    id: priceCanvas
                                    renderTarget: Canvas.Image
                                    anchors.left: phYAxisCol.right
                                    anchors.right: parent.right
                                    anchors.top: phHiLbl.bottom
                                    anchors.bottom: phXAxisRow.top
                                    anchors.leftMargin: 2
                                    anchors.rightMargin: 16
                                    anchors.topMargin: 10
                                    anchors.bottomMargin: 6

                                    property real revealProgress: 0.0
                                    property var chartModel: detailFlick.ph
                                    property int hoverIdx: phChartBox.activeNodeIndex

                                    function playReveal() {
                                        revealAnim.stop();
                                        revealProgress = 0.0;
                                        revealAnim.start();
                                    }

                                    NumberAnimation on revealProgress {
                                        id: revealAnim
                                        from: 0.0
                                        to: 1.0
                                        duration: 650
                                        easing.type: Easing.OutCubic
                                        running: false
                                    }

                                    Component.onCompleted: if (visible) playReveal()
                                    onChartModelChanged: {
                                        phChartBox.hoveredNodeIndex = -1;
                                        playReveal();
                                    }
                                    onVisibleChanged: if (visible) playReveal()
                                    onRevealProgressChanged: requestPaint()
                                    onHoverIdxChanged: requestPaint()
                                    onWidthChanged: requestPaint()
                                    onHeightChanged: requestPaint()

                                    onPaint: {
                                        const ctx = getContext("2d");
                                        ctx.clearRect(0, 0, width, height);
                                        const phData = detailFlick.ph;
                                        if (!phData || width <= 0 || height <= 0)
                                            return;

                                        const sx = width / 600.0;
                                        const sy = height / 120.0;

                                        // 1. Sale background bands (fade in smoothly with revealProgress)
                                        const rects = phData.saleRects || [];
                                        const saleAlpha = 0.16 * Math.min(1.0, revealProgress * 1.4);
                                        ctx.fillStyle = "rgba(34, 197, 94, " + saleAlpha.toFixed(3) + ")";
                                        for (let i = 0; i < rects.length; ++i) {
                                            const rx = (rects[i].x || 0) * sx;
                                            const rw = (rects[i].width || 0) * sx;
                                            ctx.fillRect(rx, 0, rw, height);
                                        }

                                        // 2. Horizontal grid lines aligned to Y-axis ticks (y=10, y=60, y=110)
                                        ctx.strokeStyle = "rgba(148, 163, 184, 0.22)";
                                        ctx.lineWidth = 1;
                                        const gridNorms = [10.0 / 120.0, 60.0 / 120.0, 110.0 / 120.0];
                                        for (let g = 0; g < gridNorms.length; ++g) {
                                            const gy = Math.round(gridNorms[g] * height) + 0.5;
                                            ctx.beginPath();
                                            ctx.moveTo(0, gy);
                                            ctx.lineTo(width, gy);
                                            ctx.stroke();
                                        }

                                        // 3. Collect chart polyline points
                                        let pts = phData.chartPoints || [];
                                        if (pts.length === 0 && phData.svgPath) {
                                            const tokens = String(phData.svgPath).replace(/([MHVLmhvl])/g, " $1 ").trim().split(/\s+/);
                                            pts = [];
                                            let cx = 0, cy = 0, idx = 0;
                                            while (idx < tokens.length) {
                                                const cmd = tokens[idx++];
                                                if ((cmd === "M" || cmd === "L") && idx + 1 < tokens.length) {
                                                    cx = parseFloat(tokens[idx++]);
                                                    cy = parseFloat(tokens[idx++]);
                                                    pts.push({ x: cx, y: cy });
                                                } else if (cmd === "H" && idx < tokens.length) {
                                                    cx = parseFloat(tokens[idx++]);
                                                    pts.push({ x: cx, y: cy });
                                                } else if (cmd === "V" && idx < tokens.length) {
                                                    cy = parseFloat(tokens[idx++]);
                                                    pts.push({ x: cx, y: cy });
                                                }
                                            }
                                        }
                                        if (pts.length === 0)
                                            return;

                                        // 4. Animated left-to-right clip for fill & step curve
                                        const clipW = Math.max(2.0, width * Math.max(0.0, Math.min(1.0, revealProgress)));
                                        ctx.save();
                                        ctx.beginPath();
                                        ctx.rect(0, 0, clipW, height);
                                        ctx.clip();

                                        // Gradient fill under step curve
                                        const grad = ctx.createLinearGradient(0, 0, 0, height);
                                        grad.addColorStop(0.0, "rgba(56, 189, 248, 0.28)");
                                        grad.addColorStop(1.0, "rgba(56, 189, 248, 0.03)");
                                        ctx.beginPath();
                                        ctx.moveTo(pts[0].x * sx, height);
                                        for (let i = 0; i < pts.length; ++i) {
                                            ctx.lineTo(pts[i].x * sx, pts[i].y * sy);
                                        }
                                        ctx.lineTo(pts[pts.length - 1].x * sx, height);
                                        ctx.closePath();
                                        ctx.fillStyle = grad;
                                        ctx.fill();

                                        // Subtle outer glow stroke
                                        ctx.beginPath();
                                        ctx.moveTo(pts[0].x * sx, pts[0].y * sy);
                                        for (let i = 1; i < pts.length; ++i) {
                                            ctx.lineTo(pts[i].x * sx, pts[i].y * sy);
                                        }
                                        ctx.strokeStyle = "rgba(56, 189, 248, 0.25)";
                                        ctx.lineWidth = 6.0;
                                        ctx.lineJoin = "round";
                                        ctx.stroke();

                                        // Crisp primary step curve
                                        ctx.beginPath();
                                        ctx.moveTo(pts[0].x * sx, pts[0].y * sy);
                                        for (let i = 1; i < pts.length; ++i) {
                                            ctx.lineTo(pts[i].x * sx, pts[i].y * sy);
                                        }
                                        ctx.strokeStyle = "#38bdf8";
                                        ctx.lineWidth = 2.6;
                                        ctx.lineJoin = "round";
                                        ctx.stroke();

                                        ctx.restore();

                                        // 5. Animated leading spark tip during draw-in
                                        if (revealProgress > 0.02 && revealProgress < 0.995) {
                                            const headSvgX = 600.0 * revealProgress;
                                            let headY = pts[0].y;
                                            for (let i = 1; i < pts.length; ++i) {
                                                if (pts[i].x <= headSvgX)
                                                    headY = pts[i].y;
                                                else
                                                    break;
                                            }
                                            ctx.beginPath();
                                            ctx.arc(clipW, headY * sy, 4.5, 0, Math.PI * 2);
                                            ctx.fillStyle = "#7dd3fc";
                                            ctx.fill();
                                        }

                                        // 6. Interactive nodes with pop-in scale & hover highlight
                                        const nodes = phData.chartNodes || [];
                                        for (let i = 0; i < nodes.length; ++i) {
                                            const nx = (nodes[i].x || 0) * sx;
                                            const ny = (nodes[i].y || 0) * sy;
                                            if (nx > clipW + 2)
                                                continue;
                                            const distRatio = Math.max(0.0, Math.min(1.0, (clipW - nx + 18.0) / 18.0));
                                            const isActive = (i === phChartBox.activeNodeIndex);
                                            const isSale = Boolean(nodes[i].onSale);
                                            const r = (isActive ? 5.2 : 3.5) * distRatio;

                                            if (isActive) {
                                                // Vertical crosshair guideline
                                                ctx.save();
                                                ctx.strokeStyle = "rgba(125, 211, 252, 0.55)";
                                                ctx.lineWidth = 1;
                                                ctx.beginPath();
                                                ctx.moveTo(nx, 0);
                                                ctx.lineTo(nx, height);
                                                ctx.stroke();
                                                ctx.restore();

                                                // Outer glow halo
                                                ctx.beginPath();
                                                ctx.arc(nx, ny, 9.5, 0, Math.PI * 2);
                                                ctx.fillStyle = isSale ? "rgba(74, 222, 128, 0.28)" : "rgba(56, 189, 248, 0.30)";
                                                ctx.fill();
                                            }

                                            ctx.beginPath();
                                            ctx.arc(nx, ny, r, 0, Math.PI * 2);
                                            ctx.fillStyle = isActive ? "#ffffff" : (isSale ? "#bbf7d0" : "#e0f2fe");
                                            ctx.fill();
                                            ctx.strokeStyle = isSale ? "#22c55e" : "#0284c7";
                                            ctx.lineWidth = isActive ? 2.2 : 1.6;
                                            ctx.stroke();
                                        }
                                    }

                                    MouseArea {
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: phChartBox.chartNodes.length > 0 ? Qt.PointingHandCursor : Qt.ArrowCursor

                                        function updateHover(mx, my) {
                                            const nodes = phChartBox.chartNodes;
                                            if (!nodes || nodes.length === 0 || priceCanvas.width <= 0 || priceCanvas.height <= 0) {
                                                phChartBox.hoveredNodeIndex = -1;
                                                return;
                                            }
                                            const sx = priceCanvas.width / 600.0;
                                            const sy = priceCanvas.height / 120.0;
                                            let bestIdx = -1;
                                            let bestScore = 1e12;
                                            for (let i = 0; i < nodes.length; ++i) {
                                                const dx = (nodes[i].x || 0) * sx - mx;
                                                const dy = (nodes[i].y || 0) * sy - my;
                                                const score = Math.abs(dx) * 1.4 + Math.abs(dy) * 0.45;
                                                if (score < bestScore) {
                                                    bestScore = score;
                                                    bestIdx = i;
                                                }
                                            }
                                            phChartBox.hoveredNodeIndex = bestIdx;
                                        }

                                        onEntered: updateHover(mouseX, mouseY)
                                        onPositionChanged: (mouse) => updateHover(mouse.x, mouse.y)
                                        onExited: phChartBox.hoveredNodeIndex = -1
                                    }

                                    // Floating animated node price tooltip
                                    Rectangle {
                                        id: nodeTooltip
                                        visible: phChartBox.activeNode !== null && priceCanvas.width > 0
                                        opacity: visible ? 1.0 : 0.0
                                        scale: visible ? 1.0 : 0.92
                                        z: 20
                                        radius: 8
                                        color: "#eb091633"
                                        border.width: 1
                                        border.color: (phChartBox.activeNode && phChartBox.activeNode.onSale) ? "#22c55e" : "#38bdf8"
                                        implicitWidth: ttCol.implicitWidth + 18
                                        implicitHeight: ttCol.implicitHeight + 12

                                        readonly property real rawNodeX: phChartBox.activeNode
                                                                         ? ((phChartBox.activeNode.x || 0) * priceCanvas.width / 600.0) : 0
                                        readonly property real rawNodeY: phChartBox.activeNode
                                                                         ? ((phChartBox.activeNode.y || 0) * priceCanvas.height / 120.0) : 0

                                        x: Math.max(4, Math.min(priceCanvas.width - width - 4, rawNodeX - width * 0.5))
                                        y: rawNodeY >= height + 16
                                           ? Math.max(2, rawNodeY - height - 14)
                                           : Math.min(priceCanvas.height - height - 2, rawNodeY + 14)

                                        Behavior on x { NumberAnimation { duration: 110; easing.type: Easing.OutCubic } }
                                        Behavior on y { NumberAnimation { duration: 110; easing.type: Easing.OutCubic } }
                                        Behavior on opacity { NumberAnimation { duration: 120 } }
                                        Behavior on scale { NumberAnimation { duration: 130; easing.type: Easing.OutCubic } }

                                        ColumnLayout {
                                            id: ttCol
                                            anchors.centerIn: parent
                                            spacing: 2

                                            RowLayout {
                                                spacing: 6
                                                Text {
                                                    text: phChartBox.activeNode ? (phChartBox.activeNode.date || "") : ""
                                                    font.pixelSize: 10
                                                    color: "#94a3b8"
                                                }
                                                Rectangle {
                                                    visible: Boolean(phChartBox.activeNode && (phChartBox.activeNode.discountText || "") !== "")
                                                    implicitWidth: ttDisc.implicitWidth + 8
                                                    implicitHeight: 15
                                                    radius: 4
                                                    color: "#14532d"
                                                    border.color: "#22c55e"
                                                    Text {
                                                        id: ttDisc
                                                        anchors.centerIn: parent
                                                        text: phChartBox.activeNode ? (phChartBox.activeNode.discountText || "") : ""
                                                        font.bold: true
                                                        font.pixelSize: 9
                                                        color: "#86efac"
                                                    }
                                                }
                                                Text {
                                                    visible: Boolean(phChartBox.activeNode && phChartBox.activeNode.isLatest)
                                                    text: "当前"
                                                    font.bold: true
                                                    font.pixelSize: 9
                                                    color: "#38bdf8"
                                                }
                                            }

                                            Text {
                                                text: phChartBox.activeNode ? (phChartBox.activeNode.price || "") : ""
                                                font.bold: true
                                                font.pixelSize: 13
                                                color: (phChartBox.activeNode && phChartBox.activeNode.onSale) ? "#4ade80" : "#f8fafc"
                                            }
                                        }
                                    }
                                }

                                // X-Axis Date Labels Row
                                RowLayout {
                                    id: phXAxisRow
                                    anchors.left: priceCanvas.left
                                    anchors.right: priceCanvas.right
                                    anchors.bottom: phLoRow.top
                                    anchors.bottomMargin: 4
                                    spacing: 0

                                    Repeater {
                                        model: detailFlick.ph.xTicks || [detailFlick.ph.xStart || "", detailFlick.ph.xEnd || ""]
                                        delegate: Text {
                                            id: xTickTxt
                                            required property string modelData
                                            required property int index
                                            readonly property int totalTicks: (detailFlick.ph.xTicks || []).length > 0
                                                                              ? (detailFlick.ph.xTicks || []).length : 2
                                            Layout.fillWidth: true
                                            horizontalAlignment: index === 0
                                                                 ? Text.AlignLeft
                                                                 : (index === totalTicks - 1 ? Text.AlignRight : Text.AlignHCenter)
                                            text: xTickTxt.modelData
                                            font.pixelSize: 10
                                            color: "#94a3b8"
                                        }
                                    }
                                }

                                RowLayout {
                                    id: phLoRow
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.bottom: parent.bottom
                                    anchors.margins: 10

                                    Text {
                                        text: "区间最低：" + (detailFlick.ph.yLow || "")
                                        font.bold: true
                                        font.pixelSize: 11
                                        color: "#4ade80"
                                        Layout.fillWidth: true
                                    }
                                    Text {
                                        text: "时间跨度：" + (detailFlick.ph.xStart || "") + " ～ " + (detailFlick.ph.xEnd || "")
                                        font.pixelSize: 11
                                        color: "#94a3b8"
                                    }
                                }
                            }

                            // Chronological Price Step Badges (bidirectionally synced with chart hover)
                            Flow {
                                Layout.fillWidth: true
                                spacing: 8
                                Repeater {
                                    model: detailFlick.ph.steps || []
                                    delegate: Rectangle {
                                        id: stpPill
                                        required property var modelData
                                        required property int index
                                        readonly property bool isLinkedActive: phChartBox.activeNode !== null
                                                                               && phChartBox.activeNode.stepIndex !== undefined
                                                                               && phChartBox.activeNode.stepIndex === stpPill.index
                                        implicitWidth: stpRow.implicitWidth + 16
                                        implicitHeight: 28
                                        radius: 7
                                        color: isLinkedActive
                                               ? "#163b6e"
                                               : ((stpPill.modelData.discountText || "") !== "" ? "#0f2e22" : "#0b1633")
                                        border.color: isLinkedActive
                                                      ? "#38bdf8"
                                                      : ((stpPill.modelData.discountText || "") !== "" ? "#22c55e" : "#274372")

                                        HoverHandler {
                                            cursorShape: Qt.PointingHandCursor
                                            onHoveredChanged: {
                                                if (hovered)
                                                    phChartBox.hoveredStepIndex = stpPill.index;
                                                else if (phChartBox.hoveredStepIndex === stpPill.index)
                                                    phChartBox.hoveredStepIndex = -1;
                                            }
                                        }

                                        RowLayout {
                                            id: stpRow
                                            anchors.centerIn: parent
                                            spacing: 6
                                            Text {
                                                text: stpPill.modelData.date || ""
                                                font.pixelSize: 11
                                                color: "#94a3b8"
                                            }
                                            Text {
                                                text: stpPill.modelData.price || ""
                                                font.bold: true
                                                font.pixelSize: 11
                                                color: "#f8fafc"
                                            }
                                            Text {
                                                visible: (stpPill.modelData.discountText || "") !== ""
                                                text: stpPill.modelData.discountText || ""
                                                font.bold: true
                                                font.pixelSize: 11
                                                color: "#4ade80"
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // 5. Global Prices Across All ~49 Store Regions
                    Rectangle {
                        Layout.fillWidth: true
                        visible: (detailFlick.d.globalPrices || []).length > 0
                        implicitHeight: gpCol.implicitHeight + 24
                        radius: 12
                        color: "#7a0a1632"
                        border.color: "#243d6b"

                        ColumnLayout {
                            id: gpCol
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 10

                            RowLayout {
                                Layout.fillWidth: true
                                Text {
                                    text: "全球全区服价格对比 (共 " + (detailFlick.d.globalPrices || []).length + " 个区服，按美元从低到高)"
                                    font.bold: true
                                    font.pixelSize: 14
                                    color: "#ffffff"
                                    Layout.fillWidth: true
                                }
                                DesktopButton {
                                    visible: (detailFlick.d.globalPrices || []).length > 18
                                    text: storeRoot.showAllGlobalPrices
                                          ? "收起仅看前 18 个区服"
                                          : ("展开全部 " + (detailFlick.d.globalPrices || []).length + " 个区服")
                                    flat: true
                                    implicitHeight: 26
                                    hPadding: 10
                                    font.pixelSize: 11
                                    onClicked: storeRoot.showAllGlobalPrices = !storeRoot.showAllGlobalPrices
                                }
                            }

                            Flow {
                                id: gpFlow
                                Layout.fillWidth: true
                                spacing: 8
                                readonly property int cols: width >= 980 ? 6 : (width >= 660 ? 3 : 2)
                                readonly property real cellW: Math.max(150, Math.floor((width - spacing * (cols - 1)) / cols))

                                Repeater {
                                    model: {
                                        const arr = detailFlick.d.globalPrices || [];
                                        return storeRoot.showAllGlobalPrices ? arr : arr.slice(0, 18);
                                    }
                                    delegate: Rectangle {
                                        id: gpCell
                                        required property var modelData
                                        width: gpFlow.cellW
                                        height: 58
                                        radius: 8
                                        color: Boolean(gpCell.modelData.isOnSale) ? "#0e2920" : "#0a142d"
                                        border.color: gpCell.modelData.storeCode === Chiaki.psnStoreRegion
                                                      ? "#38bdf8"
                                                      : (Boolean(gpCell.modelData.isOnSale) ? "#22c55e" : "#223966")
                                        border.width: gpCell.modelData.storeCode === Chiaki.psnStoreRegion ? 1.5 : 1

                                        ColumnLayout {
                                            anchors.fill: parent
                                            anchors.margins: 8
                                            spacing: 2

                                            RowLayout {
                                                Layout.fillWidth: true
                                                Text {
                                                    Layout.fillWidth: true
                                                    text: (gpCell.modelData.storeCode || "") + " · " + (gpCell.modelData.storeName || "")
                                                    font.pixelSize: 11
                                                    color: "#cbd5e1"
                                                    elide: Text.ElideRight
                                                }
                                                Text {
                                                    visible: (gpCell.modelData.discountText || "") !== ""
                                                    text: gpCell.modelData.discountText || ""
                                                    font.bold: true
                                                    font.pixelSize: 10
                                                    color: "#4ade80"
                                                }
                                            }

                                            RowLayout {
                                                Layout.fillWidth: true
                                                Text {
                                                    text: gpCell.modelData.priceText || ""
                                                    font.bold: true
                                                    font.pixelSize: 12
                                                    color: "#ffffff"
                                                    Layout.fillWidth: true
                                                    elide: Text.ElideRight
                                                }
                                                Text {
                                                    visible: (gpCell.modelData.usdText || "") !== ""
                                                    text: gpCell.modelData.usdText || ""
                                                    font.pixelSize: 11
                                                    color: "#cbd5e1"
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // 6. Sony Description & Screenshots
                    Rectangle {
                        Layout.fillWidth: true
                        visible: (detailFlick.d.description || "") !== ""
                        implicitHeight: descCol.implicitHeight + 24
                        radius: 12
                        color: "#7a0a1632"
                        border.color: "#243d6b"

                        ColumnLayout {
                            id: descCol
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 8

                            Text {
                                text: "游戏简介 · 来自 PlayStation 官方商店"
                                font.bold: true
                                font.pixelSize: 14
                                color: "#ffffff"
                            }

                            Text {
                                Layout.fillWidth: true
                                text: detailFlick.d.description || ""
                                font.pixelSize: 12
                                lineHeight: 1.45
                                color: "#cbd5e1"
                                wrapMode: Text.WordWrap
                            }
                        }
                    }

                    // Key Highlights & Journey Insights (below Game Description)
                    Rectangle {
                        Layout.fillWidth: true
                        visible: (detailFlick.d.keyHighlights || []).length > 0 || (detailFlick.d.journeyPoints || []).length > 0
                        implicitHeight: hlCol.implicitHeight + 24
                        radius: 12
                        color: "#7a0a1632"
                        border.color: "#243d6b"

                        ColumnLayout {
                            id: hlCol
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 6

                            Text {
                                text: "关键亮点与趋势洞察"
                                font.bold: true
                                font.pixelSize: 14
                                color: "#ffffff"
                            }

                            Repeater {
                                model: (detailFlick.d.keyHighlights || []).concat(detailFlick.d.journeyPoints || [])
                                delegate: Text {
                                    id: ptTxt
                                    required property string modelData
                                    Layout.fillWidth: true
                                    text: "• " + ptTxt.modelData
                                    font.pixelSize: 12
                                    color: "#cbd5e1"
                                    wrapMode: Text.WordWrap
                                }
                            }
                        }
                    }

                    // Launch Stage Milestone & Competitor Comparison (<section class="ev" id="launch">)
                    Rectangle {
                        id: launchCard
                        Layout.fillWidth: true
                        readonly property var lm: detailFlick.d.launchMilestone || ({})
                        readonly property var steps: lm.steps || []
                        readonly property var cmpRows: lm.rows || []
                        visible: steps.length > 0 || (lm.headline || "") !== ""
                        implicitHeight: launchCol.implicitHeight + 24
                        radius: 12
                        color: "#7a0a1632"
                        border.color: "#243d6b"

                        ColumnLayout {
                            id: launchCol
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 12

                            RowLayout {
                                Layout.fillWidth: true
                                Text {
                                    text: "发售阶段里程碑与同类对比"
                                    font.bold: true
                                    font.pixelSize: 14
                                    color: "#ffffff"
                                    Layout.fillWidth: true
                                }
                                Text {
                                    visible: (launchCard.lm.footNote || "") !== ""
                                    text: launchCard.lm.footNote || ""
                                    font.pixelSize: 11
                                    color: "#94a3b8"
                                }
                            }

                            GridLayout {
                                Layout.fillWidth: true
                                columns: width >= 820 ? 2 : 1
                                columnSpacing: 16
                                rowSpacing: 12

                                // Left: 3-stage bar + headline + subtitle
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    Layout.preferredWidth: 100
                                    Layout.minimumWidth: 0
                                    Layout.alignment: Qt.AlignTop
                                    spacing: 10

                                    RowLayout {
                                        Layout.fillWidth: true
                                        visible: launchCard.steps.length > 0
                                        spacing: 8

                                        Repeater {
                                            model: launchCard.steps
                                            delegate: ColumnLayout {
                                                id: stItem
                                                required property var modelData
                                                Layout.fillWidth: true
                                                Layout.preferredWidth: 100
                                                Layout.minimumWidth: 0
                                                spacing: 4

                                                Rectangle {
                                                    Layout.fillWidth: true
                                                    implicitHeight: 3
                                                    radius: 1.5
                                                    color: stItem.modelData.state === "now"
                                                           ? "#60a5fa"
                                                           : (stItem.modelData.state === "done" ? "#3b82f6" : "#243d6b")
                                                    opacity: stItem.modelData.state === "now" ? 1.0 : 0.7
                                                }
                                                Text {
                                                    Layout.fillWidth: true
                                                    text: stItem.modelData.label || ""
                                                    font.bold: stItem.modelData.state === "now"
                                                    font.pixelSize: 12
                                                    color: stItem.modelData.state === "now" ? "#ffffff" : "#94a3b8"
                                                    elide: Text.ElideRight
                                                }
                                                Text {
                                                    Layout.fillWidth: true
                                                    text: stItem.modelData.dateText || ""
                                                    font.pixelSize: 11
                                                    color: "#cbd5e1"
                                                    elide: Text.ElideRight
                                                }
                                            }
                                        }
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        visible: (launchCard.lm.headline || "") !== ""
                                        text: launchCard.lm.headline || ""
                                        font.bold: true
                                        font.pixelSize: 16
                                        color: "#ffffff"
                                        wrapMode: Text.WordWrap
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        visible: (launchCard.lm.subtitle || "") !== ""
                                        text: launchCard.lm.subtitle || ""
                                        font.pixelSize: 12
                                        color: "#cbd5e1"
                                        wrapMode: Text.WordWrap
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        visible: (launchCard.lm.compareConceptId || "") !== "" && (launchCard.lm.compareGameTitle || "") !== ""
                                        DesktopButton {
                                            text: "查看对比游戏：" + (launchCard.lm.compareGameTitle || "")
                                            implicitHeight: 28
                                            hPadding: 11
                                            font.pixelSize: 11
                                            onClicked: Chiaki.openPsnStoreGame({
                                                conceptId: launchCard.lm.compareConceptId,
                                                title: launchCard.lm.compareGameTitle
                                            }, false)
                                        }
                                    }
                                }

                                // Right: 2-game comparison table
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    Layout.preferredWidth: 100
                                    Layout.minimumWidth: 0
                                    Layout.alignment: Qt.AlignTop
                                    visible: launchCard.cmpRows.length > 0
                                    spacing: 0

                                    RowLayout {
                                        Layout.fillWidth: true
                                        height: 28
                                        spacing: 8
                                        Item { Layout.preferredWidth: 130; Layout.minimumWidth: 110 }
                                        Text {
                                            text: launchCard.lm.gameA || detailFlick.d.title || "当前游戏"
                                            font.bold: true
                                            font.pixelSize: 11
                                            color: "#e2e8f0"
                                            horizontalAlignment: Text.AlignHCenter
                                            elide: Text.ElideRight
                                            Layout.preferredWidth: 90
                                            Layout.minimumWidth: 0
                                            Layout.fillWidth: true
                                        }
                                        Text {
                                            text: launchCard.lm.gameB || "对比游戏"
                                            font.bold: true
                                            font.pixelSize: 11
                                            color: "#93c5fd"
                                            horizontalAlignment: Text.AlignHCenter
                                            elide: Text.ElideRight
                                            Layout.preferredWidth: 90
                                            Layout.minimumWidth: 0
                                            Layout.fillWidth: true
                                        }
                                    }

                                    Repeater {
                                        model: launchCard.cmpRows
                                        delegate: Rectangle {
                                            id: lmRow
                                            required property var modelData
                                            Layout.fillWidth: true
                                            implicitHeight: 46
                                            color: "transparent"

                                            Rectangle {
                                                anchors.top: parent.top
                                                anchors.left: parent.left
                                                anchors.right: parent.right
                                                height: 1
                                                color: "#1e3763"
                                            }

                                            RowLayout {
                                                anchors.fill: parent
                                                spacing: 8

                                                Text {
                                                    text: lmRow.modelData.label || ""
                                                    font.pixelSize: 11
                                                    color: "#cbd5e1"
                                                    wrapMode: Text.WordWrap
                                                    Layout.preferredWidth: 130
                                                    Layout.minimumWidth: 110
                                                }

                                                Rectangle {
                                                    Layout.fillHeight: true
                                                    Layout.preferredWidth: 90
                                                    Layout.minimumWidth: 0
                                                    Layout.fillWidth: true
                                                    color: lmRow.modelData.leadA ? "#14382c" : "#550c1a3a"
                                                    ColumnLayout {
                                                        anchors.centerIn: parent
                                                        spacing: 1
                                                        Text {
                                                            Layout.alignment: Qt.AlignHCenter
                                                            text: lmRow.modelData.valA || "0"
                                                            font.bold: true
                                                            font.pixelSize: 13
                                                            color: lmRow.modelData.leadA ? "#4ade80" : "#f8fafc"
                                                        }
                                                        Text {
                                                            Layout.alignment: Qt.AlignHCenter
                                                            visible: (lmRow.modelData.subA || "") !== ""
                                                            text: lmRow.modelData.subA || ""
                                                            font.pixelSize: 10
                                                            color: "#94a3b8"
                                                        }
                                                    }
                                                }

                                                Rectangle {
                                                    Layout.fillHeight: true
                                                    Layout.preferredWidth: 90
                                                    Layout.minimumWidth: 0
                                                    Layout.fillWidth: true
                                                    color: lmRow.modelData.leadB ? "#14382c" : "#550c1a3a"
                                                    ColumnLayout {
                                                        anchors.centerIn: parent
                                                        spacing: 1
                                                        Text {
                                                            Layout.alignment: Qt.AlignHCenter
                                                            text: lmRow.modelData.valB || "0"
                                                            font.bold: true
                                                            font.pixelSize: 13
                                                            color: lmRow.modelData.leadB ? "#4ade80" : "#f8fafc"
                                                        }
                                                        Text {
                                                            Layout.alignment: Qt.AlignHCenter
                                                            visible: (lmRow.modelData.subB || "") !== ""
                                                            text: lmRow.modelData.subB || ""
                                                            font.pixelSize: 10
                                                            color: "#94a3b8"
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        visible: (detailFlick.d.screenshots || []).length > 0
                        spacing: 8

                        Text {
                            text: "游戏截图预览"
                            font.bold: true
                            font.pixelSize: 14
                            color: "#ffffff"
                        }

                        Flickable {
                            Layout.fillWidth: true
                            implicitHeight: 132
                            contentWidth: shotsRow.implicitWidth
                            contentHeight: 132
                            clip: true
                            flickableDirection: Flickable.HorizontalFlick

                            Row {
                                id: shotsRow
                                spacing: 10
                                Repeater {
                                    model: detailFlick.d.screenshots || []
                                    delegate: Rectangle {
                                        id: shotCard
                                        required property string modelData
                                        width: 224
                                        height: 126
                                        radius: 8
                                        color: "#070e1f"
                                        border.color: "#274372"
                                        clip: true

                                        DesktopRemoteImage {
                                            anchors.fill: parent
                                            anchors.margins: 1
                                            decodeWidth: 448
                                            decodeHeight: 252
                                            cache: false
                                            imageUrl: shotCard.modelData
                                            fillMode: Image.PreserveAspectCrop
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // 7. Related Games ("Games like ...")
                    ColumnLayout {
                        Layout.fillWidth: true
                        visible: (detailFlick.d.relatedGames || []).length > 0
                        spacing: 8

                        Text {
                            text: "相似作品推荐"
                            font.bold: true
                            font.pixelSize: 14
                            color: "#ffffff"
                        }

                        Flow {
                            id: likeFlow
                            Layout.fillWidth: true
                            spacing: 10
                            readonly property int cols: width >= 980 ? 6 : (width >= 660 ? 4 : 2)
                            readonly property real cardW: Math.max(145, Math.floor((width - spacing * (cols - 1)) / cols))

                            Repeater {
                                model: detailFlick.d.relatedGames || []
                                delegate: Rectangle {
                                    id: relCard
                                    required property var modelData
                                    width: likeFlow.cardW
                                    height: likeFlow.cardW + 42
                                    radius: 10
                                    color: relHover.hovered ? "#96142c5c" : "#780b1834"
                                    border.color: relHover.hovered ? "#38bdf8" : "#233d6b"
                                    clip: true

                                    HoverHandler { id: relHover; cursorShape: Qt.PointingHandCursor }
                                    MouseArea {
                                        anchors.fill: parent
                                        onClicked: Chiaki.openPsnStoreGame(relCard.modelData, false)
                                    }

                                    ColumnLayout {
                                        anchors.fill: parent
                                        anchors.margins: 8
                                        spacing: 5

                                        DesktopRemoteImage {
                                            Layout.fillWidth: true
                                            Layout.fillHeight: true
                                            decodeWidth: 300
                                            decodeHeight: 300
                                            cache: false
                                            imageUrl: relCard.modelData.coverUrl || ""
                                            fillMode: Image.PreserveAspectCrop
                                        }

                                        Text {
                                            Layout.fillWidth: true
                                            text: storeRoot.displayTitle(relCard.modelData)
                                            font.bold: true
                                            font.pixelSize: 11
                                            color: "#f1f5f9"
                                            elide: Text.ElideRight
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
    }
}
