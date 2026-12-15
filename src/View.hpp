#pragma once
#include "App.hpp"
#include "Text.hpp"
#include "Screen.hpp"
#include "Loc.hpp"
#include <windows.h>
#include <objidl.h>
#pragma warning(push)
#pragma warning(disable : 4458)
#include <gdiplus.h>
#pragma warning(pop)
#include <algorithm>
#include <cstddef>
#include <ctime>
#include <iterator>
#include <map>
#include <memory>
#include <cstring>
#include <utility>
#include <vector>
namespace sc {
struct Entry {
    std::string name, phone, portrait;
    long long date{};
    unsigned look{};
    int heightCm{};            // taille lue dans le jeu, 0 si inconnue
    std::uint32_t character{}; // caractere du jeu, 0 si inconnu
    bool operator==(const Entry&) const = default;
};
struct Bubble {
    bool mine{};
    std::string body;
    bool operator==(const Bubble&) const = default;
};
struct ViewState {
    std::array<Bubble, App::kThreadRows> thread{};
    std::size_t bubbles{}, lastMessage{}, totalMessages{};
    bool open{}, readOnly{}, confirm{}, sent{}, reply{};
    unsigned count{}, sel{}, button{}, confirmLeft{};  // confirmLeft : secondes avant expiration
    Screen screen{};
    App::Actions actions{};
    App::ThreadAction threadAction{};
    std::size_t rowsShown = App::kThreadRows;
    int homeSeconds=0;
    bool typing=false;
    bool available=false;    // elle a dit qu'elle etait dispo
    bool firstContact=true;  // aucun message envoye : "Contacter" envoie le message de la rencontre
    bool homeReady=false;    // domicile enregistre
    unsigned pick=0;         // rendez-vous : 0 maintenant, 1 a la maison
    int clock=-1;            // heure du jeu (minutes), -1 si illisible
    int appointment = -1;
    invite::Status invite{};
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
    v.actions = a.actions();
    v.screen = a.screen;
    v.readOnly = a.readOnly;
    v.confirm = a.confirmDelete;
    v.confirmLeft = a.confirmLeft(t);
    v.homeReady = a.hasHome;
    v.clock = a.gameMinute ? *a.gameMinute : -1;
    for (unsigned i = 0; i < v.count; i++) {
        const auto& c = a.at(i);
        v.rows[i] = {c.name, c.phone, c.portrait, c.metAt, c.look, c.meet.heightCm, c.meet.character};
    }
    if (v.sel < v.count) {
        const auto& c = a.at(v.sel);
        v.sent = c.sent;
        v.reply = a.replied(v.sel, t);
        v.typing = !a.readOnly && c.pendingReply.typing(t);
        v.available = c.available;
        v.firstContact = std::none_of(c.messages.begin(), c.messages.end(), [](const Message& m) { return m.mine; });
        v.invite = a.inviteStatus(v.sel);
        v.appointment = a.appointment(v.sel);
        v.homeSeconds=a.homeSeconds[v.sel];
        if (a.screen == Screen::Thread) {
            v.threadAction = a.threadAction();
            v.rowsShown = a.threadRows();
            if (v.threadAction == App::ThreadAction::Invite) v.pick = a.pick;
            const auto& messages = c.messages;
            v.totalMessages = a.visibleMessages(t);
            const auto maxOffset = v.totalMessages > v.rowsShown ? v.totalMessages - v.rowsShown : 0;
            v.lastMessage = v.totalMessages - (std::min)(a.threadOffset, maxOffset);
            v.bubbles = (std::min)(v.lastMessage, v.rowsShown);
            for (std::size_t i = 0; i < v.bubbles; ++i) {
                const auto& msg = messages[v.lastMessage - v.bubbles + i];
                v.thread[i] = {msg.mine, msg.text};
            }
        }
    }
    return v;
}
// Le rendu est 100 % procedural (formes et textes GDI+) : aucune image fixe n'est requise.
// Seuls fichiers lus : les portraits photos\<id>.jpg, facultatifs (sans portrait -> pastille de couleur).
// load() ne fait donc que demarrer GDI+ ; status recoit le code GDI+ en cas d'echec.
// Portraits : decodes une seule fois puis gardes en memoire (cache borne, fil de rendu uniquement).
// Le JPEG est recopie dans un bitmap memoire : le fichier n'est pas garde ouvert. Un portrait absent
// n'est pas memorise (il peut arriver plus tard : copie differee de la photo).
namespace glass {
// Inter (licence OFL, fournie dans plugins\StreetContacts\fonts) : la plus proche de la police d'Apple.
inline const Gdiplus::FontCollection*& interFonts() {
    static const Gdiplus::FontCollection* fonts = nullptr;
    return fonts;
}
}  // namespace glass
struct Assets {
    static constexpr size_t kPortraitCache = 16;
    ULONG_PTR token{};
    std::wstring path;
    mutable std::map<std::string, std::unique_ptr<Gdiplus::Bitmap>> portraits;
    mutable unsigned decoded = 0;  // nombre de JPEG decodes (tests)
    std::unique_ptr<Gdiplus::PrivateFontCollection> fonts;
    unsigned fontFiles = 0;
    bool load(const std::wstring& dir, int& status) {
        path = dir;
        Gdiplus::GdiplusStartupInput input;
        status = int(Gdiplus::GdiplusStartup(&token, &input, nullptr));
        if (status != Gdiplus::Ok) token = 0;
        if (status == Gdiplus::Ok) loadFonts(dir + L"\\fonts");
        return status == Gdiplus::Ok;
    }
    // Polices du mod (facultatives) : chargees une fois ; absentes = police du systeme.
    unsigned loadFonts(const std::wstring& dir) {
        if (!token || fonts) return fontFiles;
        auto c = std::make_unique<Gdiplus::PrivateFontCollection>();
        for (const wchar_t* f : {L"Inter-Regular.ttf", L"Inter-SemiBold.ttf", L"InterDisplay-SemiBold.ttf",
                                 L"InterDisplay-Bold.ttf"})
            if (c->AddFontFile((dir + L"\\" + f).c_str()) == Gdiplus::Ok) ++fontFiles;
        if (fontFiles == 4) {
            fonts = std::move(c);
            glass::interFonts() = fonts.get();
        } else
            fontFiles = 0;
        return fontFiles;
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
        if (fonts) glass::interFonts() = nullptr;
        fonts.reset();
        if (token) Gdiplus::GdiplusShutdown(token);
    }  // bitmaps liberes AVANT l'arret de GDI+
};
namespace glass {
using namespace Gdiplus;
// Palette sombre facon iPhone (mode sombre d'iOS) : fond noir, cartes gris anthracite, couleurs systeme vives.
// Theme 5.5.16 : verre noir brillant teinte violet, accent violet vif du logo (7C4DFF -> FF4682).
constexpr ARGB ink = 0xfff8f6ff, muted = 0xffaaa3c4, faint = 0xff5d5873, blue = 0xffa47bff, green = 0xff34d399,
               orange = 0xffffa94d, danger = 0xffff5a6e, white = 0xffffffff, page = 0xff100e18, card = 0x1cffffff,
               line = 0x2effffff, herBubble = 0x26ffffff, selRow = 0x4a7c4dff, bezel = 0xff050508,
               rim = 0xff4a4458, header = 0x14ffffff;
// Degrade des boutons et de mes bulles : violet du logo vers magenta.
constexpr ARGB violetA = 0xff7c4dff, violetB = 0xffd14be0, dangerA = 0xffff4d6d, dangerB = 0xffff7a45;
constexpr ARGB bgTop = 0xff261d3d, bgMid = 0xff151221, bgBottom = 0xff0b0a10;
// La maquette est dessinee en 400 x 728 puis agrandie pour remplir l'image kCanvasW x kCanvasH.
constexpr float kDesignScale = 1.36f;
constexpr ARGB kAvatarColors[] = {0xffd9486f, 0xffd96b25, 0xff1a9470, 0xff8459c0, 0xff0a8aa6, 0xff4470d6};
constexpr unsigned kListRows = 7;              // lignes visibles dans la liste
constexpr long long kMaxDate = 32503680000LL;  // 01/01/3000 : au-dela, date jugee invalide
// Police : Segoe UI ; texte chinois, japonais ou coreen -> premiere police CJK installee (GDI+ ne fait pas de
// substitution glyphe par glyphe). Les emoji s'affichent en monochrome, ou en carre si la police ne les a pas.
inline bool needsCjk(const std::wstring& s) {
    for (const wchar_t c : s)
        if ((c >= 0x2E80 && c <= 0x9FFF) || (c >= 0xAC00 && c <= 0xD7AF) || (c >= 0xF900 && c <= 0xFAFF) ||
            (c >= 0xFF00 && c <= 0xFFEF))
            return true;
    return false;
}
inline const wchar_t* fontFor(const std::wstring& s) {
    if (!needsCjk(s)) return L"Segoe UI";
    static const wchar_t* const cjk = [] {
        for (const wchar_t* n : {L"Yu Gothic UI", L"Meiryo UI", L"Microsoft YaHei UI", L"Malgun Gothic"})
            if (FontFamily(n).IsAvailable()) return n;
        return L"Segoe UI";
    }();
    return cjk;
}
// Police facon Apple : Segoe UI Variable (Windows 11, la plus proche de San Francisco), sinon Segoe UI.
// Display pour les grands textes, Text pour le reste, comme sur l'iPhone.
struct Face {
    const wchar_t* name;
    INT style;
    const FontCollection* collection = nullptr;  // police fournie avec le mod (Inter), sinon police du systeme
};
inline bool interHas(const wchar_t* family, INT style = FontStyleRegular) {
    const auto* c = interFonts();
    if (!c) return false;
    FontFamily f(family, c);
    return f.GetLastStatus() == Ok && f.IsStyleAvailable(style);
}
inline Face faceFor(const std::wstring& s, float sz, int weight) {
    if (needsCjk(s)) return {fontFor(s), weight ? FontStyleBold : FontStyleRegular};
    static const bool inter = interHas(L"Inter") && interHas(L"Inter SemiBold") && interHas(L"Inter Display SemiBold") &&
                              interHas(L"Inter Display", FontStyleBold);
    if (inter) {
        const bool big = sz >= 20;
        if (weight == 2) return {L"Inter Display", FontStyleBold, interFonts()};
        if (weight == 1) return {big ? L"Inter Display SemiBold" : L"Inter SemiBold", FontStyleRegular, interFonts()};
        return {L"Inter", FontStyleRegular, interFonts()};
    }
    static const bool modern = FontFamily(L"Segoe UI Variable Text").IsAvailable() &&
                               FontFamily(L"Segoe UI Variable Text Semibold").IsAvailable();
    static const bool displaySemi = modern && FontFamily(L"Segoe UI Variable Display Semib").IsAvailable();
    static const bool displayBold = modern && FontFamily(L"Segoe UI Variable Display").IsStyleAvailable(FontStyleBold);
    if (!modern) return {weight == 1 ? L"Segoe UI Semibold" : L"Segoe UI", weight == 2 ? FontStyleBold : FontStyleRegular};
    const bool big = sz >= 20;
    if (weight == 2) {
        if (displayBold) return {L"Segoe UI Variable Display", FontStyleBold};
        return {displaySemi ? L"Segoe UI Variable Display Semib" : L"Segoe UI Variable Text Semibold", FontStyleRegular};
    }
    if (weight == 1)
        return {big && displaySemi ? L"Segoe UI Variable Display Semib" : L"Segoe UI Variable Text Semibold",
                FontStyleRegular};
    return {big ? L"Segoe UI Variable Display" : L"Segoe UI Variable Text", FontStyleRegular};
}
// Pictogrammes : police d'icones de Windows (Fluent sous Windows 11, MDL2 sinon), memes codes.
inline const wchar_t* iconFont() {
    static const wchar_t* const f = []() -> const wchar_t* {
        for (const wchar_t* n : {L"Segoe Fluent Icons", L"Segoe MDL2 Assets"})
            if (FontFamily(n).IsAvailable()) return n;
        return nullptr;
    }();
    return f;
}
namespace icon {
constexpr wchar_t chat = 0xE8BD, trash = 0xE74D, home = 0xE80F, pin = 0xE81D, send = 0xE724, back = 0xE76B,
                  next = 0xE76C, camera = 0xE722, walk = 0xE805, stop = 0xE769, close = 0xE711, calendar = 0xE787,
                  signal = 0xE8EA, battery = 0xE83F;
}
// Statut de l'invitation pour la fiche courante (pastille sous le nom).
inline std::wstring statusLine(const ViewState& v) {
    using S = invite::Status;
    if (v.typing) return wtr("invite.status.typing");
    if (v.homeSeconds>0) {
        char remaining[16]{};
        std::snprintf(remaining,sizeof remaining,"%02d:%02d",v.homeSeconds/60,v.homeSeconds%60);
        return utf16(trf(v.invite==S::Checking ? "home.grace" : "home.timer",remaining));
    }
    switch (v.invite) {
    case S::None: return v.available ? wtr("invite.status.available") : std::wstring{};
    case S::Sent: return wtr("invite.status.sent");
    case S::Scheduled: return utf16(trf("invite.status.at", gameClock(v.appointment).c_str()));
    case S::Checking: return wtr("invite.status.checking");
    case S::Coming: return wtr("meet.coming");
    case S::Together: return wtr("meet.near");
    case S::Declined: return wtr("invite.status.declined");
    case S::Cancelled: return wtr("invite.status.cancelled");
    case S::Ended: return wtr("meet.ended");
    case S::Failed: return wtr("meet.failed");
    }
    return {};
}
// Caractere du jeu en clair (seul "timid" est identifie avec certitude ; tout autre caractere connu
// n'est pas timide, d'ou "Sure d'elle").
inline std::wstring characterLabel(std::uint32_t c) {
    if (!c) return {};
    return wtr(c == dialogue::kTimid ? "character.timid" : c == dialogue::kAggressive ? "character.fiery"
                                                                                       : "character.confident");
}
inline std::wstring heightLabel(int cm) {
    if (cm <= 0) return {};
    return utf16(trf("detail.height.value", unsigned(cm / 100), unsigned(cm % 100)));
}
// Couleur du statut : vert quand elle est dispo, en chemin ou avec toi ; rouge en cas d'echec.
inline ARGB statusColor(const ViewState& v) {
    using S = invite::Status;
    if (v.typing) return muted;
    switch (v.invite) {
    case S::None:
    case S::Coming:
    case S::Together: return green;
    case S::Declined:
    case S::Failed: return danger;
    default: return blue;
    }
}
// Les photos du jeu (960 x 536) ont des bandes floues a gauche et a droite : seul le carre central est net.
// sharpCrop y decoupe le cadre voulu (proportions w:h), centre en largeur, a la hauteur fy (0 haut, 1 bas).
inline RectF sharpCrop(int iw, int ih, float w, float h, float zoom, float fy) {
    const float side = float((std::min)(iw, ih));
    const float sx = (float(iw) - side) / 2, sy = (float(ih) - side) / 2;
    float cw = side * zoom, ch = cw * h / w;
    if (ch > side) {
        ch = side;
        cw = ch * w / h;
    }
    const float cx = sx + (side - cw) / 2;
    const float cy = std::clamp(sy + side * fy - ch / 2, sy, sy + side - ch);
    return {cx, cy, cw, ch};
}
struct Painter {
    Graphics& g;
    static void rounded(GraphicsPath& p, float x, float y, float w, float h, float r) {
        r = (std::min)({r, w / 2, h / 2});
        const float d = r * 2;
        if (d <= 0) {
            p.AddRectangle(RectF(x, y, w, h));
            return;
        }
        p.AddArc(x, y, d, d, 180, 90);
        p.AddArc(x + w - d, y, d, d, 270, 90);
        p.AddArc(x + w - d, y + h - d, d, d, 0, 90);
        p.AddArc(x, y + h - d, d, d, 90, 90);
        p.CloseFigure();
    }
    void box(float x, float y, float w, float h, float r, ARGB color, ARGB border = 0, float bw = 1.2f) {
        GraphicsPath p;
        rounded(p, x, y, w, h, r);
        SolidBrush b(color);
        g.FillPath(&b, &p);
        if (border) {
            Pen pen(border, bw);
            g.DrawPath(&pen, &p);
        }
    }
    // Fond "verre noir" : degrade violet-graphite, halo violet en haut, reflet diagonal discret.
    void backdrop() {
        GraphicsPath p;
        rounded(p, 7, 7, 386, 714, 51);
        auto save = g.Save();
        g.SetClip(&p, CombineModeIntersect);
        {
            LinearGradientBrush b(RectF(0, 6, 400, 716), Color(bgTop), Color(bgBottom), LinearGradientModeVertical);
            const Color cs[3] = {Color(bgTop), Color(bgMid), Color(bgBottom)};
            const REAL pos[3] = {0.f, .45f, 1.f};
            b.SetInterpolationColors(cs, pos, 3);
            g.FillRectangle(&b, 0.f, 0.f, 400.f, 728.f);
        }
        glow(330, 40, 260, 0x667c4dff);   // halo violet en haut a droite
        glow(40, 700, 220, 0x33d14be0);   // reflet magenta en bas a gauche
        {  // reflet de verre : s'efface progressivement, sans bord visible
            LinearGradientBrush sheen(PointF(0, -1), PointF(0, 301), Color(0x10ffffff), Color(0x00ffffff));
            sheen.SetWrapMode(WrapModeTileFlipXY);
            g.FillRectangle(&sheen, 0.f, 0.f, 400.f, 300.f);
        }
        g.Restore(save);
    }
    void glow(float cx, float cy, float r, ARGB c) {
        GraphicsPath e;
        e.AddEllipse(cx - r, cy - r, r * 2, r * 2);
        PathGradientBrush b(&e);
        b.SetCenterColor(Color(c));
        Color edge(c & 0x00ffffff);
        INT n = 1;
        b.SetSurroundColors(&edge, &n);
        g.FillPath(&b, &e);
    }
    // Couleur du fond a une hauteur donnee (pour fondre la photo dans le fond).
    static ARGB backdropAt(float y) {
        const float t = std::clamp((y - 7.f) / 714.f, 0.f, 1.f);
        const auto mix = [](ARGB a, ARGB b, float k) {
            ARGB out = 0xff000000;
            for (int sh : {16, 8, 0}) {
                const float va = float((a >> sh) & 255), vb = float((b >> sh) & 255);
                out |= ARGB(va + (vb - va) * k + .5f) << sh;
            }
            return out;
        };
        return t < .45f ? mix(bgTop, bgMid, t / .45f) : mix(bgMid, bgBottom, (t - .45f) / .55f);
    }
    // Carte en verre : voile blanc translucide, liseré clair et reflet en haut.
    void glassCard(float x, float y, float w, float h, float r, bool selected = false) {
        GraphicsPath p;
        rounded(p, x, y, w, h, r);
        SolidBrush fill(selected ? selRow : card);
        g.FillPath(&fill, &p);
        {
            const float sh = std::min(h, 40.f);
            LinearGradientBrush shine(PointF(0, y - 1), PointF(0, y + sh + 1), Color(0x16ffffff), Color(0x00ffffff));
            shine.SetWrapMode(WrapModeTileFlipXY);
            auto save = g.Save();
            g.SetClip(&p, CombineModeIntersect);
            g.FillRectangle(&shine, x, y, w, sh);
            g.Restore(save);
        }
        LinearGradientBrush edge(PointF(0, y - 1), PointF(0, y + h + 1), Color(selected ? 0x99b794ff : 0x40ffffff),
                                 Color(selected ? 0x55b794ff : 0x10ffffff));
        edge.SetWrapMode(WrapModeTileFlipXY);
        Pen pen(&edge, 1.f);
        g.DrawPath(&pen, &p);
    }
    // Surface lumineuse des boutons actifs : degrade, reflet en haut et halo colore dessous.
    void gradientBox(float x, float y, float w, float h, float r, ARGB a, ARGB b) {
        for (int i = 3; i >= 1; --i) {
            const float k = float(i) * 2.5f;
            box(x + 6 - k * .3f, y + 6, w - 12 + k * .6f, h + k * .6f, r + k, (a & 0x00ffffff) | 0x14000000);
        }
        GraphicsPath p;
        rounded(p, x, y, w, h, r);
        LinearGradientBrush fill(PointF(x - 1, y), PointF(x + w + 1, y + h), Color(a), Color(b));
        fill.SetWrapMode(WrapModeTileFlipXY);
        g.FillPath(&fill, &p);
        LinearGradientBrush shine(PointF(0, y - 1), PointF(0, y + h * .55f), Color(0x38ffffff), Color(0x00ffffff));
        shine.SetWrapMode(WrapModeTileFlipXY);
        auto save = g.Save();
        g.SetClip(&p, CombineModeIntersect);
        g.FillRectangle(&shine, x, y, w, h * .55f);
        g.Restore(save);
        Pen pen(Color(0x40ffffff), 1.f);
        g.DrawPath(&pen, &p);
    }
    void dot(float x, float y, float d, ARGB color) {
        SolidBrush b(color);
        g.FillEllipse(&b, x, y, d, d);
    }
    // Ombre douce sous une carte (trois couches tres legeres).
    void shadow(float x, float y, float w, float h, float r) {
        for (int i = 3; i >= 1; --i) {
            const float k = float(i);
            box(x - k * .5f, y + k * 1.2f, w + k, h + k * .8f, r + k, 0x08000000);
        }
    }
    void text(const std::wstring& s, float x, float y, float w, float sz, ARGB color = ink, int weight = 0,
              int align = 0) {
        // weight : 0 normal, 1 demi-gras, 2 gras ; align : 0 gauche, 1 centre, 2 droite
        const Face f = faceFor(s, sz, weight);
        Font font(f.name, sz, f.style, UnitPixel, f.collection);
        SolidBrush b(color);
        StringFormat fmt;
        fmt.SetFormatFlags(StringFormatFlagsNoWrap);
        fmt.SetTrimming(StringTrimmingEllipsisCharacter);
        fmt.SetAlignment(align == 1 ? StringAlignmentCenter : align == 2 ? StringAlignmentFar : StringAlignmentNear);
        g.DrawString(s.c_str(), -1, &font, RectF(x, y, w, sz * 1.7f), &fmt, &b);
    }
    // Texte jamais coupe ("...") : la taille diminue jusqu'a ce qu'il tienne (12 px au minimum).
    void fitText(const std::wstring& s, float x, float y, float w, float sz, ARGB color, int weight) {
        float size = sz;
        for (; size > 12.f; size -= .5f) {
            const Face f = faceFor(s, size, weight);
            Font font(f.name, size, f.style, UnitPixel, f.collection);
            RectF box;
            g.MeasureString(s.c_str(), -1, &font, PointF(0, 0), &box);
            if (box.Width <= w) break;
        }
        text(s, x, y + (sz - size) * .6f, w + 8, size, color, weight);
    }
    void glyph(wchar_t c, float cx, float cy, float sz, ARGB color) {
        const wchar_t* f = iconFont();
        if (!f) return;
        Font font(f, sz, FontStyleRegular, UnitPixel);
        SolidBrush b(color);
        StringFormat fmt;
        fmt.SetAlignment(StringAlignmentCenter);
        fmt.SetLineAlignment(StringAlignmentCenter);
        const wchar_t s[2] = {c, 0};
        g.DrawString(s, 1, &font, RectF(cx - sz, cy - sz, sz * 2, sz * 2), &fmt, &b);
    }
    bool photo(const Assets& a, const Entry& e, float x, float y, float w, float h, float zoom, float fy,
               GraphicsPath* clip) {
        Bitmap* im = a.portrait(e.portrait);
        if (!im) return false;
        const RectF src = sharpCrop(int(im->GetWidth()), int(im->GetHeight()), w, h, zoom, fy);
        auto save = g.Save();
        if (clip) g.SetClip(clip, CombineModeIntersect);
        ImageAttributes attr;
        attr.SetWrapMode(WrapModeTileFlipXY);  // bords nets, sans liseré gris
        const auto res = g.DrawImage(im, RectF(x, y, w, h), src.X, src.Y, src.Width, src.Height, UnitPixel, &attr);
        g.Restore(save);
        return res == Ok;
    }
    void avatar(const Assets& a, const Entry& e, float x, float y, float n) {
        GraphicsPath circle;
        circle.AddEllipse(x, y, n, n);
        if (photo(a, e, x, y, n, n, .5f, .47f, &circle)) return;
        const ARGB c = kAvatarColors[e.look % std::size(kAvatarColors)];
        LinearGradientBrush b(PointF(x, y - 2), PointF(x, y + n + 2), Color(c), Color((c & 0x00ffffff) | 0xb0000000));
        b.SetWrapMode(WrapModeTileFlipXY);
        g.FillEllipse(&b, x, y, n, n);
        text(utf16(e.name).substr(0, 1), x, y + n * .2f, n, n * .44f, white, 1, 1);
    }
    // Barre d'etat de l'iPhone : heure du jeu, ilot, reseau et batterie.
    void statusBar(const ViewState& v, ARGB color) {
        if (v.clock >= 0) text(utf16(gameClock(v.clock)), 30, 19, 80, 15.5f, color, 1, 1);
        box(150, 17, 100, 29, 14.5f, bezel);
        for (int i = 0; i < 4; ++i) {  // reseau : quatre barres
            const float h = 4.5f + float(i) * 2.5f;
            box(304 + float(i) * 5.5f, 37 - h, 3.6f, h, 1.f, color);
        }
        box(334, 26, 25, 12.5f, 3.5f, 0, color, 1.1f);  // batterie
        box(336.5f, 28.5f, 17, 7.5f, 1.8f, color);
        box(360, 30, 1.8f, 4.5f, .9f, color);
    }
    void hint(const char*) {}  // aides clavier retirees : le joueur utilise la manette
    // Bouton pleine largeur : blanc a texte colore, ou plein de couleur quand il est selectionne.
    void button(float y, float h, const std::wstring& label, wchar_t ic, ARGB c, bool on, bool chevron = true) {
        if (on)
            c == danger ? gradientBox(24, y, 352, h, h / 2, dangerA, dangerB)
                        : c == blue ? gradientBox(24, y, 352, h, h / 2, violetA, violetB)
                                    : gradientBox(24, y, 352, h, h / 2, c, (c & 0x00ffffff) | 0xc0000000);
        else
            glassCard(24, y, 352, h, h / 2);
        const ARGB fg = on ? white : c;
        if (ic) glyph(ic, 58, y + h / 2, 17, fg);
        text(label, 80, y + h / 2 - 13, 262, 17.5f, fg, 1);
        if (on && chevron) glyph(icon::next, 352, y + h / 2, 12, 0xd0ffffff);
    }
    void list(const Assets& a, const ViewState& v) {
        backdrop();
        statusBar(v, ink);
        text(wtr("list.title"), 22, 54, 260, 33, ink, 2);
        if (v.count)
            text(std::to_wstring(v.count) + L" / " + std::to_wstring(App::kMax), 250, 70, 128, 15, muted, 1, 2);
        if (!v.count) {
            glassCard(158, 214, 84, 84, 42, true);
            glyph(icon::camera, 200, 256, 34, blue);
            text(wtr("list.empty.title"), 20, 320, 360, 23, ink, 2, 1);
            text(wtr("list.empty.line1"), 20, 362, 360, 16.5f, muted, 0, 1);
            text(wtr("list.empty.line2"), 20, 388, 360, 16.5f, muted, 0, 1);
            hint("hint.list");
            return;
        }
        const unsigned start = v.sel >= kListRows ? v.sel - (kListRows - 1) : 0;
        const unsigned shown = (std::min)(v.count - start, kListRows);
        constexpr float top = 112, rowH = 74;
        shadow(16, top, 368, rowH * float(shown), 16);
        glassCard(16, top, 368, rowH * float(shown), 18);
        Pen sep(line, 1.f);
        for (unsigned r = 0; r < shown; ++r) {
            const unsigned i = start + r;
            const auto& c = v.rows[i];
            const float y = top + float(r) * rowH;
            const bool on = i == v.sel;
            if (on) glassCard(20, y + 4, 360, rowH - 8, 14, true);
            avatar(a, c, 30, y + 11, 52);
            text(utf16(c.name), 96, y + 12, 230, 19, ink, 1);
            text(utf16(c.phone), 96, y + 40, 230, 14.5f, muted);
            glyph(icon::next, 360, y + rowH / 2, 13, on ? blue : faint);
            if (r + 1 < shown) g.DrawLine(&sep, 96.f, y + rowH, 384.f, y + rowH);
        }
        if (v.count > kListRows) {  // ascenseur discret
            const float h = rowH * float(shown), bar = h * float(kListRows) / float(v.count);
            const float y = top + (h - bar) * float(start) / float(v.count - kListRows);
            box(387, y + 8, 3, bar - 16, 1.5f, 0x55ffffff);
        }
        hint(v.readOnly ? "hint.readonly" : "hint.list");
    }
    void detail(const Assets& a, const ViewState& v, const Entry& e) {
        backdrop();
        // Affiche de contact : photo nette en haut, nom par-dessus (comme sur l'iPhone).
        constexpr float px = 7, py = 7, pw = 386, ph = 356;
        GraphicsPath poster;
        poster.AddArc(px, py, 102.f, 102.f, 180, 90);
        poster.AddArc(px + pw - 102, py, 102.f, 102.f, 270, 90);
        poster.AddLine(px + pw, py + 51, px + pw, py + ph);
        poster.AddLine(px + pw, py + ph, px, py + ph);
        poster.CloseFigure();
        if (!photo(a, e, px, py, pw, ph, .94f, .5f, &poster)) {
            const ARGB c = kAvatarColors[e.look % std::size(kAvatarColors)];
            LinearGradientBrush b(PointF(0, py - 4), PointF(0, py + ph + 4), Color(c), Color(backdropAt(py + ph)));
            b.SetWrapMode(WrapModeTileFlipXY);
            g.FillPath(&b, &poster);
            text(utf16(e.name).substr(0, 1), px, 96, pw, 120, 0xe6ffffff, 1, 1);
        }
        {
            auto save = g.Save();
            g.SetClip(&poster, CombineModeIntersect);
            // Degrades un peu plus longs que la zone peinte : aucun liseré a leurs bords.
            LinearGradientBrush top(PointF(0, py - 4), PointF(0, py + 100), Color(0x78000000), Color(0x00000000));
            top.SetWrapMode(WrapModeTileFlipXY);
            g.FillRectangle(&top, px, py, pw, 94.f);
            LinearGradientBrush shade(PointF(0, py + ph - 200), PointF(0, py + ph + 4),
                                      Color(backdropAt(py + ph) & 0x00ffffff), Color(backdropAt(py + ph)));  // la photo se fond dans le verre noir
            shade.SetWrapMode(WrapModeTileFlipXY);
            g.FillRectangle(&shade, px, py + ph - 196, pw, 197.f);
            g.Restore(save);
        }
        statusBar(v, white);
        box(22, 58, 38, 38, 19, 0x55000000);
        glyph(icon::back, 41, 77, 15, white);
        text(utf16(e.name), 20, 252, 360, 36, white, 2, 1);
        if (const auto status = statusLine(v); !status.empty()) {
            const Face face = faceFor(status, 14.5f, 1);
            Font f(face.name, 14.5f, face.style, UnitPixel, face.collection);
            RectF m;
            g.MeasureString(status.c_str(), -1, &f, PointF(0, 0), &m);
            const float w = (std::min)(m.Width + 42, 340.f), x = 200 - w / 2;
            box(x, 308, w, 32, 16, 0x70000000);
            dot(x + 14, 319, 10, statusColor(v));
            text(status, x + 30, 312, w - 36, 14.5f, white, 1);
        } else {
            text(utf16(e.phone), 20, 308, 360, 17, 0xe0ffffff, 0, 1);
        }
        // Date de la rencontre (formats de la langue choisie).
        tm t{};
        char date[64] = {}, hour[64] = {};
        const bool dated = e.date > 0 && e.date < kMaxDate && localtime_s(&t, &e.date) == 0 &&
                           std::strftime(date, sizeof date, tr("detail.date.strftime").c_str(), &t) > 0 &&
                           std::strftime(hour, sizeof hour, tr("detail.time.strftime").c_str(), &t) > 0;
        glassCard(24, 372, 352, 46, 16);
        glyph(icon::calendar, 50, 395, 15, muted);
        text(dated ? utf16(trf("detail.met", date, hour)) : wtr("detail.date.unknown"), 72, 381, 296, 15.5f, ink);
        // Taille et caractere lus dans le jeu (absents pour une fiche plus ancienne).
        const auto height = heightLabel(e.heightCm), character = characterLabel(e.character);
        float buttonsTop = 432;
        if (!height.empty() || !character.empty()) {
            const std::pair<const char*, std::wstring> tiles[] = {{"detail.height", height}, {"detail.character", character}};
            for (int i = 0; i < 2; ++i) {
                const float x = 24 + float(i) * 180;
                glassCard(x, 426, 172, 58, 16);
                text(wtr(tiles[i].first), x + 16, 433, 140, 12.5f, muted, 1);
                fitText(tiles[i].second.empty() ? L"—" : tiles[i].second, x + 16, 451, 148, 17, ink, 1);
            }
            buttonsTop = 496;
        }
        using Actions = App::Actions;
        const bool meeting = v.actions == Actions::Walking || v.actions == Actions::Waiting;
        const int count = meeting ? 3 : v.actions == Actions::Ending ? 1 : 2;
        for (int i = 0; i < count; ++i) {
            const bool on = v.button == unsigned(i);
            const float y = buttonsTop + float(i) * 60;
            if (i == 0) {
                button(y, 52, wtr("detail.messages"), icon::chat, blue, on);
            } else if (meeting && i == 1) {
                const bool waiting = v.actions == Actions::Waiting;
                button(y, 52, wtr(waiting ? "meet.follow" : "meet.wait"), waiting ? icon::walk : icon::stop,
                       blue, on);
            } else if (meeting) {
                button(y, 52, wtr("meet.end"), icon::close, danger, on);
            } else {
                button(y, 52, wtr(v.confirm ? "detail.confirm" : "detail.delete"), icon::trash, danger, on, !v.confirm);
                if (v.confirm) {  // compteur de 3 s : simple pastille ronde a droite, sans barre
                    const float cx = 344, cy = y + 26;
                    box(cx - 15, cy - 15, 30, 30, 15, on ? 0x40ffffff : 0x30ff5a6e);
                    text(std::to_wstring(v.confirmLeft), cx - 15, cy - 10.5f, 30, 15, on ? white : danger, 1, 1);
                }
            }
        }
        hint(v.readOnly ? "hint.readonly" : "hint.detail");
    }
    // Bulles facon iMessage : largeur ajustee au texte, ancrees en bas, la plus recente en dernier.
    void bubbles(const ViewState& v, float top, float bottom) {
        StringFormat fmt;
        fmt.SetTrimming(StringTrimmingEllipsisWord);
        constexpr float maxText = 250, padX = 14, padY = 9;
        float y = bottom;
        std::vector<Bubble> list(v.thread.begin(), v.thread.begin() + std::ptrdiff_t(v.bubbles));
        if (list.empty() && v.sent) {  // ancienne fiche : echange initial sans texte enregistre
            list.push_back({true, tr("thread.preview")});
            if (v.reply) list.push_back({false, tr("message.her")});
        }
        if (v.typing) {  // "elle ecrit" : bulle grise a trois points
            y -= 38;
            glassCard(24, y, 70, 38, 19);
            for (int d = 0; d < 3; ++d) dot(39 + float(d) * 14, y + 14, 10, 0xff8e8e93);
            y -= 10;
        }
        for (std::size_t n = list.size(); n-- > 0;) {
            const auto& b = list[n];
            const auto body = utf16(b.body);
            const Face face = faceFor(body, 16.5f, 0);
            Font font(face.name, 16.5f, face.style, UnitPixel, face.collection);
            RectF m;
            g.MeasureString(body.c_str(), -1, &font, RectF(0, 0, maxText, 200), &fmt, &m);
            const float tw = (std::min)(m.Width, maxText), th = (std::min)(m.Height, 112.f);
            const float bw = tw + padX * 2, bh = th + padY * 2;
            if (b.mine && n + 1 == list.size() && v.typing) {  // "Lu" sous mon dernier message
                y -= 18;
                text(wtr("thread.read"), 260, y, 116, 12.5f, muted, 0, 2);
                y -= 2;
            }
            y -= bh;
            if (y < top) break;
            const float x = b.mine ? 376 - bw : 24;
            if (b.mine) {
                GraphicsPath bp;
                rounded(bp, x, y, bw, bh, 18);
                LinearGradientBrush mb(PointF(x - 1, y), PointF(x + bw + 1, y + bh), Color(violetA), Color(violetB));
                mb.SetWrapMode(WrapModeTileFlipXY);
                g.FillPath(&mb, &bp);
            } else
                glassCard(x, y, bw, bh, 18);
            SolidBrush brush(b.mine ? white : ink);
            g.DrawString(body.c_str(), -1, &font, RectF(x + padX, y + padY, tw + 2, th + 1), &fmt, &brush);
            y -= n > 0 && list[n - 1].mine == b.mine ? 5 : 12;
        }
    }
    void thread(const Assets& a, const ViewState& v, const Entry& e) {
        backdrop();
        // En-tete : retour, photo et nom au centre, statut en couleur.
        GraphicsPath head;
        head.AddArc(7.f, 7.f, 102.f, 102.f, 180, 90);
        head.AddArc(291.f, 7.f, 102.f, 102.f, 270, 90);
        head.AddLine(393.f, 58.f, 393.f, 168.f);
        head.AddLine(393.f, 168.f, 7.f, 168.f);
        head.CloseFigure();
        {
            SolidBrush headFill(header);
            g.FillPath(&headFill, &head);
            Pen sep(line, 1.f);
            g.DrawLine(&sep, 7.f, 168.f, 393.f, 168.f);
        }
        statusBar(v, ink);
        glyph(icon::back, 34, 80, 17, blue);
        avatar(a, e, 168, 52, 64);
        text(utf16(e.name), 40, 119, 320, 17, ink, 1, 1);
        if (const auto status = statusLine(v); !status.empty()) text(status, 40, 141, 320, 13.5f, statusColor(v), 1, 1);
        using TA = App::ThreadAction;
        const float actionTop = v.threadAction == TA::Invite ? 548.f : v.threadAction == TA::None ? 668.f : 560.f;
        if (!v.bubbles && !v.sent && !v.typing)
            text(wtr("thread.empty"), 20, (178 + actionTop) / 2 - 12, 360, 15.5f, muted, 0, 1);
        else
            bubbles(v, 182, actionTop - 12);
        if (v.totalMessages > v.rowsShown) {  // d'autres messages au-dessus ou en dessous
            const auto range = std::to_wstring(v.lastMessage - v.bubbles + 1) + L"–" + std::to_wstring(v.lastMessage) +
                               L" / " + std::to_wstring(v.totalMessages);
            box(146, 176, 108, 24, 12, 0xf02c2c2e);
            text(range, 146, 179, 108, 12.5f, muted, 1, 1);
        }
        if (v.threadAction == TA::Contact) {
            text(L"« " + utf16(tr(v.firstContact ? "message.me" : "contact.me")) + L" »", 24, 566, 352, 14.5f, muted,
                 0, 1);
            button(598, 56, wtr("thread.contact"), icon::send, blue, true);
        } else if (v.threadAction == TA::Cancel) {
            button(598, 56, wtr("thread.cancel"), icon::close, danger, true);
        } else if (v.threadAction == TA::Invite) {
            glassCard(16, 548, 368, 122, 24);
            text(wtr("meet.title"), 24, 555, 352, 14.5f, muted, 1, 1);
            for (unsigned i = 0; i < 2; ++i) {
                const bool on = v.pick == i, home = i == 1, missing = home && !v.homeReady;
                const float x = 28 + float(i) * 176, y = 584;
                const ARGB c = missing ? muted : blue;
                if (on && !missing) gradientBox(x, y, 168, 74, 20, violetA, violetB);
                else if (on) gradientBox(x, y, 168, 74, 20, 0xff5d5873, 0xff3d394d);
                else glassCard(x, y, 168, 74, 20);
                const ARGB fg = on ? white : c;
                glyph(home ? icon::home : icon::pin, x + 84, y + (missing ? 19 : 23), 17, fg);
                text(wtr(home ? "meet.home" : "meet.now"), x + 4, y + (missing ? 31 : 37), 160, 16, fg, 1, 1);
                if (missing) text(wtr("meet.home.missing"), x + 4, y + 52, 160, 11.5f, on ? 0xd8ffffff : muted, 0, 1);
            }
        }
        hint(v.readOnly ? "hint.readonly" : v.threadAction == TA::Invite ? "hint.invite" : "hint.thread");
    }
    void draw(const Assets& a, const ViewState& v) {
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
        g.SetTextRenderingHint(TextRenderingHintAntiAlias);
        g.ScaleTransform(kDesignScale, kDesignScale);
        box(0, 0, 400, 728, 58, rim);      // tranche du telephone (visible sur le jeu)
        box(2, 2, 396, 724, 56, bezel);    // bordure noire de l'ecran
        const auto& e = v.rows[v.sel < App::kMax ? v.sel : 0];
        if (v.screen == Screen::List) list(a, v);
        else if (v.screen == Screen::Detail) detail(a, v, e);
        else thread(a, v, e);
        box(140, 707, 120, 5, 2.5f, 0xffe5e5ea);  // barre d'accueil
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
