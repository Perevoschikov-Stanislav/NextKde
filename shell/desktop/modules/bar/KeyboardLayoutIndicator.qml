import QtQuick
import qs.desktop.modules.common
import qs.desktop.modules.dock
import "../../../Kos/Ui"

// Compact text badge showing the active XKB keyboard layout from KWin via
// KeyboardLayoutService. Left-clicking cycles to the next layout.
Item {
    id: root

    property bool dockHosted: false
    property string dockEdge: "bottom"
    property bool verticalDock: false
    property bool sharedPanelOpen: false

    readonly property bool tooltipOpen: pointer.containsMouse
        && !pointer.pressed
        && !root.sharedPanelOpen
        && KeyboardLayoutService.tooltipText.length > 0

    visible: KeyboardLayoutService.visible
    rotation: verticalDock ? -90 : 0
    implicitWidth: KeyboardLayoutService.visible
        ? Math.max(26, Math.ceil(label.implicitWidth) + 12) : 0
    implicitHeight: 24
    width: implicitWidth
    height: implicitHeight

    SelectionHighlight {
        objectName: "keyboard-layout-selection-highlight"
        anchors.fill: parent
        cornerRadius: 8
        enabled: AppearanceTokens.surface.selectionHighlightStyle === "glass"
        hovered: pointer.containsMouse || pointer.activeFocus
        pressed: pointer.pressed
        dark: AppearanceTokens.isDarkTheme
        fillStrength: 0.85
    }

    Rectangle {
        anchors.fill: parent
        radius: 8
        visible: AppearanceTokens.surface.selectionHighlightStyle !== "glass"
            && pointer.containsMouse
        color: ThemeService.isDark ? Qt.rgba(1, 1, 1, 0.16) : Qt.rgba(0, 0, 0, 0.08)
    }

    Rectangle {
        anchors.centerIn: parent
        width: Math.max(22, Math.ceil(label.implicitWidth) + 10)
        height: 18
        radius: 5
        color: Qt.rgba(ThemeService.barInk.r, ThemeService.barInk.g, ThemeService.barInk.b, 0.09)
        border.width: 1
        border.color: Qt.rgba(ThemeService.barInk.r, ThemeService.barInk.g, ThemeService.barInk.b, 0.28)
        scale: pointer.pressed ? 0.92 : pointer.containsMouse ? 1.04 : 1

        Behavior on scale {
            NumberAnimation {
                duration: AppearanceTokens.motion.fastDuration
                easing.type: Easing.OutCubic
            }
        }

        GlassText {
            id: label
            objectName: "keyboard-layout-label"
            anchors.centerIn: parent
            text: KeyboardLayoutService.badgeText
            color: ThemeService.barInk
            outlineEnabled: !AppearanceTokens.bar.macStyle
            renderType: Text.NativeRendering
            font {
                family: AppearanceTokens.typography.displayFamily
                pixelSize: 11
                weight: Font.DemiBold
            }
        }
    }

    MouseArea {
        id: pointer
        objectName: "keyboard-layout-button"
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton
        cursorShape: Qt.PointingHandCursor
        onClicked: KeyboardLayoutService.switchToNext()
    }

    Loader {
        id: tooltipLoader
        active: KeyboardLayoutService.visible
            && (root.tooltipOpen || (item !== null && item.visible))
        sourceComponent: StatusTooltip {
            anchorItem: root
            shown: root.tooltipOpen
            dockHosted: root.dockHosted
            dockEdge: root.dockEdge
            primaryText: KeyboardLayoutService.tooltipText
        }
    }
}
