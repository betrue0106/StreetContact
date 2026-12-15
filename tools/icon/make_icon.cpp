// Fabrique l'icone de l'application (tuile du telephone du jeu) : icon.png 256 x 256.
// Style icone iPhone : carre aux coins arrondis, degrade violet -> rose, bulle de message blanche et coeur.
// Usage : make_icon.exe <sortie.png>
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <cstdio>
#include <string>
#include <vector>
using namespace Gdiplus;
static bool pngClsid(CLSID& out) {
    UINT n = 0, size = 0;
    GetImageEncodersSize(&n, &size);
    if (!size) return false;
    std::vector<unsigned char> buf(size);
    auto* enc = reinterpret_cast<ImageCodecInfo*>(buf.data());
    GetImageEncoders(n, size, enc);
    for (UINT i = 0; i < n; i++)
        if (std::wstring(enc[i].MimeType) == L"image/png") {
            out = enc[i].Clsid;
            return true;
        }
    return false;
}
static void rounded(GraphicsPath& p, float x, float y, float w, float h, float r) {
    const float d = r * 2;
    p.AddArc(x, y, d, d, 180, 90);
    p.AddArc(x + w - d, y, d, d, 270, 90);
    p.AddArc(x + w - d, y + h - d, d, d, 0, 90);
    p.AddArc(x, y + h - d, d, d, 90, 90);
    p.CloseFigure();
}
int wmain(int argc, wchar_t** argv) {
    if (argc < 2) return 1;
    ULONG_PTR token{};
    GdiplusStartupInput input;
    if (GdiplusStartup(&token, &input, nullptr) != Ok) return 2;
    int code = 0;
    {
        constexpr int S = 1024;  // dessine en 1024 puis reduit : bords tres doux
        Bitmap big(S, S, PixelFormat32bppPARGB);
        {
            Graphics g(&big);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
            g.Clear(Color(0, 0, 0, 0));
            // Fond : carre arrondi facon iOS, degrade diagonal.
            GraphicsPath tile;
            rounded(tile, 32, 32, 960, 960, 236);
            LinearGradientBrush bg(PointF(32, 32), PointF(992, 992), Color(255, 124, 77, 255), Color(255, 255, 70, 130));
            bg.SetWrapMode(WrapModeTileFlipXY);
            g.FillPath(&bg, &tile);
            // Reflet doux en haut.
            {
                auto save = g.Save();
                g.SetClip(&tile);
                LinearGradientBrush shine(PointF(0, 20), PointF(0, 560), Color(70, 255, 255, 255), Color(0, 255, 255, 255));
                shine.SetWrapMode(WrapModeTileFlipXY);
                g.FillRectangle(&shine, 32, 32, 960, 520);
                g.Restore(save);
            }
            // Bulle de message blanche avec sa queue en bas a gauche.
            GraphicsPath bubble;
            rounded(bubble, 212, 250, 600, 470, 200);
            GraphicsPath tail;
            tail.AddBezier(PointF(300, 640), PointF(300, 730), PointF(260, 790), PointF(200, 830));
            tail.AddBezier(PointF(200, 830), PointF(330, 825), PointF(420, 780), PointF(470, 700));
            tail.CloseFigure();
            SolidBrush white(Color(255, 255, 255, 255));
            // Ombre legere sous la bulle.
            {
                Matrix m;
                m.Translate(0, 22);
                GraphicsPath sb;
                rounded(sb, 212, 250, 600, 470, 200);
                sb.Transform(&m);
                SolidBrush sh(Color(45, 60, 0, 60));
                g.FillPath(&sh, &sb);
            }
            g.FillPath(&white, &bubble);
            g.FillPath(&white, &tail);
            // Coeur au centre de la bulle, du meme degrade que le fond.
            GraphicsPath heart;
            const float cx = 512, cy = 470, k = 1.0f;
            heart.AddBezier(PointF(cx, cy + 150 * k), PointF(cx - 40 * k, cy + 110 * k), PointF(cx - 175 * k, cy + 30 * k),
                            PointF(cx - 175 * k, cy - 45 * k));
            heart.AddBezier(PointF(cx - 175 * k, cy - 45 * k), PointF(cx - 175 * k, cy - 120 * k),
                            PointF(cx - 115 * k, cy - 160 * k), PointF(cx - 60 * k, cy - 160 * k));
            heart.AddBezier(PointF(cx - 60 * k, cy - 160 * k), PointF(cx - 25 * k, cy - 160 * k), PointF(cx, cy - 135 * k),
                            PointF(cx, cy - 100 * k));
            heart.AddBezier(PointF(cx, cy - 100 * k), PointF(cx, cy - 135 * k), PointF(cx + 25 * k, cy - 160 * k),
                            PointF(cx + 60 * k, cy - 160 * k));
            heart.AddBezier(PointF(cx + 60 * k, cy - 160 * k), PointF(cx + 115 * k, cy - 160 * k),
                            PointF(cx + 175 * k, cy - 120 * k), PointF(cx + 175 * k, cy - 45 * k));
            heart.AddBezier(PointF(cx + 175 * k, cy - 45 * k), PointF(cx + 175 * k, cy + 30 * k),
                            PointF(cx + 40 * k, cy + 110 * k), PointF(cx, cy + 150 * k));
            heart.CloseFigure();
            LinearGradientBrush hb(PointF(cx - 175, cy - 160), PointF(cx + 175, cy + 150), Color(255, 140, 80, 255),
                                   Color(255, 255, 70, 130));
            hb.SetWrapMode(WrapModeTileFlipXY);
            g.FillPath(&hb, &heart);
        }
        Bitmap out(256, 256, PixelFormat32bppARGB);
        {
            Graphics g(&out);
            g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
            g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
            g.Clear(Color(0, 0, 0, 0));
            g.DrawImage(&big, Rect(0, 0, 256, 256), 0, 0, S, S, UnitPixel);
        }
        CLSID id{};
        code = pngClsid(id) && out.Save(argv[1], &id, nullptr) == Ok ? 0 : 3;
    }
    GdiplusShutdown(token);
    return code;
}
