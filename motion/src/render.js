#!/usr/bin/env node
/**
 * canvas → ffmpeg rasterizer
 * یک انیمیشن را فریم‌به‌فریم روی Canvas می‌کشد و از طریق pipe به ffmpeg می‌دهد.
 */
const { spawn } = require('child_process');
const path = require('path');
const { createCanvas, GlobalFonts } = require('@napi-rs/canvas');

const FFMPEG =
  process.env.FFMPEG ||
  require('@ffmpeg-installer/ffmpeg').path ||
  'ffmpeg';

const W = 1920, H = 1080, FPS = 30;

const FONTS = path.join(__dirname, '..', 'fonts');
GlobalFonts.registerFromPath(path.join(FONTS, 'Vazirmatn-Bold.ttf'), 'Vazirmatn');
GlobalFonts.registerFromPath(path.join(FONTS, 'Vazirmatn-Medium.ttf'), 'VazirmatnMedium');
GlobalFonts.registerFromPath(path.join(FONTS, 'Vazirmatn-Regular.ttf'), 'VazirmatnRegular');

const canvas = createCanvas(W, H);
const ctx = canvas.getContext('2d');

// ---- easing & helpers -------------------------------------------------
const clamp = (v, a = 0, b = 1) => Math.min(b, Math.max(a, v));
const lerp = (a, b, t) => a + (b - a) * t;
const prog = (t, start, dur) => clamp((t - start) / dur);
const easeOutExpo = t => (t >= 1 ? 1 : 1 - Math.pow(2, -10 * t));
const easeInOutCubic = t => (t < 0.5 ? 4 * t * t * t : 1 - Math.pow(-2 * t + 2, 3) / 2);
const easeOutBack = (t, s = 1.70158) => 1 + (s + 1) * Math.pow(t - 1, 3) + s * Math.pow(t - 1, 2);
const fade = (t, start, dur) => easeOutExpo(prog(t, start, dur));

// RTL-safe centered text: canvas already applies bidi+shaping via Pango/Pango-less
// shaping in skia; we just center it.
function text(str, x, y, { size = 72, weight = 'Vazirmatn', color = '#fff', align = 'center', alpha = 1, letter = 0, glow = 0 } = {}) {
  ctx.save();
  ctx.globalAlpha = alpha;
  ctx.font = `${size}px ${weight}`;
  ctx.textAlign = align;
  ctx.textBaseline = 'middle';
  ctx.fillStyle = color;
  if (glow) { ctx.shadowColor = color; ctx.shadowBlur = glow; }
  if (letter) ctx.letterSpacing = letter + 'px';
  ctx.fillText(str, x, y);
  ctx.letterSpacing = '0px';
  ctx.restore();
}

function rrect(x, y, w, h, r, fill, alpha = 1) {
  ctx.save();
  ctx.globalAlpha = alpha;
  ctx.beginPath();
  ctx.roundRect(x, y, w, h, r);
  ctx.fillStyle = fill;
  ctx.fill();
  ctx.restore();
}

// Persian letter join-box for the "لیـ" → "ـالی" logic (Vazirmatn joins)
// ---- scene definitions ------------------------------------------------
const DUR = 14; // seconds

function sceneTitle(t) {
  // background gradient orb
  const g = ctx.createRadialGradient(960, 480, 50, 960, 540, 900);
  g.addColorStop(0, '#12294a');
  g.addColorStop(1, '#070b16');
  ctx.fillStyle = g;
  ctx.fillRect(0, 0, W, H);

  const p1 = easeOutExpo(prog(t, 0, 1.2));
  const p2 = easeOutExpo(prog(t, 0.9, 1.4));
  const p3 = easeOutExpo(prog(t, 1.6, 1.2));

  // floating soft orbs (parallax)
  const orbs = [
    { x: 380, y: 300, r: 260, c: '58,214,200', sp: 0.35 },
    { x: 1560, y: 760, r: 320, c: '124,156,255', sp: -0.25 },
    { x: 1350, y: 220, r: 180, c: '255,209,102', sp: 0.5 },
  ];
  orbs.forEach((o, i) => {
    const a = fade(t, 0.1 + i * 0.2, 1.4) * 0.28;
    const yy = o.y + Math.sin(t * 0.5 + i) * 22 * o.sp * 10;
    const rg = ctx.createRadialGradient(o.x, yy, 0, o.x, yy, o.r);
    rg.addColorStop(0, `rgba(${o.c},${a})`);
    rg.addColorStop(1, `rgba(${o.c},0)`);
    ctx.fillStyle = rg;
    ctx.fillRect(0, 0, W, H);
  });

  // shimmering accent dot above the wordmark
  const sp = fade(t, 0.3, 0.9);
  const pulse = 0.6 + 0.4 * Math.sin(t * 4);
  ctx.save();
  ctx.globalAlpha = sp * 0.9;
  ctx.fillStyle = '#ffd166';
  ctx.shadowColor = '#ffd166';
  ctx.shadowBlur = 34 * pulse;
  ctx.beginPath();
  ctx.arc(960, 280, 9 * pulse + 3, 0, Math.PI * 2);
  ctx.fill();
  ctx.restore();

  // wordmark: scale-pop + glow breathing
  const wp = easeOutBack(clamp(prog(t, 0.35, 1.0)));
  ctx.save();
  ctx.translate(960, 500);
  const sc = 0.86 + 0.14 * wp;
  ctx.scale(sc, sc);
  ctx.translate(-960, -500);
  text('آلـی', 960, 500, {
    size: 230, weight: 'Vazirmatn', alpha: clamp(prog(t, 0.35, 0.7)),
    glow: 26 + 12 * Math.sin(t * 2.2),
  });
  ctx.restore();

  text('استودیوی موشن گرافیک', 960, 700 + 26 * (1 - p2), {
    size: 62, weight: 'VazirmatnMedium', color: '#cfd9ea', alpha: p2, letter: 6,
  });

  // little kinetic dots row
  const dotA = fade(t, 2.2, 0.8);
  for (let i = 0; i < 5; i++) {
    const ph = (t * 1.6 + i * 0.35) % 1;
    const r = 7 + 5 * Math.sin(ph * Math.PI);
    ctx.save();
    ctx.globalAlpha = dotA * (0.35 + 0.65 * Math.sin(ph * Math.PI));
    ctx.fillStyle = i === 2 ? '#ffd166' : '#3ad6c8';
    ctx.beginPath();
    ctx.arc(960 + (i - 2) * 44, 760, r, 0, Math.PI * 2);
    ctx.fill();
    ctx.restore();
  }
}

function sceneSteps(t) {
  ctx.fillStyle = '#070b16';
  ctx.fillRect(0, 0, W, H);

  // moving grid
  ctx.save();
  ctx.globalAlpha = 0.08;
  ctx.strokeStyle = '#3ad6c8';
  ctx.lineWidth = 1;
  const off = (t * 30) % 80;
  for (let x = -80; x < W + 80; x += 80) { ctx.beginPath(); ctx.moveTo(x + off, 0); ctx.lineTo(x + off, H); ctx.stroke(); }
  for (let y = -80; y < H + 80; y += 80) { ctx.beginPath(); ctx.moveTo(0, y); ctx.lineTo(W, y); ctx.stroke(); }
  ctx.restore();

  const steps = [
    { n: '۱', title: 'متن و پیام', desc: 'پوسته و سناریو', color: '#3ad6c8' },
    { n: '۲', title: 'طراحی فریم', desc: 'دیزاین کلیدی هر صحنه', color: '#ffd166' },
    { n: '۳', title: 'انیمیت', desc: 'زمان‌بندی و ایزینگ', color: '#7c9cff' },
  ];

  steps.forEach((s, i) => {
    const start = 0.25 + i * 0.75;
    const p = prog(t, start, 1.0);
    const e = easeOutExpo(p);
    const x = 1440 - i * 480; // RTL: کارت اول سمت راست
    const y = 540 + (1 - e) * 90;

    // card
    ctx.save();
    ctx.globalAlpha = e * 0.9;
    const g = ctx.createLinearGradient(x - 180, y - 200, x + 180, y + 200);
    g.addColorStop(0, 'rgba(255,255,255,0.10)');
    g.addColorStop(1, 'rgba(255,255,255,0.02)');
    ctx.beginPath();
    ctx.roundRect(x - 200, y - 230, 400, 460, 34);
    ctx.fillStyle = g;
    ctx.fill();
    ctx.strokeStyle = s.color + '66';
    ctx.lineWidth = 2;
    ctx.stroke();
    ctx.restore();

    // number badge circle
    const cr = 46 * easeOutBack(clamp(prog(t, start + 0.25, 0.7)));
    ctx.save();
    ctx.globalAlpha = e;
    ctx.beginPath();
    ctx.arc(x, y - 120, cr, 0, Math.PI * 2);
    ctx.fillStyle = s.color + '22';
    ctx.fill();
    ctx.strokeStyle = s.color;
    ctx.lineWidth = 3;
    ctx.stroke();
    ctx.restore();
    text(s.n, x, y - 118, { size: 58, weight: 'Vazirmatn', color: s.color, alpha: e });

    text(s.title, x, y + 10, { size: 56, weight: 'Vazirmatn', color: '#ffffff', alpha: e });
    text(s.desc, x, y + 80, { size: 36, weight: 'VazirmatnRegular', color: '#9fb0c9', alpha: e });

    // progress underline
    const up = easeInOutCubic(prog(t, start + 0.5, 0.9));
    ctx.save();
    ctx.globalAlpha = e;
    ctx.fillStyle = s.color;
    ctx.fillRect(x - 90 * up, y + 150, 180 * up, 6);
    ctx.restore();
  });
}

function sceneStats(t) {
  const bg = ctx.createRadialGradient(960, 620, 60, 960, 620, 1000);
  bg.addColorStop(0, '#101c33');
  bg.addColorStop(1, '#070b16');
  ctx.fillStyle = bg;
  ctx.fillRect(0, 0, W, H);

  // rotating conic-ish rings
  ctx.save();
  ctx.globalAlpha = 0.12;
  ctx.strokeStyle = '#3ad6c8';
  for (let i = 0; i < 3; i++) {
    ctx.lineWidth = 2;
    ctx.beginPath();
    ctx.arc(960, 620, 300 + i * 90 + Math.sin(t * 0.8 + i) * 12, t * 0.4 + i, t * 0.4 + i + 2.2);
    ctx.stroke();
  }
  ctx.restore();

  const e = fade(t, 0, 0.8);
  text('همین حالا شروع کن', 960, 250 - 20 * (1 - e), {
    size: 84, weight: 'Vazirmatn', alpha: e,
  });

  const stats = [
    { v: '4K', l: 'رزولوشن', c: '#3ad6c8' },
    { v: '۶۰', l: 'فریم بر ثانیه', c: '#ffd166' },
    { v: '∞', l: 'بی‌نهایت ایده', c: '#7c9cff' },
  ];
  stats.forEach((s, i) => {
    const start = 0.4 + i * 0.3;
    const p = easeOutExpo(prog(t, start, 0.9));
    const x = 1440 - i * 480; // RTL
    const y = 620;
    text(s.v, x, y - 30 * (1 - p) + 20, { size: 150, weight: 'Vazirmatn', color: s.c, alpha: p, glow: 25 });
    text(s.l, x, y + 110, { size: 40, weight: 'VazirmatnRegular', color: '#a8b6cc', alpha: p });
  });

  // CTA pill
  const cp = easeOutBack(clamp(prog(t, 1.8, 0.9)));
  ctx.save();
  ctx.globalAlpha = clamp(cp);
  const w = 640 * clamp(cp, 0.001, 1), h = 104;
  ctx.beginPath();
  ctx.roundRect(960 - w / 2, 850 - h / 2, w, h, h / 2);
  ctx.fillStyle = '#3ad6c8';
  ctx.fill();
  ctx.restore();
  text('بساز، رندر کن، منتشر کن', 960, 852, { size: 38, weight: 'VazirmatnMedium', color: '#04141a', alpha: clamp(cp) });
}

const SCENE_LEN = 4.6667; // ~14s / 3
const scenes = [sceneTitle, sceneSteps, sceneStats];

function frame(tGlobal) {
  ctx.clearRect(0, 0, W, H);
  const idx = Math.min(scenes.length - 1, Math.floor(tGlobal / SCENE_LEN));
  const local = tGlobal - idx * SCENE_LEN;
  scenes[idx](local, tGlobal);

  // global vignette + film grain-ish darken at scene edges
  const edge = Math.min(local, SCENE_LEN - local);
  const dark = 1 - clamp(edge / 0.35); // 1 at cut point
  if (idx > 0 && dark > 0) {
    ctx.save();
    ctx.globalAlpha = dark * 0.85;
    ctx.fillStyle = '#070b16';
    ctx.fillRect(0, 0, W, H);
    ctx.restore();
  }
}

// ---- main -------------------------------------------------------------
function run(outPath) {
  return new Promise((resolve, reject) => {
    const ff = spawn(FFMPEG, [
      '-y',
      '-f', 'rawvideo',
      '-pix_fmt', 'rgba',
      '-s', `${W}x${H}`,
      '-r', String(FPS),
      '-i', 'pipe:0',
      '-c:v', 'libx264',
      '-preset', 'medium',
      '-crf', '18',
      '-pix_fmt', 'yuv420p',
      '-movflags', '+faststart',
      outPath,
    ], { stdio: ['pipe', 'inherit', 'inherit'] });
    ff.on('error', reject);
    ff.on('close', code => (code === 0 ? resolve() : reject(new Error('ffmpeg exit ' + code))));

    const total = Math.round(DUR * FPS);
    let f = 0;
    (function push() {
      while (f < total) {
        frame(f / FPS);
        const buf = ctx.getImageData(0, 0, W, H).data;
        f++;
        if (!ff.stdin.write(Buffer.from(buf.buffer, buf.byteOffset, buf.byteLength))) {
          ff.stdin.once('drain', push);
          return;
        }
      }
      ff.stdin.end();
    })();
  });
}

if (require.main === module) {
  const out = process.argv[2] || path.join(__dirname, '..', 'out', 'sample.mp4');
  const t0 = Date.now();
  run(out)
    .then(() => console.log(`✔ ${out} در ${((Date.now() - t0) / 1000).toFixed(1)}s`))
    .catch(e => { console.error(e); process.exit(1); });
}

module.exports = { frame, run, W, H, FPS, DUR, __canvas: canvas };
