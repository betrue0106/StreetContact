#pragma once
// Application "Contacts" : logique pure (aucune native, aucun dessin), testable hors jeu.
#include <array>
#include <string>
#include <vector>
#include "Model.hpp"
#include <cstdint>
#include "probe/TargetProbe.hpp"
namespace sc {
using AppMs = std::uint64_t;

struct Contact {
    std::string id;          // identifiant permanent (fichier JSON)
    long long metAt = 0;     // secondes Unix
    bool persisted = false;  // charge depuis le disque : pas de reference Entity
    Ref ref{};               // reference de session uniquement, jamais ecrite
    Word model = 0;
    unsigned look = 0;  // index du prenom / de l'avatar (0..11)
    bool sent = false;  // message envoye
    AppMs sentAt = 0;
    std::vector<Message> messages;  // conversation conservee telle quelle
    // identite conservee independamment du rendu (avatar pre-rendu = look)
    std::string name, phone, portrait;
    Meet meet;
};

enum class Screen { List, Detail, Thread };
enum class Key { None, Up, Down, Enter, Back, Left, Right };

class App {
public:
    static constexpr unsigned kMax = 12;          // 12 prenoms/avatars prepares
    static constexpr AppMs kReplyDelay = 2500;    // la reponse arrive 2,5 s apres l'envoi
    static constexpr unsigned kVisible = 9;       // lignes visibles dans la liste
    static constexpr AppMs kConfirmDelay = 3000;  // "Confirmer la suppression" expire apres 3 s

    bool readOnly = false;
    bool open = false;
    Screen screen = Screen::List;
    unsigned sel = 0, scroll = 0, button = 0;
    bool confirmDelete = false;

    unsigned count() const { return n_; }
    const Contact& at(unsigned i) const { return c_[i]; }

    // Ajout depuis une photo. Renvoie l'index, ou -1 (deja present) / -2 (plein).
    int add(const Ref& r, Word model, std::string id = {}, long long metAt = 0) {
        for (unsigned i = 0; i < n_; ++i)
            if (!c_[i].persisted && c_[i].ref == r && c_[i].model == model) return -1;
        if (readOnly) return -3;
        if (n_ == kMax) return -2;
        Contact c;
        c.ref = r;
        c.model = model;
        c.look = freeLook();
        c.id = std::move(id);
        c.metAt = metAt;
        c_[n_] = c;
        ++rev_;
        return static_cast<int>(n_++);
    }
    // Contact relu depuis le disque (sans reference). false si plein, identifiant invalide ou deja present
    // (le contact refuse rend le fichier "lecture seule" : il n'est jamais reecrit, donc rien n'est perdu).
    bool restore(const Contact& c) {
        if (n_ == kMax || !validId(c.id)) return false;
        bool lookTaken = c.look >= kMax;
        for (unsigned i = 0; i < n_; ++i) {
            if (c_[i].id == c.id) return false;
            lookTaken = lookTaken || c_[i].look == c.look;
        }
        c_[n_] = c;
        c_[n_].persisted = true;
        c_[n_].ref = Ref{};
        if (lookTaken) c_[n_].look = freeLook();
        ++n_;
        return true;
    }
    // compteur incremente a chaque changement a enregistrer (ajout, envoi, suppression)
    unsigned revision() const { return rev_; }
    // vrai une fois apres un envoi : l'appelant ajoute les messages horodates
    bool takeSend(unsigned& index) {
        if (!pendingSend_) return false;
        pendingSend_ = false;
        index = sel;
        return true;
    }
    Contact& edit(unsigned i) { return c_[i]; }
    void touch() { ++rev_; }

    void toggle() {
        open = !open;
        screen = Screen::List;
        button = 0;
        confirmDelete = false;
        clampSel();
    }
    void close() { open = false; }

    // A appeler a chaque tick : la demande de confirmation de suppression expire.
    void tick(AppMs now) {
        if (confirmDelete && (now < confirmAt_ || now - confirmAt_ >= kConfirmDelay)) confirmDelete = false;
    }
    // Secondes restantes avant l'expiration de la confirmation (arrondi superieur), 0 si aucune.
    unsigned confirmLeft(AppMs now) const {
        if (!confirmDelete || now < confirmAt_ || now - confirmAt_ >= kConfirmDelay) return 0;
        return unsigned((kConfirmDelay - (now - confirmAt_) + 999) / 1000);
    }

    // Une touche ; renvoie true si l'application l'a utilisee.
    bool press(Key k, AppMs now) {
        if (!open || k == Key::None) return false;
        tick(now);
        switch (screen) {
        case Screen::List:
            if (k == Key::Back) {
                open = false;
                return true;
            }
            if (!n_) return true;
            if (k == Key::Up && sel > 0) --sel;
            if (k == Key::Down && sel + 1 < n_) ++sel;
            if (k == Key::Enter) {
                screen = Screen::Detail;
                button = 0;
                confirmDelete = false;
            }
            fixScroll();
            return true;
        case Screen::Detail:
            if (k == Key::Back) {
                screen = Screen::List;
                return true;
            }
            if (k == Key::Left || k == Key::Right) {  // contact precedent / suivant (sans boucler)
                if (k == Key::Left && sel > 0) --sel;
                if (k == Key::Right && sel + 1 < n_) ++sel;
                button = 0;
                confirmDelete = false;
                fixScroll();
                return true;
            }
            if (readOnly) {
                if (k == Key::Enter && c_[sel].sent) screen = Screen::Thread;
                return true;
            }
            if (k == Key::Up || k == Key::Down) {
                button = k == Key::Up ? 0 : 1;
                confirmDelete = false;
            }
            if (k == Key::Enter) {
                if (button == 0)
                    screen = Screen::Thread;
                else if (!confirmDelete) {
                    confirmDelete = true;
                    confirmAt_ = now;
                } else {
                    remove(sel);
                    screen = Screen::List;
                    confirmDelete = false;
                    ++rev_;
                }
            }
            return true;
        case Screen::Thread:
            if (k == Key::Back) {
                screen = Screen::Detail;
                return true;
            }
            if (k == Key::Enter && !readOnly && !c_[sel].sent) {
                c_[sel].sent = true;
                c_[sel].sentAt = now;
                ++rev_;
                pendingSend_ = true;
            }
            return true;
        }
        return true;
    }

    bool replied(unsigned i, AppMs now) const {
        return c_[i].sent && now >= c_[i].sentAt && now - c_[i].sentAt >= kReplyDelay;
    }

private:
    std::array<Contact, kMax> c_{};
    unsigned n_ = 0, rev_ = 0;
    bool pendingSend_ = false;
    AppMs confirmAt_ = 0;

    unsigned freeLook() const {
        for (unsigned l = 0; l < kMax; ++l) {
            bool used = false;
            for (unsigned i = 0; i < n_; ++i) used = used || c_[i].look == l;
            if (!used) return l;
        }
        return 0;
    }
    void remove(unsigned i) {
        for (unsigned j = i; j + 1 < n_; ++j) c_[j] = c_[j + 1];
        --n_;
        clampSel();
    }
    void clampSel() {
        if (sel >= n_) sel = n_ ? n_ - 1 : 0;
        fixScroll();
    }
    void fixScroll() {
        if (sel < scroll) scroll = sel;
        if (sel >= scroll + kVisible) scroll = sel - kVisible + 1;
    }
};
}  // namespace sc
