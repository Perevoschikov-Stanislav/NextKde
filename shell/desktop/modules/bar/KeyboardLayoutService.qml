pragma Singleton
import QtQuick
import qs.desktop.modules.platform
import "KeyboardLayoutFormat.mjs" as Format

QtObject {
    id: service

    property bool available: false
    property int activeIndex: -1
    property var layouts: []
    property bool _subscribePending: false

    readonly property var _viewState: Format.normalizeState({
        available: available,
        activeIndex: activeIndex,
        layouts: layouts
    })
    readonly property bool visible: _viewState.visible
    readonly property string badgeText: _viewState.badgeText
    readonly property string tooltipText: _viewState.tooltipText

    function applyPayload(payload) {
        const normalized = Format.normalizeState(payload)
        service.available = normalized.available
        service.activeIndex = normalized.activeIndex
        service.layouts = normalized.layouts
    }

    function _reset() {
        service._subscribePending = false
        service.available = false
        service.activeIndex = -1
        service.layouts = []
    }

    function _subscribe() {
        if (service._subscribePending)
            return
        service._subscribePending = true
        PlatformClient.request("keyboard.layout.subscribe", {}, function(response) {
            service._subscribePending = false
            if (!response?.ok)
                service._reset()
        })
    }

    function switchToNext() {
        if (!service.visible || !PlatformClient.connected)
            return
        PlatformClient.request("keyboard.layout.next", {}, function(response) {
            if (!response?.ok) {
                console.warn("[KeyboardLayoutService] switch failed: "
                    + (response?.error?.message || "platform unavailable"))
            }
        })
    }

    property Connections _platformEvents: Connections {
        target: PlatformClient
        function onEventReceived(eventName, payload) {
            if (eventName === "keyboard.layout.changed")
                service.applyPayload(payload)
        }
    }

    property Connections _platformTransport: Connections {
        target: PlatformClient
        function onTransportChanged(connected) {
            if (connected)
                service._subscribe()
            else
                service._reset()
        }
    }

    Component.onCompleted: {
        if (PlatformClient.connected)
            service._subscribe()
    }
}
