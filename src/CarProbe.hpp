#pragma once
// Sonde voiture + chauffeur (5.5.26, Claude, 15/12). Une seule fois par partie, au premier rendez-vous a la
// maison : cree UNE voiture et UN chauffeur sur une route a 120-260 m du joueur avec les fonctions de VODKA
// (VISE::_CREATE_VEHICLE, VISE::_CREATE_PED), note dans le journal ce que VODKA rend, met le chauffeur au volant,
// le laisse repartir dans la circulation comme un taxi en fin de course, puis rend les deux au jeu.
// Elle ne touche ni a la passante ni a la rencontre (l'arrivee reste a pied). Au moindre appel refuse : arret,
// aucun nouvel essai. Jamais de recherche de voiture (GET_CLOSEST_VEHICLE a fait planter le jeu en 5.5.24).
#include "PhotoVise.hpp"
#include <cmath>
#include <cstdio>
#include <functional>
#include <vise_game.hpp>
#include <vise_natives.hpp>

namespace sc::probe {
namespace pn = vise::natives;

class CarProbe {
public:
    static constexpr bool kCreateDisabled = true;
    std::function<void(const char*)> trace;

    CarProbe(const Inv& inv, const vise::Host& host) : inv_(inv) {
        enabled_ = host.resolve_native_name("VISE::_CREATE_VEHICLE", &carFn_) == VISE_OK && carFn_ &&
                   host.resolve_native_name("VISE::_CREATE_PED", &pedFn_) == VISE_OK && pedFn_;
    }
    bool enabled() const { return enabled_; }
    void logStart() const {
        char l[160];
        std::snprintf(l, sizeof l, "sonde %s (voiture=%016llX chauffeur=%016llX)", enabled_ ? "prete" : "indisponible",
                      (unsigned long long)carFn_, (unsigned long long)pedFn_);
        note(l);
    }

    // Retient le modele de la voiture ou se trouve le joueur (4 places) et celui de son chauffeur (taxi).
    void learn(Word now) {
        if (!enabled_ || now < learnDue_) return;
        learnDue_ = now + 1000;
        const H player = me(inv_);
        const auto veh = inv_.try_call<H>(pn::PED::GET_VEHICLE_PED_IS_USING, player, false);
        if (!veh || !veh->valid()) return;
        const auto model = inv_.try_call<Word>(nid::Model, *veh);
        if (model && *model && *model != carModel_ &&
            inv_.try_call<bool>(pn::VEHICLE::IS_THIS_MODEL_A_CAR, *model).value_or(false) &&
            inv_.try_call<int>(pn::VEHICLE::GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS, *veh).value_or(0) >= 3) {
            carModel_ = *model;
            char l[96];
            std::snprintf(l, sizeof l, "modele de voiture retenu %016llX", (unsigned long long)carModel_);
            note(l);
        }
        const auto drv = inv_.try_call<H>(pn::VEHICLE::GET_PED_IN_VEHICLE_SEAT, *veh, -1);
        if (drv && drv->valid() && !(drv->lo == player.lo && drv->hi == player.hi)) {
            const auto dm = inv_.try_call<Word>(nid::Model, *drv);
            if (dm && *dm && *dm != driverModel_) {
                driverModel_ = *dm;
                char l[96];
                std::snprintf(l, sizeof l, "modele de chauffeur retenu %016llX", (unsigned long long)driverModel_);
                note(l);
            }
        }
    }

    // Lance la sonde (une fois par partie). fallbackPed : modele de la passante si aucun chauffeur n'a ete vu.
    void start(Word now, Word fallbackPed) {
        if (!enabled_ || step_ != Step::Idle) return;
        // Essai 5.5.26 : VISE::_CREATE_VEHICLE rend 1 cellule (1 = demande acceptee), pas de reference de la voiture.
        // Une voiture qu'on ne peut pas identifier ne doit plus etre creee : la sonde s'arrete ici.
        if (kCreateDisabled) { note("sonde : creation coupee (VODKA ne rend pas la reference de la voiture)"); step_ = Step::Done; return; }
        if (!carModel_) { note("sonde sautee : monte d'abord dans une voiture a 4 places ou un taxi"); step_ = Step::Done; return; }
        pedModel_ = driverModel_ ? driverModel_ : fallbackPed;
        const H player = me(inv_);
        const auto pos = inv_.try_call<vise::Vec3>(nid::Coords, player, false);
        if (!pos) return stop("position du joueur illisible");
        vise::game::Pathfind path(inv_);
        constexpr float kDirs[8][2]{{0,1},{.7071f,.7071f},{1,0},{.7071f,-.7071f},{0,-1},{-.7071f,-.7071f},{-1,0},{-.7071f,.7071f}};
        for (const float ring : {180.f, 220.f, 150.f}) {
            for (const auto& d : kDirs) {
                const auto n = path.closest_vehicle_node({pos->x + d[0] * ring, pos->y + d[1] * ring, pos->z}, 1);
                if (!n) continue;
                const float gap = std::hypot(n->pos.x - pos->x, n->pos.y - pos->y);
                if (std::isfinite(gap) && gap >= 120.f && gap <= 260.f && std::fabs(n->pos.z - pos->z) < 40.f) {
                    spot_ = n->pos; heading_ = n->heading_rad;
                    char l[128];
                    std::snprintf(l, sizeof l, "route trouvee a %.0f m (cap %.2f rad)", gap, heading_);
                    note(l);
                    if (!inv_.try_call<bool>(pn::STREAMING::IS_MODEL_A_VEHICLE, carModel_).value_or(false))
                        return stop("modele de voiture refuse par le jeu");
                    inv_.invoke_void(pn::STREAMING::REQUEST_MODEL, carModel_, false);
                    if (pedModel_ && inv_.try_call<bool>(pn::STREAMING::IS_MODEL_A_PED, pedModel_).value_or(false))
                        inv_.invoke_void(pn::STREAMING::REQUEST_MODEL, pedModel_, false);
                    else pedModel_ = 0;
                    step_ = Step::Loading; until_ = now + 10000; due_ = now;
                    return;
                }
            }
        }
        stop("aucune route a 120-260 m");
    }

    void tick(Word now) {
        if (step_ == Step::Idle || step_ == Step::Done || now < due_) return;
        due_ = now + 250;
        switch (step_) {
        case Step::Loading: {
            const bool car = inv_.try_call<bool>(pn::STREAMING::HAS_MODEL_LOADED, carModel_).value_or(false);
            const bool ped = !pedModel_ || inv_.try_call<bool>(pn::STREAMING::HAS_MODEL_LOADED, pedModel_).value_or(false);
            if (car && ped) { createCar(now); return; }
            if (now > until_) stop("modeles non charges en 10 s");
            return;
        }
        case Step::WaitCar: {
            if (now > until_) stop("voiture non rendue par VODKA");
            return;
        }
        case Step::Drive: {
            if (now < until_) return;
            const auto at = inv_.try_call<vise::Vec3>(nid::Coords, car_, false);
            char l[128];
            if (at) std::snprintf(l, sizeof l, "apres 8 s : voiture a %.1f m de son point de depart", std::hypot(at->x - spot_.x, at->y - spot_.y));
            else std::snprintf(l, sizeof l, "apres 8 s : position de la voiture illisible");
            note(l);
            release();
            return;
        }
        default: return;
        }
    }

private:
    using H = vise::NativeHandle;
    enum class Step { Idle, Loading, WaitCar, Drive, Done };
    const Inv& inv_;
    bool enabled_ = false;
    Word carFn_ = 0, pedFn_ = 0, carModel_ = 0, driverModel_ = 0, pedModel_ = 0;
    Word learnDue_ = 0, due_ = 0, until_ = 0;
    Step step_ = Step::Idle;
    vise::Vec3 spot_{};
    float heading_ = 0.f;
    H car_{}, driver_{};

    void note(const char* m) const { if (trace) trace(m); }
    void stop(const char* why) {
        char l[160];
        std::snprintf(l, sizeof l, "sonde arretee : %s", why);
        note(l);
        finishModels();
        step_ = Step::Done;
    }
    void finishModels() {
        if (carModel_) inv_.invoke_void(pn::STREAMING::SET_MODEL_AS_NO_LONGER_NEEDED, carModel_);
        if (pedModel_) inv_.invoke_void(pn::STREAMING::SET_MODEL_AS_NO_LONGER_NEEDED, pedModel_);
    }
    // Appel brut : on veut voir exactement ce que VODKA rend (nombre de cellules et valeurs).
    std::optional<H> create(const char* what, Word fn, Word model, vise::Vec3 at, float heading) {
        vise::NativeCall nc{};
        if (!nc.push_u64(model) || !nc.push_vec3(at) || !nc.push_f32(heading)) return std::nullopt;
        const bool ok = inv_.call_raw(fn, nc);
        char l[200];
        std::snprintf(l, sizeof l, "%s : appel=%d cellules=%u r0=%016llX r1=%016llX", what, int(ok), nc.ctx.return_count,
                      (unsigned long long)nc.ctx.returns[0], (unsigned long long)nc.ctx.returns[1]);
        note(l);
        if (!ok || nc.ctx.return_count < 2) return std::nullopt;
        const H h{nc.ctx.returns[0], nc.ctx.returns[1]};
        if (!h.valid() || askBool(inv_, nid::Exists, h) != 1) { note("reference rendue mais entite absente"); return std::nullopt; }
        const auto m = inv_.try_call<Word>(nid::Model, h);
        const auto p = inv_.try_call<vise::Vec3>(nid::Coords, h, false);
        std::snprintf(l, sizeof l, "%s confirme : modele %s, a %.1f m du point", what, m && *m == model ? "identique" : "DIFFERENT",
                      p ? std::hypot(p->x - at.x, p->y - at.y) : -1.f);
        note(l);
        if (!m || *m != model) return std::nullopt;
        return h;
    }
    void createCar(Word now) {
        const auto c = create("voiture", carFn_, carModel_, {spot_.x, spot_.y, spot_.z + 0.5f}, heading_);
        if (!c) { step_ = Step::WaitCar; until_ = now + 10000; note("pas de reference directe : la voiture n'est pas identifiable, aucun chauffeur cree"); return; }
        car_ = *c;
        if (!pedModel_) { note("aucun modele de chauffeur"); return release(); }
        const vise::Vec3 side{spot_.x + 3.f * std::cos(heading_), spot_.y + 3.f * std::sin(heading_), spot_.z + 0.5f};
        const auto d = create("chauffeur", pedFn_, pedModel_, side, heading_);
        if (!d) { note("chauffeur non identifiable"); return release(); }
        driver_ = *d;
        inv_.invoke_void(pn::PED::SET_PED_INTO_VEHICLE, driver_, car_, -1);
        const auto who = inv_.try_call<H>(pn::VEHICLE::GET_PED_IN_VEHICLE_SEAT, car_, -1);
        const bool seated = who && who->lo == driver_.lo && who->hi == driver_.hi;
        note(seated ? "chauffeur au volant confirme" : "chauffeur PAS au volant");
        if (!seated) return release();
        const bool go = inv_.invoke_void(pn::TASK::TASK_VEHICLE_DRIVE_WANDER, driver_, car_, 35.f, 0x104083, 1);
        note(go ? "chauffeur part dans la circulation (style taxi)" : "ordre de conduite refuse");
        if (!go) return release();
        step_ = Step::Drive; until_ = now + 8000;
    }
    // Rend la voiture et le chauffeur au jeu, comme a la fin d'une course de taxi (pointeur aligne sur la reference).
    void release() {
        if (driver_.valid()) {
            alignas(16) H d = driver_;
            note(inv_.invoke_void(pn::ENTITY::SET_PED_AS_NO_LONGER_NEEDED, &d) ? "chauffeur rendu au jeu" : "chauffeur : rendu refuse");
        }
        if (car_.valid()) {
            alignas(16) H c = car_;
            note(inv_.invoke_void(pn::ENTITY::SET_VEHICLE_AS_NO_LONGER_NEEDED, &c) ? "voiture rendue au jeu" : "voiture : rendu refuse");
        }
        finishModels();
        note("sonde terminee");
        step_ = Step::Done;
    }
};
}
