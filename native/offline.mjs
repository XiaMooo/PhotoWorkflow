import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { createHash } from "node:crypto";
import fs from "node:fs";
import { tmpdir } from "node:os";
import { join, resolve } from "node:path";
import { crc32, deflateSync } from "node:zlib";

const stage = resolve(process.argv[2]),
  d = fs.mkdtempSync(join(tmpdir(), "photo-test-"));
const pm = join(stage, "bin/photomasks"),
  raw = join(stage, "bin/rawclassic"),
  handoff = join(stage, "bin/photo-handoff");
const file = join(d, "input.png"),
  out = join(d, "out"),
  root = join(d, "missing");
const json = (f) => JSON.parse(fs.readFileSync(f)),
  write = (f, obj) => fs.writeFileSync(f, JSON.stringify(obj));
const env = { PATH: d, TEST_IMAGE: file, PC_TOKEN: "unused", C1_MODELS: root };
function run(exe, args = [], status = 0, extra = {}) {
  const p = spawnSync(exe, args, {
    env: { ...env, ...extra },
    encoding: "utf8",
    timeout: 30000,
  });
  assert.equal(p.status, status, [exe, ...args, p.error, p.stderr].join(" "));
  return p;
}
function word(x) {
  const b = Buffer.alloc(4);
  b.writeUInt32BE(x);
  return b;
}
function chunk(name, ...data) {
  const b = Buffer.concat([Buffer.from(name), ...data]);
  return Buffer.concat([word(b.length - 4), b, word(crc32(b))]);
}
// Generate lossless fixtures without any downloaded assets.
function png(name, channels, box) {
  const size = 2400 * channels + 1,
    b = Buffer.alloc(size * 3598);
  for (let y = 0; y < 3598; y++) {
    if (!box) {
      b.fill(128, y * size + 1, (y + 1) * size);
      continue;
    }
    if (y >= box[1] && y < box[3])
      b.fill(
        255,
        y * size + 1 + box[0] * channels,
        y * size + 1 + box[2] * channels,
      );
  }
  fs.writeFileSync(
    name,
    Buffer.concat([
      Buffer.from("89504e470d0a1a0a", "hex"),
      chunk(
        "IHDR",
        word(2400),
        word(3598),
        Buffer.from([8, { 1: 0, 3: 2, 4: 6 }[channels], 0, 0, 0]),
      ),
      chunk("IDAT", deflateSync(b)),
      chunk("IEND"),
    ]),
  );
}
try {
  fs.symlinkSync(process.execPath, join(d, "node"));
  for (const name of [
    "lightcraft-cli",
    "photocraft-cli",
    "spektralab-cli",
    "exiftool",
  ])
    fs.symlinkSync(join(import.meta.dirname, "mock.mjs"), join(d, name));
  for (const exe of [pm, raw, handoff]) run(exe, ["--help"]);
  const guide = fs.readFileSync(
    join(stage, "photomasks/AIModels/README.md"),
    "utf8",
  );
  const manifest = json(join(stage, "photomasks/manifest.json"));
  for (const row of manifest) assert(guide.includes(row.path));
  const status = JSON.parse(run(pm, ["verify"]).stdout);
  assert.equal(status.verified, 0);
  assert.deepEqual(status.available, []);
  assert.equal(status.missing.length, manifest.length);
  assert.match(
    run(pm, ["verify", "--all"], 1).stderr,
    /C1_MODELS.*Capture One/,
  );
  png(file, 3);
  for (const [args, model] of [
    [["mask", file, out, "skin"], "skinMasking"],
    [["face", file, out], "faceMesh"],
    [["point", file, out, "--point", "40", "50", "1"], "eSamDecoder"],
    [["rank", file, out, "--compare", file], "similarity"],
    [["calibrate", out, file, file, file], "autoRotation"],
  ]) {
    assert(run(pm, args, 1).stderr.includes(model));
    assert(!fs.existsSync(out));
  }
  const broken = "Common/PeopleMasking/skinMasking.onnx";
  fs.mkdirSync(join(root, "Common/PeopleMasking"), { recursive: true });
  fs.writeFileSync(join(root, broken), "invalid");
  assert(JSON.parse(run(pm, ["verify"], 1).stdout).invalid[broken]);
  const report = {
    source: file,
    size: [2400, 3598],
    coverage: { skin: 0.1, eyes: 0.1 },
    sha256: createHash("sha256").update(fs.readFileSync(file)).digest("hex"),
  };
  for (const [k, box] of [
    ["eyes", [200, 300, 500, 365]],
    ["skin", [150, 200, 800, 970]],
  ]) {
    png(join(d, k + ".png"), 1, box);
    png(join(d, k + "-alpha.png"), 4, box);
  }
  write(join(d, "masks.json"), report);
  const pack = ["pack", file, out, d];
  run(pm, pack);
  run(pm, pack, 1);
  for (const mode of ["seg", "brush", "conflict"]) {
    const backup = join(d, mode),
      args = ["import-lc", file, out, backup, "eyes", "skin"];
    if (mode === "brush") args.push("--brush");
    if (mode === "conflict")
      assert.match(
        run(pm, args, 1, { TEST_CONFLICT: "1" }).stderr,
        /Edits changed/,
      );
    else assert.match(run(pm, args).stdout, /ONNX eyes/);
    assert.deepEqual(json(backup).develop.masks, [{ id: 2, name: "original" }]);
  }
  assert.equal(
    JSON.parse(run(pm, ["import-pc", file, "1", out, "eyes"]).stdout).revision,
    3,
  );
  assert.equal(
    JSON.parse(
      run(pm, ["import-alpha", file, "1", join(d, "eyes-alpha.png"), "Eyes"])
        .stdout,
    ).revision,
    3,
  );
  const bad = join(d, "bad");
  write(join(d, "masks.json"), { ...report, sha256: "bad" });
  run(pm, ["pack", file, bad, d], 1);
  for (const opts of [
    [],
    ["--dr"],
    ["--dr", "auto"],
    ["--dr=50"],
    ["--dr=200", "--dr", "400"],
    ["--dr="],
  ])
    assert.match(run(raw, [file, "nc", "-o", bad, ...opts], 1).stderr, /--dr/);
  for (const dr of ["100", "200", "400"])
    assert.match(
      run(raw, [join(d, "absent.ARW"), "cc", "-o", bad, "--dr", dr], 1).stderr,
      /absent.ARW/,
    );
  run(raw, [file, "nc", "-o", bad, "--dr", "100", "--ev", "nan"], 1);
  assert(!fs.existsSync(bad));
  for (const route of ["spektralab", "lightcraft"]) {
    const job = join(d, route),
      src = join(job, "source/sample.ARW");
    fs.mkdirSync(join(job, "source"), { recursive: true });
    fs.mkdirSync(join(job, "masters"));
    fs.writeFileSync(src, "RAW");
    const ctx = { TEST_JOB: job, TEST_STAGE: route, TEST_IMAGE: src };
    const args = [
      "film",
      src,
      ...(route === "spektralab"
        ? ["--scan", "frontier", "--strength", "60"]
        : []),
    ];
    run(handoff, args, 2, { ...ctx, TEST_CONFLICT: "1" });
    const master = run(handoff, args, 0, ctx).stdout.trim();
    assert.equal(
      json(join(job, master.split("/").pop() + ".lens.json")).stage,
      route,
    );
    if (route === "spektralab")
      assert.equal(
        json(join(job, "frontier-edit.json")).params.scanStrength,
        60,
      );
    ctx.TEST_IMAGE = master;
    run(handoff, ["light", job], 0, ctx);
    assert.equal(
      json(join(job, "develop-5.json")).optics.lens_profile,
      route === "lightcraft",
    );
    run(
      handoff,
      [
        "check",
        master,
        "--optics",
        join(job, "develop-5.json"),
        "--lens-stage",
        route === "lightcraft" ? "spektralab" : "lightcraft",
      ],
      1,
      ctx,
    );
    fs.appendFileSync(master, "changed");
    assert.match(run(handoff, ["light", job], 2, ctx).stderr, /Check handoff/);
  }
  console.log("PASS masks, MCP, DR, scan, lens routing and conflict guards");
} finally {
  fs.rmSync(d, { recursive: true, force: true });
}
