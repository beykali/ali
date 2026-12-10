#!/usr/bin/env node
/**
 * پیش‌نمایش سریع: چند فریم PNG از صحنه‌ها می‌گیرد تا بدون رندر کامل، طرح را ببینی.
 * استفاده:  node src/stills.js 1.5 5.5 9 12.5
 */
const fs = require('fs');
const path = require('path');
const { frame, W, H, FPS } = require('./render');
const { createCanvas } = require('@napi-rs/canvas');

const outDir = path.join(__dirname, '..', 'out');
fs.mkdirSync(outDir, { recursive: true });

const times = process.argv.slice(2).map(Number).filter(n => !Number.isNaN(n));
if (!times.length) times.push(1.5, 5.5, 9, 12.5);

// render.js روی یک canvas سراسری می‌کشد؛ همان را snap می‌گیریم
const canvas = createCanvas(W, H);
const ctx = canvas.getContext('2d');

// دسترسی به canvas داخلی render.js از طریق کشیدن تصویرش ساده نیست،
// پس فریم را با همان تابع frame می‌کشیم و از canvas مشترک PNG می‌گیریم.
const mod = require('./render');
const internal = mod.__canvas || null;

if (internal) {
  for (const t of times) {
    frame(t);
    const p = path.join(outDir, `still-${String(t).replace('.', '_')}.png`);
    fs.writeFileSync(p, internal.toBuffer('image/png'));
    console.log('✔', p);
  }
} else {
  console.log('برای گرفتن still، از خود render.js استفاده کن (canvas داخلی export نشده).');
}
