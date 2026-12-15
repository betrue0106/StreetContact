// Rendu Glass hors jeu + lecture des photos de la galerie (conteneur ASAV) + cache des portraits.
// Ne depend PAS de la galerie du PC : une fausse photo du jeu est fabriquee ici.
#include "../src/View.hpp"
#ifndef SC_SOURCE_DIR
#define SC_SOURCE_DIR ".."
#endif
#include "../src/Gallery.hpp"
#include "../src/Screen.hpp"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <vector>
#define VERIFY(x)                                                                                                      \
    do {                                                                                                               \
        if (!(x)) {                                                                                                    \
            std::printf("Failure line %d: %s\n", __LINE__, #x);                                                        \
            return __LINE__;                                                                                           \
        }                                                                                                              \
    } while (false)
namespace {
bool jpegClsid(CLSID& out) {
    UINT n = 0, size = 0;
    Gdiplus::GetImageEncodersSize(&n, &size);
    if (!size) return false;
    std::vector<unsigned char> buf(size);
    auto* enc = reinterpret_cast<Gdiplus::ImageCodecInfo*>(buf.data());
    Gdiplus::GetImageEncoders(n, size, enc);
    for (UINT i = 0; i < n; i++)
        if (std::wstring(enc[i].MimeType) == L"image/jpeg") {
            out = enc[i].Clsid;
            return true;
        }
    return false;
}
// JPEG 960x536 encode par GDI+
std::string makeJpeg() {
    Gdiplus::Bitmap bm(960, 536, PixelFormat24bppRGB);
    {
        Gdiplus::Graphics g(&bm);
        Gdiplus::SolidBrush b(0xff3366cc);
        g.FillRectangle(&b, 0, 0, 960, 536);
    }
    CLSID id{};
    if (!jpegClsid(id)) return {};
    bm.Save(L"render_test_tmp.jpg", &id, nullptr);
    std::string s;
    {
        std::ifstream f("render_test_tmp.jpg", std::ios::binary);
        s.assign(std::istreambuf_iterator<char>(f), {});
    }
    std::filesystem::remove("render_test_tmp.jpg");
    return s;
}
// Conteneur du jeu : "ASAV" ... "JPEG" a 384, taille a 392, JPEG a 396, puis d'autres donnees.
std::string asav(const std::string& jpg, size_t trailing, unsigned lenOverride = 0) {
    std::string b(396, '\0');
    b.replace(0, 4, "ASAV");
    b.replace(384, 4, "JPEG");
    unsigned len = lenOverride ? lenOverride : unsigned(jpg.size());
    std::memcpy(b.data() + 392, &len, 4);
    return b + jpg + std::string(trailing, '\x5a');
}
void put(const std::filesystem::path& p, const std::string& s) {
    std::ofstream(p, std::ios::binary).write(s.data(), std::streamsize(s.size()));
}
}  // namespace
int main() {
    using namespace sc;
    Assets a;
    int status = -1;
    VERIFY(a.load(L".", status) && status == 0);
    auto p = placeFor(2560, 1440);
    VERIFY(p.ok() && p.h < 760);

    // --- photo du jeu : seuls l'en-tete et le JPEG sont lus, la fin du fichier est ignoree ---
    const std::string jpg = makeJpeg();
    VERIFY(jpg.size() > 100);
    put("GA4_test_1", asav(jpg, 3u << 20));  // 3 Mo de donnees apres le JPEG
    std::string got;
    VERIFY(jpeg(L"GA4_test_1", got) && got == jpg);
    put("GA4_test_2", asav(jpg, 0, unsigned(jpg.size() + 10)));  // taille annoncee > fichier : refuse
    VERIFY(!jpeg(L"GA4_test_2", got));
    std::string bad = asav(jpg, 0);
    bad[0] = 'X';
    put("GA4_test_3", bad);
    VERIFY(!jpeg(L"GA4_test_3", got));
    put("GA4_test_4", std::string(100, 'A'));
    VERIFY(!jpeg(L"GA4_test_4", got));  // trop court
    for (int i = 1; i <= 4; i++) std::filesystem::remove("GA4_test_" + std::to_string(i));

    // --- portraits : decodes une fois, noms dangereux refuses, absent non memorise ---
    std::filesystem::create_directories("photos");
    const std::string name = "sc-render-test.jpg";
    std::filesystem::remove(std::filesystem::path("photos") / name);
    VERIFY(a.portrait(name) == nullptr);  // pas encore la
    put(std::filesystem::path("photos") / name, jpg);
    Gdiplus::Bitmap* first = a.portrait(name);
    VERIFY(first && first->GetWidth() == 960 && first->GetHeight() == 536 && a.decoded == 1);
    VERIFY(a.portrait(name) == first && a.decoded == 1);              // deuxieme fois : depuis le cache
    std::filesystem::remove(std::filesystem::path("photos") / name);  // fichier non verrouille par le cache
    VERIFY(!std::filesystem::exists(std::filesystem::path("photos") / name));
    for (const char* evil : {"..\\x.jpg", "../x.jpg", "a/b.jpg", "x.png", "C:x.jpg", ".jpg", ""})
        VERIFY(a.portrait(evil) == nullptr);

    // --- rendu des 3 ecrans ---
    ViewState v;
    v.open = true;
    v.count = 5;
    int k = 0;
    for (auto nm : {"Maya", "Jade", "Lina", "Chlo\xC3\xA9", "Nora"}) {
        v.rows[k] = {nm,         "+1 305-555-014" + std::to_string(k + 2),
                     "",         "Position   X -1224   \xC2\xB7   Y 2872",
                     1797282867, unsigned(k)};
        ++k;
    }
    v.rows[0].portrait = name;  // deja en cache
    for (int i = 0; i < 4; i++) {
        v.screen = i == 0 ? Screen::List : i == 1 ? Screen::Detail : Screen::Thread;
        v.sent = v.reply = i == 3;
        std::vector<unsigned char> data;
        VERIFY(glass::render(a, v, data));
        VERIFY(data.size() == 544 * 990 * 4 && data[3] == 0 && data[4 * 544 * 400 + 1103] > 200);
        std::ofstream("glass" + std::to_string(i) + ".raw", std::ios::binary)
            .write((char*)data.data(), std::streamsize(data.size()));
    }
    // fiche avec la confirmation de suppression en cours (compte a rebours)
    v.screen = Screen::Detail;
    v.sent = v.reply = false;
    v.button = 1;
    v.confirm = true;
    v.confirmLeft = 2;
    {
        std::vector<unsigned char> data;
        VERIFY(glass::render(a, v, data));
        std::ofstream("glass4.raw", std::ios::binary).write((char*)data.data(), std::streamsize(data.size()));
    }
    // meme fiche en anglais, nom japonais, lieu compose depuis les coordonnees (glass5.raw)
    {
        loc::ui().clear();
        VERIFY(loc::ui().loadFile(utf16(std::string(SC_SOURCE_DIR) + "/data/plugins/StreetContacts/lang/en.lang")));
        ViewState j = v;
        j.rows[j.sel].name = "\xE3\x81\x95\xE3\x81\x8F\xE3\x82\x89";  // sakura
        j.rows[j.sel].hasPos = true;
        j.rows[j.sel].x = -1224;
        j.rows[j.sel].y = 2872;
        std::vector<unsigned char> data;
        VERIFY(glass::render(a, j, data));
        std::ofstream("glass5.raw", std::ios::binary).write((char*)data.data(), std::streamsize(data.size()));
        loc::ui().clear();
    }
    v.button = 0;
    v.confirm = false;
    v.confirmLeft = 0;
    v.screen = Screen::List;
    v.count = 12;
    v.sel = 11;
    std::vector<unsigned char> data;
    VERIFY(glass::render(a, v, data));

    // --- vraie galerie du PC, si elle existe (facultatif : absente sur la CI) ---
    const auto dir = gallery();
    if (dir.empty()) {
        std::printf("Galerie locale : absente (controle saute)\n");
        return 0;
    }
    unsigned n = 0;
    for (auto& f : std::filesystem::directory_iterator(dir)) {
        if (f.path().filename().wstring().starts_with(L"GA4")) {
            std::string bytes;
            if (jpeg(f.path().wstring(), bytes)) {
                ++n;
                if (n >= 3) break;
            }
        }
    }
    std::printf("Galerie locale, JPEG valides : %u\n", n);
    return 0;
}
