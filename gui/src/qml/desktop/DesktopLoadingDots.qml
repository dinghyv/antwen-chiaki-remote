import QtQuick

Item {
    id: dotsRoot

    property bool running: true
    property int dotCount: 5
    property real dotSize: 6
    property color dotColor: "#38bdf8"
    property int durationMs: 2100
    property real progress: 0.0

    implicitWidth: 220
    implicitHeight: Math.max(14, Math.ceil(dotSize * 1.8))

    NumberAnimation on progress {
        from: 0.0
        to: 1.0
        duration: dotsRoot.durationMs
        loops: Animation.Infinite
        running: dotsRoot.running && dotsRoot.visible
    }

    Repeater {
        model: dotsRoot.dotCount

        delegate: Item {
            id: dotSlot
            required property int index

            readonly property real stagger: dotsRoot.dotCount > 1
                                            ? (index * (0.34 / (dotsRoot.dotCount - 1)))
                                            : 0.0
            readonly property real span: 0.62
            readonly property real u: (dotsRoot.progress - stagger) / span
            readonly property bool active: dotsRoot.running && u > 0.0 && u < 1.0
            readonly property real centered: u - 0.5
            // Classic Windows horizontal ease: fast entry from left, slow glide across center, fast exit right
            readonly property real xRatio: Math.max(0.0, Math.min(1.0, 0.30 * u + 0.70 * (0.5 + 4.0 * centered * centered * centered)))

            width: dotsRoot.dotSize
            height: dotsRoot.dotSize
            y: Math.round((dotsRoot.height - height) * 0.5)
            x: xRatio * Math.max(0.0, dotsRoot.width - width)

            opacity: {
                if (!active)
                    return 0.0;
                if (u < 0.14)
                    return u / 0.14;
                if (u > 0.84)
                    return Math.max(0.0, (1.0 - u) / 0.16);
                return 1.0;
            }

            // Grow progressively larger from left entrance into center, then taper out cleanly on the right
            scale: {
                if (!active)
                    return 0.35;
                if (u < 0.42)
                    return 0.35 + (u / 0.42) * 0.80;
                if (u < 0.78)
                    return 1.15 - ((u - 0.42) / 0.36) * 0.20;
                return Math.max(0.35, 0.95 - ((u - 0.78) / 0.22) * 0.55);
            }

            Rectangle {
                anchors.fill: parent
                radius: width * 0.5
                color: dotsRoot.dotColor
                antialiasing: true
            }
        }
    }
}
