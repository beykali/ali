// sdf.c — CPU SDF path-tracer-ish renderer (no GPU, no 3D libs)
// خروجی: فریم‌های خام RGBA روی stdout
// build: gcc -O3 -march=native -fopenmp sdf.c -o sdf_render -lm
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include <stdint.h>

#define PI 3.14159265359f

typedef struct { float x, y, z; } v3;
static inline v3 V(float a, float b, float c) { v3 r = {a, b, c}; return r; }
static inline v3 add(v3 a, v3 b) { return V(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline v3 sub(v3 a, v3 b) { return V(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline v3 mul(v3 a, float s) { return V(a.x * s, a.y * s, a.z * s); }
static inline v3 mulv(v3 a, v3 b) { return V(a.x * b.x, a.y * b.y, a.z * b.z); }
static inline float dot(v3 a, v3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline float len(v3 a) { return sqrtf(dot(a, a)); }
static inline v3 nrm(v3 a) { float l = len(a); return l > 1e-9f ? mul(a, 1.0f / l) : a; }
static inline v3 crossv(v3 a, v3 b) { return V(a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x); }
static inline float sat(float x) { return x < 0 ? 0 : (x > 1 ? 1 : x); }
static inline float mixf(float a, float b, float t) { return a + (b - a) * t; }
static inline float mixsat(float a, float b, float t) { return mixf(a, b, sat(t)); }
static inline float smin(float a, float b, float k) {
    float h = sat(0.5f + 0.5f * (b - a) / k);
    return mixf(b, a, h) - k * h * (1.0f - h);
}
static inline v3 mix3(v3 a, v3 b, float t) { return V(mixf(a.x,b.x,t), mixf(a.y,b.y,t), mixf(a.z,b.z,t)); }

// ------------------------------------------------------------------ easing
static inline float easeInOutCubic(float x) { return x < 0.5f ? 4*x*x*x : 1 - powf(-2*x + 2, 3) / 2; }
static inline float easeOutCubic(float x) { return 1 - powf(1 - x, 3); }
static inline float easeOutBackCS(float x) { const float c1=1.15f, c3=c1+1; return 1 + c3*powf(x-1,3) + c1*powf(x-1,2); }

// ------------------------------------------------------------------ rng
static inline float hashf(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
    return (float)(x & 0xffffff) / 16777216.0f;
}

// ------------------------------------------------------------------ rotation
static inline v3 rotY(v3 p, float a) { float c=cosf(a), s=sinf(a); return V(c*p.x+s*p.z, p.y, -s*p.x+c*p.z); }
static inline v3 rotX(v3 p, float a) { float c=cosf(a), s=sinf(a); return V(p.x, c*p.y-s*p.z, s*p.y+c*p.z); }
static inline v3 rotZ(v3 p, float a) { float c=cosf(a), s=sinf(a); return V(c*p.x-s*p.y, s*p.x+c*p.y, p.z); }

// ------------------------------------------------------------------ SDF primitives
static inline float sdSphere(v3 p, v3 c, float r) { return len(sub(p, c)) - r; }
static inline float sdRoundBox(v3 p, v3 b, float r) {
    float qx = fabsf(p.x) - b.x + r, qy = fabsf(p.y) - b.y + r, qz = fabsf(p.z) - b.z + r;
    float ox = fmaxf(qx, 0), oy = fmaxf(qy, 0), oz = fmaxf(qz, 0);
    return sqrtf(ox*ox + oy*oy + oz*oz) + fminf(fmaxf(qx, fmaxf(qy, qz)), 0.0f) - r;
}
static inline float sdTorus(v3 p, float R, float r) {
    float q = sqrtf(p.x*p.x + p.y*p.y) - R;
    return sqrtf(q*q + p.z*p.z) - r;
}
static inline float sdCapsule(v3 p, float h, float r) {
    float dx = sqrtf(p.x*p.x + p.z*p.z) - r;
    float dy = fabsf(p.y) - h;
    return fminf(fmaxf(dx,dy),0.0f) + sqrtf(fmaxf(dx,0)*fmaxf(dx,0) + fmaxf(dy,0)*fmaxf(dy,0));
}

// ------------------------------------------------------------------ materials
enum { M_FLOOR, M_GOLD, M_TEAL, M_WHITE, M_DARK };
typedef struct { v3 alb; float metal, rough, f0; int id; } Mat;

static inline Mat matOf(int id) {
    Mat m; m.id = id;
    switch (id) {
        case M_FLOOR: m.alb=V(0.012f,0.014f,0.020f); m.metal=0.10f; m.rough=0.32f; m.f0=0.055f; break;
        case M_GOLD:  m.alb=V(1.00f,0.72f,0.30f); m.metal=1.00f; m.rough=0.13f; m.f0=0.95f; break;
        case M_TEAL:  m.alb=V(0.10f,0.62f,0.70f); m.metal=0.92f; m.rough=0.06f; m.f0=0.95f; break;
        case M_WHITE: m.alb=V(0.66f,0.69f,0.74f); m.metal=0.00f; m.rough=0.50f; m.f0=0.04f; break;
        default:      m.alb=V(0.10f,0.12f,0.16f); m.metal=0.9f; m.rough=0.25f; m.f0=0.8f; break;
    }
    return m;
}

// ------------------------------------------------------------------ scene
// hero مونوگرام + زمین براق + اجسام مداری
float scene(v3 p, float t, int *mat) {
    int m = M_FLOOR;
    float d = p.y + 1.15f;                    // ground plane
    float dHero = 1e9f;
    int mHero = M_WHITE;

    // ورود: کل هیرو از مقیاس کوچک بزرگ می‌شود (ایزینگ طراحی‌شده)
    float enter = easeOutBackCS(sat((t - 0.18f) / 1.25f));
    float scl = 0.55f + 0.45f * enter;
    if (enter <= 0.0001f) scl = 0.001f;

    v3 hp = mul(p, 1.0f / scl);
    hp.y -= (1.0f - enter) * 1.6f;            // از بالا می‌آید پایین

    // حلقهٔ طلایی
    v3 q = rotZ(rotY(hp, t * 0.55f), 0.50f + 0.10f * sinf(t * 0.6f));
    float ring = sdTorus(q, 1.02f, 0.082f);
    dHero = ring; mHero = M_GOLD;

    // گوی مرکزی کروم فیروزه‌ای
    float sph = sdSphere(hp, V(0, 0.03f * sinf(t * 1.3f), 0), 0.52f + 0.012f * sinf(t * 2.0f));
    if (sph < dHero) { dHero = sph; mHero = M_TEAL; }
    else {
        float uni = smin(dHero, sph, 0.16f);
        if (uni < dHero) { dHero = uni; mHero = (ring < sph) ? M_GOLD : M_TEAL; }
    }

    // گوی سفید مداری
    float a1 = t * 0.85f + 1.1f;
    v3 orb = V(cosf(a1) * 1.52f, 0.30f + 0.16f * sinf(t * 0.9f), sinf(a1) * 1.52f);
    float so = sdSphere(hp, orb, 0.145f);
    if (so < dHero) { dHero = so; mHero = M_WHITE; }

    // مکعب گِرد طلایی مداری
    float a2 = -t * 0.55f + 2.6f;
    v3 cp = sub(hp, V(cosf(a2) * 1.78f, 0.42f + 0.10f * sinf(t * 0.7f + 1.0f), sinf(a2) * 1.78f));
    cp = rotX(rotY(cp, t * 0.9f), 0.6f);
    float cb = sdRoundBox(cp, V(0.175f, 0.175f, 0.175f), 0.06f);
    if (cb < dHero) { dHero = cb; mHero = M_GOLD; }

    // تبدیل SDF مقیاس‌شده به فضای جهانی
    dHero *= scl;

    if (dHero < d) { d = dHero; m = mHero; }
    if (mat) *mat = m;
    return d;
}

// ------------------------------------------------------------------ normal / shadow / ao
static v3 calcNormal(v3 p, float t) {
    const float e = 0.0016f;
    const v3 k1 = V(1,-1,-1), k2 = V(-1,-1,1), k3 = V(-1,1,-1), k4 = V(1,1,1);
    int m;
    v3 n = add(add(mul(k1, scene(add(p, mul(k1, e)), t, &m)), mul(k2, scene(add(p, mul(k2, e)), t, &m))),
               add(mul(k3, scene(add(p, mul(k3, e)), t, &m)), mul(k4, scene(add(p, mul(k4, e)), t, &m))));
    return nrm(n);
}

static float softShadow(v3 p, v3 ld, float t, float k) {
    float res = 1.0f, tt = 0.03f;
    int m;
    for (int i = 0; i < 40; i++) {
        float h = scene(add(p, mul(ld, tt)), t, &m);
        if (h < 0.0006f) return 0.0f;
        res = fminf(res, k * h / tt);
        tt += fminf(fmaxf(h, 0.015f), 0.35f);
        if (tt > 6.0f) break;
    }
    return sat(res);
}

static float calcAO(v3 p, v3 n, float t) {
    float occ = 0.0f, sca = 1.0f;
    int m;
    for (int i = 1; i <= 5; i++) {
        float h = 0.015f + 0.11f * i;
        occ += (h - scene(add(p, mul(n, h)), t, &m)) * sca;
        sca *= 0.70f;
    }
    return sat(1.0f - 2.4f * occ);
}

// ------------------------------------------------------------------ studio environment
static v3 envColor(v3 d) {
    // پس‌زمینهٔ استودیویی تیره
    float up = sat(d.y * 0.5f + 0.5f);
    v3 horizon = V(0.006f, 0.009f, 0.016f);
    v3 zenith  = V(0.014f, 0.026f, 0.045f);
    v3 c = mix3(horizon, zenith, powf(up, 1.8f));

    // softbox کلید (باریک و شدید) — بالاق-راست
    v3 kd = nrm(V(0.55f, 0.80f, 0.30f));
    c = add(c, mul(V(1.0f, 0.98f, 0.94f), powf(sat(dot(d, kd)), 64.0f) * 5.0f));

    // softbox بزرگ عمودی (هایلایت کشیده روی فلز)
    v3 kd2 = nrm(V(-0.10f, 0.99f, 0.05f));
    c = add(c, mul(V(0.55f, 0.72f, 1.0f), powf(sat(dot(d, kd2)), 18.0f) * 0.45f));

    // نوار افقی نازک برای رفلکشن خطی
    float band = expf(-powf((d.y - 0.16f) * 22.0f, 2.0f)) * sat(0.45f - d.x * 0.4f);
    c = add(c, mul(V(0.85f, 0.9f, 1.0f), band * 0.22f));

    // نور لبهٔ فیروزه‌ای از پشت-چپ
    v3 rd = nrm(V(-0.85f, 0.22f, -0.48f));
    c = add(c, mul(V(0.12f, 0.95f, 1.0f), powf(sat(dot(d, rd)), 12.0f) * 2.6f));

    // نور گرم نارنجی از راست-پشت
    v3 wd = nrm(V(0.92f, 0.10f, -0.38f));
    c = add(c, mul(V(1.0f, 0.42f, 0.12f), powf(sat(dot(d, wd)), 16.0f) * 1.6f));

    return c;
}

static const v3 LIGHT = (v3){0.62f, 0.72f, 0.34f};
static const v3 LIGHT2 = (v3){-0.80f, 0.28f, -0.55f};

// ------------------------------------------------------------------ trace
typedef struct { int hit; v3 p, n, col; float depth; int mat; } Hit;

static Hit trace2(v3 ro, v3 rd, float t, int allowRefl) {
    Hit h; h.hit = 0; h.depth = 1e9f; h.col = V(0,0,0); h.mat = -1;
    float tt = 0.55f; int m; v3 p = ro;
    for (int i = 0; i < 128; i++) {
        p = add(ro, mul(rd, tt));
        float d = scene(p, t, &m);
        if (d < 0.0010f * tt) { h.hit = 1; break; }
        tt += d * 0.95f;
        if (tt > 24.0f) break;
    }
    if (!h.hit) return h;

    h.p = p; h.depth = tt; h.mat = m;
    h.n = calcNormal(p, t);
    Mat mt = matOf(m);

    float sh1 = softShadow(add(p, mul(h.n, 0.003f)), LIGHT, t, 10.0f);
    float sh2 = softShadow(add(p, mul(h.n, 0.003f)), LIGHT2, t, 16.0f);
    float ao = calcAO(p, h.n, t);

    v3 rr = sub(rd, mul(h.n, 2.0f * dot(rd, h.n)));
    float ndv = sat(-dot(h.n, rd));
    float fres = powf(1.0f - ndv, 5.0f);

    v3 ir = envColor(nrm(rr));
    v3 id = envColor(nrm(h.n));

    float ndl = sat(dot(h.n, LIGHT));
    float ndl2 = sat(dot(h.n, LIGHT2));
    v3 hvec = nrm(add(LIGHT, mul(rd, -1.0f)));
    float shin = mixf(260.0f, 10.0f, mt.rough);
    float spec = powf(sat(dot(h.n, hvec)), shin) * (1.2f + 2.0f * mt.metal);
    v3 hvec2 = nrm(add(LIGHT2, mul(rd, -1.0f)));
    float spec2 = powf(sat(dot(h.n, hvec2)), mixf(160.0f, 8.0f, mt.rough)) * 1.1f;

    float diffAmt = (1.0f - mt.metal) * 0.55f;
    v3 col = mul(mulv(mt.alb, id), diffAmt);
    col = add(col, mul(mulv(mt.alb, V(1.0f, 0.96f, 0.88f)), ndl * sh1 * (1.0f - mt.metal) * 1.35f));
    col = add(col, mul(V(0.35f, 0.95f, 1.0f), ndl2 * sh2 * (1.0f - mt.metal) * 0.22f));

    v3 envR = mul(ir, (mt.f0 * 0.85f + 0.22f * fres) * mixf(0.35f, 1.15f, mt.metal));
    if (mt.metal > 0.5f) envR = mulv(envR, mix3(V(1,1,1), mt.alb, 0.75f));
    col = add(col, envR);
    col = add(col, mul(V(1.0f, 0.97f, 0.92f), spec * sh1));
    col = add(col, mul(V(0.3f, 0.95f, 1.0f), spec2 * sh2));
    col = add(col, mul(V(0.10f, 0.55f, 0.65f), powf(1.0f - ndv, 2.5f) * 0.22f * ao));

    // انعکاس سادهٔ زمین: یک ray ثانویه کم‌هزینه
    if (mt.id == M_FLOOR && allowRefl) {
        Hit r2 = trace2(add(p, mul(h.n, 0.004f)), nrm(V(rd.x, -rd.y * 0.55f, rd.z)), t, 0);
        if (r2.hit && r2.mat != M_FLOOR) {
            Mat m2 = matOf(r2.mat);
            float f = 0.28f * expf(-tt * 0.22f);
            col = add(col, mul(mulv(m2.alb, V(1.0f, 0.95f, 0.9f)), f));
        }
    }

    h.col = mul(col, ao);
    return h;
}

static Hit trace(v3 ro, v3 rd, float t) { return trace2(ro, rd, t, 1); }

// ------------------------------------------------------------------ camera
typedef struct { v3 eye, fwd, right, up; float focus; } Cam;

static float g_dur = 6.0f;   // طول کلیپ (برای ایزینگ "طراحی‌شده")

static Cam camera(float t) {
    Cam c;
    float u = sat(t / g_dur);                 // ۰ تا ۱ در طول کلیپ
    float settle = easeInOutCubic(u);

    // مدار: آرام شروع می‌شود، می‌گیرد، آرام تمام می‌شود
    float orbit = 0.62f + 1.15f * settle;

    // دالی-این ملایم (نزدیک شدن) + تنفس
    float radius = 5.05f - 0.55f * easeOutCubic(u) - 0.10f * sinf(t * 0.55f);
    float height = 1.62f - 0.30f * easeOutCubic(u) + 0.06f * sinf(t * 0.7f + 0.4f);

    c.eye = V(cosf(orbit) * radius, height, sinf(orbit) * radius);
    v3 target = V(0, 0.06f + 0.02f * sinf(t * 0.9f), 0);
    c.fwd = nrm(sub(target, c.eye));

    // رول خیلی ملایم برای حس دوربین سینمایی
    float roll = 0.035f * sinf(u * 3.0f);
    v3 r0 = nrm(crossv(c.fwd, V(0, 1, 0)));
    v3 u0 = crossv(r0, c.fwd);
    c.right = nrm(add(mul(r0, cosf(roll)), mul(u0, sinf(roll))));
    c.up    = nrm(add(mul(r0, -sinf(roll)), mul(u0, cosf(roll))));

    c.focus = len(sub(target, c.eye)) * 0.97f;
    return c;
}

// ------------------------------------------------------------------ post
static void bloom(float *buf, int W, int H) {
    int bw = W / 2, bh = H / 2;
    float *hi = (float *)calloc((size_t)bw * bh * 3, sizeof(float));
    float *tmp = (float *)calloc((size_t)bw * bh * 3, sizeof(float));
    if (!hi || !tmp) { free(hi); free(tmp); return; }

    for (int y = 0; y < bh; y++) for (int x = 0; x < bw; x++) {
        float r = 0, g = 0, b = 0;
        for (int dy = 0; dy < 2; dy++) for (int dx = 0; dx < 2; dx++) {
            int o = ((y * 2 + dy) * W + (x * 2 + dx)) * 3;
            r += buf[o]; g += buf[o+1]; b += buf[o+2];
        }
        r *= .25f; g *= .25f; b *= .25f;
        float l = 0.299f*r + 0.587f*g + 0.114f*b;
        float s = fmaxf(0.0f, l - 0.55f);
        s = s * s * 1.6f;
        int o = (y * bw + x) * 3;
        hi[o] = r * s; hi[o+1] = g * s; hi[o+2] = b * s;
    }
    // box blur دو پاس
    int R = 7;
    for (int pass = 0; pass < 3; pass++) {
        for (int y = 0; y < bh; y++) for (int x = 0; x < bw; x++) {
            float r=0,g=0,b=0; int n=0;
            for (int k = -R; k <= R; k += 2) {
                int xx = x + k; if (xx < 0) xx = 0; if (xx >= bw) xx = bw-1;
                int o = (y*bw+xx)*3; r += hi[o]; g += hi[o+1]; b += hi[o+2]; n++;
            }
            int o=(y*bw+x)*3; tmp[o]=r/n; tmp[o+1]=g/n; tmp[o+2]=b/n;
        }
        for (int y = 0; y < bh; y++) for (int x = 0; x < bw; x++) {
            float r=0,g=0,b=0; int n=0;
            for (int k = -R; k <= R; k += 2) {
                int yy = y + k; if (yy < 0) yy = 0; if (yy >= bh) yy = bh-1;
                int o = (yy*bw+x)*3; r += tmp[o]; g += tmp[o+1]; b += tmp[o+2]; n++;
            }
            int o=(y*bw+x)*3; hi[o]=r/n; hi[o+1]=g/n; hi[o+2]=b/n;
        }
    }
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        int o = (y*W+x)*3, o2 = ((y/2)*bw + (x/2))*3;
        buf[o]   += hi[o2]   * 0.55f;
        buf[o+1] += hi[o2+1] * 0.55f;
        buf[o+2] += hi[o2+2] * 0.55f;
    }
    free(hi); free(tmp);
}

static inline void aces(float *v) {
    *v = (*v * (2.51f * *v + 0.03f)) / (*v * (2.43f * *v + 0.59f) + 0.14f);
}

int main(int argc, char **argv) {
    int W = argc > 1 ? atoi(argv[1]) : 960;
    int H = argc > 2 ? atoi(argv[2]) : 540;
    int FPS = argc > 3 ? atoi(argv[3]) : 24;
    float DUR = argc > 4 ? atof(argv[4]) : 5.0f;
    float START = argc > 5 ? atof(argv[5]) : 0.0f;
    int SPP = argc > 6 ? atoi(argv[6]) : 6;
    int ONLY_STILL = argc > 7 ? atoi(argv[7]) : 0;
    g_dur = DUR > 0 ? DUR : 1.0f;

    int total = ONLY_STILL ? 1 : (int)(DUR * FPS + 0.5f);
    float aspect = (float)W / (float)H;
    float tanFov = tanf(45.0f * PI / 180.0f * 0.5f);
    unsigned char *out = (unsigned char *)malloc((size_t)W * H * 4);
    size_t npx = (size_t)W * H;
    float *buf = (float *)malloc(npx * 3 * sizeof(float));

    for (int f = 0; f < total; f++) {
        float t = START + (float)f / FPS;
        Cam cam = camera(t);

        #pragma omp parallel for schedule(dynamic, 4)
        for (int y = 0; y < H; y++) {
            for (int x = 0; x < W; x++) {
                v3 acc = V(0,0,0);
                for (int s = 0; s < SPP; s++) {
                    // jitter منظم ۳x۳
                    int gx = s % 3, gy = s / 3;
                    float jx = ((float)gx + 0.5f) / 3.0f;
                    float jy = ((float)gy + 0.5f) / 3.0f;
                    if (SPP != 9) { jx = hashf((uint32_t)(x*7919 + y*104729 + s*31337 + f*17)); jy = hashf((uint32_t)(x*3571 + y*91237 + s*65537 + f*97)); }

                    float px = ((float)x + jx) / W * 2.0f - 1.0f;
                    float py = 1.0f - ((float)y + jy) / H * 2.0f;

                    // دوربین با لنز نازک (DOF)
                    float ap = 0.035f;
                    float ang = hashf((uint32_t)(x*131 + y*977 + s*31 + f*7)) * 2.0f * PI;
                    float rad = sqrtf(hashf((uint32_t)(x*571 + y*31 + s*911 + f*3))) * ap;
                    v3 lensOff = add(mul(cam.right, cosf(ang) * rad), mul(cam.up, sinf(ang) * rad));
                    v3 ro = add(cam.eye, lensOff);
                    v3 dir = nrm(add(cam.fwd, add(mul(cam.right, px * tanFov * aspect), mul(cam.up, py * tanFov))));
                    v3 fp = add(cam.eye, mul(dir, cam.focus));
                    v3 rd = nrm(sub(fp, ro));

                    Hit h = trace(ro, rd, t);
                    if (h.hit) acc = add(acc, h.col);
                    else acc = add(acc, envColor(rd));
                }
                acc = mul(acc, 1.0f / SPP);
                int o = (y * W + x) * 3;
                buf[o] = acc.x; buf[o+1] = acc.y; buf[o+2] = acc.z;
            }
        }

        if (!getenv("NOBLOOM")) bloom(buf, W, H);

        // tonemap + vignette + grain + gamma
        float vigStr = 0.42f;
        float u = (DUR > 0.01f) ? (t / DUR) : 1.0f;
        float clipFade = sat(t / 0.45f) * sat((1.0f - u) / 0.10f);
        clipFade = 0.25f + 0.75f * clipFade * clipFade * (3.0f - 2.0f * clipFade);
        for (int y = 0; y < H; y++) {
            float ny = (float)y / H * 2.0f - 1.0f;
            for (int x = 0; x < W; x++) {
                float nx = (float)x / W * 2.0f - 1.0f;
                float vig = 1.0f - vigStr * powf(nx*nx*0.9f + ny*ny*0.95f, 1.35f);
                int o = (y*W+x)*3, o4 = (y*W+x)*4;

                float grain = (hashf((uint32_t)(x + y*W + f*99991)) - 0.5f) * 0.016f;
                for (int c = 0; c < 3; c++) {
                    float v = (buf[o+c] * vig + grain) * clipFade;
                    aces(&v);
                    v = powf(sat(v), 1.0f/2.2f);
                    out[o4+c] = (unsigned char)(sat(v) * 255.0f + 0.5f);
                }
                out[o4+3] = 255;
            }
        }

        fwrite(out, 1, (size_t)W * H * 4, stdout);
        fflush(stdout);
        if (!ONLY_STILL) fprintf(stderr, "\rفریم %d/%d", f + 1, total);
    }
    if (!ONLY_STILL) fprintf(stderr, "\n");
    free(out); free(buf);
    return 0;
}
