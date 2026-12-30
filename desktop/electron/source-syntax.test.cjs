const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const vm = require("node:vm");

const electronSources = [
  "main.cjs",
  "preload.cjs"
];

for (const filename of electronSources) {
  test(`Electron ${filename} parses as valid JavaScript`, () => {
    const sourcePath = path.join(__dirname, filename);
    const source = fs.readFileSync(sourcePath, "utf8");
    assert.doesNotThrow(
      () => new vm.Script(source, { filename }),
      `${filename} must remain syntactically valid before Electron starts`
    );
  });
}
