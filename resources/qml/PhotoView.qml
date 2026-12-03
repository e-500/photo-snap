import QtQuick 2.15

Item {
    id: root

    property url imageSource
    property real imageWidth: 0
    property real imageHeight: 0
    property real imageX: 0
    property real imageY: 0
    property real zoomFactor: 1
    property bool hasPhoto: false
    property bool cropMode: false
    property rect cropRect: Qt.rect(0, 0, 0, 0)

    signal photoClicked()
    signal panRequested(real dx, real dy)
    signal zoomRequested(real factor, real anchorX, real anchorY)
    signal cropResizeStarted(real horizontalDirection, real verticalDirection,
                             real pointerX, real pointerY)
    signal cropResizeRequested(real pointerX, real pointerY)
    signal cropResizeFinished()

    Rectangle {
        anchors.fill: parent
        color: "#111318"
    }

    Image {
        x: root.imageX
        y: root.imageY
        width: root.imageWidth * root.zoomFactor
        height: root.imageHeight * root.zoomFactor
        source: root.imageSource
        visible: root.hasPhoto
        cache: false
        asynchronous: false
        smooth: true
        mipmap: true
        fillMode: Image.Stretch
    }

    Item {
        anchors.fill: parent
        visible: root.cropMode
        z: 1

        Rectangle {
            x: 0
            y: 0
            width: parent.width
            height: root.cropRect.y
            color: "#60000000"
        }
        Rectangle {
            x: 0
            y: root.cropRect.y + root.cropRect.height
            width: parent.width
            height: parent.height - y
            color: "#60000000"
        }
        Rectangle {
            x: 0
            y: root.cropRect.y
            width: root.cropRect.x
            height: root.cropRect.height
            color: "#60000000"
        }
        Rectangle {
            x: root.cropRect.x + root.cropRect.width
            y: root.cropRect.y
            width: parent.width - x
            height: root.cropRect.height
            color: "#60000000"
        }
        Rectangle {
            x: root.cropRect.x
            y: root.cropRect.y
            width: root.cropRect.width
            height: root.cropRect.height
            color: "transparent"
            border.color: "#e6ffffff"
            border.width: 1

            Repeater {
                model: 2
                Rectangle {
                    x: parent.width * (index + 1) / 3
                    width: 1
                    height: parent.height
                    color: "#a6ffffff"
                }
            }
            Repeater {
                model: 2
                Rectangle {
                    y: parent.height * (index + 1) / 3
                    width: parent.width
                    height: 1
                    color: "#a6ffffff"
                }
            }
        }

        Repeater {
            model: 4
            delegate: Rectangle {
                property int cornerIndex: index
                property real horizontalDirection: cornerIndex % 2 === 0 ? -1 : 1
                property real verticalDirection: cornerIndex < 2 ? -1 : 1

                x: (cornerIndex % 2 === 0 ? root.cropRect.x
                                          : root.cropRect.x + root.cropRect.width)
                   - width / 2
                y: (cornerIndex < 2 ? root.cropRect.y
                                    : root.cropRect.y + root.cropRect.height)
                   - height / 2
                width: 14
                height: 14
                radius: 7
                color: "#f4f4f4"
                border.color: "#20242b"
                border.width: 1
                z: 1

                MouseArea {
                    anchors.fill: parent
                    preventStealing: true
                    hoverEnabled: true
                    cursorShape: index === 0 || index === 3
                                 ? Qt.SizeFDiagCursor : Qt.SizeBDiagCursor
                    property real pressX: 0
                    property real pressY: 0

                    onPressed: function(mouse) {
                        var point = mapToItem(root, mouse.x, mouse.y)
                        pressX = point.x
                        pressY = point.y
                        root.cropResizeStarted(parent.horizontalDirection,
                                               parent.verticalDirection,
                                               pressX, pressY)
                    }
                    onPositionChanged: function(mouse) {
                        if (!pressed)
                            return
                        var point = mapToItem(root, mouse.x, mouse.y)
                        root.cropResizeRequested(point.x, point.y)
                    }
                    onReleased: root.cropResizeFinished()
                    onCanceled: root.cropResizeFinished()
                }
            }
        }
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton
        hoverEnabled: true
        property real previousX: 0
        property real previousY: 0

        onPressed: function(mouse) {
            previousX = mouse.x
            previousY = mouse.y
            root.photoClicked()
        }
        onPositionChanged: function(mouse) {
            if (!pressed)
                return
            root.panRequested(mouse.x - previousX, mouse.y - previousY)
            previousX = mouse.x
            previousY = mouse.y
        }
    }

    WheelHandler {
        onWheel: function(event) {
            var delta = event.angleDelta.y / 120
            if (delta === 0)
                delta = event.pixelDelta.y / 40
            if (delta !== 0)
                root.zoomRequested(delta, event.x, event.y)
            event.accepted = true
        }
    }
}
