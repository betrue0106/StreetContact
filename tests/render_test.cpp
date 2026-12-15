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
    VERIFY(a.loadFonts(utf16(std::string(SC_SOURCE_DIR) + "/data/plugins/StreetContacts/fonts").c_str()) == 4);  // Inter fournie avec le mod
    VERIFY(glass::faceFor(L"Maya", 15.f, 0).collection && glass::faceFor(L"Maya", 33.f, 2).collection &&
           glass::faceFor(L"Maya", 17.f, 1).collection && glass::faceFor(L"Maya", 24.f, 1).collection);
    auto p = placeFor(2560, 1440);
    VERIFY(p.ok() && p.h < 900 && p.w < 500);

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
        v.rows[k] = {nm, "+1 305-555-014" + std::to_string(k + 2), "", 1797282867, unsigned(k)};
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
    // --- parcours complet (15/12) : fiche, Contacter, elle ecrit, rendez-vous maintenant / a la maison ---
    {
        // Apercu : une vraie photo du jeu "preview.jpg" a cote du test sert de portrait (sinon la fausse photo).
        std::string portrait = name;
        if (std::filesystem::exists("preview.jpg")) {
            std::filesystem::copy_file("preview.jpg", "photos/sc-preview.jpg",
                                       std::filesystem::copy_options::overwrite_existing);
            if (a.portrait("sc-preview.jpg")) portrait = "sc-preview.jpg";
        }
        const auto save = [&](const char* file, const App& app, AppMs t) {
            std::vector<unsigned char> img;
            if (!glass::render(a, snapshotOf(app, t), img)) return false;
            std::ofstream(file, std::ios::binary).write((char*)img.data(), std::streamsize(img.size()));
            return true;
        };
        App app;
        VERIFY(app.add({1, 2}, 45, "maria") == 0);
        app.edit(0).name = "Maria";
        app.edit(0).phone = "+1 305-555-0142";
        app.edit(0).metAt = 1797282867;
        app.edit(0).portrait = portrait;
        app.edit(0).meet.heightCm = 162;
        app.edit(0).meet.character = dialogue::kTimid;
        VERIFY(app.add({1, 3}, 46, "jade") == 1);
        app.edit(1).name = "Jade";
        app.edit(1).phone = "+1 305-555-0187";
        companion::Controller control;
        control.setEnabled(true, 1);
        app.syncMeeting(control);
        invite::Inviter invites;
        app.syncInvite(invites, true, 21 * 60 + 47, true);
        app.toggle();
        VERIFY(save("p1-list.raw", app, 10));
        app.press(Key::Enter, 10);
        VERIFY(app.screen == Screen::Detail && app.actions() == App::Actions::Invite);
        VERIFY(save("p2-detail.raw", app, 10));
        app.press(Key::Down, 11);
        VERIFY(app.button == 1);  // fiche : Messages puis Supprimer, rien d'autre
        app.press(Key::Down, 11);
        VERIFY(app.button == 1);
        app.press(Key::Up, 11);
        app.press(Key::Enter, 12);
        VERIFY(app.screen == Screen::Thread && app.threadAction() == App::ThreadAction::Contact);
        VERIFY(!app.pending && !app.inviteAsk);
        VERIFY(save("p3-contact.raw", app, 12));
        app.press(Key::Enter, 13);
        unsigned idx = 9;
        VERIFY(app.takeSend(idx) && idx == 0);
        app.edit(0).messages.push_back({true, tr("message.me"), 1});
        app.edit(0).pendingReply.contact("maria", 13, true);
        VERIFY(app.threadAction() == App::ThreadAction::None);
        const AppMs replyAt = 13 + dialogue::delay("maria");
        VERIFY(snapshotOf(app, replyAt - 1000).typing && save("p4-typing.raw", app, replyAt - 1000));
        VERIFY(app.edit(0).pendingReply.take(replyAt));
        app.edit(0).messages.push_back({false, tr(dialogue::variant("contact.yes", "maria")), 2});
        app.edit(0).available = true;
        VERIFY(app.threadAction() == App::ThreadAction::Invite && app.pick == 0);
        VERIFY(save("p5-invite.raw", app, replyAt));
        app.press(Key::Right, replyAt);
        VERIFY(save("p6-invite-home.raw", app, replyAt));
        app.press(Key::Enter, replyAt);
        VERIFY(app.inviteAsk && app.inviteAsk->home && !app.inviteAsk->inMinutes);
        app.inviteAsk.reset();
        app.syncInvite(invites, true, 21 * 60 + 47, false);  // domicile absent : choix grise, explication
        VERIFY(save("p7-invite-nohome.raw", app, replyAt));
        app.press(Key::Enter, replyAt);
        VERIFY(!app.inviteAsk && app.homeNotice);
        app.homeNotice = nullptr;
        app.press(Key::Left, replyAt);
        app.press(Key::Enter, replyAt);
        VERIFY(app.inviteAsk && !app.inviteAsk->home);
        VERIFY(invites.invite("maria", replyAt, true, false, false, 0, 21 * 60 + 47) == invite::Answer::Accepted);
        app.edit(0).messages.push_back({true, tr("invite.me"), 3});
        app.invitationAccepted("maria", replyAt);
        app.inviteAsk.reset();
        app.syncInvite(invites, true, 21 * 60 + 47, true);
        VERIFY(app.threadAction() == App::ThreadAction::Cancel && !app.at(0).available);
        VERIFY(save("p8-cancel.raw", app, replyAt));
        // rendez-vous chez soi : minuteur d'attente devant la porte
        {
            invite::Inviter atDoor;
            VERIFY(atDoor.invite("maria", 0, true, false, false, 0, {}, true) == invite::Answer::Accepted);
            atDoor.tick(6000, {false, true, false});
            App door = app;
            door.syncInvite(atDoor, true, 900, true, 6000);
            VERIFY(snapshotOf(door, 6000).homeSeconds == 60);
            atDoor.tick(7000, {false, true, true});
            atDoor.onEvent({companion::EventKind::OnTheWay, 1, "maria"}, 7100);
            atDoor.onEvent({companion::EventKind::WithYou, 1, "maria"}, 7200);
            door.syncInvite(atDoor, true, 900, true, 8200);
            VERIFY(snapshotOf(door, 8200).homeSeconds == 479);
            VERIFY(save("p9-timer.raw", door, 8200));
        }
        // rencontre en cours : la fiche propose Attends ici / Terminer
        app.press(Key::Back, 20);
        VERIFY(control.request({companion::IntentKind::Start, "maria"}, 20) == companion::Answer::Accepted);
        app.syncMeeting(control);
        VERIFY(app.actions() == App::Actions::Walking);
        app.press(Key::Down, 21);
        VERIFY(save("p10-meeting.raw", app, 21));
        app.press(Key::Enter, 22);
        VERIFY(app.pending && app.pending->kind == companion::IntentKind::Wait);
        app.readOnly = true;
        app.press(Key::Down, 23);
        app.press(Key::Down, 24);
        app.press(Key::Enter, 25);
        VERIFY(app.pending->kind == companion::IntentKind::End && app.count() == 2);
        app.readOnly = false;
        app.pending.reset();
        app.screen = Screen::List;
        app.sel = 0;
        VERIFY(save("p0-list-meeting.raw", app, 26));
    }
    // Le fil reprend le texte stocke et differe seulement la derniere reponse.
    {
        App app;
        VERIFY(app.add({1, 2}, 45, "maria") == 0);
        auto& contact = app.edit(0);
        contact.name = "Maria";
        contact.sent = true;
        contact.sentAt = 100;
        contact.messages = {{true, "Salut !", 1}, {false, "Bonjour !", 2},
                            {true, "Tu veux qu’on se voie ?", 3}, {false, "Oui, tu es où ?", 4},
                            {true, "Je t’envoie ma position.", 5}, {false, "D’accord, j’arrive !", 8}};
        app.toggle();
        app.press(Key::Enter, 100);
        app.press(Key::Enter, 100);
        contact.pendingReply.after(0);
        std::vector<unsigned char> dataTyping;
        const auto typing=snapshotOf(app,59000);
        VERIFY(typing.typing && glass::render(a,typing,dataTyping));
        contact.pendingReply={};
        const auto before = snapshotOf(app, 2599);
        VERIFY(before.totalMessages == 5 && before.thread[2].body == contact.messages[4].text);
        const auto after = snapshotOf(app, 2600);
        VERIFY(after.bubbles == 3 && after.totalMessages == 6 && !after.thread[2].mine);  // + bouton Contacter
        VERIFY(after.thread[2].body == contact.messages.back().text);
        app.readOnly = true;
        for (int n = 0; n < 8; ++n) app.press(Key::Up, 2700);
        VERIFY(snapshotOf(app, 2700).thread[0].body == "Salut !");
        app.press(Key::Down, 2700);
        VERIFY(snapshotOf(app, 2700).lastMessage == 5);
        std::vector<unsigned char> data;
        VERIFY(glass::render(a, after, data));
        std::ofstream("thread.raw", std::ios::binary).write((char*)data.data(), std::streamsize(data.size()));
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
