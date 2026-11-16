import QtQuick
import QtQuick.Layouts
import QtQuick.Controls

Rectangle {
    id: spin
    property int from: 0
    property int to: 100000
    property int stepSize: 1
    property int value: 0
    property string suffix: ""
    property string zeroText: ""
    signal valueModified(int newValue)

    implicitWidth: 280
    implicitHeight: 36
    radius: 8
    color: "#161e2c"
    border.width: (spin.activeFocus || valueEdit.activeFocus) ? 2 : 1
    border.color: (spin.activeFocus || valueEdit.activeFocus) ? "#00a7ff" : "#29364d"
    focus: true
    activeFocusOnTab: true
    property bool uiConsumesHorizArrows: true

    Keys.onLeftPressed: (event) => {
        if (!valueEdit.activeFocus) {
            spin.commitValue(spin.value - spin.stepSize);
            event.accepted = true;
        }
    }
    Keys.onRightPressed: (event) => {
        if (!valueEdit.activeFocus) {
            spin.commitValue(spin.value + spin.stepSize);
            event.accepted = true;
        }
    }
    Keys.onReturnPressed: (event) => {
        if (!valueEdit.activeFocus) {
            valueEdit.forceActiveFocus(Qt.TabFocusReason);
            event.accepted = true;
        }
    }

    function commitValue(v) {
        var clamped = Math.max(from, Math.min(to, v));
        if (clamped !== value) {
            value = clamped;
            valueModified(clamped);
        }
        valueEdit.text = String(value);
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        DesktopButton {
            Layout.fillHeight: true
            Layout.preferredWidth: 38
            flat: true
            text: "−"
            font.pixelSize: 15
            enabled: spin.value > spin.from
            onClicked: spin.commitValue(spin.value - spin.stepSize)
        }

        Rectangle { Layout.fillHeight: true; width: 1; color: "#263246" }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 8
                anchors.rightMargin: 8
                spacing: 4

                TextInput {
                    id: valueEdit
                    Layout.fillWidth: true
                    text: String(spin.value)
                    color: "#f8fafc"
                    font.pixelSize: 13
                    horizontalAlignment: TextInput.AlignHCenter
                    verticalAlignment: TextInput.AlignVCenter
                    selectByMouse: true
                    validator: IntValidator { bottom: spin.from; top: spin.to }
                    onEditingFinished: {
                        var parsed = parseInt(text);
                        if (!isNaN(parsed))
                            spin.commitValue(parsed);
                        else
                            text = String(spin.value);
                    }
                }

                Text {
                    visible: spin.zeroText !== "" && spin.value === 0
                    text: "(" + spin.zeroText + ")"
                    font.pixelSize: 11
                    color: "#38bdf8"
                }

                Text {
                    visible: spin.suffix !== "" && !(spin.zeroText !== "" && spin.value === 0)
                    text: spin.suffix
                    font.pixelSize: 11
                    color: "#94a3b8"
                }
            }

            Connections {
                target: spin
                function onValueChanged() {
                    if (!valueEdit.activeFocus)
                        valueEdit.text = String(spin.value);
                }
            }
        }

        Rectangle { Layout.fillHeight: true; width: 1; color: "#263246" }

        DesktopButton {
            Layout.fillHeight: true
            Layout.preferredWidth: 38
            flat: true
            text: "+"
            font.pixelSize: 15
            enabled: spin.value < spin.to
            onClicked: spin.commitValue(spin.value + spin.stepSize)
        }
    }
}
