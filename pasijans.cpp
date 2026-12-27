// Pasijans (Klondike) - Win32 + GDI+, jedna izvrsna datoteka
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define NOMINMAX
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <windowsx.h>
#include <objidl.h>
#include <gdiplus.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <random>
#include <string>
#include <vector>
using namespace Gdiplus;
using std::max;
using std::min;

// ------------------------------------------------------------ pravila igre
// karta = boja*13 + (vrijednost 0..12); boje: 0 pik, 1 srce, 2 karo, 3 tref
enum { STOCK = 0, WASTE = 1, FND = 2, TAB = 6, NP = 13 };
static int suitOf(int c) { return c / 13; }
static int rankOf(int c) { return c % 13; }
static bool redOf(int c) { int s = suitOf(c); return s == 1 || s == 2; }

struct State {
    std::vector<int> p[NP];
    bool up[52] = {};
    int fan = 0;
    int moves = 0;
};
static State S, dealt;
static std::vector<State> undoStack;
static int drawCount = 1;

static void dealState(State &s, unsigned seed) {
    s = State();
    std::mt19937 rng(seed);
    std::vector<int> d(52);
    for (int i = 0; i < 52; i++) d[i] = i;
    std::shuffle(d.begin(), d.end(), rng);
    for (int i = 0; i < 7; i++)
        for (int j = 0; j <= i; j++) {
            s.p[TAB + i].push_back(d.back());
            s.up[d.back()] = (j == i);
            d.pop_back();
        }
    s.p[STOCK] = d;
}
static bool canPlace(const State &s, int c, int n, int dst) {
    const auto &d = s.p[dst];
    if (dst >= TAB) {
        if (d.empty()) return rankOf(c) == 12;
        int t = d.back();
        return s.up[t] && redOf(t) != redOf(c) && rankOf(t) == rankOf(c) + 1;
    }
    if (dst >= FND) {
        if (n != 1) return false;
        if (d.empty()) return rankOf(c) == 0;
        return suitOf(d.back()) == suitOf(c) && rankOf(d.back()) == rankOf(c) - 1;
    }
    return false;
}
static bool canPick(const State &s, int src, int idx) {
    const auto &p = s.p[src];
    if (src == STOCK || idx < 0 || idx >= (int)p.size()) return false;
    if (src < TAB) return idx == (int)p.size() - 1;
    return s.up[p[idx]];
}
static void doMove(State &s, int src, int idx, int dst) {
    auto &a = s.p[src];
    auto &b = s.p[dst];
    b.insert(b.end(), a.begin() + idx, a.end());
    a.erase(a.begin() + idx, a.end());
    if (src >= TAB && !a.empty()) s.up[a.back()] = true;
    if (src == WASTE) s.fan = max(1, s.fan - 1);
    s.moves++;
}
static bool doStock(State &s) {
    auto &st = s.p[STOCK];
    auto &w = s.p[WASTE];
    if (st.empty()) {
        if (w.empty()) return false;
        while (!w.empty()) { s.up[w.back()] = false; st.push_back(w.back()); w.pop_back(); }
        s.fan = 0;
    } else {
        int n = min(drawCount, (int)st.size());
        for (int i = 0; i < n; i++) { w.push_back(st.back()); s.up[st.back()] = true; st.pop_back(); }
        s.fan = n;
    }
    s.moves++;
    return true;
}
// Najvjerojatnije odrediste: temelj, zatim stupac s kartama, zatim prazan stupac (kralj)
static int bestDest(const State &s, int src, int idx) {
    if (!canPick(s, src, idx) || (src >= FND && src < TAB)) return -1;
    const auto &p = s.p[src];
    int c = p[idx], n = (int)p.size() - idx;
    for (int pass = 0; pass < 2; pass++)          // as: prvo prazno mjesto
        for (int d = FND; d < TAB; d++)
            if (canPlace(s, c, n, d)) return d;
    int best = -1, bestHidden = 99;
    for (int d = TAB; d < NP; d++) {
        if (d == src || s.p[d].empty() || !canPlace(s, c, n, d)) continue;
        int hidden = 0;
        for (int k : s.p[d]) hidden += !s.up[k];
        if (hidden < bestHidden) { best = d; bestHidden = hidden; }
    }
    if (best >= 0) return best;
    if (src >= TAB && idx == 0) return -1;        // kralj je vec na dnu stupca
    for (int d = TAB; d < NP; d++)
        if (s.p[d].empty() && canPlace(s, c, n, d)) return d;
    return -1;
}
static bool autoStep(State &s) {
    int bs = -1, bd = -1, br = 99;
    for (int src = WASTE; src < NP; src++) {
        if ((src >= FND && src < TAB) || s.p[src].empty()) continue;
        int c = s.p[src].back();
        for (int d = FND; d < TAB; d++)
            if (canPlace(s, c, 1, d)) { if (rankOf(c) < br) { br = rankOf(c); bs = src; bd = d; } break; }
    }
    if (bs < 0) return false;
    doMove(s, bs, (int)s.p[bs].size() - 1, bd);
    return true;
}
static bool isWon(const State &s) {
    for (int f = FND; f < TAB; f++) if (s.p[f].size() != 13) return false;
    return true;
}

// ------------------------------------------------------------ slike
struct Img {
    int w = 0, h = 0;
    std::vector<uint32_t> px;
    void make(int W, int H) { w = W; h = H; px.assign((size_t)W * H, 0); }
};
struct Canvas {                                  // GDI+ crtanje u Img
    Bitmap bmp;
    Graphics g;
    Canvas(Img &i) : bmp(i.w, i.h, i.w * 4, PixelFormat32bppPARGB, (BYTE *)i.px.data()), g(&bmp) {
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(PixelOffsetModeHalf);
        g.SetTextRenderingHint(TextRenderingHintAntiAlias);
    }
};
static void blit(uint32_t *dst, int W, int H, const Img &s, int x, int y) {
    int x0 = max(0, -x), x1 = min(s.w, W - x), y0 = max(0, -y), y1 = min(s.h, H - y);
    for (int j = y0; j < y1; j++) {
        const uint32_t *a = &s.px[(size_t)j * s.w];
        uint32_t *b = dst + (size_t)(y + j) * W + x;
        for (int i = x0; i < x1; i++) {
            uint32_t p = a[i], al = p >> 24;
            if (al == 255) b[i] = p;
            else if (al) {
                uint32_t q = b[i], ia = 255 - al;
                uint32_t rb = (q & 0xff00ff) * ia + 0x800080;
                rb = ((rb + ((rb >> 8) & 0xff00ff)) >> 8) & 0xff00ff;
                uint32_t ag = ((q >> 8) & 0xff00ff) * ia + 0x800080;
                ag = (ag + ((ag >> 8) & 0xff00ff)) & 0xff00ff00;
                b[i] = p + (rb | ag);
            }
        }
    }
}

static Color rgb(uint32_t v, int a = 255) { return Color(a, (v >> 16) & 255, (v >> 8) & 255, v & 255); }

struct Deck {
    const wchar_t *name;
    uint32_t face, edge, col[4];                 // pik, srce, karo, tref
    const wchar_t *font;
    int style;                                   // 0 klasicni raspored, 1 veliki simboli
    uint32_t robe2, skin, hair, panel;
};
static const Deck DECKS[4] = {
    {L"Klasični", 0xFFFEFA, 0xA8A498, {0x1B1B1F, 0xC4161C, 0xC4161C, 0x1B1B1F}, L"Times New Roman", 0, 0xE3B23C, 0xF4D3B0, 0x6B4423, 0xFBF3DF},
    {L"Moderni (velike oznake)", 0xFFFFFF, 0x9AA3AE, {0x20262E, 0xE02F44, 0xE02F44, 0x20262E}, L"Segoe UI", 1, 0, 0, 0, 0},
    {L"Četverobojni", 0xFFFFFF, 0x9AA3AE, {0x18181C, 0xD0202A, 0x1A5FC8, 0x17803A}, L"Arial", 0, 0xF0C75A, 0xF2CFAE, 0x4A3426, 0xF1F5F8},
    {L"Noćni", 0x262A35, 0x59617A, {0xE9ECF5, 0xFF7478, 0xFF7478, 0xE9ECF5}, L"Arial", 0, 0xD9B35B, 0xE8C6A4, 0x8A6A4C, 0x323848},
};
struct Bg { const wchar_t *name; uint32_t mid, edge; };
static const Bg BGS[4] = {
    {L"Tamnozelena", 0x17603A, 0x093019},
    {L"Tamnoplava", 0x1D4474, 0x0A1B33},
    {L"Bordo", 0x6A1F2E, 0x310B14},
    {L"Antracit", 0x3B4048, 0x17191D},
};
static int curDeck = 0, curBg = 0;

static void roundRect(GraphicsPath &p, float x, float y, float w, float h, float r) {
    float d = 2 * r;
    p.AddArc(x, y, d, d, 180, 90);
    p.AddArc(x + w - d, y, d, d, 270, 90);
    p.AddArc(x + w - d, y + h - d, d, d, 0, 90);
    p.AddArc(x, y + h - d, d, d, 90, 90);
    p.CloseFigure();
}
static void suitPath(GraphicsPath &p, int suit, float cx, float cy, float s) {
    auto B = [&](float a, float b, float c, float d, float e, float f, float g, float h) {
        p.AddBezier(cx + a * s, cy + b * s, cx + c * s, cy + d * s, cx + e * s, cy + f * s, cx + g * s, cy + h * s);
    };
    p.SetFillMode(FillModeWinding);
    auto stem = [&]() {
        p.StartFigure();
        B(0, .05f, .02f, .32f, .08f, .44f, .2f, .5f);
        p.AddLine(cx + .2f * s, cy + .5f * s, cx - .2f * s, cy + .5f * s);
        B(-.2f, .5f, -.08f, .44f, -.02f, .32f, 0, .05f);
        p.CloseFigure();
    };
    if (suit == 1) {
        B(0, .5f, -.12f, .28f, -.48f, .08f, -.48f, -.2f);
        B(-.48f, -.2f, -.48f, -.54f, -.08f, -.56f, 0, -.24f);
        B(0, -.24f, .08f, -.56f, .48f, -.54f, .48f, -.2f);
        B(.48f, -.2f, .48f, .08f, .12f, .28f, 0, .5f);
        p.CloseFigure();
    } else if (suit == 2) {
        B(0, -.52f, .1f, -.32f, .24f, -.13f, .4f, 0);
        B(.4f, 0, .24f, .13f, .1f, .32f, 0, .52f);
        B(0, .52f, -.1f, .32f, -.24f, .13f, -.4f, 0);
        B(-.4f, 0, -.24f, -.13f, -.1f, -.32f, 0, -.52f);
        p.CloseFigure();
    } else if (suit == 0) {
        B(0, -.52f, .12f, -.3f, .47f, -.12f, .47f, .13f);
        B(.47f, .13f, .47f, .42f, .1f, .42f, 0, .16f);
        B(0, .16f, -.1f, .42f, -.47f, .42f, -.47f, .13f);
        B(-.47f, .13f, -.47f, -.12f, -.12f, -.3f, 0, -.52f);
        p.CloseFigure();
        stem();
    } else {
        float r = .235f * s;
        p.AddEllipse(cx - r, cy - .5f * s, 2 * r, 2 * r);
        p.StartFigure();
        p.AddEllipse(cx - .47f * s, cy - .11f * s, 2 * r, 2 * r);
        p.StartFigure();
        p.AddEllipse(cx + .47f * s - 2 * r, cy - .11f * s, 2 * r, 2 * r);
        p.StartFigure();
        p.AddEllipse(cx - .13f * s, cy - .13f * s, .26f * s, .26f * s);
        stem();
    }
}
static void drawSuit(Graphics &g, int suit, float cx, float cy, float s, Color c) {
    GraphicsPath p;
    suitPath(p, suit, cx, cy, s);
    SolidBrush b(c);
    g.FillPath(&b, &p);
}
static const wchar_t *RANKS[13] = {L"A", L"2", L"3", L"4", L"5", L"6", L"7", L"8", L"9", L"10", L"J", L"Q", L"K"};
// Oznaka se skalira na zadanu visinu; vraca sirinu. align: 0 lijevo, 1 sredina
static float drawRank(Graphics &g, int r, const wchar_t *font, float x, float y, float h, float maxW, Color c, int align = 0) {
    std::unique_ptr<FontFamily> ff(new FontFamily(font));
    if (!ff->IsAvailable()) ff.reset(new FontFamily(L"Arial"));
    if (!ff->IsAvailable()) ff.reset(FontFamily::GenericSansSerif()->Clone());
    GraphicsPath p, ref;
    StringFormat sf(StringFormat::GenericTypographic());
    p.AddString(RANKS[r], -1, ff.get(), FontStyleBold, 100, PointF(0, 0), &sf);
    ref.AddString(L"K", -1, ff.get(), FontStyleBold, 100, PointF(0, 0), &sf);
    RectF b, k;
    p.GetBounds(&b);
    ref.GetBounds(&k);
    if (k.Height <= 0 || b.Width <= 0) return 0;
    float sy = h / k.Height, sx = min(sy, maxW / b.Width), w = b.Width * sx;
    Matrix m(sx, 0, 0, sy, x - b.X * sx - (align ? w / 2 : 0), y - k.Y * sy);
    p.Transform(&m);
    SolidBrush br(c);
    g.FillPath(&br, &p);
    return w;
}

// Gornja polovica lika (J, Q, K) u okviru 100 x 65.6
static void drawFigure(Graphics &g, const Deck &D, int rank, int suit) {
    Color mainC = rgb(D.col[suit]), gold = rgb(D.robe2), skin = rgb(D.skin), hair = rgb(D.hair);
    bool night = D.face < 0x808080;
    if (night) mainC = rgb(suit == 1 || suit == 2 ? 0xB8434F : 0x5A6C9C);
    Color ink = rgb(0x2A2020);
    SolidBrush bm(mainC), bg(gold), bs(skin), bh(hair), bi(ink), bw(rgb(0xFFFFFF));
    Pen pi(ink, 1.1f), pg(gold, 2.2f), pthin(ink, .8f);
    pi.SetLineJoin(LineJoinRound);
    auto poly = [&](Brush &b, std::initializer_list<PointF> v, bool line = true) {
        std::vector<PointF> q(v);
        g.FillPolygon(&b, q.data(), (int)q.size());
        if (line) g.DrawPolygon(&pi, q.data(), (int)q.size());
    };
    // duga kosa kraljice
    if (rank == 11) { g.FillEllipse(&bh, 34.f, 15.f, 32.f, 40.f); g.DrawEllipse(&pi, 34.f, 15.f, 32.f, 40.f); }
    // plast
    {
        GraphicsPath p;
        p.AddBezier(42.f, 45.f, 26.f, 47.f, 12.f, 52.f, 8.f, 68.f);
        p.AddLine(8.f, 68.f, 92.f, 68.f);
        p.AddBezier(92.f, 68.f, 88.f, 52.f, 74.f, 47.f, 58.f, 45.f);
        p.CloseFigure();
        g.FillPath(&bm, &p);
        g.DrawPath(&pi, &p);
    }
    poly(bg, {{41, 46}, {59, 46}, {66, 68}, {34, 68}});
    for (int i = 0; i < 3; i++) g.FillEllipse(&bm, 47.7f, 50.5f + i * 6.f, 4.6f, 4.6f);
    g.DrawBezier(&pg, 38.f, 49.f, 26.f, 52.f, 20.f, 58.f, 18.f, 68.f);
    g.DrawBezier(&pg, 62.f, 49.f, 74.f, 52.f, 80.f, 58.f, 82.f, 68.f);
    // vrat i ovratnik
    poly(bs, {{45, 38}, {55, 38}, {56, 47}, {44, 47}});
    poly(bw, {{39, 45}, {50, 49}, {61, 45}, {59, 50}, {50, 54}, {41, 50}});
    // kosa
    if (rank == 10) { g.FillEllipse(&bh, 36.5f, 18.f, 27.f, 25.f); g.DrawEllipse(&pi, 36.5f, 18.f, 27.f, 25.f); }
    if (rank == 12) { g.FillEllipse(&bh, 36.f, 18.f, 28.f, 29.f); g.DrawEllipse(&pi, 36.f, 18.f, 28.f, 29.f); }
    // lice
    g.FillEllipse(&bs, 39.5f, 17.f, 21.f, 26.f);
    g.DrawEllipse(&pi, 39.5f, 17.f, 21.f, 26.f);
    if (rank == 12) {                            // brada i brkovi
        GraphicsPath p;
        p.AddBezier(40.f, 32.f, 42.f, 36.f, 46.f, 35.f, 50.f, 34.5f);
        p.AddBezier(50.f, 34.5f, 54.f, 35.f, 58.f, 36.f, 60.f, 32.f);
        p.AddBezier(60.f, 32.f, 61.f, 44.f, 54.f, 49.f, 50.f, 50.f);
        p.AddBezier(50.f, 50.f, 46.f, 49.f, 39.f, 44.f, 40.f, 32.f);
        g.FillPath(&bh, &p);
        g.DrawPath(&pi, &p);
    }
    g.FillEllipse(&bi, 44.2f, 27.f, 2.4f, 2.8f);
    g.FillEllipse(&bi, 53.4f, 27.f, 2.4f, 2.8f);
    g.DrawArc(&pthin, 42.8f, 23.6f, 5.4f, 3.6f, 200, 140);
    g.DrawArc(&pthin, 51.8f, 23.6f, 5.4f, 3.6f, 200, 140);
    g.DrawLine(&pthin, 50.f, 28.f, 49.f, 33.f);
    g.DrawLine(&pthin, 49.f, 33.f, 50.8f, 33.f);
    { Pen lip(rgb(0xB0403C), 1.5f); g.DrawArc(&lip, 47.f, 34.6f, 6.f, 3.4f, 20, 140); }
    // pokrivalo i predmet u ruci
    if (rank == 12) {
        poly(bg, {{37, 21}, {34, 5}, {42, 12}, {50, 2}, {58, 12}, {66, 5}, {63, 21}});
        poly(bm, {{37, 17.5f}, {63, 17.5f}, {63, 21.5f}, {37, 21.5f}});
        for (float x : {34.f, 50.f, 66.f}) g.FillEllipse(&bm, x - 2, (x == 50.f ? 2.f : 5.f) - 2, 4.f, 4.f);
        poly(bw, {{82, 14}, {85, 8}, {88, 14}, {88, 48}, {82, 48}});
        poly(bg, {{76, 48}, {94, 48}, {94, 51.5f}, {76, 51.5f}});
        poly(bg, {{83, 51.5f}, {87, 51.5f}, {87, 61}, {83, 61}});
        g.FillEllipse(&bs, 80.f, 52.f, 10.f, 7.f);
        g.DrawEllipse(&pi, 80.f, 52.f, 10.f, 7.f);
    } else if (rank == 11) {
        poly(bg, {{39, 19}, {36, 9}, {43, 13}, {46, 6}, {50, 12}, {54, 6}, {57, 13}, {64, 9}, {61, 19}, {50, 16}});
        g.FillEllipse(&bm, 48.f, 11.6f, 4.f, 4.f);
        g.FillEllipse(&bg, 37.5f, 34.f, 3.f, 4.f);
        g.FillEllipse(&bg, 59.5f, 34.f, 3.f, 4.f);
        Pen st(rgb(0x3E8E4E), 1.8f);
        g.DrawBezier(&st, 85.f, 60.f, 84.f, 50.f, 87.f, 42.f, 85.f, 34.f);
        for (int i = 0; i < 5; i++) {
            float a = i * 1.2566f - 1.5708f, x = 85 + 5.2f * cosf(a), y = 30 + 5.2f * sinf(a);
            g.FillEllipse(&bm, x - 4, y - 4, 8.f, 8.f);
            g.DrawEllipse(&pthin, x - 4, y - 4, 8.f, 8.f);
        }
        g.FillEllipse(&bg, 81.8f, 26.8f, 6.4f, 6.4f);
        g.FillEllipse(&bs, 80.f, 53.f, 10.f, 7.f);
        g.DrawEllipse(&pi, 80.f, 53.f, 10.f, 7.f);
    } else {
        GraphicsPath p;                          // beretka s perom
        p.AddBezier(37.f, 21.f, 28.f, 10.f, 46.f, 4.f, 58.f, 8.f);
        p.AddBezier(58.f, 8.f, 68.f, 11.f, 66.f, 18.f, 63.f, 21.f);
        p.CloseFigure();
        g.FillPath(&bm, &p);
        g.DrawPath(&pi, &p);
        poly(bg, {{37, 18.5f}, {63, 18.5f}, {63, 22}, {37, 22}});
        GraphicsPath f;
        f.AddBezier(60.f, 18.f, 62.f, 6.f, 70.f, 2.f, 78.f, 3.f);
        f.AddBezier(78.f, 3.f, 76.f, 11.f, 70.f, 16.f, 60.f, 18.f);
        g.FillPath(&bg, &f);
        g.DrawPath(&pi, &f);
        Pen st(rgb(0x7A5230), 3);
        g.DrawLine(&st, 85.f, 26.f, 85.f, 66.f);
        poly(bw, {{85, 12}, {90, 22}, {85, 30}, {80, 22}});
        g.FillEllipse(&bs, 80.f, 50.f, 10.f, 7.f);
        g.DrawEllipse(&pi, 80.f, 50.f, 10.f, 7.f);
    }
}

static int CW = 100, CH = 140, PADC = 5;         // velicina karte i rub za sjenu
static void cardBase(Graphics &g, uint32_t face, uint32_t edge) {
    float r = CW * .07f;
    for (int i = 3; i >= 1; i--) {               // meka sjena
        GraphicsPath p;
        float e = PADC * .28f * i;
        roundRect(p, PADC - e * .5f, PADC - e * .3f + 1, CW + e, CH + e, r + e * .5f);
        SolidBrush b(Color(26, 0, 0, 0));
        g.FillPath(&b, &p);
    }
    GraphicsPath p;
    roundRect(p, PADC + .5f, PADC + .5f, CW - 1.f, CH - 1.f, r);
    SolidBrush b(rgb(face));
    g.FillPath(&b, &p);
    Pen pen(rgb(edge), max(1.f, CW / 130.f));
    g.DrawPath(&pen, &p);
}
static void renderFace(Img &im, int card, const Deck &D) {
    im.make(CW + 2 * PADC, CH + 2 * PADC);
    Canvas c(im);
    Graphics &g = c.g;
    cardBase(g, D.face, D.edge);
    int s = suitOf(card), r = rankOf(card);
    Color col = rgb(D.col[s]);
    float w = (float)CW, h = (float)CH;
    auto half = [&](bool flip) {                 // ishodiste u kutu karte
        g.ResetTransform();
        if (flip) { g.TranslateTransform(PADC + w, PADC + h); g.RotateTransform(180); }
        else g.TranslateTransform((float)PADC, (float)PADC);
    };
    if (D.style == 1) {
        half(false);
        drawRank(g, r, D.font, w * .075f, h * .05f, h * .165f, w * .36f, col);
        drawSuit(g, s, w * .79f, h * .132f, w * .25f, col);
        if (r >= 10) {
            GraphicsPath p;                      // veliko slovo na obojenoj plohi
            roundRect(p, w * .14f, h * .3f, w * .72f, h * .6f, w * .08f);
            SolidBrush b(col);
            g.FillPath(&b, &p);
            drawRank(g, r, D.font, w * .5f, h * .445f, h * .255f, w * .5f, rgb(0xFFFFFF), 1);
            SolidBrush wb(rgb(0xFFFFFF));
            if (r == 12) { PointF q[] = {{w * .36f, h * .41f}, {w * .34f, h * .34f}, {w * .43f, h * .375f}, {w * .5f, h * .325f}, {w * .57f, h * .375f}, {w * .66f, h * .34f}, {w * .64f, h * .41f}}; g.FillPolygon(&wb, q, 7); }
            if (r == 11) for (int i = -1; i <= 1; i++) g.FillEllipse(&wb, w * (.5f + i * .1f) - w * .032f, h * .385f - w * .032f - (i ? 0 : h * .02f), w * .064f, w * .064f);
            if (r == 10) g.FillRectangle(&wb, w * .38f, h * .385f, w * .24f, h * .018f);
            drawSuit(g, s, w * .5f, h * .83f, w * .13f, rgb(0xFFFFFF));
        } else drawSuit(g, s, w * .5f, h * .6f, w * .62f, col);
        return;
    }
    for (int k = 0; k < 2; k++) {
        half(k);
        float rw = drawRank(g, r, D.font, w * .06f, h * .043f, h * .118f, w * .23f, col);
        drawSuit(g, s, w * .06f + rw + w * .105f, h * .103f, w * .145f, col);
    }
    half(false);
    if (r == 0) { drawSuit(g, s, w * .5f, h * .5f, w * .5f, col); return; }
    if (r >= 10) {
        float px = w * .155f, pw = w * .69f, ph = pw * 1.312f, py = (h - ph) / 2;
        GraphicsPath p;
        roundRect(p, px, py, pw, ph, w * .03f);
        SolidBrush b(rgb(D.panel));
        g.FillPath(&b, &p);
        for (int k = 0; k < 2; k++) {
            half(k);
            g.SetClip(RectF(px, py, pw, ph / 2 + (k ? 0.f : .5f)));
            g.TranslateTransform(px, py);
            g.ScaleTransform(pw / 100, pw / 100);
            drawFigure(g, D, r, s);
            drawSuit(g, s, 16, 17, 21, col);
            g.ResetClip();
        }
        half(false);
        Pen ln(rgb(0x2A2020), max(1.f, w / 110));
        g.DrawLine(&ln, px, h / 2, px + pw, h / 2);
        Pen pen(D.face < 0x808080 ? rgb(D.robe2) : col, max(1.f, w / 90));
        g.DrawPath(&pen, &p);
        return;
    }
    static const float L = .29f, M = .5f, R = .71f, T = .27f, B = .73f;
    float q = (B - T) / 3;
    std::vector<PointF> v;
    int n = r + 1;
    if (n == 2 || n == 3) { v = {{M, T}, {M, B}}; if (n == 3) v.push_back({M, .5f}); }
    else {
        v = {{L, T}, {R, T}, {L, B}, {R, B}};
        if (n == 5) v.push_back({M, .5f});
        if (n >= 6 && n <= 8) { v.push_back({L, .5f}); v.push_back({R, .5f}); }
        if (n == 7 || n == 8) v.push_back({M, (T + .5f) / 2});
        if (n == 8) v.push_back({M, (B + .5f) / 2});
        if (n >= 9) { for (float x : {L, R}) { v.push_back({x, T + q}); v.push_back({x, B - q}); } }
        if (n == 9) v.push_back({M, .5f});
        if (n == 10) { v.push_back({M, T + q / 2}); v.push_back({M, B - q / 2}); }
    }
    for (auto &p : v) {
        bool flip = p.Y > .501f;
        half(flip);
        drawSuit(g, s, w * (flip ? 1 - p.X : p.X), h * (flip ? 1 - p.Y : p.Y), w * .2f, col);
    }
}
static void renderBack(Img &im, int deck) {
    im.make(CW + 2 * PADC, CH + 2 * PADC);
    Canvas c(im);
    Graphics &g = c.g;
    float w = (float)CW, h = (float)CH;
    cardBase(g, deck == 3 ? 0x1E1B33 : 0xFFFFFF, deck == 3 ? 0x6D6490 : 0x9A9A9A);
    g.TranslateTransform((float)PADC, (float)PADC);
    float m = w * .06f;
    GraphicsPath in;
    roundRect(in, m, m, w - 2 * m, h - 2 * m, w * .04f);
    static const uint32_t base[4] = {0xA31621, 0x1F4E9E, 0x0F766E, 0x2A2450};
    SolidBrush b(rgb(base[deck]));
    g.FillPath(&b, &in);
    g.SetClip(&in);
    float cx = w / 2, cy = h / 2;
    if (deck == 0) {                             // romboidna mreza
        Pen p(rgb(0xF6D9C8, 200), w * .012f);
        float st = w * .11f;
        for (int i = -30; i <= 30; i++) {
            g.DrawLine(&p, cx + i * st - h, cy - h, cx + i * st + h, cy + h);
            g.DrawLine(&p, cx + i * st + h, cy - h, cx + i * st - h, cy + h);
        }
        SolidBrush d(rgb(0xF6D9C8)), e(rgb(base[0]));
        for (int k = 0; k < 3; k++) {
            float a = w * (.27f - k * .06f);
            PointF q[] = {{cx, cy - a * 1.25f}, {cx + a, cy}, {cx, cy + a * 1.25f}, {cx - a, cy}};
            g.FillPolygon(k == 1 ? &e : &d, q, 4);
        }
        drawSuit(g, 0, cx, cy, w * .16f, rgb(base[0]));
    } else if (deck == 1) {                      // cik-cak trake
        static const uint32_t t[4] = {0x1F4E9E, 0x3F7BD6, 0x173B7A, 0x8FB8F2};
        float st = w * .1f, a = w * .11f;
        int k = 0;
        for (float y = -a * 2; y < h + a * 2; y += st, k++) {
            Pen p(rgb(t[k % 4]), st * 1.03f);
            p.SetLineJoin(LineJoinMiter);
            std::vector<PointF> v;
            for (int i = -1; i <= 9; i++) v.push_back({cx + (i - 4) * w * .14f, y + ((i & 1) ? a : 0)});
            g.DrawLines(&p, v.data(), (int)v.size());
        }
    } else if (deck == 2) {                      // ljuske
        float rr = w * .11f;
        int row = 0;
        for (float y = -rr; y < h + 2 * rr; y += rr * .5f, row++)
            for (int i = -6; i <= 6; i++) {
                float x = cx + i * 2 * rr + ((row & 1) ? rr : 0);
                static const uint32_t t[3] = {0xBFE9DF, 0x0F766E, 0x49AFA0};
                for (int k = 0; k < 3; k++) {
                    float q = rr * (1 - k * .28f + (k ? .14f : 0));
                    SolidBrush s(rgb(t[k]));
                    g.FillEllipse(&s, x - q, y - q, 2 * q, 2 * q);
                }
            }
    } else {                                     // nocno nebo
        LinearGradientBrush lg(PointF(0, 0), PointF(0, h), rgb(0x171433), rgb(0x4B3A7C));
        g.FillRectangle(&lg, 0.f, 0.f, w, h);
        std::mt19937 rn(7);
        auto U = [&]() { return (rn() % 10000) / 10000.f; };
        for (int i = 0; i < 46; i++) {
            float x = U() * w, y = U() * h, q = w * (.004f + .008f * U());
            SolidBrush s(rgb(0xFFF3D0, 120 + rn() % 130));
            g.FillEllipse(&s, x - q, y - q, 2 * q, 2 * q);
        }
        SolidBrush gold(rgb(0xE6C36A));
        float a = w * .2f;
        GraphicsPath p1, p2;
        p1.AddEllipse(cx - a, cy - a, 2 * a, 2 * a);
        p2.AddEllipse(cx - a * .45f, cy - a * 1.15f, 1.8f * a, 1.8f * a);
        Region rg(&p1);
        rg.Exclude(&p2);
        // rub mjeseca zagladjen putanjom od dva luka
        GraphicsPath moon;
        float a0 = 0, d = hypotf(.45f, .25f), R1 = 1, R2 = .9f;
        float kk = (d * d + R1 * R1 - R2 * R2) / (2 * d), base2 = atan2f(-.25f, .45f), half1 = acosf(kk / R1);
        float half2 = acosf((d - kk) / R2), deg = 57.29578f;
        (void)a0;
        moon.AddArc(cx - a, cy - a, 2 * a, 2 * a, (base2 + half1) * deg, 360 - 2 * half1 * deg);
        moon.AddArc(cx - a * .45f, cy - a * 1.15f, 1.8f * a, 1.8f * a, (base2 + 3.14159265f + half2) * deg, -2 * half2 * deg);
        moon.CloseFigure();
        g.FillPath(&gold, &moon);
        for (int k = 0; k < 3; k++) {
            float sx = cx + w * (k == 0 ? .1f : k == 1 ? -.2f : .22f), sy = cy + h * (k == 0 ? -.06f : k == 1 ? -.27f : .25f), q = w * (k ? .07f : .055f);
            PointF v[8];
            for (int i = 0; i < 8; i++) { float an = i * .7853982f, l = (i & 1) ? q * .32f : q; v[i] = {sx + l * sinf(an), sy - l * cosf(an)}; }
            g.FillPolygon(&gold, v, 8);
        }
    }
    g.ResetClip();
    Pen pe(rgb(deck == 3 ? 0xE6C36A : base[deck]), max(1.f, w * .015f));
    g.DrawPath(&pe, &in);
}

// ------------------------------------------------------------ prikaz
static HWND hwnd;
static HDC memDC;
static HBITMAP memBmp;
static uint32_t *fb;
static int FW, FH;
static Img faceImg[52], backImg, slotImg, slotFnd, slotStock, glowImg, bgImg;
static float dpiS = 1;
static int colX[7], topY, tabY, statusH;
static float PX[52], PY[52];                     // ciljni polozaji

struct Anim { bool on = false, wasDown = false; float x, y; double t0, dur; };
static Anim an[52];
static double shakeT = -1; static std::vector<int> shakeCards;
static struct { bool on = false; int src, idx; float dx, dy; int mx, my, sx, sy; bool moved; } drag;
static bool autoplay = false;
static double autoNext = 0;
static bool started = false, won = false, counted = false;
static double startT = 0, endT = 0;
static int stPlayed = 0, stWon = 0, stBest = 0;

static double now() {
    static LARGE_INTEGER f = [] { LARGE_INTEGER q; QueryPerformanceFrequency(&q); return q; }();
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart / f.QuadPart;
}
static void renderSlots() {
    auto mk = [&](Img &im, int kind) {
        im.make(CW + 2 * PADC, CH + 2 * PADC);
        Canvas c(im);
        GraphicsPath p;
        float r = CW * .07f, e = max(1.f, CW * .015f);
        roundRect(p, PADC + e, PADC + e, CW - 2 * e, CH - 2 * e, r);
        if (kind == 3) { Pen pen(rgb(0xFFD54A), CW * .04f); c.g.DrawPath(&pen, &p); return; }
        SolidBrush b(Color(38, 0, 0, 0));
        c.g.FillPath(&b, &p);
        Pen pen(Color(80, 255, 255, 255), e);
        c.g.DrawPath(&pen, &p);
        float cx = PADC + CW / 2.f, cy = PADC + CH / 2.f;
        if (kind == 1) drawRank(c.g, 0, L"Times New Roman", cx, cy - CH * .12f, CH * .24f, CW * .5f, Color(70, 255, 255, 255), 1);
        if (kind == 2) {
            Pen q(Color(110, 255, 255, 255), CW * .05f);
            float a = CW * .2f;
            c.g.DrawArc(&q, cx - a, cy - a, 2 * a, 2 * a, -40, 300);
            SolidBrush w(Color(110, 255, 255, 255));
            float an0 = -40 / 57.29578f, x = cx + a * cosf(an0), y = cy + a * sinf(an0), t = CW * .085f;
            PointF v[] = {{x - t * 1.3f, y + t * .1f}, {x + t * .75f, y + t * .75f}, {x + t * .35f, y - t * 1.4f}};
            c.g.FillPolygon(&w, v, 3);
        }
    };
    mk(slotImg, 0); mk(slotFnd, 1); mk(slotStock, 2); mk(glowImg, 3);
}
static void renderDeck() {
    for (int i = 0; i < 52; i++) renderFace(faceImg[i], i, DECKS[curDeck]);
    renderBack(backImg, curDeck);
}
static void renderBg() {
    bgImg.make(FW, FH);
    const Bg &B = BGS[curBg];
    for (int y = 0; y < FH; y++)
        for (int x = 0; x < FW; x++) {
            float dx = (x - FW * .5f) / (FW * .72f), dy = (y - FH * .42f) / (FH * .8f);
            float t = min(1.f, dx * dx + dy * dy);
            uint32_t n = (uint32_t)(x * 73856093u) ^ (uint32_t)(y * 19349663u);
            n = (n ^ (n >> 13)) * 1274126177u;
            float nz = ((n >> 24) / 255.f - .5f) * 3.5f;      // fina tekstura filca
            uint32_t o = 0xff000000;
            for (int k = 16; k >= 0; k -= 8) {
                float a = (B.mid >> k) & 255, b = (B.edge >> k) & 255;
                o |= (uint32_t)min(255.f, max(0.f, a + (b - a) * t + nz)) << k;
            }
            bgImg.px[(size_t)y * FW + x] = o;
        }
}
static void layoutCards() {
    auto &w = S.p[WASTE];
    for (int c : S.p[STOCK]) { PX[c] = (float)colX[0]; PY[c] = (float)topY; }
    int n = (int)w.size(), f = min(S.fan, n);
    for (int i = 0; i < n; i++) {
        PX[w[i]] = colX[1] + max(0, i - (n - f)) * CW * .3f;
        PY[w[i]] = (float)topY;
    }
    for (int k = 0; k < 4; k++) for (int c : S.p[FND + k]) { PX[c] = (float)colX[3 + k]; PY[c] = (float)topY; }
    float avail = (float)(FH - statusH - tabY - CH - 4);
    for (int k = 0; k < 7; k++) {
        auto &p = S.p[TAB + k];
        float dn = CH * .11f, up = CH * .215f, tot = 0;
        for (size_t i = 0; i + 1 < p.size(); i++) tot += S.up[p[i]] ? up : dn;
        float q = tot > avail && tot > 0 ? max(.2f, avail / tot) : 1, y = (float)tabY;
        for (int c : p) { PX[c] = (float)colX[k]; PY[c] = y; y += (S.up[c] ? up : dn) * q; }
    }
}
static void computeLayout() {
    statusH = (int)(26 * dpiS);
    float cw = min(FW / 8.3f, (FH - statusH) / 5.15f);
    int ncw = max(36, (int)cw), nch = (int)(ncw * 1.4f + .5f);
    bool ch = ncw != CW || faceImg[0].w == 0;
    CW = ncw; CH = nch; PADC = max(3, CW / 22);
    int gap = min((int)(CW * .32f), max(2, (FW - 7 * CW) / 8));
    int x0 = (FW - 7 * CW - 6 * gap) / 2;
    for (int i = 0; i < 7; i++) colX[i] = x0 + i * (CW + gap);
    topY = (int)(CW * .16f);
    tabY = topY + CH + (int)(CW * .2f);
    if (ch) { renderSlots(); renderDeck(); }
}
static void curPos(int c, double t, float &x, float &y) {
    x = PX[c]; y = PY[c];
    const Anim &a = an[c];
    if (!a.on) return;
    double k = (t - a.t0) / a.dur;
    k = max(0., min(1., k));
    k = 1 - pow(1 - k, 3);
    x = a.x + (x - a.x) * (float)k;
    y = a.y + (y - a.y) * (float)k;
}
static const UINT_PTR T_ANIM = 1, T_CLOCK = 2;
static void kick() { SetTimer(hwnd, T_ANIM, 10, nullptr); InvalidateRect(hwnd, nullptr, FALSE); }

// Izvrsi promjenu stanja i animiraj sve karte koje su promijenile polozaj
template <class F> static void transition(F f, double dur = .16, double stagger = 0) {
    double t = now();
    float ox[52], oy[52];
    bool ou[52];
    memcpy(ou, S.up, sizeof ou);
    for (int c = 0; c < 52; c++) curPos(c, t, ox[c], oy[c]);
    if (drag.on) {
        auto &p = S.p[drag.src];
        float bx = PX[p[drag.idx]], by = PY[p[drag.idx]];
        for (size_t i = drag.idx; i < p.size(); i++) {
            ox[p[i]] = drag.mx - drag.dx + PX[p[i]] - bx;
            oy[p[i]] = drag.my - drag.dy + PY[p[i]] - by;
        }
        drag.on = false;
    }
    f();
    layoutCards();
    int k = 0;
    for (int j = 0; j < NP; j++)
        for (int c : S.p[j]) {
            if (fabsf(ox[c] - PX[c]) + fabsf(oy[c] - PY[c]) < 1) { an[c].on = false; continue; }
            an[c].on = true; an[c].x = ox[c]; an[c].y = oy[c];
            an[c].t0 = t + stagger * k++; an[c].dur = dur;
            an[c].wasDown = !ou[c];
        }
    kick();
}

// ------------------------------------------------------------ pobjeda
struct Fly { int c; float x, y, vx, vy; };
static std::vector<Fly> flies;
static std::vector<uint32_t> trail;
static int flyNext = 0;
static double flyT = 0, flyLaunch = 0;
static std::mt19937 rng;
static void put(const Img &i, float x, float y) { blit(fb, FW, FH, i, (int)lroundf(x) - PADC, (int)lroundf(y) - PADC); }

static void saveInt(const wchar_t *k, int v) {
    HKEY h;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Pasijans", 0, nullptr, 0, KEY_WRITE, nullptr, &h, nullptr) == 0) {
        DWORD d = (DWORD)v;
        RegSetValueExW(h, k, 0, REG_DWORD, (BYTE *)&d, 4);
        RegCloseKey(h);
    }
}
static int loadInt(const wchar_t *k, int def, int lo, int hi) {
    DWORD d = 0, n = 4;
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Pasijans", k, RRF_RT_REG_DWORD, nullptr, &d, &n) != 0) return def;
    return (int)d < lo || (int)d > hi ? def : (int)d;
}

static std::wstring fmtTime(int s) {
    wchar_t b[32];
    if (s >= 3600) swprintf(b, 32, L"%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60);
    else swprintf(b, 32, L"%d:%02d", s / 60, s % 60);
    return b;
}
static int elapsed() { return !started ? 0 : (int)((won ? endT : now()) - startT); }

static void text(Graphics &g, const std::wstring &s, float size, int style, RectF r, Color c, StringAlignment al) {
    static FontFamily *ff = [] {
        for (auto n : {L"Segoe UI", L"Arial"}) { auto *q = new FontFamily(n); if (q->IsAvailable()) return q; delete q; }
        return FontFamily::GenericSansSerif()->Clone();
    }();
    Font f(ff, size, style, UnitPixel);
    StringFormat sf;
    sf.SetAlignment(al);
    sf.SetLineAlignment(StringAlignmentCenter);
    sf.SetFormatFlags(StringFormatFlagsNoWrap);
    SolidBrush b(c);
    g.DrawString(s.c_str(), -1, &f, r, &sf, &b);
}
static void drawBase(double t) {
    memcpy(fb, bgImg.px.data(), (size_t)FW * FH * 4);
    put(S.p[STOCK].empty() ? slotStock : slotImg, (float)colX[0], (float)topY);
    put(slotImg, (float)colX[1], (float)topY);
    for (int i = 0; i < 4; i++) put(slotFnd, (float)colX[3 + i], (float)topY);
    for (int i = 0; i < 7; i++) put(slotImg, (float)colX[i], (float)tabY);
    float sh = 0;
    if (shakeT >= 0) {
        double k = (t - shakeT) / .28;
        if (k < 1) sh = (float)(sin(k * 6.2832 * 2.5) * (1 - k) * CW * .05);
        else { shakeT = -1; shakeCards.clear(); }
    }
    std::vector<int> moving;
    for (int j = 0; j < NP; j++) {
        std::vector<int> still;
        auto &p = S.p[j];
        for (size_t i = 0; i < p.size(); i++) {
            if (drag.on && drag.src == j && (int)i >= drag.idx) continue;
            if (an[p[i]].on && t >= an[p[i]].t0 + an[p[i]].dur) an[p[i]].on = false;
            if (an[p[i]].on) moving.push_back(p[i]);
            else still.push_back(p[i]);
        }
        size_t from = 0;                         // na hrpama crtaj samo vidljivo
        if (j == WASTE) from = still.size() > 3 ? still.size() - 3 : 0;
        else if (j < TAB) from = still.empty() ? 0 : still.size() - 1;
        for (size_t i = from; i < still.size(); i++) {
            int c = still[i];
            bool s = std::find(shakeCards.begin(), shakeCards.end(), c) != shakeCards.end();
            put(S.up[c] ? faceImg[c] : backImg, PX[c] + (s ? sh : 0), PY[c]);
        }
    }
    for (int c : moving) {
        float x, y;
        curPos(c, t, x, y);
        bool half = an[c].wasDown && (t - an[c].t0) / an[c].dur < .35;
        put(S.up[c] && !half ? faceImg[c] : backImg, x, y);
    }
}
static RectF panelRect() {
    float w = min(FW * .9f, 430 * dpiS), h = 200 * dpiS;
    return RectF((FW - w) / 2, (FH - h) / 2, w, h);
}
static int dropTarget();
static void pileTop(int d, float &x, float &y) {
    if (d >= TAB) { x = (float)colX[d - TAB]; y = S.p[d].empty() ? (float)tabY : PY[S.p[d].back()]; }
    else { x = (float)colX[d - FND + 3]; y = (float)topY; }
}
static void drawFrame() {
    double t = now();
    Bitmap bmp(FW, FH, FW * 4, PixelFormat32bppPARGB, (BYTE *)fb);
    if (won && !trail.empty()) {
        memcpy(fb, trail.data(), (size_t)FW * FH * 4);
        Graphics g(&bmp);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAlias);
        RectF r = panelRect();
        GraphicsPath p;
        roundRect(p, r.X, r.Y, r.Width, r.Height, 14 * dpiS);
        SolidBrush b(Color(225, 16, 18, 24));
        g.FillPath(&b, &p);
        Pen pen(rgb(0xE6C36A), 2 * dpiS);
        g.DrawPath(&pen, &p);
        auto row = [&](float y, float h) { return RectF(r.X, r.Y + y * dpiS, r.Width, h * dpiS); };
        text(g, L"Čestitke, pobjeda!", 32 * dpiS, FontStyleBold, row(18, 48), rgb(0xFFE7A8), StringAlignmentCenter);
        text(g, L"Vrijeme " + fmtTime(elapsed()) + L"   ·   Potezi " + std::to_wstring(S.moves), 18 * dpiS, 0, row(74, 30), rgb(0xFFFFFF), StringAlignmentCenter);
        text(g, L"Pobjede " + std::to_wstring(stWon) + L" od " + std::to_wstring(stPlayed) + L"   ·   Najbolje vrijeme " + fmtTime(stBest), 15 * dpiS, 0, row(106, 26), rgb(0xC8CCD6), StringAlignmentCenter);
        text(g, L"Klikni za novu igru", 16 * dpiS, FontStyleBold, row(148, 30), rgb(0xE6C36A), StringAlignmentCenter);
        return;
    }
    drawBase(t);
    if (drag.on && drag.moved) {
        int d = dropTarget();
        if (d >= 0) { float x, y; pileTop(d, x, y); put(glowImg, x, y); }
    }
    if (drag.on) {
        auto &p = S.p[drag.src];
        float bx = PX[p[drag.idx]], by = PY[p[drag.idx]];
        for (size_t i = drag.idx; i < p.size(); i++)
            put(faceImg[p[i]], drag.mx - drag.dx + PX[p[i]] - bx, drag.my - drag.dy + PY[p[i]] - by);
    }
    Graphics g(&bmp);
    g.SetTextRenderingHint(TextRenderingHintAntiAlias);
    float y = (float)(FH - statusH);
    SolidBrush b(Color(90, 0, 0, 0));
    g.FillRectangle(&b, 0.f, y, (float)FW, (float)statusH);
    RectF r(12 * dpiS, y, FW - 24 * dpiS, (float)statusH);
    Color c(215, 255, 255, 255);
    text(g, L"Vrijeme  " + fmtTime(elapsed()) + L"      Potezi  " + std::to_wstring(S.moves), 14 * dpiS, 0, r, c, StringAlignmentNear);
    if (FW > 620 * dpiS)
        text(g, L"Desni klik šalje kartu na njezino mjesto", 13 * dpiS, 0, r, Color(140, 255, 255, 255), StringAlignmentFar);
}
static void startWin() {
    won = true; endT = now(); autoplay = false;
    int e = elapsed();
    stWon++; saveInt(L"Won", stWon);
    if (!stBest || e < stBest) { stBest = max(1, e); saveInt(L"Best", stBest); }
    undoStack.clear();
    for (auto &a : an) a.on = false;
    drawBase(now());
    trail.assign(fb, fb + (size_t)FW * FH);
    flies.clear(); flyNext = 0; flyT = flyLaunch = now();
    kick();
}
static void stepWin() {
    double t = now();
    if (trail.size() != (size_t)FW * FH) return;
    auto tput = [&](const Img &i, float x, float y) { blit(trail.data(), FW, FH, i, (int)lroundf(x) - PADC, (int)lroundf(y) - PADC); };
    if (flyNext < 52 && t >= flyLaunch) {
        int f = flyNext % 4, i = 12 - flyNext / 4;
        auto &p = S.p[FND + f];
        float x = (float)colX[3 + f], y = (float)topY;
        if (i > 0) tput(faceImg[p[i - 1]], x, y); else tput(slotFnd, x, y);
        float v = CW * (1.6f + (rng() % 100) / 45.f);
        flies.push_back({p[i], x, y, (rng() % 4) ? -v : v, -CW * ((rng() % 100) / 50.f)});
        flyNext++; flyLaunch = t + .38;
    }
    int n = 0;
    const double dt = 1 / 90.;
    while (flyT < t && n++ < 8) {
        flyT += dt;
        for (auto &f : flies) {
            f.vy += CW * 14 * (float)dt;
            f.x += f.vx * (float)dt; f.y += f.vy * (float)dt;
            if (f.y > FH - CH) { f.y = (float)(FH - CH); f.vy *= -.8f; }
            tput(faceImg[f.c], f.x, f.y);
        }
    }
    if (flyT < t) flyT = t;
    flies.erase(std::remove_if(flies.begin(), flies.end(), [](const Fly &f) { return f.x < -CW * 1.2f || f.x > FW + CW * .2f; }), flies.end());
}

// ------------------------------------------------------------ naredbe
static void touch() {
    if (!started) { started = true; startT = now(); }
    if (!counted) { counted = true; stPlayed++; saveInt(L"Played", stPlayed); }
}
static void pushUndo() { undoStack.push_back(S); }
static void begin(const State &s, bool sameDeal) {
    State ns = s;
    won = started = autoplay = drag.on = false;
    if (GetCapture() == hwnd) ReleaseCapture();
    if (!sameDeal) counted = false;
    undoStack.clear(); trail.clear(); flies.clear(); shakeT = -1; shakeCards.clear();
    dealt = ns;
    for (int c = 0; c < 52; c++) { an[c].on = false; PX[c] = (float)colX[0]; PY[c] = (float)topY; }
    memset(S.up, 0, sizeof S.up);
    transition([&] { S = ns; }, .22, .018);
}
static bool confirmLose() {
    if (won || !started || S.moves == 0) return true;
    return MessageBoxW(hwnd, L"Trenutačna igra će biti prekinuta. Nastaviti?", L"Pasijans", MB_YESNO | MB_ICONQUESTION) == IDYES;
}
static void newGame() { State s; dealState(s, std::random_device{}()); begin(s, false); }
static void checkWin() {
    if (won || !isWon(S)) return;
    for (auto &a : an) if (a.on) return;
    startWin();
}
static void actStock() {
    if (S.p[STOCK].empty() && S.p[WASTE].empty()) return;
    touch(); pushUndo();
    transition([] { doStock(S); }, .15);
}
static void actMove(int src, int idx, int dst) {
    touch(); pushUndo();
    transition([&] { doMove(S, src, idx, dst); });
}
static void actUndo() {
    if (won || drag.on || undoStack.empty()) return;
    autoplay = false;
    int m = S.moves;
    transition([&] { S = undoStack.back(); undoStack.pop_back(); S.moves = m + 1; });
}
static void shake(int src, int idx) {
    shakeCards.assign(S.p[src].begin() + idx, S.p[src].end());
    shakeT = now();
    kick();
}
static void startAuto() {
    State t = S;
    if (won || !autoStep(t)) return;
    touch(); pushUndo();
    autoplay = true; autoNext = 0;
    kick();
}
static bool inCard(float x, float y, int mx, int my) { return mx >= x && mx < x + CW && my >= y && my < y + CH; }
// vraca hrpu; idx = indeks karte ili -1 za prazno mjesto
static int hit(int mx, int my, int &idx) {
    idx = -1;
    for (int j = NP - 1; j >= 0; j--) {
        auto &p = S.p[j];
        for (int i = (int)p.size() - 1; i >= 0; i--)
            if (inCard(PX[p[i]], PY[p[i]], mx, my)) { idx = i; return j; }
        float x, y;
        if (j >= FND) pileTop(j, x, y); else { x = (float)colX[j]; y = (float)topY; }
        if (p.empty() && inCard(x, y, mx, my)) return j;
    }
    return -1;
}
static int dropTarget() {
    int c = S.p[drag.src][drag.idx], n = (int)S.p[drag.src].size() - drag.idx, best = -1;
    float x = drag.mx - drag.dx, y = drag.my - drag.dy, ba = 0;
    for (int d = FND; d < NP; d++) {
        if (d == drag.src || !canPlace(S, c, n, d)) continue;
        float tx, ty;
        pileTop(d, tx, ty);
        float w = CW - fabsf(x - tx), h = CH - fabsf(y - ty);
        if (w > 0 && h > 0 && w * h > ba) { ba = w * h; best = d; }
    }
    return best;
}
static void sendCard(int src, int idx) {         // desni klik / dvoklik
    if (!canPick(S, src, idx)) return;
    int d = bestDest(S, src, idx);
    if (d >= 0) actMove(src, idx, d); else shake(src, idx);
}

enum { M_NEW = 100, M_AGAIN, M_UNDO, M_AUTO, M_EXIT, M_D1, M_D3, M_HELP, M_STATS, M_DECK = 120, M_BG = 130 };
static HMENU mBar;
static void syncMenu() {
    CheckMenuRadioItem(mBar, M_DECK, M_DECK + 3, M_DECK + curDeck, MF_BYCOMMAND);
    CheckMenuRadioItem(mBar, M_BG, M_BG + 3, M_BG + curBg, MF_BYCOMMAND);
    CheckMenuRadioItem(mBar, M_D1, M_D3, drawCount == 1 ? M_D1 : M_D3, MF_BYCOMMAND);
}
static HMENU buildMenu() {
    HMENU b = CreateMenu(), g = CreatePopupMenu(), d = CreatePopupMenu(), p = CreatePopupMenu(), h = CreatePopupMenu();
    AppendMenuW(g, 0, M_NEW, L"&Nova igra\tF2");
    AppendMenuW(g, 0, M_AGAIN, L"&Ponovi istu podjelu");
    AppendMenuW(g, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(g, 0, M_UNDO, L"P&oništi potez\tCtrl+Z");
    AppendMenuW(g, 0, M_AUTO, L"Pošalji &sve što može gore\tA");
    AppendMenuW(g, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(g, 0, M_D1, L"Okreći &1 kartu");
    AppendMenuW(g, 0, M_D3, L"Okreći &3 karte");
    AppendMenuW(g, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(g, 0, M_STATS, L"S&tatistika");
    AppendMenuW(g, 0, M_EXIT, L"&Izlaz");
    for (int i = 0; i < 4; i++) {
        AppendMenuW(d, 0, M_DECK + i, (std::wstring(DECKS[i].name) + L"\t" + std::to_wstring(i + 1)).c_str());
        AppendMenuW(p, 0, M_BG + i, BGS[i].name);
    }
    AppendMenuW(h, 0, M_HELP, L"&Kako se igra\tF1");
    AppendMenuW(b, MF_POPUP, (UINT_PTR)g, L"&Igra");
    AppendMenuW(b, MF_POPUP, (UINT_PTR)d, L"&Špil");
    AppendMenuW(b, MF_POPUP, (UINT_PTR)p, L"&Pozadina");
    AppendMenuW(b, MF_POPUP, (UINT_PTR)h, L"P&omoć");
    return b;
}
static void redrawWin() {                        // nakon promjene izgleda ili velicine
    if (won) { drawBase(now()); trail.assign(fb, fb + (size_t)FW * FH); }
    InvalidateRect(hwnd, nullptr, FALSE);
}
static void cancelDrag() {
    if (!drag.on) return;
    transition([] {});
    if (GetCapture() == hwnd) ReleaseCapture();
}
static void command(int id) {
    cancelDrag();
    if (id >= M_DECK && id < M_DECK + 4) { curDeck = id - M_DECK; saveInt(L"Deck", curDeck); renderDeck(); redrawWin(); }
    else if (id >= M_BG && id < M_BG + 4) { curBg = id - M_BG; saveInt(L"Background", curBg); renderBg(); redrawWin(); }
    else switch (id) {
        case M_NEW: if (confirmLose()) newGame(); break;
        case M_AGAIN: if (confirmLose()) { State s = dealt; begin(s, true); } break;
        case M_UNDO: actUndo(); break;
        case M_AUTO: startAuto(); break;
        case M_EXIT: DestroyWindow(hwnd); return;
        case M_D1: case M_D3: {
            int n = id == M_D1 ? 1 : 3;
            if (n != drawCount && confirmLose()) { drawCount = n; saveInt(L"Draw", n); newGame(); }
            break;
        }
        case M_STATS: {
            std::wstring s = L"Odigrano: " + std::to_wstring(stPlayed) + L"\nPobjede: " + std::to_wstring(stWon) +
                             L"\nNajbolje vrijeme: " + (stBest ? fmtTime(stBest) : std::wstring(L"–"));
            MessageBoxW(hwnd, s.c_str(), L"Statistika", MB_OK | MB_ICONINFORMATION);
            break;
        }
        case M_HELP:
            MessageBoxW(hwnd,
                L"Cilj: složiti sve četiri boje od asa do kralja na četiri mjesta gore desno.\n"
                L"U stupcima se karte slažu silazno, naizmjence crvena i crna. Na prazan stupac ide samo kralj.\n\n"
                L"Desni klik na kartu (ili dvoklik) – šalje kartu, ili niz od te karte nadolje, na najvjerojatnije mjesto: "
                L"najprije gore na boju, zatim na odgovarajući stupac. Ako se karta zatrese, nema kamo.\n"
                L"Desni klik na pozadinu (ili tipka A) – šalje gore sve što može.\n"
                L"Lijevi klik na špil (ili razmaknica) – okreće nove karte.\n"
                L"Povlačenje lijevom tipkom – ručno premještanje.\n\n"
                L"Ctrl+Z – poništi     F2 – nova igra     1–4 – špil     B – pozadina",
                L"Kako se igra", MB_OK | MB_ICONINFORMATION);
            break;
    }
    syncMenu();
}

static void resizeFB(int w, int h) {
    if (w < 1 || h < 1 || (w == FW && h == FH && fb)) return;
    if (memBmp) { SelectObject(memDC, GetStockObject(NULL_BRUSH)); }
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    void *bits = nullptr;
    HBITMAP nb = CreateDIBSection(memDC, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!nb) return;
    SelectObject(memDC, nb);
    if (memBmp) DeleteObject(memBmp);
    memBmp = nb; fb = (uint32_t *)bits; FW = w; FH = h;
    computeLayout();
    renderBg();
    layoutCards();
    for (auto &a : an) a.on = false;
    if (won) { flies.clear(); redrawWin(); }
}

static LRESULT CALLBACK wndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    int mx = GET_X_LPARAM(l), my = GET_Y_LPARAM(l), idx;
    switch (m) {
    case WM_SIZE:
        if (w != SIZE_MINIMIZED) { cancelDrag(); resizeFB(LOWORD(l), HIWORD(l)); InvalidateRect(h, nullptr, FALSE); }
        return 0;
    case WM_DPICHANGED: {
        dpiS = HIWORD(w) / 96.f;
        RECT *r = (RECT *)l;
        SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_GETMINMAXINFO:
        ((MINMAXINFO *)l)->ptMinTrackSize = {(LONG)(480 * dpiS), (LONG)(400 * dpiS)};
        return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        if (fb) { drawFrame(); GdiFlush(); BitBlt(dc, 0, 0, FW, FH, memDC, 0, 0, SRCCOPY); }
        EndPaint(h, &ps);
        return 0;
    }
    case WM_TIMER:
        if (w == T_CLOCK) { if (started && !won) InvalidateRect(h, nullptr, FALSE); return 0; }
        {
            double t = now();
            if (won) stepWin();
            else {
                if (autoplay && t >= autoNext) {
                    bool ok = false;
                    transition([&] { ok = autoStep(S); }, .18);
                    autoNext = t + .07;
                    if (!ok) autoplay = false;
                }
                for (auto &a : an) if (a.on && t >= a.t0 + a.dur) a.on = false;
                if (!drag.on) checkWin();
            }
            bool busy = autoplay || shakeT >= 0 || (won && (flyNext < 52 || !flies.empty()));
            for (auto &a : an) busy |= a.on;
            if (!busy) KillTimer(h, T_ANIM);
            InvalidateRect(h, nullptr, FALSE);
        }
        return 0;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK: {
        if (won) { newGame(); return 0; }
        if (drag.on || autoplay) return 0;
        int j = hit(mx, my, idx);
        if (j == STOCK) { actStock(); return 0; }
        if (j < 0 || idx < 0 || !canPick(S, j, idx)) return 0;
        if (m == WM_LBUTTONDBLCLK) { sendCard(j, idx); return 0; }
        int c = S.p[j][idx];
        drag.on = true; drag.src = j; drag.idx = idx; drag.moved = false;
        drag.dx = mx - PX[c]; drag.dy = my - PY[c];
        drag.mx = drag.sx = mx; drag.my = drag.sy = my;
        SetCapture(h);
        InvalidateRect(h, nullptr, FALSE);
        return 0;
    }
    case WM_MOUSEMOVE:
        if (drag.on) {
            drag.mx = mx; drag.my = my;
            if (abs(mx - drag.sx) + abs(my - drag.sy) > 4 * dpiS) drag.moved = true;
            InvalidateRect(h, nullptr, FALSE);
        }
        return 0;
    case WM_LBUTTONUP:
        if (drag.on) {
            int d = drag.moved ? dropTarget() : -1;
            if (d >= 0) actMove(drag.src, drag.idx, d);
            else transition([] {});
            ReleaseCapture();
        }
        return 0;
    case WM_CAPTURECHANGED:
        if (drag.on && (HWND)l != h) transition([] {});
        return 0;
    case WM_RBUTTONDOWN:
    case WM_RBUTTONDBLCLK: {
        if (won || drag.on || autoplay) return 0;
        int j = hit(mx, my, idx);
        if (j == STOCK) actStock();
        else if (j < 0 || idx < 0) startAuto();
        else sendCard(j, idx);
        return 0;
    }
    case WM_KEYDOWN:
        if (w == 'Z' && GetKeyState(VK_CONTROL) < 0) command(M_UNDO);
        else if (GetKeyState(VK_CONTROL) < 0) break;
        else if (w >= '1' && w <= '4') command(M_DECK + (int)w - '1');
        else if (w == 'B') command(M_BG + (curBg + 1) % 4);
        else if (w == 'A') command(M_AUTO);
        else if (w == VK_F1) command(M_HELP);
        else if (w == VK_F2) command(M_NEW);
        else if (w == VK_SPACE) { if (!won && !drag.on && !autoplay) actStock(); }
#ifdef TEST
        else if (w == VK_F9) {                   // gotovo rijesena igra
            State s;
            for (int f = 0; f < 4; f++) for (int r = 0; r < 13; r++) { s.p[r < 11 ? FND + f : TAB + f + (12 - r) * 0].push_back(f * 13 + r); s.up[f * 13 + r] = true; }
            for (int f = 0; f < 4; f++) std::reverse(s.p[TAB + f].begin(), s.p[TAB + f].end());
            begin(s, false);
        }
#endif
        else break;
        return 0;
    case WM_COMMAND: command(LOWORD(w)); return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

#ifdef TEST
static int selfTest() {                          // tisuce partija igranih logikom desnog klika
    FILE *f = fopen("test.txt", "w");
    int wins = 0, bad = 0;
    for (int g = 0; g < 6000; g++) {
        drawCount = g % 2 ? 3 : 1;
        State s;
        dealState(s, g);
        std::mt19937 r(g);
        for (int step = 0; step < 600 && !isWon(s); step++) {
            bool did = false;
            for (int k = 0; k < 12 && !did; k++) {
                int src = 1 + r() % 12;
                if (s.p[src].empty()) continue;
                int idx = r() % s.p[src].size(), d = bestDest(s, src, idx);
                if (d < 0) continue;
                if (!canPlace(s, s.p[src][idx], (int)s.p[src].size() - idx, d)) bad++;
                doMove(s, src, idx, d); did = true;
            }
            if (r() % 3 == 0) doStock(s);
            int seen[52] = {}, n = 0;
            for (auto &p : s.p) for (int c : p) { seen[c]++; n++; }
            for (int x : seen) bad += x != 1;
            bad += n != 52;
            for (int j = TAB; j < NP; j++) {
                auto &p = s.p[j];
                if (!p.empty() && !s.up[p.back()]) bad++;
                for (size_t i = 1; i < p.size(); i++)
                    if (s.up[p[i - 1]] && (!s.up[p[i]] || redOf(p[i]) == redOf(p[i - 1]) || rankOf(p[i]) + 1 != rankOf(p[i - 1]))) bad++;
            }
            for (int j = FND; j < TAB; j++) for (size_t i = 0; i < s.p[j].size(); i++) bad += rankOf(s.p[j][i]) != (int)i || suitOf(s.p[j][i]) != suitOf(s.p[j][0]);
            for (int c : s.p[STOCK]) bad += s.up[c];
        }
        wins += isWon(s);
    }
    fprintf(f, "games 6000 wins %d violations %d\n", wins, bad);
    fclose(f);
    CW = 150; CH = 210; PADC = 6;                // list svih karata
    Img sh;
    int cw = CW + 12, ch = CH + 12;
    sh.make(cw * 14, ch * 8);
    for (auto &p : sh.px) p = 0xff17603A;
    for (int d = 0; d < 4; d++) {
        int cards[14] = {0, 14, 28, 3 * 13 + 4, 6, 13 + 7, 2 * 13 + 8, 9, 3 * 13 + 9, 10, 13 + 11, 2 * 13 + 12, 3 * 13 + 10, -1};
        int cards2[14] = {13, 26, 39, 2, 3, 13 + 5, 13 + 10, 11, 12, 13 + 12, 26 + 10, 26 + 11, 39 + 12, 39 + 11};
        for (int i = 0; i < 28; i++) {
            Img im;
            int c = i < 14 ? cards[i] : cards2[i - 14];
            if (c < 0) renderBack(im, d); else renderFace(im, c, DECKS[d]);
            blit(sh.px.data(), sh.w, sh.h, im, (i % 14) * cw, (d * 2 + i / 14) * ch);
        }
    }
    FILE *o = fopen("sheet.raw", "wb");
    fwrite(sh.px.data(), 4, sh.px.size(), o);
    fclose(o);
    return 0;
}
#endif

int WINAPI wWinMain(HINSTANCE hi, HINSTANCE, PWSTR cmd, int show) {
    GdiplusStartupInput si;
    ULONG_PTR tok;
    if (GdiplusStartup(&tok, &si, nullptr) != Ok) return 1;
#ifdef TEST
    if (cmd && wcsstr(cmd, L"/test")) return selfTest();
#else
    (void)cmd;
#endif
    rng.seed(std::random_device{}());
    curDeck = loadInt(L"Deck", 0, 0, 3);
    curBg = loadInt(L"Background", 0, 0, 3);
    drawCount = loadInt(L"Draw", 1, 1, 3) == 3 ? 3 : 1;
    stPlayed = loadInt(L"Played", 0, 0, 1 << 30);
    stWon = loadInt(L"Won", 0, 0, 1 << 30);
    stBest = loadInt(L"Best", 0, 0, 1 << 30);
    HDC dc = GetDC(nullptr);
    dpiS = GetDeviceCaps(dc, LOGPIXELSX) / 96.f;
    ReleaseDC(nullptr, dc);
    memDC = CreateCompatibleDC(nullptr);
    WNDCLASSEXW wc = {sizeof wc};
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = wndProc;
    wc.hInstance = hi;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(hi, MAKEINTRESOURCEW(1));
    wc.lpszClassName = L"PasijansWnd";
    RegisterClassExW(&wc);
    mBar = buildMenu();
    RECT wa;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int W = min((int)(1120 * dpiS), (int)((wa.right - wa.left) * .95)), H = min((int)(820 * dpiS), (int)((wa.bottom - wa.top) * .95));
    hwnd = CreateWindowExW(0, wc.lpszClassName, L"Pasijans", WS_OVERLAPPEDWINDOW, wa.left + (wa.right - wa.left - W) / 2,
                           wa.top + (wa.bottom - wa.top - H) / 2, W, H, nullptr, mBar, hi, nullptr);
    if (!hwnd) return 1;
    syncMenu();
    RECT cr;
    GetClientRect(hwnd, &cr);
    resizeFB(cr.right, cr.bottom);
    newGame();
    ShowWindow(hwnd, show);
    SetTimer(hwnd, T_CLOCK, 500, nullptr);
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    GdiplusShutdown(tok);
    return 0;
}
