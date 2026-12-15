#pragma once
// StreetContacts 5.1 : rendu logiciel de l'application, puis deformation en perspective
// sur les 4 coins de l'ecran du telephone du jeu. Aucune native, aucun appel VISE :
// testable hors jeu. Pixels RGBA8 premultiplies en interne ; sortie RGBA8 droite (canvas VISE).
#include <windows.h>
#include <wincodec.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>
namespace sc::gfx {

struct Image {
    int w = 0, h = 0;
    std::vector<std::uint8_t> px;   // RGBA premultiplie
    bool ok() const { return w > 0 && h > 0 && px.size() == std::size_t(w) * std::size_t(h) * 4u; }
    void reset(int W, int H) { w = W; h = H; px.assign(std::size_t(W) * std::size_t(H) * 4u, 0); }
};

template <class T> struct Com {
    T* p = nullptr;
    ~Com() { if (p) p->Release(); }
    T** put() { return &p; }
    T* operator->() const { return p; }
};

// PNG -> RGBA premultiplie via WIC. Le thread appelant doit avoir initialise COM.
inline bool loadImage(const std::wstring& path, Image& out) {
    Com<IWICImagingFactory> f;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(f.put())))) return false;
    Com<IWICBitmapDecoder> dec;
    if (FAILED(f->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, dec.put()))) return false;
    Com<IWICBitmapFrameDecode> frame;
    if (FAILED(dec->GetFrame(0, frame.put()))) return false;
    Com<IWICFormatConverter> conv;
    if (FAILED(f->CreateFormatConverter(conv.put()))) return false;
    if (FAILED(conv->Initialize(frame.p, GUID_WICPixelFormat32bppPRGBA, WICBitmapDitherTypeNone, nullptr, 0.0,
                                WICBitmapPaletteTypeCustom))) return false;
    UINT w = 0, h = 0;
    if (FAILED(conv->GetSize(&w, &h)) || !w || !h || w > 4096 || h > 4096) return false;
    out.reset(int(w), int(h));
    return SUCCEEDED(conv->CopyPixels(nullptr, w * 4u, UINT(out.px.size()), out.px.data()));
}

inline void fill(Image& d, std::uint8_t r, std::uint8_t g, std::uint8_t b) {
    for (std::size_t i = 0; i < d.px.size(); i += 4) { d.px[i] = r; d.px[i + 1] = g; d.px[i + 2] = b; d.px[i + 3] = 255; }
}

// Echantillon bilineaire premultiplie ; coordonnees bornees au bord de l'image.
inline void sample(const Image& s, float x, float y, float out[4]) {
    x = std::clamp(x, 0.f, float(s.w - 1)); y = std::clamp(y, 0.f, float(s.h - 1));
    const int x0 = int(x), y0 = int(y), x1 = std::min(x0 + 1, s.w - 1), y1 = std::min(y0 + 1, s.h - 1);
    const float fx = x - float(x0), fy = y - float(y0);
    const std::uint8_t* a = &s.px[(std::size_t(y0) * s.w + x0) * 4];
    const std::uint8_t* b = &s.px[(std::size_t(y0) * s.w + x1) * 4];
    const std::uint8_t* c = &s.px[(std::size_t(y1) * s.w + x0) * 4];
    const std::uint8_t* d = &s.px[(std::size_t(y1) * s.w + x1) * 4];
    for (int k = 0; k < 4; ++k) {
        const float top = a[k] + (b[k] - a[k]) * fx, bot = c[k] + (d[k] - c[k]) * fx;
        out[k] = top + (bot - top) * fy;
    }
}

// Pose src (premultiplie) en (x, y), largeur w (0 = taille d'origine), "par-dessus".
inline void blit(Image& d, const Image& s, float x, float y, float w = 0.f) {
    if (!s.ok() || !d.ok()) return;
    if (w <= 0.f) w = float(s.w);
    const float h = float(s.h) * w / float(s.w);
    const bool exact = std::fabs(w - float(s.w)) < 0.01f;
    const int X0 = std::max(0, int(std::floor(x))), Y0 = std::max(0, int(std::floor(y)));
    const int X1 = std::min(d.w, int(std::ceil(x + w))), Y1 = std::min(d.h, int(std::ceil(y + h)));
    const int ix = int(std::lround(x)), iy = int(std::lround(y));
    for (int Y = Y0; Y < Y1; ++Y) {
        for (int X = X0; X < X1; ++X) {
            float p[4];
            if (exact) {
                const int sx = X - ix, sy = Y - iy;
                if (sx < 0 || sy < 0 || sx >= s.w || sy >= s.h) continue;
                const std::uint8_t* q = &s.px[(std::size_t(sy) * s.w + sx) * 4];
                p[0] = q[0]; p[1] = q[1]; p[2] = q[2]; p[3] = q[3];
            } else {
                const float u = (float(X) + 0.5f - x) * float(s.w) / w - 0.5f, v = (float(Y) + 0.5f - y) * float(s.h) / h - 0.5f;
                if (u < -0.5f || v < -0.5f || u > float(s.w) - 0.5f || v > float(s.h) - 0.5f) continue;
                sample(s, u, v, p);
            }
            if (p[3] <= 0.f) continue;
            std::uint8_t* o = &d.px[(std::size_t(Y) * d.w + X) * 4];
            const float k = 1.f - p[3] / 255.f;
            for (int c = 0; c < 4; ++c) o[c] = std::uint8_t(std::clamp(p[c] + o[c] * k + 0.5f, 0.f, 255.f));
        }
    }
}

// Reduction 2x2 (moyenne), pour que la deformation n'echantillonne pas trop loin (texte net).
inline Image half(const Image& s) {
    Image d;
    d.reset(std::max(1, s.w / 2), std::max(1, s.h / 2));
    for (int y = 0; y < d.h; ++y)
        for (int x = 0; x < d.w; ++x)
            for (int c = 0; c < 4; ++c) {
                const int sx = std::min(2 * x, s.w - 1), sy = std::min(2 * y, s.h - 1);
                const int sx1 = std::min(sx + 1, s.w - 1), sy1 = std::min(sy + 1, s.h - 1);
                const unsigned sum = s.px[(std::size_t(sy) * s.w + sx) * 4 + c] + s.px[(std::size_t(sy) * s.w + sx1) * 4 + c] +
                                     s.px[(std::size_t(sy1) * s.w + sx) * 4 + c] + s.px[(std::size_t(sy1) * s.w + sx1) * 4 + c];
                d.px[(std::size_t(y) * d.w + x) * 4 + c] = std::uint8_t((sum + 2) / 4);
            }
    return d;
}

// ---------- perspective : carre unite <-> quadrilatere (Heckbert) ----------
struct Pt { double x = 0, y = 0; };
using M3 = std::array<double, 9>;

// Coins dans l'ordre haut-gauche, haut-droit, bas-droit, bas-gauche.
inline M3 squareToQuad(const std::array<Pt, 4>& q) {
    const double x0 = q[0].x, y0 = q[0].y, x1 = q[1].x, y1 = q[1].y, x2 = q[2].x, y2 = q[2].y, x3 = q[3].x, y3 = q[3].y;
    const double dx1 = x1 - x2, dx2 = x3 - x2, dx3 = x0 - x1 + x2 - x3;
    const double dy1 = y1 - y2, dy2 = y3 - y2, dy3 = y0 - y1 + y2 - y3;
    double g = 0, h = 0;
    if (std::fabs(dx3) > 1e-12 || std::fabs(dy3) > 1e-12) {
        const double den = dx1 * dy2 - dx2 * dy1;
        if (std::fabs(den) < 1e-12) return M3{};
        g = (dx3 * dy2 - dx2 * dy3) / den;
        h = (dx1 * dy3 - dx3 * dy1) / den;
    }
    return M3{x1 - x0 + g * x1, x3 - x0 + h * x3, x0, y1 - y0 + g * y1, y3 - y0 + h * y3, y0, g, h, 1.0};
}
inline bool invert(const M3& m, M3& r) {
    const double A = m[4] * m[8] - m[5] * m[7], B = m[5] * m[6] - m[3] * m[8], C = m[3] * m[7] - m[4] * m[6];
    const double det = m[0] * A + m[1] * B + m[2] * C;
    if (!std::isfinite(det) || std::fabs(det) < 1e-12) return false;
    r = {A / det, (m[2] * m[7] - m[1] * m[8]) / det, (m[1] * m[5] - m[2] * m[4]) / det,
         B / det, (m[0] * m[8] - m[2] * m[6]) / det, (m[2] * m[3] - m[0] * m[5]) / det,
         C / det, (m[1] * m[6] - m[0] * m[7]) / det, (m[0] * m[4] - m[1] * m[3]) / det};
    return true;
}
inline Pt apply(const M3& m, double x, double y) {
    const double w = m[6] * x + m[7] * y + m[8];
    return {(m[0] * x + m[1] * y + m[2]) / w, (m[3] * x + m[4] * y + m[5]) / w};
}

// Proportions reelles de l'ecran du telephone (moyenne des cotes opposes).
inline double quadAspect(const std::array<Pt, 4>& q) {
    auto len = [](Pt a, Pt b) { return std::hypot(a.x - b.x, a.y - b.y); };
    const double w = (len(q[0], q[1]) + len(q[3], q[2])) / 2, h = (len(q[0], q[3]) + len(q[1], q[2])) / 2;
    return h > 0 ? w / h : 0.5;
}

// Rendu deforme : src (design 1080 x H, premultiplie, deja reduit si `scale` = 2) dans un canvas
// RGBA droit de taille cw x ch, ou `quad` est exprime en pixels du canvas.
// Le design est centre horizontalement dans l'ecran ; marges et coins arrondis compris.
struct WarpParams {
    std::array<Pt, 4> quad{};
    int cw = 0, ch = 0;
    double designW = 1080, designH = 2340;   // taille du design en pixels "telephone"
    double srcScale = 2;                      // src = design / srcScale
    double cornerRadius = 0.035;              // fraction de la largeur de l'ecran
    std::uint8_t bg[3] = {12, 12, 14};
};
inline bool warp(const Image& src, const WarpParams& p, std::vector<std::uint8_t>& out) {
    if (!src.ok() || p.cw <= 0 || p.ch <= 0 || p.cw > 4096 || p.ch > 4096) return false;
    M3 toQuad = squareToQuad(p.quad), toSquare{};
    if (!invert(toQuad, toSquare)) return false;
    const double aspect = quadAspect(p.quad);
    const double glassH = p.designH, glassW = std::max(p.designW, glassH * aspect);   // ecran virtuel
    const double off = (glassW - p.designW) / 2, R = p.cornerRadius * glassW;
    out.assign(std::size_t(p.cw) * std::size_t(p.ch) * 4u, 0);
    static const double sub[4][2] = {{0.25, 0.25}, {0.75, 0.25}, {0.25, 0.75}, {0.75, 0.75}};
    for (int y = 0; y < p.ch; ++y) {
        for (int x = 0; x < p.cw; ++x) {
            float acc[4] = {0, 0, 0, 0};
            int inside = 0;
            for (const auto& s : sub) {
                const Pt uv = apply(toSquare, x + s[0], y + s[1]);
                if (!(uv.x >= 0 && uv.x <= 1 && uv.y >= 0 && uv.y <= 1)) continue;
                const double gx = uv.x * glassW, gy = uv.y * glassH;
                // coins arrondis
                const double cx = gx < R ? R - gx : (gx > glassW - R ? gx - (glassW - R) : 0);
                const double cy = gy < R ? R - gy : (gy > glassH - R ? gy - (glassH - R) : 0);
                if (cx > 0 && cy > 0 && cx * cx + cy * cy > R * R) continue;
                float c[4];
                const double dx = gx - off;
                if (dx < 0 || dx >= p.designW) { c[0] = p.bg[0]; c[1] = p.bg[1]; c[2] = p.bg[2]; c[3] = 255; }
                else sample(src, float(dx / p.srcScale - 0.5), float(gy / p.srcScale - 0.5), c);
                for (int k = 0; k < 4; ++k) acc[k] += c[k];
                ++inside;
            }
            if (!inside) continue;
            std::uint8_t* o = &out[(std::size_t(y) * p.cw + x) * 4];
            const float a = acc[3] / 4.f;            // couverture : 0..255
            if (a <= 0.f) continue;
            for (int k = 0; k < 3; ++k) o[k] = std::uint8_t(std::clamp(acc[k] / 4.f * 255.f / a + 0.5f, 0.f, 255.f));
            o[3] = std::uint8_t(std::clamp(a + 0.5f, 0.f, 255.f));
        }
    }
    return true;
}
}
