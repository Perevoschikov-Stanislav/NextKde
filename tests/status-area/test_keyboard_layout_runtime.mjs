import assert from "node:assert/strict";
import { spawn } from "node:child_process";
import { createServer } from "node:net";
import { copyFileSync, mkdirSync, mkdtempSync, rmSync, symlinkSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { fileURLToPath } from "node:url";

const repository = fileURLToPath(new URL("../..", import.meta.url));
const directory = mkdtempSync(join(tmpdir(), "kos-kbd-ui-"));
const socket = join(directory, "platform.sock");

const twoLayouts = [
    { shortName: "us", displayName: "", longName: "English (US)" },
    { shortName: "ru", displayName: "", longName: "Russian" },
];
const oneLayout = [twoLayouts[0]];

let nextRequests = 0;
let subscribeCount = 0;
let activeIndex = 0;
let currentLayouts = twoLayouts;

const server = createServer((connection) => {
    let pending = "";
    const send = (obj) => {
        if (!connection.destroyed)
            connection.write(JSON.stringify(obj) + "\n");
    };

    connection.on("data", (chunk) => {
        pending += chunk;
        let nl;
        while ((nl = pending.indexOf("\n")) >= 0) {
            const req = JSON.parse(pending.slice(0, nl));
            pending = pending.slice(nl + 1);
            if (req.operation === "platform.ping") {
                send({ version: 1, requestId: req.requestId, ok: true, result: { ready: true, capabilities: ["keyboard.layout"] } });
            } else if (req.operation === "keyboard.layout.subscribe") {
                subscribeCount += 1;
                const sessionNumber = subscribeCount;
                send({ version: 1, requestId: req.requestId, ok: true, result: { subscribed: true } });
                send({
                    version: 1,
                    event: "keyboard.layout.changed",
                    payload: { available: true, activeIndex, layouts: currentLayouts },
                });
                if (sessionNumber === 2) {
                    // After reconnect recovery, drop to a single layout to test collapse.
                    setTimeout(() => {
                        currentLayouts = oneLayout;
                        activeIndex = 0;
                        send({
                            version: 1,
                            event: "keyboard.layout.changed",
                            payload: { available: true, activeIndex: 0, layouts: oneLayout },
                        });
                    }, 150);
                }
            } else if (req.operation === "keyboard.layout.next") {
                nextRequests += 1;
                if (nextRequests === 1) {
                    send({
                        version: 1,
                        requestId: req.requestId,
                        ok: false,
                        error: { code: "keyboard-layout-unavailable", message: "D-Bus error", retryable: true },
                    });
                } else {
                    activeIndex = 1;
                    send({ version: 1, requestId: req.requestId, ok: true, result: { accepted: true } });
                    send({
                        version: 1,
                        event: "keyboard.layout.changed",
                        payload: { available: true, activeIndex: 1, layouts: twoLayouts },
                    });
                    // Simulate daemon restart / transport drop after RU is rendered.
                    setTimeout(() => connection.destroy(), 150);
                }
            } else {
                send({ version: 1, requestId: req.requestId, ok: true, result: { available: false } });
            }
        }
    });
});

try {
    copyFileSync(new URL("./keyboard_layout.qml", import.meta.url), join(directory, "shell.qml"));
    symlinkSync(join(repository, "shell/desktop"), join(directory, "desktop"), "dir");
    symlinkSync(join(repository, "shell/shared"), join(directory, "shared"), "dir");
    symlinkSync(join(repository, "shell/Kos"), join(directory, "Kos"), "dir");
    mkdirSync(join(directory, "config"));
    mkdirSync(join(directory, "state"));
    const runtimeDir = join(directory, "runtime");
    mkdirSync(runtimeDir, { mode: 0o700 });

    await new Promise((resolve) => server.listen(socket, resolve));

    const child = spawn(process.argv[2] || "quickshell", ["-p", directory], {
        env: {
            ...process.env,
            QT_QPA_PLATFORM: "offscreen",
            QT_QUICK_BACKEND: "software",
            XDG_RUNTIME_DIR: runtimeDir,
            XDG_CONFIG_HOME: join(directory, "config"),
            XDG_STATE_HOME: join(directory, "state"),
            KOS_PLATFORM_SOCKET: socket,
            KOS_DATA_SOCKET: join(directory, "absent-data.sock"),
            WAYLAND_DISPLAY: "",
            DISPLAY: "",
        },
    });

    let output = "";
    child.stdout.on("data", (chunk) => { output += chunk; });
    child.stderr.on("data", (chunk) => { output += chunk; });
    const timeout = setTimeout(() => child.kill("SIGKILL"), 15000);
    try {
        const status = await new Promise((resolve, reject) => {
            child.on("error", reject);
            child.on("exit", resolve);
        });
        assert.equal(status, 0, output);
        assert.doesNotMatch(output, /KEYBOARD_LAYOUT_FAIL|ReferenceError|TypeError|Binding loop/, output);
        assert.match(output, /KEYBOARD_LAYOUT_PASS/, output);
        assert.equal(subscribeCount, 2, "expected initial subscribe plus reconnect resubscribe");
        assert.equal(nextRequests, 2, "expected error click plus successful switch click");
        console.log("status area keyboard layout: subscribe, error-guard, US->RU switch, disconnect-hide, reconnect-resubscribe, and single-layout hide passed");
    } finally {
        clearTimeout(timeout);
        child.kill();
    }
} finally {
    server.close();
    try {
        rmSync(directory, { recursive: true, force: true });
    } catch {
        console.error(`left ${directory} for the system temp reaper`);
    }
}
