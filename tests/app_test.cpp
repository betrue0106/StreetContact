#include "../src/App.hpp"
#include <iostream>
#define CHECK(x)                                                                                                       \
    do {                                                                                                               \
        if (!(x)) {                                                                                                    \
            std::cerr << "Failure line " << __LINE__ << "\n";                                                          \
            return 1;                                                                                                  \
        }                                                                                                              \
    } while (false)
int main() {
    using namespace sc;
    App a;
    CHECK(!a.press(Key::Down, 0));  // fermee : touche non utilisee
    a.toggle();
    CHECK(a.open && a.screen == Screen::List);
    CHECK(a.press(Key::Enter, 0) && a.screen == Screen::List);  // liste vide : rien
    CHECK(a.add({1, 2}, 7) == 0 && a.add({1, 3}, 8) == 1 && a.add({1, 2}, 7) == -1);
    CHECK(a.at(0).look == 0 && a.at(1).look == 1);
    a.press(Key::Down, 0);
    a.press(Key::Down, 0);
    CHECK(a.sel == 1);  // borne basse
    a.press(Key::Up, 0);
    a.press(Key::Up, 0);
    CHECK(a.sel == 0);  // borne haute
    a.press(Key::Down, 0);
    a.press(Key::Enter, 0);
    CHECK(a.screen == Screen::Detail && a.button == 0);
    a.press(Key::Enter, 0);
    CHECK(a.screen == Screen::Thread);
    a.press(Key::Enter, 1000);
    CHECK(a.at(1).sent && !a.replied(1, 3499) && a.replied(1, 3500));
    a.press(Key::Enter, 9000);
    CHECK(a.at(1).sentAt == 1000);  // un seul envoi
    a.press(Key::Back, 0);
    CHECK(a.screen == Screen::Detail);
    a.press(Key::Down, 0);
    a.press(Key::Enter, 0);
    CHECK(a.confirmDelete && a.count() == 2);
    a.press(Key::Up, 0);
    CHECK(!a.confirmDelete);  // changer de bouton annule
    a.press(Key::Down, 0);
    a.press(Key::Enter, 0);
    a.press(Key::Enter, 0);
    CHECK(a.count() == 1 && a.screen == Screen::List && a.sel == 0 && a.at(0).look == 0);
    CHECK(a.add({1, 9}, 9) == 1 && a.at(1).look == 1);  // avatar libere reutilise
    a.press(Key::Back, 0);
    CHECK(!a.open);
    for (unsigned i = 0; i < 20; ++i) a.add({2, i}, 5);
    CHECK(a.count() == App::kMax && a.add({3, 3}, 3) == -2);
    a.toggle();
    for (int i = 0; i < 11; ++i) a.press(Key::Down, 0);
    CHECK(a.sel == 11 && a.scroll == 3);  // defilement : 9 lignes visibles
    for (int i = 0; i < 11; ++i) a.press(Key::Up, 0);
    CHECK(a.sel == 0 && a.scroll == 0);
    // identifiants : seuls A-Z a-z 0-9 - _ (1..64), jamais un morceau de chemin
    CHECK(validId("sc-1a276c37e73-cc046316") && validId("A_b-9") && validId(std::string(64, 'a')));
    CHECK(!validId("") && !validId(std::string(65, 'a')) && !validId("..") && !validId("../x") && !validId("..\\x"));
    CHECK(!validId("a/b") && !validId("a\\b") && !validId("C:x") && !validId(std::string("a\0b", 3)) &&
          !validId("a b"));
    CHECK(!validId("photo.jpg") && !validId("\xC3\xA9"));
    {
        App r;
        Contact bad;
        bad.id = "..\\..\\Windows\\x";
        Contact good;
        good.id = "sc-ok";
        CHECK(!r.restore(bad) && r.restore(good) && r.count() == 1);  // id malveillant : jamais repris
    }
    // --- liste pleine : ni ajout ni contact relu en plus ---
    {
        App f;
        for (unsigned i = 0; i < App::kMax; ++i) CHECK(f.add({5, i}, 1, "sc-" + std::to_string(i)) == int(i));
        Contact extra;
        extra.id = "sc-extra";
        CHECK(f.add({6, 6}, 1) == -2 && !f.restore(extra) && f.count() == App::kMax);
    }
    // --- gauche / droite sur la fiche : contact precedent / suivant, sans boucler ---
    {
        App d;
        d.add({1, 1}, 1, "sc-a");
        d.add({1, 2}, 1, "sc-b");
        d.add({1, 3}, 1, "sc-c");
        d.toggle();
        CHECK(d.press(Key::Right, 0) && d.screen == Screen::List && d.sel == 0);  // liste : sans effet
        d.press(Key::Enter, 0);
        d.press(Key::Right, 0);
        CHECK(d.screen == Screen::Detail && d.sel == 1);
        d.press(Key::Right, 0);
        d.press(Key::Right, 0);
        CHECK(d.sel == 2);  // dernier : on reste
        d.press(Key::Left, 0);
        d.press(Key::Left, 0);
        d.press(Key::Left, 0);
        CHECK(d.sel == 0);  // premier : on reste
        d.press(Key::Down, 0);
        d.press(Key::Enter, 100);
        CHECK(d.confirmDelete && d.button == 1);
        d.press(Key::Right, 200);
        CHECK(!d.confirmDelete && d.button == 0 && d.sel == 1 && d.count() == 3);  // changer de contact annule
    }
    // --- la confirmation de suppression expire (3 s) avec un compte a rebours ---
    {
        App e;
        e.add({1, 1}, 1, "sc-a");
        e.add({1, 2}, 1, "sc-b");
        e.toggle();
        e.press(Key::Enter, 0);
        e.press(Key::Down, 0);
        CHECK(e.confirmLeft(1000) == 0);
        e.press(Key::Enter, 1000);
        CHECK(e.confirmDelete && e.confirmLeft(1000) == 3 && e.confirmLeft(2001) == 2 && e.confirmLeft(3999) == 1);
        CHECK(e.confirmLeft(4000) == 0);
        e.tick(3999);
        CHECK(e.confirmDelete);
        e.tick(4000);
        CHECK(!e.confirmDelete && e.count() == 2);  // expiree : rien n'est supprime
        e.press(Key::Enter, 4500);                  // nouvel appui : on redemande
        CHECK(e.confirmDelete && e.count() == 2);
        e.press(Key::Enter, 7600);                 // trop tard : expiree au moment de l'appui
        CHECK(e.count() == 2 && e.confirmDelete);  // ... et l'appui a re-arme la confirmation
        e.press(Key::Enter, 8000);                 // a temps : supprime
        CHECK(e.count() == 1 && e.screen == Screen::List && !e.confirmDelete);
        e.toggle();
        e.toggle();
        CHECK(!e.confirmDelete);
        e.tick(1);  // horloge qui recule : jamais bloque en confirmation
    }
    // --- lecture seule : on consulte, on ne change rien ---
    {
        App r;
        r.add({1, 1}, 1, "sc-a");
        r.add({1, 2}, 1, "sc-b");
        r.readOnly = true;
        const unsigned rev = r.revision();
        CHECK(r.add({1, 3}, 1) == -3);
        r.toggle();
        r.press(Key::Enter, 0);
        r.press(Key::Down, 0);
        r.press(Key::Enter, 0);
        r.press(Key::Enter, 0);
        CHECK(r.count() == 2 && !r.confirmDelete && r.button == 0 && r.screen == Screen::Detail);
        r.press(Key::Enter, 0);
        CHECK(r.screen == Screen::Detail);  // aucun message envoye : pas de conversation
        r.press(Key::Right, 0);
        CHECK(r.sel == 1);  // la navigation reste possible
        CHECK(r.revision() == rev);
    }
    // --- conversation (15/12) : Contacter -> elle repond dispo -> maintenant ou a la maison, annulation ---
    {
        App ia;
        ia.add({1, 1}, 1, "sc-a");  // rencontree a l'instant (reference de session)
        sc::Contact old;
        old.id = "sc-old";
        CHECK(ia.restore(old));  // fiche relue du disque, sans rattachement
        sc::invite::Inviter inv;
        ia.toggle();
        ia.press(Key::Enter, 0);
        ia.press(Key::Enter, 0);  // Messages
        CHECK(ia.screen == Screen::Thread && ia.threadAction() == App::ThreadAction::Contact);
        ia.syncInvite(inv, true, std::nullopt);
        CHECK(ia.threadAction() == App::ThreadAction::Contact);  // pas encore dispo : on la contacte d'abord
        ia.press(Key::Enter, 10);
        CHECK(ia.threadAction() == App::ThreadAction::None);  // envoi en cours : pas de double message
        unsigned idx = 99;
        CHECK(ia.takeSend(idx) && idx == 0 && ia.at(0).sent);
        ia.edit(0).pendingReply.contact("sc-a", 10, true);
        CHECK(ia.threadAction() == App::ThreadAction::None);  // elle repond
        CHECK(ia.edit(0).pendingReply.take(100000) != nullptr);
        ia.edit(0).available = true;
        CHECK(ia.threadAction() == App::ThreadAction::Invite && ia.pick == 0);
        ia.press(Key::Right, 11);
        CHECK(ia.pick == 1);
        ia.press(Key::Enter, 12);  // a la maison sans domicile : explication, rien n'est envoye
        CHECK(!ia.inviteAsk && ia.homeNotice && std::string(ia.homeNotice) == "home.setup");
        ia.homeNotice = nullptr;
        ia.syncInvite(inv, true, std::nullopt, true);
        ia.press(Key::Enter, 13);
        CHECK(ia.inviteAsk && ia.inviteAsk->home && !ia.inviteAsk->inMinutes && !ia.inviteAsk->cancel);
        ia.inviteAsk.reset();
        ia.press(Key::Left, 14);
        ia.press(Key::Enter, 14);
        CHECK(ia.inviteAsk && !ia.inviteAsk->home && !ia.inviteAsk->inMinutes);
        CHECK(inv.invite("sc-a", 14, true, false, false, 0, 600) == sc::invite::Answer::Accepted);
        ia.invitationAccepted("sc-a", 14);
        CHECK(!ia.at(0).available);  // sa reponse sert une seule fois
        ia.inviteAsk.reset();
        ia.syncInvite(inv, true, std::nullopt, true);
        CHECK(ia.threadAction() == App::ThreadAction::Cancel && ia.inviteStatus(0) == sc::invite::Status::Sent);
        ia.press(Key::Right, 15);  // pas de choix pendant une invitation
        ia.press(Key::Enter, 15);
        CHECK(ia.inviteAsk && ia.inviteAsk->cancel && ia.inviteAsk->id == "sc-a");
        // fiche relue du disque, jamais rattachee : on peut lui ecrire, pas lui proposer de venir
        ia.press(Key::Back, 16);
        ia.press(Key::Right, 16);
        ia.press(Key::Enter, 16);
        CHECK(ia.sel == 1 && ia.threadAction() == App::ThreadAction::Contact);
        ia.edit(1).available = true;
        CHECK(ia.threadAction() == App::ThreadAction::None);
        // lecture seule : aucune action
        ia.readOnly = true;
        CHECK(ia.threadAction() == App::ThreadAction::None && ia.threadRows() == App::kThreadRows);
    }
    // Passante partie trop loin : archivee seulement si sa tenue est connue, jamais en lecture seule.
    {
        App z;
        CHECK(z.add({4, 5}, 9) == 0 && z.add({4, 6}, 9) == 1);
        CHECK(!z.archive(0) && App::sessionContact(z.at(0)));  // tenue inconnue : rien ne change
        z.edit(0).meet.outfitKey = *OutfitKey::parse("0102030405060708090a0b0c");
        z.readOnly = true;
        CHECK(!z.archive(0));
        z.readOnly = false;
        CHECK(z.archive(0) && z.at(0).persisted && z.at(0).ref == Ref{} && !App::sessionContact(z.at(0)));
        CHECK(!z.archive(0) && !z.archive(7) && App::sessionContact(z.at(1)));  // deja archivee ; autre fiche intacte
    }
    std::cout << "app OK\n";
}
