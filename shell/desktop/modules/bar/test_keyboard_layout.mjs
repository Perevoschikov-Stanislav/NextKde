import assert from "node:assert/strict";
import { test } from "node:test";
import { normalizeState } from "./KeyboardLayoutFormat.mjs";

const twoLayouts = [
    { shortName: "us", displayName: "", longName: "English (US)" },
    { shortName: "ru", displayName: "ru", longName: "Russian" },
];

test("formats active layout badge in uppercase and prefers displayName over shortName", () => {
    const first = normalizeState({ available: true, activeIndex: 0, layouts: twoLayouts });
    assert.equal(first.visible, true);
    assert.equal(first.badgeText, "US");
    assert.equal(first.tooltipText, "English (US)");

    const custom = normalizeState({
        available: true,
        activeIndex: 1,
        layouts: [
            { shortName: "us", displayName: "", longName: "English (US)" },
            { shortName: "ru", displayName: "рус", longName: "Russian" },
        ],
    });
    assert.equal(custom.visible, true);
    assert.equal(custom.badgeText, "РУС");
    assert.equal(custom.tooltipText, "Russian");
});

test("coerces array-like layout sequences from QML signals", () => {
    const sequenceLike = { 0: twoLayouts[0], 1: twoLayouts[1], length: 2 };
    const state = normalizeState({ available: true, activeIndex: 1, layouts: sequenceLike });
    assert.equal(state.visible, true);
    assert.equal(state.badgeText, "RU");
    assert.equal(state.layouts.length, 2);
});

test("hides indicator when unavailable, single layout, empty list, or out-of-range index", () => {
    assert.equal(normalizeState(null).visible, false);
    assert.equal(normalizeState({ available: false, activeIndex: 0, layouts: twoLayouts }).visible, false);
    assert.equal(normalizeState({ available: true, activeIndex: 0, layouts: [twoLayouts[0]] }).visible, false);
    assert.equal(normalizeState({ available: true, activeIndex: 0, layouts: [] }).visible, false);
    assert.equal(normalizeState({ available: true, activeIndex: -1, layouts: twoLayouts }).visible, false);
    assert.equal(normalizeState({ available: true, activeIndex: 5, layouts: twoLayouts }).visible, false);
});

test("falls back tooltipText to badgeText when longName is empty", () => {
    const state = normalizeState({
        available: true,
        activeIndex: 0,
        layouts: [
            { shortName: "de", displayName: "", longName: "" },
            { shortName: "en", displayName: "", longName: "English" },
        ],
    });
    assert.equal(state.badgeText, "DE");
    assert.equal(state.tooltipText, "DE");
});
