"use strict";
// Draws what engine.wasm calculates. The WebAssembly file is built by tools/build_demo.py.

const FS = 160, N = 3200, FULL = 500, HUM = 60;
const DEFAULT = { source: "eeg", hum: 0, noise: 0, clip: false, gaps: false, kernel: "0", kind: "2", f1: 0.5, f2: 40, order: "4", notch: true };
const CASES = [
  ["eeg", "EEG", {}, "A real recording with eyes closed. The strong waves have about ten beats per second."],
  ["hum", "Mains hum", { hum: 100 }, "Hum from the power line, larger than the signal. The notch removes it."],
  ["low", "Very low corner", { source: "tones", kernel: "2", f1: 0.1, f2: 30, notch: true }, "A band from 0.1 Hz, calculated as one fraction in float. Change the calculation to see the difference."],
  ["gaps", "Missing samples", { gaps: true }, "Three samples are missing at 5 s and 100 samples at 11 s."],
  ["clip", "Clipping", { source: "tones", clip: true }, "The input ends at 60 µV, as with a gain that is too high."],
  ["step", "Steps", { source: "step", kind: "0", f1: 5, notch: false }, "The answer of a low-pass to sudden steps."],
  ["sweep", "Sweep", { source: "sweep", f1: 10, f2: 20, notch: false }, "A tone that rises from 1 to 70 Hz. Only the part inside the band is left."],
];
const PROBLEMS = ["", "The sample rate is not possible.", "The frequencies have to rise and stay below 80 Hz.", "This order is not possible.", "", "This filter would be unstable.", "This filter would be too loud inside.", "This filter needs too many stages."];

const $ = (id) => document.getElementById(id);
const css = (n) => getComputedStyle(document.documentElement).getPropertyValue(n).trim();
let wasm, eeg, last;

const f32 = (at, n) => new Float32Array(wasm.memory.buffer, at, n);
const u32 = (at, n) => new Uint32Array(wasm.memory.buffer, at, n);

function signal(o) {
  let state = 7;
  const random = () => (state = (state * 48271) % 2147483647) / 1073741823.5 - 1;
  let phase = 0;
  return Array.from({ length: N }, (_, i) => {
    const t = i / FS;
    let x = 0;
    if (o.source === "eeg") x = eeg.x[i];
    else if (o.source === "tones") x = 40 * Math.sin(2 * Math.PI * 2 * t) + 30 * Math.sin(2 * Math.PI * 10 * t) + 15 * Math.sin(2 * Math.PI * 25 * t);
    else if (o.source === "step") x = Math.floor(t / 2.5) % 2 ? 60 : -60;
    else {
      phase += (2 * Math.PI * 70 ** (t / 20)) / FS;
      x = 80 * Math.sin(phase);
    }
    x += o.hum * Math.sin(2 * Math.PI * HUM * t + 1) + o.noise * random();
    return o.clip ? Math.max(-60, Math.min(60, x)) : x;
  });
}

function options() {
  const o = {};
  for (const k of Object.keys(DEFAULT)) o[k] = $(k).type === "checkbox" ? $(k).checked : $(k).type === "select-one" ? $(k).value : Number($(k).value);
  return o;
}

function power(which, n) {
  wasm.welch(which, 512, FS, n);
  return Array.from(f32(wasm.spectrum_data(), 257));
}
const decibel = (x) => 20 * Math.log10(x);
const text = (db) => (!Number.isFinite(db) || db > 40 ? "grows without end" : db < -140 ? "below −140 dB" : `${db.toFixed(0).replace("-", "−")} dB`);

function calculate() {
  const o = options(), x = signal(o), kernel = Number(o.kernel);
  const band = o.kind === "2";
  $("f2label").hidden = !band;
  const args = [kernel, Number(o.kind), Number(o.order), FS, o.f1, o.f2, o.notch ? HUM : 0, FULL];
  const missing = (i) => o.gaps && ((i >= 800 && i < 803) || (i >= 1760 && i < 1860));
  const kept = x.map((_, i) => i).filter((i) => !missing(i));
  const place = () => {
    f32(wasm.input(), kept.length).set(kept.map((i) => x[i]));
    u32(wasm.clock(), kept.length).set(kept.map((i) => i * (1e6 / FS)));
  };
  place();
  let n = wasm.process(...args, kept.length);
  $("problem").textContent = n < 0 ? PROBLEMS[-n] : "";
  if (n < 0) {
    for (const id of ["error", "scipy", "left", "found", "speed"]) $(id).textContent = "–";
    return;
  }
  const begin = performance.now();
  let rounds = 0;
  while (performance.now() - begin < 12) {
    n = wasm.process(...args, kept.length);
    rounds++;
  }
  const nanoseconds = ((performance.now() - begin) * 1e6) / rounds / n;
  const y = Array.from(f32(wasm.output(), n)), marks = Array.from(new Uint8Array(wasm.memory.buffer, wasm.marks(), n));
  const times = Array.from(u32(wasm.out_clock(), n), (t) => t / 1e6);
  const counts = Array.from(u32(wasm.counters(), 8));
  const after = power(1, n), before = power(0, kept.length);

  // Error to the same filter in double precision, on the signal as each filter got it
  wasm.exact_filter(kept.length, kernel < 2 ? 1 : 0);
  const exact = Array.from(f32(wasm.reference(), kept.length));
  const rms = (a) => Math.sqrt(a.reduce((s, v) => s + v * v, 0) / a.length);
  $("error").textContent = o.gaps && kernel < 2 ? "– (new start)" : text(decibel(rms(y.map((v, i) => v - exact[i])) / rms(exact)));
  const same = ["hum", "noise", "clip", "gaps", "kind", "f1", "f2", "order", "notch", "source"].every((k) => o[k] === DEFAULT[k]);
  $("scipy").textContent = same ? text(decibel(rms(y.map((v, i) => v - eeg.scipy[i])) / rms(eeg.scipy))) : "only for “EEG”";
  // The hum is a known tone, so its share can be measured in the second half
  const tone = (a, at) => {
    let s = 0, c = 0;
    for (let i = n >> 1; i < n; i++) (s += a[i] * Math.sin(2 * Math.PI * HUM * at(i))), (c += a[i] * Math.cos(2 * Math.PI * HUM * at(i)));
    return (2 * Math.hypot(s, c)) / (n - (n >> 1));
  };
  $("left").textContent = o.hum ? `${tone(y, (i) => times[i]).toPrecision(2)} of ${o.hum} µV` : "no hum added";
  $("found").textContent = kernel < 2 ? `${counts[1]} / ${counts[2]}` : "not noticed";
  $("speed").textContent = `${nanoseconds.toFixed(0)} ns`;
  last = { x, kept, y, marks, times, before, after };
  draw();
}

function prepare(id) {
  const canvas = $(id), ratio = devicePixelRatio || 1, w = canvas.clientWidth, h = canvas.clientHeight;
  canvas.width = Math.round(w * ratio);
  canvas.height = Math.round(h * ratio);
  const g = canvas.getContext("2d");
  g.setTransform(ratio, 0, 0, ratio, 0, 0);
  g.font = "12px system-ui, sans-serif";
  return [g, w, h];
}
const frame = (g, w, h, left, bottom) => {
  g.strokeStyle = css("--line");
  g.strokeRect(left, 6, w - left - 8, h - bottom - 6);
  g.fillStyle = css("--muted");
};

function draw() {
  if (!last) return;
  const { x, kept, y, marks, times, before, after } = last;
  {
    const [g, w, h] = prepare("time"), L = 44, B = 24;
    const from = 0, to = 20, top = Math.max(50, ...x.map(Math.abs)) * 1.05;
    const px = (t) => L + ((t - from) / (to - from)) * (w - L - 8);
    const py = (v) => 6 + ((top - Math.max(-top, Math.min(top, v))) / (2 * top)) * (h - B - 6);
    frame(g, w, h, L, B);
    g.textAlign = "right";
    for (const v of [-1, 0, 1]) g.fillText(`${Math.round((v * top) / 1.05)}`, L - 5, py((v * top) / 1.05) + 4);
    g.textAlign = "center";
    for (let t = 0; t <= 20; t += 5) g.fillText(`${t} s`, Math.min(w - 16, px(t)), h - 7);
    const line = (n, at, value, colour, width, jump) => {
      g.strokeStyle = colour;
      g.lineWidth = width;
      g.beginPath();
      for (let i = 0; i < n; i++) (i && !jump(i) ? g.lineTo : g.moveTo).call(g, px(at(i)), py(value(i)));
      g.stroke();
    };
    line(kept.length, (i) => kept[i] / FS, (i) => x[kept[i]], css("--muted"), 0.8, (i) => kept[i] - kept[i - 1] > 1);
    const finite = (i) => (Number.isFinite(y[i]) ? y[i] : top);
    line(y.length, (i) => times[i], finite, css("--hit"), 1.5, (i) => marks[i] & 8);
    line(y.length, (i) => times[i], finite, css("--bad"), 1.8, (i) => !(marks[i] & 3) || marks[i] & 8);
  }
  {
    const [g, w, h] = prepare("freq"), L = 44, B = 24, top = 40, bottom = -80;
    const px = (f) => L + (f / 80) * (w - L - 8);
    const py = (v) => 6 + ((top - Math.max(bottom, Math.min(top, v))) / (top - bottom)) * (h - B - 6);
    frame(g, w, h, L, B);
    g.textAlign = "right";
    for (let v = top; v >= bottom; v -= 40) g.fillText(`${v}`.replace("-", "−"), L - 5, Math.max(14, py(v) + 4));
    g.textAlign = "center";
    for (let f = 0; f <= 80; f += 20) g.fillText(`${f} Hz`, Math.min(w - 18, Math.max(L + 10, px(f))), h - 7);
    g.textAlign = "left";
    g.fillText("dB (µV²/Hz)", L + 6, 20);
    for (const [p, colour, width] of [[before, "--muted", 1], [after, "--hit", 1.6]]) {
      g.strokeStyle = css(colour);
      g.lineWidth = width;
      g.beginPath();
      p.forEach((v, i) => g[i ? "lineTo" : "moveTo"](px((i * FS) / 512), py(Number.isFinite(v) ? 10 * Math.log10(v + 1e-30) : top)));
      g.stroke();
    }
  }
}

function choose(key) {
  const [, , change, note] = CASES.find((c) => c[0] === key) ?? CASES[0];
  for (const [k, v] of Object.entries({ ...DEFAULT, ...change })) $(k)[$(k).type === "checkbox" ? "checked" : "value"] = v;
  $("note").textContent = note;
  for (const b of $("cases").children) b.setAttribute("aria-pressed", String(b.dataset.key === key));
  history.replaceState(null, "", `#${key}`);
  calculate();
}

async function main() {
  const wasi = new Proxy({}, { get: () => () => 0 }); // the standard library asks for files it never uses here
  const [bytes, recording] = await Promise.all([fetch("engine.wasm").then((r) => r.arrayBuffer()), fetch("eeg.json").then((r) => r.json())]);
  wasm = (await WebAssembly.instantiate(bytes, { wasi_snapshot_preview1: wasi })).instance.exports;
  wasm._initialize?.();
  eeg = recording;
  for (const [key, label] of CASES) {
    const b = document.createElement("button");
    b.type = "button";
    b.textContent = label;
    b.dataset.key = key;
    b.onclick = () => choose(key);
    $("cases").append(b);
  }
  for (const k of Object.keys(DEFAULT)) $(k).oninput = calculate;
  const start = () => choose(CASES.some((c) => c[0] === location.hash.slice(1)) ? location.hash.slice(1) : "eeg");
  addEventListener("hashchange", start);
  addEventListener("resize", draw);
  matchMedia("(prefers-color-scheme: dark)").addEventListener("change", draw);
  start();
}
main().catch((e) => {
  $("problem").textContent = `The calculation could not start: ${e.message}`;
});
