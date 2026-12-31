#!/usr/bin/env node
import { createInterface } from "node:readline";
import fs from "node:fs";
import assert from "node:assert/strict";
import { inflateRawSync } from "node:zlib";
import { join } from "node:path";

const {
  TEST_IMAGE: path,
  TEST_CONFLICT: conflict,
  TEST_JOB: job,
  TEST_STAGE: stage,
} = process.env;
const lc = process.argv[1].endsWith("lightcraft-cli");
const docs = [{ index: 0, path, dirty: true, revision: 1 }];
const doc = {
  path,
  revision: 1,
  width: 2400,
  height: 3598,
  layers: [],
  hasSelection: false,
};
const develop = {
  crop: {
    flip_h: false,
    flip_v: false,
    geometry: { angle: 0, rect: { x0: 0, y0: 0, x1: 1, y1: 1 } },
  },
  geometry: {
    scale: 100,
    upright: "off",
    upright_transform: null,
    horizontal: 0,
    vertical: 0,
    rotate: 0,
    aspect: 0,
    offset_x: 0,
    offset_y: 0,
  },
  orientation: "Normal",
  optics: {
    lens_profile: false,
    distortion: 0,
    remove_ca: false,
    vignetting: 0,
    ca_red: 0,
    ca_blue: 0,
    defringe_green_amount: 0,
    defringe_purple_amount: 0,
  },
  masks: [{ id: 2, name: "original" }],
};
const edit = {
  params: {
    rgbScan: false,
    digitalIntermediate: false,
    scanFilm: false,
    grainActive: true,
    filmStock: "kodak_portra_400",
    printStock: "kodak_supra_endura",
    exposureCompensationEV: 0,
  },
  decode: { lensCorrection: stage === "spektralab" },
};
let reads = 0,
  imported = false;
function call(name, a) {
  switch (name) {
    case "doc_inspect":
      return lc ? { library: { selection: { ids: [5], active: 5 } } } : doc;
    case "query_photos":
      return {
        photos:
          job && !imported
            ? []
            : [{ id: 5, path, width: 2400, height: 3598, edited: false }],
      };
    case "get_develop":
      if (++reads === 2 && conflict) develop.changed = true;
      return develop;
    case "set_develop":
      assert(!conflict);
      if (job) assert.equal(stage, "lightcraft");
      Object.assign(develop.optics, a.settings.optics);
      if (a.settings.masks) develop.masks = a.settings.masks;
      for (const mask of develop.masks.slice(1)) {
        const shape = mask.components[0].shape;
        if (shape.kind === "brush") assert(shape.strokes.length);
        else {
          const q = inflateRawSync(Buffer.from(shape.seg.data, "base64"));
          assert(
            shape.seg.side === 1024 &&
              q.length === 1024 ** 2 &&
              new Set(q).size > 1,
          );
        }
      }
      return {};
    case "session_list":
      return { session: { active: docs.length - 1, documents: docs } };
    case "doc_open":
      docs.push({ index: 1, path: a.path, dirty: false, revision: 1 });
      return {};
    case "doc_close":
      docs.pop();
      return {};
    case "doc_select":
      assert.equal(a.index, 0);
      return {};
    case "command_run":
      doc.revision++;
      if (a.id === "select.loadSelection") {
        Object.assign(doc, {
          hasSelection: true,
          selectionBounds: [200, 300, 300, 65],
        });
        return {};
      }
      doc.layers.push({
        name: a.params.name,
        id: 8,
        kind: "Adjustment",
        hasMask: true,
      });
      return { layer: 8 };
    case "get_active":
      return { path, unsaved: false, conflict: !!conflict };
    case "get_history":
      return { undo: [], redo: [] };
    case "get_edit":
      return edit;
    case "describe_image":
      return {
        metadata: {
          lens_correction: {
            available: stage === "spektralab",
            profile: "mock",
          },
        },
      };
    case "create_checkpoint":
      return {};
    case "edit_image":
      for (const k in a.patch) Object.assign(edit[k], a.patch[k]);
      return {};
    case "export_image": {
      const file = join(a.folder, "mock.tif");
      fs.writeFileSync(file, "mock TIFF");
      return { files: [file] };
    }
    case "import":
      assert.deepEqual(a.paths, [path]);
      imported = true;
      return { failed: [], imported: [5] };
    case "select_photos":
    case "set_ui":
      return {};
    case "ui_inspect":
      return { selection: [5] };
    default:
      throw Error(name);
  }
}
if (process.argv[1].endsWith("exiftool")) {
  console.log(
    JSON.stringify([
      {
        FileType: "TIFF",
        ImageSize: "2400x3598",
        SamplesPerPixel: 3,
        BitsPerSample: "16 16 16",
        PhotometricInterpretation: "RGB",
        Compression: "LZW",
        ProfileDescription: "ProPhoto RGB",
        Make: "Test",
        Model: "Cam",
        LensModel: "A",
        FocalLength: 50,
        FNumber: 2,
      },
    ]),
  );
} else
  for await (const line of createInterface({ input: process.stdin })) {
    const req = JSON.parse(line);
    if (req.id === undefined) continue;
    if (process.argv[2] === "--agent-files") {
      assert.equal(req.method, "status");
      const access = join(
        process.env.XDG_DATA_HOME,
        "app.spektralab.desktop/Agents/access.json",
      );
      const enabled =
        fs.existsSync(access) &&
        JSON.parse(fs.readFileSync(access)).enabled === true;
      console.log(
        JSON.stringify({ id: req.id, ok: true, result: { enabled } }),
      );
      continue;
    }
    let result = {};
    if (req.method === "tools/call") {
      const { name, arguments: a } = req.params;
      const item = ["preview_image", "ui_screenshot"].includes(name)
        ? { type: "image", data: "YWJj" }
        : { type: "text", text: JSON.stringify(call(name, a)) };
      result = { content: [item] };
    }
    console.log(JSON.stringify({ id: req.id, jsonrpc: "2.0", result }));
  }
