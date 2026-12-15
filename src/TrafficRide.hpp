#pragma once
// Arrivee en voiture empruntee a la circulation (Claude, 15/12, decision du proprietaire R035).
// Transport seulement : choisir une voiture avec chauffeur hors de vue, y installer la passagere, conduire
// jusqu'a la porte, la faire descendre, rendre le chauffeur a la circulation. Le deroulement (quand reserver,
// quand annuler, quand passer a la marche) appartient a ride::Arrival (HomeRide.hpp, Codex).
//
// Arguments releves en jeu sur 1.0.2.1 (WalkSpy 0.4, course de taxi du 15/12) :
//   style de conduite = masque d'entiers comme GTA V : 0x104083 a 35 m/s pour la circulation normale ;
//   TASK_LEAVE_VEHICLE(ped, veh, 1, ped nul, 0, 0) ; TASK_VEHICLE_DRIVE_WANDER(ped, veh, 35, 0x104083, 1) ;
//   _SET_VEHICLE_CAN_PULL_OVER(veh, 1) a la fin de la course.
// Aucune voiture ni aucun chauffeur n'est cree, rien n'est marque comme entite de mission : si le jeu retire la
// voiture en route, l'observation le voit et le controleur annule (repli a pied).
#include "HomeRide.hpp"
#include "PhotoVise.hpp"
#include <cmath>
#include <cstdio>
#include <functional>
#include <optional>
#include <vise_natives.hpp>

namespace sc::ride {
namespace tn = vise::natives;

// 5.5.25 : COUPE. Essai 5.5.24 : la recherche de voiture (GET_CLOSEST_VEHICLE) a provoque 23 acces memoire
// interdits dans le jeu (rattrapes par VODKA), puis un arret du jeu (0x80000003) 30 s plus tard. Ne pas
// reactiver sans une autre methode pour trouver la voiture. L'arrivee au domicile se fait a pied.
inline constexpr bool kTrafficEnabled=false;
inline bool trafficSupported(const vise::Host& host) {
    if(!kTrafficEnabled) return false;
    auto has=[&](const char* name,Word expected) {
        Word actual{};
        return host.resolve_native_name(name,&actual)==VISE_OK && actual==expected;
    };
#define SC_TR(n) has(#n,tn::n)
    return SC_TR(VEHICLE::GET_CLOSEST_VEHICLE) && SC_TR(VEHICLE::GET_PED_IN_VEHICLE_SEAT) &&
        SC_TR(VEHICLE::IS_VEHICLE_SEAT_FREE) && SC_TR(VEHICLE::GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS) &&
        SC_TR(VEHICLE::IS_VEHICLE_DRIVEABLE) && SC_TR(VEHICLE::IS_THIS_MODEL_A_CAR) &&
        SC_TR(ENTITY::IS_ENTITY_ON_SCREEN) && SC_TR(ENTITY::IS_ENTITY_A_MISSION_ENTITY) &&
        SC_TR(ENTITY::GET_ENTITY_SPEED) && SC_TR(PED::IS_PED_ON_FOOT) &&
        SC_TR(PED::SET_PED_INTO_VEHICLE) && SC_TR(PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS) &&
        SC_TR(PED::SET_PED_KEEP_TASK) && SC_TR(TASK::TASK_VEHICLE_DRIVE_TO_COORD) &&
        SC_TR(TASK::TASK_LEAVE_VEHICLE) && SC_TR(TASK::TASK_VEHICLE_DRIVE_WANDER) &&
        SC_TR(VEHICLE::_SET_VEHICLE_CAN_PULL_OVER);
#undef SC_TR
}

class TrafficCar {
public:
    static constexpr Word kStyle=0x104083;        // releve en jeu : circulation normale
    static constexpr float kCruise=35.f;          // vitesse de la circulation relevee avec ce style
    static constexpr float kToDoor=14.f;          // m/s vers la porte, conduite calme
    static constexpr float kStopRange=12.f;       // le chauffeur s'arrete a 12 m de la porte
    static constexpr float kMinGap=110.f, kMaxGap=260.f;  // loin du joueur, hors de vue
    std::function<void(const char*)> trace;

    explicit TrafficCar(const Inv& inv) : inv_(inv) {}
    int seat() const { return seat_; }

    // Cherche une voiture de la circulation : chauffeur ordinaire, place arriere libre, hors de vue,
    // entre 110 et 260 m du joueur. Ne modifie rien.
    std::optional<Car> find(vise::Vec3 player) {
        constexpr float kDirs[8][2]{{0,1},{.7071f,.7071f},{1,0},{.7071f,-.7071f},{0,-1},{-.7071f,-.7071f},{-1,0},{-.7071f,.7071f}};
        unsigned seen=0;
        for(const float ring : {170.f, 220.f, 130.f})
            for(const auto& d : kDirs) {
                const vise::Vec3 probe{player.x+d[0]*ring, player.y+d[1]*ring, player.z};
                for(const int flags : {70, 0}) {
                    const auto v=inv_.try_call<H>(tn::VEHICLE::GET_CLOSEST_VEHICLE,probe,60.f,Word{0},flags);
                    if(!v || !v->valid()) continue;
                    ++seen;
                    if(const auto c=usable(*v,player)) {
                        if(trace) {
                            char line[96];
                            std::snprintf(line,sizeof line,"voiture trouvee (%u examinees, filtre %d)",seen,flags);
                            trace(line);
                        }
                        return c;
                    }
                }
            }
        if(trace) {
            char line[96];
            std::snprintf(line,sizeof line,"aucune voiture utilisable (%u examinees)",seen);
            trace(line);
        }
        return {};
    }

    // Installe la passagere a l'arriere et envoie le chauffeur vers la porte. La passagere doit etre hors de vue
    // (elle disparait de l'endroit ou elle est). Echec = rien d'irreversible : le controleur repasse a pied.
    bool board(const Ticket& t, const Car& c) {
        const H guest=handleOf(t.guest), veh=handleOf(c.vehicle), driver=handleOf(c.driver);
        if(!guest.valid() || askBool(inv_,tn::ENTITY::IS_ENTITY_ON_SCREEN,guest)!=0 ||
           askBool(inv_,tn::PED::IS_PED_ON_FOOT,guest)!=1) { note("passagere visible ou pas a pied"); return false; }
        seat_=-2;
        for(const int s : {2, 1})
            if(inv_.try_call<bool>(tn::VEHICLE::IS_VEHICLE_SEAT_FREE,veh,s).value_or(false)) { seat_=s; break; }
        if(seat_<0 || !inv_.invoke_void(tn::PED::SET_PED_INTO_VEHICLE,guest,veh,seat_)) { note("place arriere refusee"); return false; }
        if(inside(t,c)!=1) { note("passagere non confirmee a bord"); return false; }
        inv_.invoke_void(tn::PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS,guest,true);
        inv_.invoke_void(tn::PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS,driver,true);
        inv_.invoke_void(tn::PED::SET_PED_KEEP_TASK,driver,true);
        const vise::Vec3 door{t.door.x,t.door.y,t.door.z};
        if(!inv_.invoke_void(tn::TASK::TASK_VEHICLE_DRIVE_TO_COORD,driver,veh,door,kToDoor,0,Word{0},
                             static_cast<int>(kStyle),kStopRange,-1.f)) { note("trajet refuse"); return false; }
        note("passagere a bord, en route vers la porte");
        return true;
    }

    // Photographie fraiche pour ride::Arrival::tick.
    Sample observe(const Ticket& t, const Car& c) const {
        Sample s{};
        s.ticket=t;
        s.car=c;
        const H guest=handleOf(t.guest), veh=handleOf(c.vehicle);
        const int in=inside(t,c);
        if(in==1) s.status=Observation::Passenger;
        else if(askBool(inv_,tn::PED::IS_PED_ON_FOOT,guest)==1) s.status=Observation::OnFoot;
        const auto at=inv_.try_call<vise::Vec3>(nid::Coords,in==1 ? veh : guest,false);
        if(at && std::isfinite(at->x) && std::isfinite(at->y) && std::isfinite(at->z)) s.position={at->x,at->y,at->z};
        // Chauffeur confirme a chaque observation (C031) : s'il a change, la paire differe et le controleur annule.
        const auto who=inv_.try_call<H>(tn::VEHICLE::GET_PED_IN_VEHICLE_SEAT,veh,-1);
        if(!who || !who->valid() || refOf(*who)!=c.driver) s.car.driver=who && who->valid() ? refOf(*who) : Ref{};
        const auto speed=inv_.try_call<float>(tn::ENTITY::GET_ENTITY_SPEED,veh);
        s.stopped=speed && *speed<0.5f;
        // Lecture inconnue = pas libre (C031).
        s.clearExit=s.stopped && inv_.try_call<bool>(tn::VEHICLE::IS_VEHICLE_DRIVEABLE,veh,false,false).value_or(false);
        s.walkable=s.status==Observation::OnFoot;
        return s;
    }

    // Descente, avec les arguments du jeu releves pendant la course de taxi.
    bool exit(const Ticket& t, const Car& c) {
        const bool ok=inv_.invoke_void(tn::TASK::TASK_LEAVE_VEHICLE,handleOf(t.guest),handleOf(c.vehicle),1,H{},0,0);
        note(ok ? "descente demandee" : "descente refusee");
        return ok;
    }

    // Rend le chauffeur a la circulation, comme le jeu le fait a la fin d'une course de taxi. Si la passagere est
    // encore a bord (annulation), elle descend d'abord, mais seulement voiture arretee : sinon rien n'est fait et
    // la fonction rend false (le controleur reessaie, ou appelle abandon).
    bool release(const Ticket& t, const Car& c) {
        const H guest=handleOf(t.guest), veh=handleOf(c.vehicle), driver=handleOf(c.driver);
        if(inside(t,c)==1) {
            const auto speed=inv_.try_call<float>(tn::ENTITY::GET_ENTITY_SPEED,veh);
            if(!speed || *speed>=0.5f) { note("liberation differee : voiture en mouvement"); return false; }
            exit(t,c);
        }
        if(guest.valid()) inv_.invoke_void(tn::PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS,guest,false);
        if(driver.valid() && veh.valid()) {
            inv_.invoke_void(tn::PED::SET_PED_KEEP_TASK,driver,false);
            inv_.invoke_void(tn::PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS,driver,false);
            inv_.invoke_void(tn::TASK::TASK_VEHICLE_DRIVE_WANDER,driver,veh,kCruise,kStyle,true);
            inv_.invoke_void(tn::VEHICLE::_SET_VEHICLE_CAN_PULL_OVER,veh,true);
        }
        note("chauffeur rendu a la circulation");
        return true;
    }

    // Abandon sans ordre (C031) : rend les reactions normales, sans descente ni conduite. Pour un vehicule ou un
    // chauffeur qui a change, ou une annulation qui n'aboutit pas.
    void abandon(const Ticket& t, const Car& c) {
        const H guest=handleOf(t.guest), driver=handleOf(c.driver);
        if(guest.valid()) inv_.invoke_void(tn::PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS,guest,false);
        if(driver.valid()) {
            const auto who=inv_.try_call<H>(tn::VEHICLE::GET_PED_IN_VEHICLE_SEAT,handleOf(c.vehicle),-1);
            if(who && refOf(*who)==c.driver) {
                inv_.invoke_void(tn::PED::SET_PED_KEEP_TASK,driver,false);
                inv_.invoke_void(tn::PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS,driver,false);
            }
        }
        note("abandon sans ordre");
    }

private:
    using H=vise::NativeHandle;
    const Inv& inv_;
    int seat_=-2;
    static Ref refOf(H h) { return Ref{h.lo,h.hi}; }
    void note(const char* m) const { if(trace) trace(m); }
    // 1 : a la place reservee, 0 : non, -1 : lecture impossible.
    int inside(const Ticket& t, const Car& c) const {
        if(seat_<0) return 0;
        const auto who=inv_.try_call<H>(tn::VEHICLE::GET_PED_IN_VEHICLE_SEAT,handleOf(c.vehicle),seat_);
        if(!who) return -1;
        const H guest=handleOf(t.guest);
        return who->lo==guest.lo && who->hi==guest.hi ? 1 : 0;
    }
    std::optional<Car> usable(H v, vise::Vec3 player) const {
        if(askBool(inv_,nid::Exists,v)!=1 || askBool(inv_,nid::IsDead,v)!=0 ||
           askBool(inv_,tn::ENTITY::IS_ENTITY_ON_SCREEN,v)!=0 ||
           askBool(inv_,tn::ENTITY::IS_ENTITY_A_MISSION_ENTITY,v)!=0) return {};
        const auto model=inv_.try_call<Word>(nid::Model,v);
        if(!model || !inv_.try_call<bool>(tn::VEHICLE::IS_THIS_MODEL_A_CAR,*model).value_or(false)) return {};
        if(inv_.try_call<int>(tn::VEHICLE::GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS,v).value_or(0)<3) return {};
        if(!inv_.try_call<bool>(tn::VEHICLE::IS_VEHICLE_DRIVEABLE,v,false,false).value_or(false)) return {};
        if(!inv_.try_call<bool>(tn::VEHICLE::IS_VEHICLE_SEAT_FREE,v,2).value_or(false) &&
           !inv_.try_call<bool>(tn::VEHICLE::IS_VEHICLE_SEAT_FREE,v,1).value_or(false)) return {};
        const auto driver=inv_.try_call<H>(tn::VEHICLE::GET_PED_IN_VEHICLE_SEAT,v,-1);
        if(!driver || !driver->valid() || askBool(inv_,nid::IsPlayer,*driver)!=0 || askBool(inv_,nid::IsDead,*driver)!=0 ||
           askBool(inv_,tn::ENTITY::IS_ENTITY_A_MISSION_ENTITY,*driver)!=0) return {};
        const auto at=inv_.try_call<vise::Vec3>(nid::Coords,v,false);
        if(!at) return {};
        const float gap=std::hypot(at->x-player.x,at->y-player.y);
        if(!std::isfinite(gap) || gap<kMinGap || gap>kMaxGap) return {};
        return Car{refOf(v),refOf(*driver)};
    }
};
}
