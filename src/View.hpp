#pragma once
#include "App.hpp"
#include "Text.hpp"
#include "Screen.hpp"
#include <windows.h>
#include <objidl.h>
#pragma warning(push)
#pragma warning(disable : 4458)
#include <gdiplus.h>
#pragma warning(pop)
#include <ctime>
#include <iterator>
#include <map>
#include <memory>
#include <cstring>
namespace sc {
struct Entry {
    std::string name, phone, portrait, place;
    long long date{};
    unsigned look{};
    bool operator==(const Entry&) const = default;
};
struct ViewState {
    bool open{}, readOnly{}, confirm{}, sent{}, reply{};
    unsigned count{}, sel{}, button{}, confirmLeft{};  // confirmLeft : secondes avant expiration
    Screen screen{};
    std::array<Entry, 12> rows;
    bool operator==(const ViewState&) const = default;
};
inline ViewState snapshotOf(const App& a, AppMs t) {
    ViewState v;
    v.open = a.open;
    if (!a.open) return v;
    v.count = a.count();
    v.sel = a.sel;
    v.button = a.button;
    v.screen = a.screen;
    v.readOnly = a.readOnly;
    v.confirm = a.confirmDelete;
    v.confirmLeft = a.confirmLeft(t);
    for (unsigned i = 0; i < v.count; i++) {
        const auto& c = a.at(i);
        v.rows[i] = {c.name, c.phone, c.portrait, c.meet.place, c.metAt, c.look};
    }
    if (v.sel < v.count) {
        v.sent = a.at(v.sel).sent;
        v.reply = a.replied(v.sel, t);
    }
    return v;
}
// Le rendu est 100 % procedural (formes et textes GDI+) : aucune image fixe n'est requise.
// Seuls fichiers lus : les portraits photos\<id>.jpg, facultatifs (sans portrait -> pastille de couleur).
// load() ne fait donc que demarrer GDI+ ; status recoit le code GDI+ en cas d'echec.
// Portraits : decodes une seule fois puis gardes en memoire (cache borne, fil de rendu uniquement).
// Le JPEG est recopie dans un bitmap memoire : le fichier n'est pas garde ouvert. Un portrait absent
// n'est pas memorise (il peut arriver plus tard : copie differee de la photo).
struct Assets {
    static constexpr size_t kPortraitCache = 16;
    ULONG_PTR token{};
    std::wstring path;
    mutable std::map<std::string, std::unique_ptr<Gdiplus::Bitmap>> portraits;
    mutable unsigned decoded = 0;  // nombre de JPEG decodes (tests)
    bool load(const std::wstring& dir, int& status) {
        path = dir;
        Gdiplus::GdiplusStartupInput input;
        status = int(Gdiplus::GdiplusStartup(&token, &input, nullptr));
        if (status != Gdiplus::Ok) token = 0;
        return status == Gdiplus::Ok;
    }
    Gdiplus::Bitmap* portrait(const std::string& name) const {
        if (!validPortrait(name)) return nullptr;
        if (auto it = portraits.find(name); it != portraits.end()) return it->second.get();
        Gdiplus::Bitmap file((path + L"\\photos\\" + utf16(name)).c_str());
        if (file.GetLastStatus() != Gdiplus::Ok || !file.GetWidth() || !file.GetHeight()) return nullptr;
        auto copy =
            std::make_unique<Gdiplus::Bitmap>(int(file.GetWidth()), int(file.GetHeight()), PixelFormat32bppPARGB);
        {
            Gdiplus::Graphics g(copy.get());
            if (g.DrawImage(&file, 0, 0, int(file.GetWidth()), int(file.GetHeight())) != Gdiplus::Ok) return nullptr;
        }
        ++decoded;
        if (portraits.size() >= kPortraitCache) portraits.clear();
        return portraits.emplace(name, std::move(copy)).first->second.get();
    }
    static bool validPortrait(const std::string& n) {
        return n.size() > 4 && n.ends_with(".jpg") && validId(n.substr(0, n.size() - 4));
    }
    ~Assets() {
        portraits.clear();
        if (token) Gdiplus::GdiplusShutdown(token);
    }  // bitmaps liberes AVANT l'arret de GDI+
};
namespace glass {
using namespace Gdiplus;
// Palette
constexpr ARGB ink = 0xff162034, muted = 0xff505e72, blue = 0xff1261cd, danger = 0xffba3043, white = 0xffffffff,
               panel = 0xbfffffff, selRow = 0xf9ffffff, row = 0x76ffffff, selBorder = 0xff7fb4fc,
               rowBorder = 0xceffffff, heroFill = 0x955b9ddb;
// La maquette est dessinee en 400 x 728 puis agrandie pour remplir l'image kCanvasW x kCanvasH.
constexpr float kDesignScale = 1.36f;
constexpr ARGB kAvatarColors[] = {0xffbe426d, 0xffbd5e21, 0xff188363, 0xff7752ac, 0xff087992, 0xff3d65bf};
constexpr unsigned kListRows = 6;              // lignes visibles dans la liste
constexpr long long kMaxDate = 32503680000LL;  // 01/01/3000 : au-dela, date jugee invalide
struct Painter {
    Graphics& g;
    void card(int x, int y, int w, int h, int r, ARGB color, ARGB border = 0) {
        int d = r * 2;
        GraphicsPath p;
        p.AddArc(x, y, d, d, 180, 90);
        p.AddArc(x + w - d, y, d, d, 270, 90);
        p.AddArc(x + w - d, y + h - d, d, d, 0, 90);
        p.AddArc(x, y + h - d, d, d, 90, 90);
        p.CloseFigure();
        SolidBrush b(color);
        g.FillPath(&b, &p);
        if (border) {
            Pen pen(border, 1.3f);
            g.DrawPath(&pen, &p);
        }
    }
    void text(std::wstring s, int x, int y, int w, int sz, ARGB color = ink, bool bold = false, bool center = false) {
        Font font(L"Segoe UI", float(sz), bold ? FontStyleBold : FontStyleRegular, UnitPixel);
        SolidBrush b(color);
        StringFormat fmt;
        fmt.SetFormatFlags(StringFormatFlagsNoWrap);
        fmt.SetTrimming(StringTrimmingEllipsisCharacter);
        if (center) fmt.SetAlignment(StringAlignmentCenter);
        g.DrawString(s.c_str(), -1, &font, RectF(float(x), float(y), float(w), float(sz * 2)), &fmt, &b);
    }
    bool photo(const Assets& a, const Entry& e, int x, int y, int w, int h, bool circle) {
        Bitmap* pim = a.portrait(e.portrait);
        if (!pim) return false;
        Bitmap& im = *pim;
        int iw = int(im.GetWidth()), ih = int(im.GetHeight());
        int sw = std::min(iw, ih * w / h), sh = std::min(ih, iw * h / w);
        GraphicsPath p;
        if (circle)
            p.AddEllipse(x, y, w, h);
        else {
            int d = 36;
            p.AddArc(x, y, d, d, 180, 90);
            p.AddArc(x + w - d, y, d, d, 270, 90);
            p.AddArc(x + w - d, y + h - d, d, d, 0, 90);
            p.AddArc(x, y + h - d, d, d, 90, 90);
            p.CloseFigure();
        }
        auto save = g.Save();
        g.SetClip(&p, CombineModeIntersect);
        auto res = g.DrawImage(&im, Rect(x, y, w, h), (iw - sw) / 2, (ih - sh) / 2, sw, sh, UnitPixel);
        g.Restore(save);
        return res == Ok;
    }
    void avatar(const Assets& a, const Entry& e, int x, int y, int n) {
        if (photo(a, e, x, y, n, n, true)) return;
        SolidBrush b(kAvatarColors[e.look % std::size(kAvatarColors)]);
        g.FillEllipse(&b, x, y, n, n);
        text(utf16(e.name).substr(0, 1), x, y + n / 5, n, n * 43 / 100, white, true, true);
    }
    void draw(const Assets& a, const ViewState& v) {
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        g.ScaleTransform(kDesignScale, kDesignScale);
        card(2, 2, 396, 724, 42, 0xe7edf1f8, 0xfaffffff);
        card(7, 7, 386, 714, 38, 0x4effffff, 0x9fffffff);
        card(22, 24, 34, 34, 17, ink);
        text(L"S", 22, 28, 34, 18, 0xffffffff, true, true);
        text(L"StreetContacts", 64, 29, 220, 16, ink, true);
        card(301, 25, 76, 32, 16, 0xbfffffff, 0xffffffff);
        text(std::to_wstring(v.count) + L" / " + std::to_wstring(App::kMax), 301, 30, 76, 15, blue, true, true);
        const auto& e = v.rows[v.sel < App::kMax ? v.sel : 0];
        if (v.screen == Screen::List) {
            text(L"Contacts", 21, 72, 350, 36, ink, true);
            if (!v.count) {
                card(24, 213, 352, 239, 30, 0x9effffff, 0xffffffff);
                card(168, 247, 64, 50, 14, 0xffdce9ff);
                card(185, 241, 30, 14, 6, 0xffdce9ff);
                SolidBrush l(blue);
                g.FillEllipse(&l, 187, 259, 26, 26);
                SolidBrush w(0xffffffff);
                g.FillEllipse(&w, 192, 264, 16, 16);
                text(L"Premier portrait", 26, 320, 348, 24, ink, true, true);
                text(L"Cadre une passante de près,", 22, 363, 356, 17, muted, false, true);
                text(L"prends la photo et confirme avec F2.", 16, 390, 368, 17, muted, false, true);
            }
            unsigned start = v.sel >= kListRows ? v.sel - (kListRows - 1) : 0;
            for (unsigned i = start; i < v.count && i < start + kListRows; ++i) {
                const auto& c = v.rows[i];
                int y = 134 + int(i - start) * 85;
                bool on = i == v.sel;
                card(18, y, 364, 78, 23, on ? selRow : row, on ? selBorder : rowBorder);
                avatar(a, c, 32, y + 12, 54);
                text(utf16(c.name), 99, y + 10, 230, 21, ink, true);
                text(utf16(c.phone), 99, y + 40, 235, 16, muted);
                text(L"›", 340, y + 12, 30, 31, on ? blue : muted);
            }
        } else if (v.screen == Screen::Detail) {
            if (!photo(a, e, 24, 86, 352, 196, false)) card(24, 86, 352, 196, 22, heroFill);
            card(148, 224, 104, 104, 52, 0xffffffff);
            avatar(a, e, 152, 228, 96);
            text(utf16(e.name), 10, 330, 380, 30, ink, true, true);
            text(utf16(e.phone), 10, 373, 380, 18, muted, false, true);
            card(24, 417, 352, 98, 22, 0xbfffffff, 0xffffffff);
            tm t{};
            wchar_t date[64] = L"Date inconnue";
            if (e.date > 0 && e.date < kMaxDate && localtime_s(&t, &e.date) == 0)
                wcsftime(date, 64, L"%d/%m/%Y   ·   %H:%M", &t);
            text(date, 40, 432, 320, 18, ink, true, true);
            text(e.place.empty() ? L"Lieu indisponible" : utf16(e.place), 35, 468, 330, 16, muted, false, true);
            for (int i = 0; i < 2; ++i) {
                bool on = v.button == unsigned(i);
                int y = 539 + i * 63;
                ARGB c = i ? danger : blue;
                card(24, y, 352, 53, 24, on ? c : 0xd9ffffff, white);
                const std::wstring del = v.confirm
                                             ? L"Confirmer la suppression (" + std::to_wstring(v.confirmLeft) + L" s)"
                                             : std::wstring(L"Supprimer le contact");
                text(i ? del : std::wstring(L"Messages"), 24, y + 12, 352, 19, on ? white : c, true, true);
                if (i && v.confirm) {  // barre qui se vide jusqu'a l'expiration
                    const int full = 300, w = int(full * v.confirmLeft / ((App::kConfirmDelay + 999) / 1000));
                    card(50, y + 44, full, 5, 2, 0x55ffffff);
                    if (w > 0) card(50, y + 44, w, 5, 2, white);
                }
            }
        } else {
            avatar(a, e, 163, 85, 74);
            text(utf16(e.name), 12, 165, 376, 25, ink, true, true);
            if (v.sent) {
                card(77, 244, 300, 93, 26, blue);
                text(L"Salut, c’était sympa de", 94, 262, 270, 18, 0xffffffff);
                text(L"te rencontrer !", 94, 290, 270, 18, 0xffffffff);
                if (v.reply) {
                    text(L"Lu", 328, 344, 45, 14, muted);
                    card(22, 386, 296, 93, 26, 0xf9ffffff, 0xffffffff);
                    text(L"Haha oui, moi aussi !", 41, 403, 260, 18);
                    text(L"À bientôt.", 41, 431, 260, 18);
                }
            } else {
                text(L"Salut, c’était sympa de te rencontrer !", 12, 524, 376, 17, muted, false, true);
                card(24, 576, 352, 57, 26, blue);
                text(L"Envoyer", 24, 591, 352, 19, 0xffffffff, true, true);
            }
        }
        const wchar_t* hint = v.readOnly                   ? L"Lecture seule      ← →   Contact"
                              : v.screen == Screen::Detail ? L"← →   Contact      ↑ ↓   Choisir      Entrée   Valider"
                                                           : L"↑ ↓   Parcourir      Entrée   Valider      Retour";
        text(hint, 12, 676, 376, 15, muted, false, true);
    }
};
inline bool render(const Assets& a, const ViewState& v, std::vector<unsigned char>& out) {
    out.assign(size_t(kCanvasW) * kCanvasH * 4, 0);
    Bitmap bm(kCanvasW, kCanvasH, kCanvasW * 4, PixelFormat32bppARGB, out.data());
    {
        Graphics g(&bm);
        Painter{g}.draw(a, v);
    }
    for (size_t i = 0; i < out.size(); i += 4) std::swap(out[i], out[i + 2]);
    return true;
}
}  // namespace glass
}  // namespace sc
