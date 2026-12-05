// Cardputer Adv —— 3D 弹珠迷宫
#include <M5Cardputer.h>
#include <Preferences.h>

static const int W = 240, H = 135;
M5Canvas cv(&M5Cardputer.Display);
uint16_t* fb;
uint16_t* zb;
Preferences prefs;

/* ---------- 颜色工具（精灵缓冲是字节交换过的 RGB565） ---------- */
static inline int cl(float v) { return v < 0 ? 0 : v > 255 ? 255 : (int)v; }
static inline uint16_t C(float rf, float gf, float bf) {
  int r = cl(rf), g = cl(gf), b = cl(bf);
  uint16_t c = ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
  return (c >> 8) | (c << 8);
}
static inline void unC(uint16_t c, int& r, int& g, int& b) {
  c = (c >> 8) | (c << 8);
  r = (c >> 8) & 0xF8; g = (c >> 3) & 0xFC; b = (c << 3) & 0xF8;
}
static inline float sstep(float a, float b, float x) { float t = (x - a) / (b - a); t = t < 0 ? 0 : t > 1 ? 1 : t; return t * t * (3 - 2 * t); }
static inline float pw(float x, float n) { return x <= 0 ? 0 : powf(x, n); }
static inline uint16_t zq(float iw) { float z = (iw - 0.02f) * 500000.f; return z < 2 ? 2 : z > 65535 ? 65535 : (uint16_t)z; }
const uint16_t ORG = 0xFB43;
// 给 M5GFX 绘图函数用的正常 RGB565（C() 是给直接写缓冲区用的字节交换版）
static inline uint16_t N(float rf, float gf, float bf) { int r = cl(rf), g = cl(gf), b = cl(bf); return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3); }

/* ---------- IMU 与校准 ---------- */
struct V3 { float x, y, z; };
static inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline V3 nrm3(V3 a) { float m = sqrtf(dot(a, a)); if (m < 1e-6f) m = 1; return {a.x / m, a.y / m, a.z / m}; }
V3 ex = {0, -1, 0}, ey = {1, 0, 0};
float gX = 0, gY = 0;
void readImu() {
  M5.Imu.update();
  auto d = M5.Imu.getImuData();
  V3 a = {d.accel.x, d.accel.y, d.accel.z};
  gX = -dot(a, ex); gY = -dot(a, ey);
}

/* ---------- 键盘 ---------- */
char keyBuf[8]; int keyN = 0;
void pollKeys() {
  keyN = 0;
  M5Cardputer.update();
  if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) {
    auto& ks = M5Cardputer.Keyboard.keysState();
    for (char c : ks.word) if (keyN < 7) keyBuf[keyN++] = c;
    if (ks.enter && keyN < 7) keyBuf[keyN++] = '\n';
    if (ks.del && keyN < 7) keyBuf[keyN++] = 8;
  }
}
bool hasKey(char c) { for (int i = 0; i < keyN; i++) if (keyBuf[i] == c) return true; return false; }
bool held(char c) { return M5Cardputer.Keyboard.isKeyPressed(c); }
void beep(int f, int ms) { M5Cardputer.Speaker.tone(f, ms); }
void text(const char* s, int x, int y, uint16_t col, int datum = top_left) { cv.setTextDatum(datum); cv.setTextColor(col); cv.drawString(s, x, y); }
void textSh(const char* s, int x, int y, uint16_t col, int datum = top_left) { cv.setTextDatum(datum); cv.setTextColor(0x0000); cv.drawString(s, x + 1, y + 1); cv.setTextColor(col); cv.drawString(s, x, y); }

void drawDevice(float cx, float cy, float ang) {
  float c = cosf(ang), s = sinf(ang);
  auto P = [&](float x, float y, int& X, int& Y) { X = lroundf(cx + x * c - y * s); Y = lroundf(cy + x * s + y * c); };
  auto quad = [&](float x0, float y0, float x1, float y1, uint16_t col) {
    int ax, ay, bx, by, qx, qy, dx, dy;
    P(x0, y0, ax, ay); P(x1, y0, bx, by); P(x1, y1, qx, qy); P(x0, y1, dx, dy);
    cv.fillTriangle(ax, ay, bx, by, qx, qy, col); cv.fillTriangle(ax, ay, qx, qy, dx, dy, col);
  };
  quad(-26, -17, 26, 17, N(60, 64, 72));
  quad(-21, -13, 21, 2, N(40, 110, 200));
  for (int r = 0; r < 2; r++) for (int k = 0; k < 7; k++) quad(-19 + k * 5.6f, 6 + r * 5, -16 + k * 5.6f, 9 + r * 5, N(150, 155, 165));
  int X, Y; P(18, -10, X, Y); cv.fillCircle(X, Y, 1, ORG);
}
void cwArrow(float cx, float cy, float r, float a0, float a1, uint16_t col) {
  for (float a = a0; a <= a1; a += 0.04f) cv.fillCircle(lroundf(cx + cosf(a) * r), lroundf(cy + sinf(a) * r), 1, col);
  float ex_ = cx + cosf(a1) * r, ey_ = cy + sinf(a1) * r, tx = -sinf(a1), ty = cosf(a1), nx = cosf(a1), ny = sinf(a1);
  cv.fillTriangle(lroundf(ex_ + tx * 8), lroundf(ey_ + ty * 8), lroundf(ex_ + nx * 6), lroundf(ey_ + ny * 6), lroundf(ex_ - nx * 6), lroundf(ey_ - ny * 6), col);
}
V3 avgAccel() {
  V3 s = {0, 0, 0};
  for (int i = 0; i < 25; i++) { M5.Imu.update(); auto d = M5.Imu.getImuData(); s.x += d.accel.x; s.y += d.accel.y; s.z += d.accel.z; delay(10); }
  return {s.x / 25, s.y / 25, s.z / 25};
}
void calibrate() {
  const char* steps[2][4] = {
    {"Keep the screen landscape,", "hold it UPRIGHT facing you", "(keyboard down, not flat)", "Press ENTER when steady"},
    {"Turn it 90 deg CLOCKWISE", "so the RIGHT side faces down", "(like a steering wheel)", "Press ENTER when steady"}};
  V3 a[2];
  for (int s = 0; s < 2; s++) {
    uint32_t start = millis();
    for (;;) {
      pollKeys();
      M5.Imu.update(); auto d = M5.Imu.getImuData();
      cv.fillSprite(TFT_BLACK);
      cv.setFont(&fonts::FreeSansBold9pt7b);
      char t[32]; snprintf(t, sizeof t, "Calibration %d/2", s + 1);
      text(t, 6, 6, ORG);
      cv.setFont(&fonts::Font0);
      for (int i = 0; i < 4; i++) text(steps[s][i], 6, 34 + i * 16, i == 3 ? TFT_YELLOW : TFT_WHITE);
      const float cx = 190, cy = 66;
      if (s == 0) {
        drawDevice(cx, cy - 8, 0);
        cv.fillRect(cx - 2, cy + 14, 5, 18, TFT_GREEN);
        cv.fillTriangle(cx - 8, cy + 30, cx + 8, cy + 30, cx, cy + 40, TFT_GREEN);
        cv.setFont(&fonts::Font0); text("ground", cx + 10, cy + 28, TFT_GREEN);
      } else {
        float k = ((millis() - start) % 2200) / 1400.f; if (k > 1) k = 1;
        float e = k * k * (3 - 2 * k);
        cwArrow(cx, cy, 40, -2.6f, -0.35f, ORG);
        drawDevice(cx, cy, e * 1.5708f);
        cv.setFont(&fonts::Font0); text("90 deg clockwise", cx, cy + 52, ORG, top_center);
      }
      char v[48]; snprintf(v, sizeof v, "x%+.2f y%+.2f z%+.2f", d.accel.x, d.accel.y, d.accel.z);
      cv.setFont(&fonts::Font0); text(v, 6, 124, 0x8410);
      cv.pushSprite(0, 0);
      if (hasKey('\n')) { a[s] = avgAccel(); beep(1800, 40); break; }
      delay(20);
    }
  }
  ey = nrm3({-a[0].x, -a[0].y, -a[0].z});
  V3 r = nrm3({-a[1].x, -a[1].y, -a[1].z});
  float k = dot(r, ey);
  if (fabsf(k) > 0.7f) {
    cv.fillSprite(TFT_BLACK); cv.setFont(&fonts::Font2);
    text("Too similar - try again", 120, 60, TFT_RED, middle_center);
    cv.pushSprite(0, 0); delay(1500);
    calibrate(); return;
  }
  ex = nrm3({r.x - k * ey.x, r.y - k * ey.y, r.z - k * ey.z});
  prefs.begin("marble", false); prefs.putBytes("ex", &ex, sizeof(V3)); prefs.putBytes("ey", &ey, sizeof(V3)); prefs.end();
  cv.fillSprite(TFT_BLACK); cv.setFont(&fonts::FreeSansBold9pt7b);
  text("Calibrated!", 120, 60, TFT_GREEN, middle_center);
  cv.pushSprite(0, 0); beep(2400, 80); delay(800);
}

/* ---------- 相机 / 3D ---------- */
const float PITCH = 24 * PI / 180, CP = cosf(PITCH), SP = sinf(PITCH), D = 17;
const float WALLH = 0.5f, TH = 0.16f, R = 0.36f, HOLE = 0.41f;
float F = 1, CX = 120, CY = 67;
float M[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}, T[3] = {0, 0, 0};
V3 L, CAM, VV, HV;
float SLX, SLY;
struct Vtx { float x, y, iw, bx, by, bz; };

static inline V3 xf(float x, float y, float z) {
  return {M[0] * x + M[1] * y + M[2] * z + T[0], M[3] * x + M[4] * y + M[5] * z + T[1], M[6] * x + M[7] * y + M[8] * z + T[2]};
}
static inline V3 xfn(V3 n) { return {M[0] * n.x + M[1] * n.y + M[2] * n.z, M[3] * n.x + M[4] * n.y + M[5] * n.z, M[6] * n.x + M[7] * n.y + M[8] * n.z}; }
static inline Vtx proj(V3 w) {
  float v = w.y * CP - w.z * SP, t = w.y * SP + w.z * CP, d = D - t;
  return {CX + F * w.x / d, CY + F * v / d, 1 / d, 0, 0, 0};
}
static inline Vtx vert(float x, float y, float z) { Vtx v = proj(xf(x, y, z)); v.bx = x; v.by = y; v.bz = z; return v; }
void setTilt(float ax, float ay) {
  float a = ax * 0.105f, b = ay * 0.105f, ca = cosf(a), sa = sinf(a), cb = cosf(b), sb = sinf(b);
  float m[9] = {ca, -sa * sb, sa * cb, 0, cb, sb, -sa, -ca * sb, ca * cb};
  memcpy(M, m, sizeof m); T[0] = ax * 0.2f; T[1] = ay * 0.2f; T[2] = 0;
}
float lit(V3 n) { V3 w = xfn(n); float d = w.x * L.x + w.y * L.y + w.z * L.z; return d > 0 ? d : 0; }

/* ---------- 迷宫与状态 ---------- */
int cols = 13, rows = 7, steps_ = 0, level = 1, mat = 0, mazeN = 0;
bool big = false;
bool Rw[9][17], Bw[9][17];
float runs[256][4]; int nruns = 0;
float goalX, goalY;
struct Ball { float x, y, z, vx, vy; float rot[9]; } ball;
uint32_t t0 = 0, won = 0, bumpT = 0;
float bestT[2] = {0, 0};
float ENV[3] = {150, 222, 236};
float bgTop[3], bgBot[3], bgTopO[3], bgBotO[3];
uint32_t fadeT = 0; bool fading = false;

static inline bool wallN(int r, int c) { return r == 0 || Bw[r - 1][c]; }
static inline bool wallS(int r, int c) { return r == rows - 1 || Bw[r][c]; }
static inline bool wallW(int r, int c) { return c == 0 || Rw[r][c - 1]; }
static inline bool wallE(int r, int c) { return c == cols - 1 || Rw[r][c]; }

void hsl(float h, float s, float l, float* out) {
  h = fmodf(fmodf(h, 360) + 360, 360) / 360.f;
  for (int i = 0; i < 3; i++) {
    int n = i == 0 ? 0 : i == 1 ? 8 : 4;
    float k = fmodf(n + h * 12, 12);
    float m = fminf(k - 3, 9 - k); m = fminf(m, 1); m = fmaxf(m, -1);
    out[i] = (l - s * fminf(l, 1 - l) * m) * 255;
  }
}
float levelHue(int n) { float h = fmodf(190 + (n - 1) * 137.508f, 360); if (h > 8 && h < 68) h += 60; return h; }
void levelColors(int n, float* top, float* bot) { float h = levelHue(n); hsl(h, .62f, .53f, top); hsl(h + 7, .74f, .33f, bot); }
void setLevelBG(bool fade) {
  if (fade) { memcpy(bgTopO, bgTop, sizeof bgTop); memcpy(bgBotO, bgBot, sizeof bgBot); fadeT = millis(); fading = true; }
  levelColors(level, bgTop, bgBot);
  hsl(levelHue(level), .55f, .75f, ENV);
  if (!fade) fading = false;
}
void renderBoard();
void aaCache();
uint32_t hintT = 0;
void fitCam() {
  float m[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}; memcpy(M, m, sizeof m); T[0] = T[1] = T[2] = 0; F = 1; CX = 0; CY = 0;
  float mnx = 1e9, mxx = -1e9, mny = 1e9, mxy = -1e9, hx = cols / 2.f + .3f, hy = rows / 2.f + .3f;
  for (float x : {-hx, hx}) for (float y : {-hy, hy}) for (float z : {-.6f, WALLH}) {
    Vtx p = proj(xf(x, y, z));
    mnx = fminf(mnx, p.x); mxx = fmaxf(mxx, p.x); mny = fminf(mny, p.y); mxy = fmaxf(mxy, p.y);
  }
  F = fminf((W - 14) / (mxx - mnx), (H - 12) / (mxy - mny));
  CX = W / 2.f - F * (mnx + mxx) / 2; CY = H / 2.f - F * (mny + mxy) / 2;
}
void gen(bool advance) {
  if (advance) {
    level++;
    prefs.begin("marble", false); prefs.putInt("level", level); prefs.end();
    setLevelBG(true);
  }
  cols = big ? 14 : 11; rows = big ? 8 : 6;
  static bool seen[9][17]; static int16_t dist[9][17]; static uint8_t st[160][2], qu[160][2];
  for (int r = 0; r < rows; r++) for (int c = 0; c < cols; c++) { Rw[r][c] = Bw[r][c] = true; seen[r][c] = false; dist[r][c] = -1; }
  int sp = 0; st[sp][0] = 0; st[sp][1] = 0; sp++; seen[0][0] = true;
  while (sp) {
    int r = st[sp - 1][0], c = st[sp - 1][1];
    int opt[4][2], no = 0;
    const int Dd[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
    for (auto& d : Dd) { int a = r + d[0], b = c + d[1]; if (a >= 0 && b >= 0 && a < rows && b < cols && !seen[a][b]) { opt[no][0] = a; opt[no][1] = b; no++; } }
    if (!no) { sp--; continue; }
    int k = esp_random() % no, a = opt[k][0], b = opt[k][1];
    if (a > r) Bw[r][c] = false; else if (a < r) Bw[a][b] = false; else if (b > c) Rw[r][c] = false; else Rw[a][b] = false;
    seen[a][b] = true; st[sp][0] = a; st[sp][1] = b; sp++;
  }
  int qh = 0, qt = 0, fr = 0, fc = 0; dist[0][0] = 0; qu[qt][0] = 0; qu[qt][1] = 0; qt++;
  while (qh < qt) {
    int r = qu[qh][0], c = qu[qh][1]; qh++;
    if (dist[r][c] > dist[fr][fc]) { fr = r; fc = c; }
    int nb[4][2], n = 0;
    if (c < cols - 1 && !Rw[r][c]) { nb[n][0] = r; nb[n][1] = c + 1; n++; }
    if (c > 0 && !Rw[r][c - 1]) { nb[n][0] = r; nb[n][1] = c - 1; n++; }
    if (r < rows - 1 && !Bw[r][c]) { nb[n][0] = r + 1; nb[n][1] = c; n++; }
    if (r > 0 && !Bw[r - 1][c]) { nb[n][0] = r - 1; nb[n][1] = c; n++; }
    for (int i = 0; i < n; i++) { int a = nb[i][0], b = nb[i][1]; if (dist[a][b] < 0) { dist[a][b] = dist[r][c] + 1; qu[qt][0] = a; qu[qt][1] = b; qt++; } }
  }
  steps_ = dist[fr][fc]; goalX = fc + .5f; goalY = fr + .5f;
  nruns = 0;
  for (int r = 0; r <= rows; r++) { int s = -1; for (int c = 0; c <= cols; c++) {
    bool on = c < cols && (r == 0 || r == rows || Bw[r - 1][c]);
    if (on && s < 0) s = c;
    if (!on && s >= 0) { runs[nruns][0] = s - TH / 2; runs[nruns][1] = r - TH / 2; runs[nruns][2] = c + TH / 2; runs[nruns][3] = r + TH / 2; nruns++; s = -1; } } }
  for (int c = 0; c <= cols; c++) { int s = -1; for (int r = 0; r <= rows; r++) {
    bool on = r < rows && (c == 0 || c == cols || Rw[r][c - 1]);
    if (on && s < 0) s = r;
    if (!on && s >= 0) { runs[nruns][0] = c - TH / 2; runs[nruns][1] = s - TH / 2; runs[nruns][2] = c + TH / 2; runs[nruns][3] = r + TH / 2; nruns++; s = -1; } } }
  ball.x = .5f; ball.y = .5f; ball.z = R; ball.vx = ball.vy = 0;
  float id[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}; memcpy(ball.rot, id, sizeof id);
  t0 = millis(); won = 0; mazeN++;
  fitCam();
  renderBoard();
}

/* ---------- 光栅化（只在换迷宫时把整块盘子渲染进缓存） ---------- */
// zb 编码：0=背景 1=盘子投影 2=洞 偶数≥4=墙/侧面 奇数≥5=地板
enum { SH_SHADOW, SH_WALL, SH_FLOOR };
int shMode; float wallBase[3], wallL;
float floorLit = 1;
uint16_t* cache;
int16_t shL[H], shR[H];

uint16_t floorShade(float bx, float by, bool& far) {
  float gx = bx + cols * .5f, gy = by + rows * .5f, k = floorLit;
  float r0 = 238, g0 = 216, b0 = 172;
  if (gx > 0 && gy > 0 && gx < cols && gy < rows) {
    int c = (int)gx, r = (int)gy; float fx = gx - c, fy = gy - r, ao = 1;
    if (wallN(r, c)) ao = fminf(ao, sstep(0, .26f, fy - TH / 2));
    if (wallS(r, c)) ao = fminf(ao, sstep(0, .26f, 1 - fy - TH / 2));
    if (wallW(r, c)) ao = fminf(ao, sstep(0, .26f, fx - TH / 2));
    if (wallE(r, c)) ao = fminf(ao, sstep(0, .26f, 1 - fx - TH / 2));
    k *= .74f + .26f * ao;
    float sh = 0;
    if (wallN(r, c)) sh = fmaxf(sh, 1 - sstep(SLY * .7f, SLY * 1.1f, fy - TH / 2));
    if (wallW(r, c)) sh = fmaxf(sh, 1 - sstep(SLX * .7f, SLX * 1.1f, fx - TH / 2));
    k *= 1 - .2f * sh;
    float dx = gx - goalX, dy = gy - goalY, hd = sqrtf(dx * dx + dy * dy);
    if (hd < HOLE) { float t = hd / HOLE; far = true; return C(26 + 40 * t * t, 20 + 30 * t * t, 14 + 18 * t * t); }
    if (hd < HOLE + .07f) k *= .62f + .38f * (hd - HOLE) / .07f;
    else if (hd < HOLE + .22f) {
      float a = (1 - (hd - HOLE - .07f) / .15f) * .3f;
      r0 += (ENV[0] * .45f - r0) * a; g0 += (ENV[1] * .8f - g0) * a; b0 += (ENV[2] * .9f - b0) * a;
    }
  } else { r0 = 228; g0 = 204; b0 = 158; }
  return C(r0 * k, g0 * k, b0 * k);
}

void raster(Vtx a, Vtx b, Vtx c) {
  float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
  if (fabsf(area) < 1e-6f) return;
  if (area < 0) { Vtx t = b; b = c; c = t; area = -area; }
  int x0 = max(0, (int)floorf(fminf(a.x, fminf(b.x, c.x)))), x1 = min(W - 1, (int)ceilf(fmaxf(a.x, fmaxf(b.x, c.x))));
  int y0 = max(0, (int)floorf(fminf(a.y, fminf(b.y, c.y)))), y1 = min(H - 1, (int)ceilf(fmaxf(a.y, fmaxf(b.y, c.y))));
  float inv = 1 / area, aw = a.iw, bw = b.iw, cw = c.iw;
  float abx = a.bx * aw, bbx = b.bx * bw, cbx = c.bx * cw, aby = a.by * aw, bby = b.by * bw, cby = c.by * cw, abz = a.bz * aw, bbz = b.bz * bw, cbz = c.bz * cw;
  for (int y = y0; y <= y1; y++) {
    float py = y + .5f;
    for (int x = x0; x <= x1; x++) {
      float px = x + .5f;
      float w0 = (c.x - b.x) * (py - b.y) - (c.y - b.y) * (px - b.x); if (w0 < 0) continue;
      float w1 = (a.x - c.x) * (py - c.y) - (a.y - c.y) * (px - c.x); if (w1 < 0) continue;
      float w2 = (b.x - a.x) * (py - a.y) - (b.y - a.y) * (px - a.x); if (w2 < 0) continue;
      int p = y * W + x;
      if (shMode == SH_SHADOW) { if (zb[p] == 0) zb[p] = 1; continue; }
      float l0 = w0 * inv, l1 = w1 * inv, l2 = w2 * inv, iw = l0 * aw + l1 * bw + l2 * cw;
      uint16_t z = zq(iw);
      if (z <= zb[p]) continue;
      float ii = 1 / iw;
      if (shMode == SH_WALL) {
        float bz = (l0 * abz + l1 * bbz + l2 * cbz) * ii;
        float k = wallL * (.72f + .28f * fminf(1, bz / WALLH));
        cache[p] = C(wallBase[0] * k, wallBase[1] * k, wallBase[2] * k); zb[p] = max<uint16_t>(z, 4) & 0xFFFE;
      } else {
        float bx = (l0 * abx + l1 * bbx + l2 * cbx) * ii, by = (l0 * aby + l1 * bby + l2 * cby) * ii;
        bool far = false;
        cache[p] = floorShade(bx, by, far); zb[p] = far ? 2 : (max<uint16_t>(z, 5) | 1);
      }
    }
  }
}
void quad(const float q[4][3], V3 n, bool cull) {
  if (cull) {
    V3 nw = xfn(n), c = xf((q[0][0] + q[2][0]) / 2, (q[0][1] + q[2][1]) / 2, (q[0][2] + q[2][2]) / 2);
    if (nw.x * (CAM.x - c.x) + nw.y * (CAM.y - c.y) + nw.z * (CAM.z - c.z) <= 0) return;
  }
  Vtx v[4]; for (int i = 0; i < 4; i++) v[i] = vert(q[i][0], q[i][1], q[i][2]);
  raster(v[0], v[1], v[2]); raster(v[0], v[2], v[3]);
}
void wallQuad(const float q[4][3], V3 n, const float* base) {
  shMode = SH_WALL; wallBase[0] = base[0]; wallBase[1] = base[1]; wallBase[2] = base[2]; wallL = .56f + .5f * lit(n);
  quad(q, n, true);
}
// 一次性边缘平滑：颜色突变的像素和上下左右的邻居混合（fb 此时空闲，借来当临时副本）
void aaCache() {
  memcpy(fb, cache, W * H * 2);
  for (int y = 1; y < H - 1; y++) for (int x = 1; x < W - 1; x++) {
    int p = y * W + x; if (!zb[p]) continue;
    int r, g, b; unC(fb[p], r, g, b);
    int lum = r * 2 + g * 5 + b, sr = r * 4, sg = g * 4, sb = b * 4, n = 4, mx = 0;
    const int nb[4] = {p - 1, p + 1, p - W, p + W};
    for (int k = 0; k < 4; k++) {
      int q = nb[k]; if (!zb[q]) continue;
      int r2, g2, b2; unC(fb[q], r2, g2, b2);
      int d = abs(r2 * 2 + g2 * 5 + b2 - lum); if (d > mx) mx = d;
      sr += r2; sg += g2; sb += b2; n++;
    }
    if (mx > 160) cache[p] = C(sr / (float)n, sg / (float)n, sb / (float)n);
  }
}
void renderBoard() {
  setTilt(0, 0);
  memset(zb, 0, W * H * 2);
  float hx = cols / 2.f + .3f, hy = rows / 2.f + .3f;
  Vtx sc[4]; float cs_[4][2] = {{-hx, -hy}, {hx, -hy}, {hx, hy}, {-hx, hy}};
  for (int i = 0; i < 4; i++) {
    V3 w = xf(cs_[i][0], cs_[i][1], -.6f); float k = (w.z + 2.6f) / L.z;
    sc[i] = proj({w.x - L.x * k, w.y - L.y * k, -2.6f});
  }
  // 影子单独成一层：只记下每一行的左右边界，合成时再按视差平移
  for (int y = 0; y < H; y++) { shL[y] = 32767; shR[y] = -32768; }
  for (int i = 0; i < 4; i++) {
    Vtx a = sc[i], b = sc[(i + 1) % 4];
    if (a.y > b.y) { Vtx t = a; a = b; b = t; }
    int y0 = max(0, (int)ceilf(a.y - .5f)), y1 = min(H - 1, (int)floorf(b.y - .5f));
    for (int y = y0; y <= y1; y++) {
      float t = (y + .5f - a.y) / (b.y - a.y), x = a.x + (b.x - a.x) * t;
      int xi = lroundf(x); if (xi < shL[y]) shL[y] = xi; if (xi > shR[y]) shR[y] = xi;
    }
  }
  const float side[3] = {214, 184, 136};
  { float q[4][3] = {{-hx, hy, 0}, {hx, hy, 0}, {hx, hy, -.6f}, {-hx, hy, -.6f}}; wallQuad(q, {0, 1, 0}, side); }
  { float q[4][3] = {{-hx, -hy, 0}, {-hx, -hy, -.6f}, {hx, -hy, -.6f}, {hx, -hy, 0}}; wallQuad(q, {0, -1, 0}, side); }
  { float q[4][3] = {{hx, -hy, 0}, {hx, -hy, -.6f}, {hx, hy, -.6f}, {hx, hy, 0}}; wallQuad(q, {1, 0, 0}, side); }
  { float q[4][3] = {{-hx, -hy, 0}, {-hx, hy, 0}, {-hx, hy, -.6f}, {-hx, -hy, -.6f}}; wallQuad(q, {-1, 0, 0}, side); }
  floorLit = .62f + .42f * lit({0, 0, 1});
  shMode = SH_FLOOR;
  { float q[4][3] = {{-hx, -hy, 0}, {hx, -hy, 0}, {hx, hy, 0}, {-hx, hy, 0}}; quad(q, {0, 0, 1}, false); }
  const float wb[3] = {246, 226, 184}, wt[3] = {255, 244, 214};
  for (int i = 0; i < nruns; i++) {
    float a = runs[i][0] - cols / 2.f, b = runs[i][1] - rows / 2.f, c = runs[i][2] - cols / 2.f, d = runs[i][3] - rows / 2.f, h = WALLH;
    { float q[4][3] = {{a, b, h}, {c, b, h}, {c, d, h}, {a, d, h}}; wallQuad(q, {0, 0, 1}, wt); }
    { float q[4][3] = {{a, d, h}, {c, d, h}, {c, d, 0}, {a, d, 0}}; wallQuad(q, {0, 1, 0}, wb); }
    { float q[4][3] = {{a, b, h}, {a, b, 0}, {c, b, 0}, {c, b, h}}; wallQuad(q, {0, -1, 0}, wb); }
    { float q[4][3] = {{c, b, h}, {c, b, 0}, {c, d, 0}, {c, d, h}}; wallQuad(q, {1, 0, 0}, wb); }
    { float q[4][3] = {{a, b, h}, {a, d, h}, {a, d, 0}, {a, b, 0}}; wallQuad(q, {-1, 0, 0}, wb); }
  }
  aaCache();
}

/* ---------- 弹珠材质 ---------- */
const int NMAT = 7;
const char* matName[NMAT] = {"Red Glass", "Chrome", "Gold", "Cat's Eye", "Pearl", "Glow", "Wood"};
const char* matTag[NMAT] = {"glass", "metal", "metal", "clear", "pearl", "glow", "matte"};
static uint16_t behindBox[70 * 70]; int bbx0, bby0, bbw, bbh;

void envc(float rx, float ry, float rz, float* e) {
  if (rz > 0) {
    float t = fminf(1, rz * 1.4f);
    for (int i = 0; i < 3; i++) e[i] = ENV[i] + ((i == 0 ? 248 : i == 1 ? 250 : 252) - ENV[i]) * t * .55f;
    if (rx < -.25f && ry < -.2f && rz > .45f) for (int i = 0; i < 3; i++) e[i] += 70;
  } else { float t = fminf(1, -rz * 2.2f); e[0] = 232 - 70 * t; e[1] = 214 - 66 * t; e[2] = 176 - 58 * t; }
}
void shade(int m, float nx, float ny, float nz, float nt, float lx, float ly, float lz, int px, int py, float dx, float dy, float rs, float* o) {
  float nl = nx * L.x + ny * L.y + nz * L.z, dif = nl > 0 ? nl : 0, nh = nx * HV.x + ny * HV.y + nz * HV.z;
  float ndv = nx * VV.x + ny * VV.y + nz * VV.z, rx = 2 * ndv * nx - VV.x, ry = 2 * ndv * ny - VV.y, rz = 2 * ndv * nz - VV.z;
  float fr = powf(1 - fmaxf(0, ndv), 2.5f), e[3]; envc(rx, ry, rz, e);
  switch (m) {
    case 0: {
      bool band = fabsf(lz + .28f * sinf(atan2f(ly, lx) * 2)) < .2f;
      float glow = fmaxf(0, -nl), k = .22f + .78f * dif + .35f * glow, s = 255 * pw(nh, 48);
      float b[3] = {band ? 246.f : 206.f, band ? 236.f : 34.f, band ? 214.f : 48.f};
      for (int i = 0; i < 3; i++) o[i] = b[i] * k + e[i] * fr * .55f + s;
      return;
    }
    case 1: { float s = 300 * pw(nh, 140); o[0] = e[0] * .9f + s; o[1] = e[1] * .9f + s; o[2] = e[2] * .92f + s; return; }
    case 2: { float s = pw(nh, 60); o[0] = e[0] * .98f + 30 * dif + 255 * s; o[1] = e[1] * .74f + 22 * dif + 215 * s; o[2] = e[2] * .32f + 8 * dif + 140 * s; return; }
    case 3: {
      float s = 255 * pw(nh, 90);
      if (fabsf(ly + .16f * sinf(atan2f(lz, lx) * 3)) < .085f && nt > .25f) {
        float c = 1 - fminf(1, sqrtf(lx * lx + lz * lz) * 1.1f), k = .5f + .5f * dif;
        o[0] = 255 * k + s; o[1] = (120 + 110 * c) * k + s; o[2] = (30 + 40 * c) * k + s; return;
      }
      int sx = lroundf(px - dx * rs * .5f) - bbx0, sy = lroundf(py - dy * rs * .5f) - bby0;
      sx = sx < 0 ? 0 : sx >= bbw ? bbw - 1 : sx; sy = sy < 0 ? 0 : sy >= bbh ? bbh - 1 : sy;
      int br, bg, bb; unC(behindBox[sy * bbw + sx], br, bg, bb);
      o[0] = br * .5f + 18 + e[0] * fr * .8f + s; o[1] = bg * .72f + 30 + e[1] * fr * .8f + s; o[2] = bb * .95f + 52 + e[2] * fr * .8f + s; return;
    }
    case 4: {
      float k = .38f + .62f * dif, h = ndv * 7 + lz * 2.5f, a = 22 + 60 * fr, s = 170 * pw(nh, 22);
      o[0] = 238 * k + a * sinf(h) + e[0] * fr * .3f + s; o[1] = 232 * k + a * sinf(h + 2.1f) + e[1] * fr * .3f + s; o[2] = 226 * k + a * sinf(h + 4.2f) + e[2] * fr * .3f + s; return;
    }
    case 5: {
      float core = nt * nt * nt, ring = .85f + .15f * sinf(lz * 14), s = 120 * pw(nh, 40);
      o[0] = (70 + 150 * core) * ring + s; o[1] = (220 + 35 * core) * ring + s; o[2] = (140 + 90 * core) * ring + s; return;
    }
    default: {
      float ring = .84f + .16f * sinf(sqrtf(lx * lx + ly * ly) * 20 + lz * 3), k = (.3f + .7f * dif) * ring, s = 40 * pw(nh, 10);
      o[0] = 178 * k + s; o[1] = 120 * k + s; o[2] = 68 * k + s; return;
    }
  }
}
/* ---------- 透视梯形变形：用缓存图模拟盘子倾斜 ---------- */
const float WK = 0.10f;  // 最大倾斜时边缘缩放 ±10%
const float WCX = W / 2.f, WCY = H / 2.f;
float wtx = 0, wty = 0; int offX = 0, offY = 0, shX = 0, shY = 0;
float invRow[H], invCol[W];
static inline float sRow(float y) { return 1 - wty * WK * (y - WCY) / (H / 2.f); }  // 前后倾：每行横向缩放
static inline float sCol(float x) { return 1 - wtx * WK * (x - WCX) / (W / 2.f); }  // 左右倾：每列纵向缩放
void setWarp(float tx, float ty) {
  // 棋盘本身保持矩形不动；只有地上的影子层随倾斜反向移动，做视差
  wtx = 0; wty = 0; offX = 0; offY = 0;
  shX = lroundf(-tx * 12); shY = lroundf(-ty * 9);
  for (int y = 0; y < H; y++) invRow[y] = 1 / sRow(y + .5f);
  for (int x = 0; x < W; x++) invCol[x] = 1 / sCol(x + .5f);
}
// 屏幕像素 -> 缓存里的源坐标
static inline void srcF(int x, int y, float& fx, float& fy) {
  fx = WCX + (x + .5f - offX - WCX) * invRow[y];
  fy = WCY + (y + .5f - offY - WCY) * invCol[x];
}
// 缓存坐标 -> 屏幕坐标（迭代两次求近似逆）
void dstOf(float px, float py, float& dx, float& dy) {
  dx = px + offX; dy = py + offY;
  for (int i = 0; i < 2; i++) { float nx = WCX + (px - WCX) * sRow(dy) + offX, ny = WCY + (py - WCY) * sCol(dx) + offY; dx = nx; dy = ny; }
}

// d<0：不做深度测试（菜单预览）。ox,oy：盘子当前平移量，用来去缓存里查深度
void drawSphere(float cx, float cy, float rs, float d, const float* Rb, int m) {
  int y0 = max(0, (int)floorf(cy - rs - 1)), y1 = min(H - 1, (int)ceilf(cy + rs + 1)), x0 = max(0, (int)floorf(cx - rs - 1)), x1 = min(W - 1, (int)ceilf(cx + rs + 1));
  bbx0 = x0; bby0 = y0; bbw = x1 - x0 + 1; bbh = y1 - y0 + 1;
  if (bbw > 70) bbw = 70; if (bbh > 70) bbh = 70;
  if (m == 3) for (int y = 0; y < bbh; y++) memcpy(behindBox + y * bbw, fb + (y0 + y) * W + x0, bbw * 2);
  for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
    float dx = (x + .5f - cx) / rs, dy = (y + .5f - cy) / rs, q = dx * dx + dy * dy;
    if (q > 1.08f) continue;
    float nt = sqrtf(1 - fminf(q, .999f));
    int p = y * W + x;
    if (d > 0) {
      float fx, fy; srcF(x, y, fx, fy); int sx = (int)fx, sy = (int)fy;
      if (fx >= 0 && fy >= 0 && sx < W && sy < H && zq(1 / (d - nt * R)) <= zb[sy * W + sx]) continue;
    }
    float nx = dx, ny = dy * CP + nt * SP, nz = -dy * SP + nt * CP;
    float lx = Rb[0] * nx + Rb[3] * ny + Rb[6] * nz, ly = Rb[1] * nx + Rb[4] * ny + Rb[7] * nz, lz = Rb[2] * nx + Rb[5] * ny + Rb[8] * nz;
    float o[3]; shade(m, nx, ny, nz, nt, lx, ly, lz, x, y, dx, dy, rs, o);
    float a = fminf(1, (1 - sqrtf(q)) * rs + .5f);
    if (a < 1) { int r, g, b; unC(fb[p], r, g, b); o[0] = o[0] * a + r * (1 - a); o[1] = o[1] * a + g * (1 - a); o[2] = o[2] * a + b * (1 - a); }
    fb[p] = C(o[0], o[1], o[2]);
  }
}

/* ---------- 每帧合成：背景行色 + 平移后的盘子缓存 + 动态的影子/光/弹珠 ---------- */
uint16_t bgRow[H], bgShRow[H];
void bgRows(uint32_t now) {
  float t = 1;
  if (fading) { t = (now - fadeT) / 600.f; if (t >= 1) { t = 1; fading = false; } }
  for (int y = 0; y < H; y++) {
    float k = 1 - y / (float)H, dy = (y - H * .45f) / H, v = .8f + .2f * (1 - fminf(1, dy * dy * 4));
    float c[3];
    for (int i = 0; i < 3; i++) {
      float tp = fading ? bgTopO[i] + (bgTop[i] - bgTopO[i]) * t : bgTop[i];
      float bt = fading ? bgBotO[i] + (bgBot[i] - bgBotO[i]) * t : bgBot[i];
      c[i] = (bt + (tp - bt) * k) * v;
    }
    bgRow[y] = C(c[0], c[1], c[2]); bgShRow[y] = C(c[0] * .62f, c[1] * .66f, c[2] * .72f);
  }
}
static inline uint32_t spread(uint16_t sw) { uint32_t c = (uint16_t)((sw >> 8) | (sw << 8)); return (c | (c << 16)) & 0x07E0F81F; }
static inline uint16_t pack(uint32_t v) { v &= 0x07E0F81F; uint16_t c = (uint16_t)(v | (v >> 16)); return (c >> 8) | (c << 8); }
// 合成：棋盘直接拷贝缓存（不变形），棋盘外是背景，背景上叠一层可平移的影子
void compose() {
  for (int y = 0; y < H; y++) {
    uint16_t* dst = fb + y * W; const uint16_t* zr = zb + y * W; const uint16_t* cr = cache + y * W;
    uint16_t bc = bgRow[y], sc = bgShRow[y], hc = pack((spread(bc) + spread(sc)) >> 1);
    int sy = y - shY; int sl = 32767, sr = -32768;
    if (sy >= 0 && sy < H) { sl = shL[sy] + shX; sr = shR[sy] + shX; }
    for (int x = 0; x < W; x++) {
      if (zr[x]) { dst[x] = cr[x]; continue; }
      dst[x] = (x > sl && x < sr) ? sc : (x == sl || x == sr) ? hc : bc;
    }
  }
}
// 地板上的椭圆效果：影子（变暗）或夜光（加绿）。在缓存坐标里算形状，再变形到屏幕
void floorSpot(float bxl, float byl, float rad, bool glow, float strength) {
  Vtx p0 = proj(xf(bxl, byl, 0)), p1 = proj(xf(bxl + rad, byl, 0)), p2 = proj(xf(bxl, byl + rad, 0));
  float rx = fabsf(p1.x - p0.x), ry = fabsf(p2.y - p0.y);
  if (rx < 1 || ry < 1) return;
  float lim = glow ? 1 : 1.4f, dcx, dcy; dstOf(p0.x, p0.y, dcx, dcy);
  int x0 = max(0, (int)(dcx - rx * lim * 1.15f) - 1), x1 = min(W - 1, (int)(dcx + rx * lim * 1.15f) + 1);
  int y0 = max(0, (int)(dcy - ry * lim * 1.15f) - 1), y1 = min(H - 1, (int)(dcy + ry * lim * 1.15f) + 1);
  for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
    float fx, fy; srcF(x, y, fx, fy);
    if (fx < 0 || fy < 0 || fx >= W || fy >= H) continue;
    uint16_t z = zb[(int)fy * W + (int)fx]; if (z < 5 || !(z & 1)) continue;  // 只作用在地板上
    float dx = (fx - p0.x) / rx, dy = (fy - p0.y) / ry, dn = sqrtf(dx * dx + dy * dy);
    int r, g, b; unC(fb[y * W + x], r, g, b);
    if (glow) {
      if (dn >= 1) continue; float gl = (1 - dn) * (1 - dn) * strength;
      fb[y * W + x] = C(r * (1 - gl * .35f) + 40 * gl, g + 70 * gl, b * (1 - gl * .2f) + 40 * gl);
    } else {
      if (dn >= 1.4f) continue; float k = .5f + .5f * sstep(.5f, 1.4f, dn);
      fb[y * W + x] = C(r * k, g * k, b * k);
    }
  }
}
void renderFrame(uint32_t now, float tvx, float tvy) {
  bgRows(now);
  setWarp(tvx, tvy);
  compose();
  float bxl = ball.x - cols / 2.f, byl = ball.y - rows / 2.f;
  if (mat == 5) floorSpot(bxl, byl, 1.9f, true, ball.z > 0 ? 1 : .4f);
  else if (ball.z > 0) floorSpot(bxl - L.x / L.z * ball.z, byl - L.y / L.z * ball.z, R * 1.05f, false, 1);
  Vtx c = proj(xf(bxl, byl, ball.z));
  float d = 1 / c.iw, dx, dy; dstOf(c.x, c.y, dx, dy);
  float sc = (sRow(dy) + sCol(dx)) * .5f;
  drawSphere(dx, dy, F * R / d * sc, d, ball.rot, mat);
}

/* ---------- 物理 ---------- */
void roll(float dx, float dy) {
  float m = sqrtf(dx * dx + dy * dy); if (m < 1e-6f) return;
  float ax = -dy / m, ay = dx / m, an = m / R, c = cosf(an), s = sinf(an), t = 1 - c;
  float Rm[9] = {t * ax * ax + c, t * ax * ay, s * ay, t * ax * ay, t * ay * ay + c, -s * ax, -s * ay, s * ax, c}, n[9];
  for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) n[i * 3 + j] = Rm[i * 3] * ball.rot[j] + Rm[i * 3 + 1] * ball.rot[3 + j] + Rm[i * 3 + 2] * ball.rot[6 + j];
  memcpy(ball.rot, n, sizeof n);
}
void physics(float gx, float gy, float stepScale) {
  Ball& b = ball;
  if (won) { b.x += (goalX - b.x) * .15f * stepScale; b.y += (goalY - b.y) * .15f * stepScale; b.z = fmaxf(-R * 1.2f, b.z - .025f * stepScale); return; }
  b.vx = (b.vx + gx * .0065f * stepScale) * powf(.99f, stepScale); b.vy = (b.vy + gy * .0065f * stepScale) * powf(.99f, stepScale);
  float s = sqrtf(b.vx * b.vx + b.vy * b.vy); if (s > .25f) { b.vx *= .25f / s; b.vy *= .25f / s; }
  float ox = b.x, oy = b.y, hit = 0;
  int sub = (int)ceilf(4 * stepScale); if (sub < 1) sub = 1;
  for (int k = 0; k < sub; k++) {
    b.x += b.vx * stepScale / sub; b.y += b.vy * stepScale / sub;
    for (int i = 0; i < nruns; i++) {
      float x0 = runs[i][0], y0 = runs[i][1], x1 = runs[i][2], y1 = runs[i][3];
      if (b.x < x0 - R || b.x > x1 + R || b.y < y0 - R || b.y > y1 + R) continue;
      float cx = b.x < x0 ? x0 : b.x > x1 ? x1 : b.x, cy = b.y < y0 ? y0 : b.y > y1 ? y1 : b.y;
      float dx = b.x - cx, dy = b.y - cy, d2 = dx * dx + dy * dy;
      if (d2 >= R * R) continue;
      float d = sqrtf(d2);
      if (d < 1e-4f) { dx = 0; dy = -1; d = 1e-4f; } else { dx /= d; dy /= d; }
      b.x += dx * (R - d); b.y += dy * (R - d);
      float vn = b.vx * dx + b.vy * dy;
      if (vn < 0) { if (-vn > hit) hit = -vn; b.vx -= 1.4f * vn * dx; b.vy -= 1.4f * vn * dy; }
    }
  }
  if (hit > .06f) { bumpT = millis(); beep(260 + hit * 2500, 12); }
  roll(b.x - ox, b.y - oy);
  float hd = sqrtf((b.x - goalX) * (b.x - goalX) + (b.y - goalY) * (b.y - goalY));
  if (hd < .3f && s < .09f) {
    won = millis(); float t = (won - t0) / 1000.f;
    if (!bestT[big] || t < bestT[big]) { bestT[big] = t; prefs.begin("marble", false); prefs.putFloat(big ? "bb" : "bs", t); prefs.end(); }
    beep(1320, 90); delay(5); beep(1760, 160);
  } else if (hd < .5f) { b.vx += (goalX - b.x) * .004f * stepScale; b.vy += (goalY - b.y) * .004f * stepScale; }
}

/* ---------- 设置菜单 ---------- */
bool menuOpen = false; int menuSel = 0; uint32_t pauseAt = 0;
void saveMat() { prefs.begin("marble", false); prefs.putInt("mat", mat); prefs.end(); }
void drawMenu(uint32_t now) {
  for (int p = 0; p < W * H; p++) { int r, g, b; unC(fb[p], r, g, b); fb[p] = C(r * .35f, g * .35f, b * .38f); }
  cv.fillRoundRect(6, 6, 228, 123, 4, N(22, 27, 33));
  cv.drawRoundRect(6, 6, 228, 123, 4, N(70, 82, 94));
  cv.fillRoundRect(10, 26 + menuSel * 13, 120, 13, 2, N(48, 96, 124));
  for (int y = 10; y < 96; y++) for (int x = 138; x < 222; x++) {
    float dd = sqrtf((x - 180) * (x - 180) + (y - 52) * (y - 52)) / 42; if (dd >= 1) continue;
    float k = .3f + .3f * (1 - dd); fb[y * W + x] = C(ENV[0] * k, ENV[1] * k, ENV[2] * k);
  }
  float a = now / 900.f, ca = cosf(a), sa = sinf(a), cb = cosf(.5f), sb = sinf(.5f);
  float Rp[9] = {ca, -sa * cb, sa * sb, sa, ca * cb, -ca * sb, 0, sb, cb};
  drawSphere(180, 52, 27, -1, Rp, menuSel);
  cv.setFont(&fonts::Font2); text("MARBLES", 12, 8, ORG);
  cv.setFont(&fonts::DejaVu12);
  for (int i = 0; i < NMAT; i++) {
    int y = 26 + i * 13;
    if (i == mat) cv.fillCircle(16, y + 6, 2, ORG);
    text(matName[i], 22, y + 1, i == menuSel ? 0xFFFF : N(196, 206, 214));
  }
  text(matName[menuSel], 180, 84, 0xFFFF, top_center);
  cv.setFont(&fonts::Font0);
  text(matTag[menuSel], 180, 98, N(127, 214, 232), top_center);
  text("; . move", 180, 108, N(170, 182, 192), top_center);
  text("ENTER pick  ` back  C calib  R reset", 120, 119, N(170, 182, 192), top_center);
}

/* ---------- 左下角设置入口：齿轮图标 + S 键帽 ---------- */
void drawSettingsHint() {
  const int cx = 10, cy = H - 10;
  uint16_t sh = N(0, 0, 0), fg = N(245, 245, 240), hole = N(40, 52, 60);
  for (int pass = 0; pass < 2; pass++) {
    int o = pass == 0 ? 1 : 0; uint16_t col = pass == 0 ? sh : fg;
    for (int i = 0; i < 8; i++) {
      float a = i * PI / 4;
      int tx = lroundf(cx + o + cosf(a) * 5.6f), ty = lroundf(cy + o + sinf(a) * 5.6f);
      cv.fillRect(tx - 1, ty - 1, 3, 3, col);
    }
    cv.fillCircle(cx + o, cy + o, 4, col);
  }
  cv.fillCircle(cx, cy, 2, hole);
  // 键帽
  cv.fillRoundRect(20, H - 17, 13, 13, 2, sh);
  cv.fillRoundRect(19, H - 18, 13, 13, 2, N(235, 238, 240));
  cv.drawFastHLine(21, H - 6, 9, N(170, 176, 182));
  cv.setFont(&fonts::Font0); cv.setTextDatum(middle_center); cv.setTextColor(N(30, 36, 42)); cv.drawString("S", 26, H - 12);
}

/* ---------- 主程序 ---------- */
float tvx = 0, tvy = 0;
void setup() {
  auto cfg = M5.config();
  M5Cardputer.begin(cfg, true);
  // 新版 M5GFX 给 Adv 屏幕加了旋转偏移：0 才是横屏；再检查一次宽高，保证一定是横的
  M5Cardputer.Display.setRotation(0);
  if (M5Cardputer.Display.width() < M5Cardputer.Display.height()) M5Cardputer.Display.setRotation(1);
  M5Cardputer.Speaker.setVolume(70);
  cv.setColorDepth(16);
  cv.createSprite(W, H);
  fb = (uint16_t*)cv.getBuffer();
  zb = (uint16_t*)malloc(W * H * 2);
  cache = (uint16_t*)malloc(W * H * 2);
  cv.setTextWrap(false);
  if (!fb || !zb || !cache) { M5Cardputer.Display.drawString("Out of memory", 10, 10); for (;;) delay(1000); }
  L = nrm3({-0.45f, -0.6f, 0.66f}); CAM = {0, D * SP, D * CP}; VV = {0, SP, CP};
  HV = nrm3({L.x + VV.x, L.y + VV.y, L.z + VV.z});
  SLX = WALLH * -L.x / L.z; SLY = WALLH * -L.y / L.z;
  if (!M5.Imu.isEnabled()) {
    cv.fillSprite(TFT_BLACK); cv.setFont(&fonts::Font2);
    text("No IMU found", 120, 55, TFT_RED, middle_center);
    cv.setFont(&fonts::Font0); text("This firmware needs a Cardputer ADV", 120, 78, 0xFFFF, middle_center);
    cv.pushSprite(0, 0); for (;;) delay(1000);
  }
  prefs.begin("marble", true);
  bool hasCal = prefs.isKey("ex");
  if (hasCal) { prefs.getBytes("ex", &ex, sizeof(V3)); prefs.getBytes("ey", &ey, sizeof(V3)); }
  level = prefs.getInt("level", 1); mat = prefs.getInt("mat", 0); if (mat < 0 || mat >= NMAT) mat = 0;
  bestT[0] = prefs.getFloat("bs", 0); bestT[1] = prefs.getFloat("bb", 0);
  prefs.end();
  if (!hasCal) calibrate();
  setLevelBG(false);
  gen(false);
}

uint32_t lastMs = 0, fpsT = 0; int fpsN = 0, fpsShow = 0;
void loop() {
  pollKeys();
  uint32_t now = millis();
  float dt = lastMs ? (now - lastMs) / 1000.f : 1 / 30.f; lastMs = now;
  if (dt > .1f) dt = .1f;
  float stepScale = dt * 60;  // 物理按 60 帧标定

  if (menuOpen) {
    if (hasKey(';')) menuSel = (menuSel + NMAT - 1) % NMAT;
    if (hasKey('.')) menuSel = (menuSel + 1) % NMAT;
    for (int i = 0; i < NMAT; i++) if (hasKey('1' + i)) menuSel = i;
    bool close = false;
    if (hasKey('\n')) { mat = menuSel; saveMat(); beep(1600, 30); close = true; }
    if (hasKey('`') || hasKey(8) || hasKey('s')) close = true;
    if (hasKey('c')) { calibrate(); }
    if (hasKey('r')) { level = 0; menuOpen = false; t0 += millis() - pauseAt; gen(true); return; }
    if (close) { menuOpen = false; uint32_t p = millis() - pauseAt; t0 += p; if (won) won += p; return; }
    renderFrame(now, tvx, tvy); drawMenu(now); cv.pushSprite(0, 0);
    return;
  }
  if (hasKey('s') || hasKey('`') || hasKey(8)) { menuOpen = true; menuSel = mat; pauseAt = now; return; }
  if (hasKey('n')) gen(false);
  if (hasKey('b')) { big = !big; gen(false); }

  readImu();
  float gx = gX, gy = gY;
  if (held(';') || held('.') || held(',') || held('/')) { gx = (held('/') - held(',')) * .75f; gy = (held('.') - held(';')) * .75f; }
  float m = sqrtf(gx * gx + gy * gy); if (m > 1) { gx /= m; gy /= m; }
  if (fabsf(gx) < .03f) gx = 0; if (fabsf(gy) < .03f) gy = 0;

  physics(gx, gy, stepScale);
  float lerp = 1 - powf(1 - .12f, stepScale);
  tvx += (gx - tvx) * lerp; tvy += (gy - tvy) * lerp;
  float bump = now - bumpT < 120 ? (1 - (now - bumpT) / 120.f) * .5f : 0;
  renderFrame(now, tvx, tvy + bump);

  float t = ((won ? won : now) - t0) / 1000.f;
  char s[40];
  cv.setFont(&fonts::Font2);
  snprintf(s, sizeof s, "LEVEL %03d", level); textSh(s, 4, 2, 0xFFFF);
  snprintf(s, sizeof s, "%.1fs", t); textSh(s, W - 4, 2, 0xFFFF, top_right);
  if (now - hintT < 4000) { cv.setFont(&fonts::Font0); textSh("N new maze   B big maze", W / 2 + 10, H - 10, 0xFFFF, top_center); }
  drawSettingsHint();
  if (won) {
    cv.fillRoundRect(60, 42, 120, 50, 6, N(11, 40, 52)); cv.drawRoundRect(60, 42, 120, 50, 6, N(255, 231, 194));
    cv.setFont(&fonts::FreeSansBold9pt7b); text("GOAL!", 120, 58, N(255, 231, 194), middle_center);
    snprintf(s, sizeof s, "%.1fs   best %.1fs", t, bestT[big]);
    cv.setFont(&fonts::Font0); text(s, 120, 80, 0xFFFF, middle_center);
    if (now - won > 2600) gen(true);
  }
  fpsN++; if (now - fpsT >= 1000) { fpsShow = fpsN; fpsN = 0; fpsT = now; }
  if (held('f')) { snprintf(s, sizeof s, "%d fps", fpsShow); cv.setFont(&fonts::Font0); textSh(s, W - 4, H - 10, 0xFFFF, top_right); }
  cv.pushSprite(0, 0);
}
