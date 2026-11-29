import QtQuick
import Quickshell
import qs.desktop.modules.bar
import qs.desktop.modules.common
import qs.desktop.modules.platform

// Offscreen runtime verification of KeyboardLayoutIndicator + KeyboardLayoutService
// wired to a fake KOS_PLATFORM_SOCKET JSONL server.
Item {
    id: root

    width: 240
    height: 80

    property int stage: 0
    property int ticks: 0
    property int errorWaitTicks: 0

    function fail(message) {
        console.error("KEYBOARD_LAYOUT_FAIL: " + message)
        Qt.quit()
    }

    function assertTrue(condition, message) {
        if (!condition)
            root.fail(message)
    }

    function find(node, name) {
        if (!node)
            return null
        if (node.objectName === name)
            return node
        for (let i = 0; i < (node.children ? node.children.length : 0); i++) {
            const match = find(node.children[i], name)
            if (match)
                return match
        }
        return null
    }

    Item {
        id: slot
        objectName: "status-keyboard-slot"
        visible: KeyboardLayoutService.visible
        width: visible ? indicator.implicitWidth : 0
        height: 24

        KeyboardLayoutIndicator {
            id: indicator
            objectName: "keyboard-layout-indicator"
            anchors.centerIn: parent
        }
    }

    Timer {
        interval: 60
        repeat: true
        running: true
        onTriggered: {
            root.ticks++
            if (root.ticks > 160) {
                root.fail("timed out at stage " + root.stage)
                return
            }
            const label = root.find(indicator, "keyboard-layout-label")
            const button = root.find(indicator, "keyboard-layout-button")

            if (root.stage === 0) {
                if (!PlatformClient.connected)
                    return
                root.stage = 1
                return
            }

            if (root.stage === 1) {
                if (!KeyboardLayoutService.available || KeyboardLayoutService.badgeText !== "US")
                    return
                root.assertTrue(slot.visible && slot.width >= 26, "slot should become visible with non-zero width")
                root.assertTrue(indicator.visible, "indicator should be visible for 2 layouts")
                root.assertTrue(indicator.implicitWidth >= 26, "indicator should reserve width for US badge")
                root.assertTrue(label !== null && label.text === "US", "label should show US")
                root.assertTrue(KeyboardLayoutService.tooltipText === "English (US)", "tooltipText should show English (US)")
                root.assertTrue(button !== null && button.width >= 26 && button.height === 24,
                    "click target must cover badge slot")
                // First click fails on daemon side: UI must keep "US".
                button.clicked(null)
                root.errorWaitTicks = 0
                root.stage = 2
                return
            }

            if (root.stage === 2) {
                root.errorWaitTicks++
                if (root.errorWaitTicks < 3)
                    return
                root.assertTrue(label.text === "US", "failed switch must not optimistically change label")
                button.clicked(null)
                root.stage = 3
                return
            }

            if (root.stage === 3) {
                if (KeyboardLayoutService.badgeText !== "RU")
                    return
                root.assertTrue(indicator.visible, "indicator should stay visible after switch")
                root.assertTrue(label.text === "RU", "label should update to RU after layoutChanged")
                root.assertTrue(KeyboardLayoutService.tooltipText === "Russian", "tooltipText should update to Russian")
                root.stage = 4
                return
            }

            if (root.stage === 4) {
                // Server disconnects after pushing RU; verify indicator hides while offline.
                if (PlatformClient.connected)
                    return
                root.assertTrue(!indicator.visible && !KeyboardLayoutService.available,
                    "indicator must hide when platform transport disconnects")
                root.stage = 5
                return
            }

            if (root.stage === 5) {
                // Wait for auto-reconnect and re-subscribe replay.
                if (!PlatformClient.connected || !KeyboardLayoutService.available)
                    return
                root.assertTrue(indicator.visible && label.text === "RU",
                    "reconnecting should auto-resubscribe and restore RU")
                root.stage = 6
                return
            }

            if (root.stage === 6) {
                if (KeyboardLayoutService.layouts.length !== 1)
                    return
                root.assertTrue(!indicator.visible && indicator.implicitWidth === 0,
                    "indicator must collapse when only 1 layout remains")
                console.log("KEYBOARD_LAYOUT_PASS")
                Qt.quit()
            }
        }
    }
}
