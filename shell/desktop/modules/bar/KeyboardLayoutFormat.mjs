import { toArray } from "../dock/PayloadArray.mjs";

export function normalizeState(payload) {
    const rawAvailable = Boolean(payload?.available);
    const rawLayouts = toArray(payload?.layouts);
    if (!rawAvailable || !rawLayouts) {
        return {
            available: false,
            activeIndex: -1,
            layouts: [],
            visible: false,
            badgeText: "",
            tooltipText: "",
        };
    }

    const layouts = rawLayouts.map(entry => ({
        shortName: String(entry?.shortName ?? "").trim(),
        displayName: String(entry?.displayName ?? "").trim(),
        longName: String(entry?.longName ?? "").trim(),
    }));
    const rawIndex = payload?.activeIndex;
    const activeIndex = Number.isInteger(rawIndex) && rawIndex >= 0 && rawIndex < layouts.length
        ? rawIndex : -1;
    const active = activeIndex >= 0 ? layouts[activeIndex] : null;
    const badgeText = active
        ? (active.displayName || active.shortName).toUpperCase()
        : "";
    const tooltipText = active
        ? (active.longName || badgeText)
        : "";
    const visible = layouts.length > 1 && badgeText.length > 0;

    return {
        available: true,
        activeIndex,
        layouts,
        visible,
        badgeText,
        tooltipText,
    };
}
