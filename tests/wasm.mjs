// The browser build filters the stored recording. It has to agree with SciPy, and bit by bit with the PC.
// The checksums are those of the PC build, from tools/engine.py.
import { createHash } from "node:crypto";
import { readFileSync } from "node:fs";

const wasi = new Proxy({}, { get: () => () => 0 });
const { instance } = await WebAssembly.instantiate(readFileSync("site/engine.wasm"), { wasi_snapshot_preview1: wasi });
const w = instance.exports;
w._initialize?.();
const { x, scipy, fs } = JSON.parse(readFileSync("site/eeg.json", "utf8"));
const rms = (a) => Math.sqrt(a.reduce((s, v) => s + v * v, 0) / a.length);
let bad = 0;
for (const [kernel, name, pc] of [[0, "float", "aaff820f6f77ef7e"], [1, "fixed point", "120bfa2dfb7090f3"]]) {
  new Float32Array(w.memory.buffer, w.input(), x.length).set(x);
  new Uint32Array(w.memory.buffer, w.clock(), x.length).set(x.map((_, i) => i * (1e6 / fs)));
  const n = w.process(kernel, 2, 4, fs, 0.5, 40, 60, 500, x.length);
  const y = Array.from(new Float32Array(w.memory.buffer, w.output(), Math.max(n, 0)));
  const error = 20 * Math.log10(rms(y.map((v, i) => v - scipy[i])) / rms(scipy));
  const sum = createHash("sha256").update(new Uint8Array(w.memory.buffer, w.output(), 4 * Math.max(n, 0))).digest("hex").slice(0, 16);
  console.log(`${name}: ${error.toFixed(1)} dB to SciPy, ${sum === pc ? "same bits as" : "DIFFERENT from"} the PC`);
  if (n !== x.length || !(error < -110) || sum !== pc) bad++;
}
process.exit(bad);
