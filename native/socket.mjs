// Exercise the pinned desktop agent using an isolated workspace and a fake GUI.
import assert from "node:assert/strict";
import fs from "node:fs";
import { join, resolve } from "node:path";
import { spawn } from "node:child_process";
import { once } from "node:events";
import { createInterface } from "node:readline";
import { setTimeout as delay } from "node:timers/promises";
import { tmpdir } from "node:os";

const app = resolve(process.argv[2], "agents");
const d = fs.mkdtempSync(join(tmpdir(), "photo-socket-"));
const access = join(d, "app.spektralab.desktop/Agents/access.json");
fs.mkdirSync(join(access, ".."), { recursive: true });
function agent(...args) {
  return spawn(join(app, "node"), [join(app, "agent.mjs"), ...args], {
    env: {
      ...process.env,
      XDG_DATA_HOME: d,
      XDG_RUNTIME_DIR: d,
      SPEKTRALAB_AGENT_APP: join(import.meta.dirname, "mock.mjs"),
    },
    stdio: ["pipe", "pipe", "inherit"],
  });
}
async function call(expected = 0) {
  const child = agent("mcp", "--connect"),
    closed = once(child, "close");
  child.stdin.end(
    JSON.stringify({
      jsonrpc: "2.0",
      id: 1,
      method: "tools/call",
      params: { name: "get_active" },
    }) + "\n",
  );
  let data = "";
  for await (const chunk of child.stdout) data += chunk;
  assert.equal((await closed)[0], expected);
  if (!expected) return JSON.parse(data).result;
}
try {
  await call(2);
  const server = agent("serve-local"),
    closed = once(server, "close");
  const dir = join(d, "spektralab");
  let socket;
  try {
    for (let i = 0; i < 100; i++) {
      const sockets = fs.existsSync(dir)
        ? fs.readdirSync(dir).filter((x) => x.endsWith(".sock"))
        : [];
      if (sockets.length) {
        assert.equal(sockets.length, 1);
        socket = join(dir, sockets[0]);
        break;
      }
      await delay(50);
    }
    assert.equal(fs.statSync(socket).mode & 0o777, 0o600);
    createInterface({ input: server.stdout }).on("line", (line) => {
      const req = JSON.parse(line);
      assert.equal(req.name, "get_active");
      server.stdin.write(
        JSON.stringify({ id: req.id, body: { path: "/tmp/selected.ARW" } }) +
          "\n",
      );
    });
    assert((await call()).isError);
    fs.writeFileSync(access, '{"enabled":true}');
    assert.equal(
      JSON.parse((await call()).content[0].text).path,
      "/tmp/selected.ARW",
    );
    fs.writeFileSync(access, '{"enabled":false}');
    assert((await call()).isError);
  } finally {
    server.stdin.end();
    assert.equal((await closed)[0], 0);
  }
  assert(!fs.existsSync(socket));
  console.log("PASS local MCP socket, access and shutdown");
} finally {
  fs.rmSync(d, { recursive: true, force: true });
}
