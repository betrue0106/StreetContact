#pragma once
#include "PhotoVise.hpp"
#include <optional>
#include <vise_natives.hpp>
#include <vise_game.hpp>

namespace sc::companion {
namespace car = vise::natives;
// VISE 1.0.2.1 signatures checked against ViceNET 06eac589, natives.h.
// Only an acknowledged passenger seat can authorize an exit.
inline bool vehicleSupported(const vise::Host& host) {
    auto has=[&](const char* name,Word expected) {
        Word actual{};
        return host.resolve_native_name(name,&actual)==VISE_OK && actual==expected;
    };
#define SC_VEH(n) has(#n,car::n)
    return SC_VEH(VEHICLE::GET_DRIVER_OF_VEHICLE) && SC_VEH(PED::GET_PED_CONFIG_FLAG) && SC_VEH(PED::SET_PED_CONFIG_FLAG) &&
        SC_VEH(PED::GET_VEHICLE_PED_IS_ENTERING) && SC_VEH(PED::GET_SEAT_PED_IS_TRYING_TO_ENTER) &&
        SC_VEH(PED::GET_VEHICLE_PED_IS_USING) && SC_VEH(PED::IS_PED_GETTING_INTO_A_VEHICLE) &&
        SC_VEH(VEHICLE::GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS) && SC_VEH(VEHICLE::IS_VEHICLE_SEAT_FREE) &&
        SC_VEH(VEHICLE::GET_PED_IN_VEHICLE_SEAT) && SC_VEH(VEHICLE::IS_VEHICLE_DRIVEABLE) &&
        SC_VEH(VEHICLE::IS_THIS_MODEL_A_CAR) && SC_VEH(VEHICLE::GET_VEHICLE_DOOR_LOCK_STATUS) &&
        SC_VEH(ENTITY::GET_ENTITY_SPEED) && SC_VEH(PED::SET_PED_GROUP_MEMBER_PASSENGER_INDEX) &&
        SC_VEH(TASK::TASK_LEAVE_ANY_VEHICLE) && SC_VEH(PED::IS_PED_ON_FOOT);
#undef SC_VEH
}
class Passenger {
    using H=vise::NativeHandle;
    enum class State { Foot, Boarding, Riding, Exiting };
    State state=State::Foot;
    H vehicle{};
    int seat=-1;
    Word since{},retry{};
    std::optional<Word> driverAway, seatLost;
    static bool stable(std::optional<Word>& start,Word now) {
        if(!start || now<*start) start=now;
        return now-*start>=500;
    }
    unsigned attempts=0;
    Word waitStart{};
    bool waiting=false, carContext=false, shown=false;
    const char* hint=nullptr;
    const char* advice=nullptr;
    const char* detail="a pied";
    static bool same(H a,H b) { return a.valid() && a.lo==b.lo && a.hi==b.hi; }
    static constexpr int noShuffle=vise::game::PedConfigFlag::kPreventAutoShuffleToDriversSeat;
    bool changedFlag=false;
    static bool driverIs(const Inv& inv,H v,H person) {
        const auto who=inv.try_call<H>(car::VEHICLE::GET_DRIVER_OF_VEHICLE,v);
        return who && same(*who,person);
    }
    bool protect(const Inv& inv,H ped) {
        auto flag=inv.try_call<bool>(car::PED::GET_PED_CONFIG_FLAG,ped,noShuffle);
        if(!flag) return false;
        if(*flag) return true;
        if(!inv.invoke_void(car::PED::SET_PED_CONFIG_FLAG,ped,noShuffle,true)) return false;
        changedFlag=true;
        return inv.try_call<bool>(car::PED::GET_PED_CONFIG_FLAG,ped,noShuffle).value_or(false);
    }
    static bool stopped(const Inv& inv,H v) {
        const auto speed=inv.try_call<float>(car::ENTITY::GET_ENTITY_SPEED,v);
        return speed && *speed>=0.f && *speed<=0.35f;
    }
    static bool free(const Inv& inv,H v,int s) {
        if(!inv.try_call<bool>(car::VEHICLE::IS_VEHICLE_SEAT_FREE,v,s).value_or(false)) return false;
        const auto occupant=inv.try_call<H>(car::VEHICLE::GET_PED_IN_VEHICLE_SEAT,v,s);
        return occupant && !occupant->valid();
    }
public:
    enum class Result { Walk, Pause, Travel, Stop, Waiting };
    bool changedSeatFlag() const { return changedFlag; }
    void restore(const Inv& inv,H ped) {
        if(changedFlag && inv.invoke_void(car::PED::SET_PED_CONFIG_FLAG,ped,noShuffle,false))
            changedFlag=false;
    }
    bool boarding() const { return state==State::Boarding; }
    bool stopApproach(const Inv& inv,H ped) const {
        // Never interrupt a door animation or order someone out of a moving car.
        if(!boarding() || inv.try_call<bool>(car::PED::IS_PED_IN_ANY_VEHICLE,ped,false,false,false).value_or(true) ||
           askBool(inv,car::PED::IS_PED_ON_FOOT,ped)!=1 ||
           askBool(inv,car::PED::IS_PED_GETTING_INTO_A_VEHICLE,ped)!=0) return false;
        return inv.invoke_void(car::TASK::TASK_STAND_STILL,ped,750);
    }
    bool riding() const { return state==State::Riding; }
    const char* status() const { return detail; }
    int seatIndex() const { return state==State::Foot ? -1 : seat; }
    const char* takeHint() { auto p=hint; hint=nullptr; return p; }
    bool guardGroup(const Inv& inv,H ped) { return protect(inv,ped); }
    Result update(const Inv& inv,H player,H ped,Word now,bool groupMember) {
        carContext=false;
        advice=nullptr;
        hint=nullptr;
        detail="lecture en attente";
        auto r=step(inv,player,ped,now,groupMember);
        if(r==Result::Walk && changedFlag && askBool(inv,car::PED::IS_PED_ON_FOOT,ped)==1)
            restore(inv,ped);
        if(r==Result::Pause && carContext) {
            if(!waiting || now<waitStart) waitStart=now;
            waiting=true;
            if(!shown && advice && now-waitStart>=8000) {
                hint=advice;
                shown=true;
            }
            return Result::Waiting;
        } else {
            waiting=false;
            if(r==Result::Walk || riding()) shown=false;
            if(r==Result::Walk) detail="a pied";
            if(r==Result::Stop) detail="interruption";
            if(r==Result::Travel) detail=boarding()?"place attribuee au groupe":riding()?"passagere confirmee":"sortie demandee";
        }
        return r;
    }
private:
    Result step(const Inv& inv,H player,H ped,Word now,bool groupMember) {
        const auto inside=[&](H h){return inv.try_call<bool>(car::PED::IS_PED_IN_ANY_VEHICLE,h,false,false,false);};
        const auto usingCar=[&](H h){return inv.try_call<H>(car::PED::GET_VEHICLE_PED_IS_USING,h,false).value_or(H{});};
        const auto a=inside(player),b=inside(ped);
        if(!a || !b) { driverAway.reset(); seatLost.reset(); return Result::Pause; }
        carContext=*a || *b || state!=State::Foot;
        const bool entering=groupMember && !*a && !*b &&
            askBool(inv,car::PED::IS_PED_GETTING_INTO_A_VEHICLE,player)==1;
        const auto targetCar=[&]() {
            if(!entering) return *a ? usingCar(player) : H{};
            return inv.try_call<H>(car::PED::GET_VEHICLE_PED_IS_ENTERING,player,false).value_or(H{});
        };
        const H current=targetCar();
        const auto driverReady=[&]() {
            if(!current.valid()) return false;
            if(!entering) return driverIs(inv,current,player);
            const auto wanted=inv.try_call<int>(car::PED::GET_SEAT_PED_IS_TRYING_TO_ENTER,player);
            const auto driver=inv.try_call<H>(car::VEHICLE::GET_DRIVER_OF_VEHICLE,current);
            return wanted && *wanted==-1 && driver && (!driver->valid() || same(*driver,player));
        };
        if(entering) {
            carContext=true;
            if(!current.valid() || askBool(inv,nid::Exists,current)!=1 || !driverReady()) {
                detail="attente du siege conducteur";
                return Result::Pause;
            }
        }
        if(*a && !current.valid()) { driverAway.reset(); return Result::Pause; }
        if(same(current,vehicle)) driverAway.reset();
        if(*b) seatLost.reset();
        if(!*b && state==State::Riding && !stable(seatLost,now)) {
            detail="verification du siege";
            return Result::Pause;
        }
        if(!groupMember && carContext) {
            detail="aucun groupe confirme, montee suspendue";
            advice="Descends et attends que ton contact rejoigne le groupe.";
            if(!*a && !*b) { state=State::Foot; return Result::Walk; }
            return Result::Pause;
        }
        if(*b) {
            const auto actual=usingCar(ped);
            if(!actual.valid() || askBool(inv,nid::Exists,actual)!=1) return Result::Pause;
            // Group AI can board before the player finishes the door animation.
            if(state==State::Foot || !same(actual,vehicle)) {
                if(!same(actual,current) || !driverIs(inv,actual,player)) {
                    detail="vehicule du groupe non confirme";
                    return Result::Pause;
                }
                vehicle=actual;
                seat=-1;
            }
            if(state==State::Exiting) return now>=since && now-since<10000 ? Result::Travel : Result::Stop;
            if(!protect(inv,ped)) { detail="protection conducteur indisponible"; return Result::Pause; }
            auto seated=[&](int i) {
                if(i<0) return false;
                const auto who=inv.try_call<H>(car::VEHICLE::GET_PED_IN_VEHICLE_SEAT,vehicle,i);
                return who && same(*who,ped);
            };
            bool verified=seated(seat);
            if(!verified && driverIs(inv,vehicle,player)) {
                const int n=inv.try_call<int>(car::VEHICLE::GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS,vehicle).value_or(0);
                for(int i=0;i<n && n<=15;++i) {
                    if(i!=seat && seated(i)) { seat=i; verified=true; break; }
                }
            }
            if(!verified) {
                if(!driverIs(inv,vehicle,ped)) { detail="siege passager non confirme"; return Result::Pause; }
                detail="contact au volant";
                if(!stopped(inv,vehicle) || !driverIs(inv,vehicle,ped)) return Result::Pause;
                if(!inv.invoke_void(car::TASK::TASK_LEAVE_ANY_VEHICLE,ped,0,0)) return Result::Stop;
                state=State::Exiting;
                since=now;
                return Result::Travel;
            }
            state=State::Riding;
            attempts=0;
            if(same(current,vehicle)) {
                if(!driverIs(inv,current,player)) { detail="conducteur non confirme"; return Result::Pause; }
                return Result::Travel;
            }
            if(!*a && askBool(inv,car::PED::IS_PED_ON_FOOT,player)!=1) {
                driverAway.reset();
                return Result::Pause;
            }
            if(!stable(driverAway,now)) { detail="verification du conducteur"; return Result::Pause; }
            if(!stopped(inv,vehicle)) return Result::Pause;
            if(!same(usingCar(ped),vehicle) || !stopped(inv,vehicle)) return Result::Pause;
            if(!inv.invoke_void(car::TASK::TASK_LEAVE_ANY_VEHICLE,ped,0,0)) return Result::Stop;
            state=State::Exiting;
            since=now;
            return Result::Travel;
        }
        if(state==State::Boarding) {
            bool cancel=now<since || !same(current,vehicle) || !driverReady();
            if(!cancel) {
                if(askBool(inv,nid::Exists,vehicle)!=1) return Result::Pause;
                const auto occupant=inv.try_call<H>(car::VEHICLE::GET_PED_IN_VEHICLE_SEAT,vehicle,seat);
                cancel=!occupant || (occupant->valid() && !same(*occupant,ped)) || !stopped(inv,vehicle);
            }
            if(cancel) {
                if(askBool(inv,car::PED::IS_PED_ON_FOOT,ped)!=1 ||
                   askBool(inv,car::PED::IS_PED_GETTING_INTO_A_VEHICLE,ped)!=0) return Result::Pause;
                state=State::Foot;
                retry=now+(attempts>=2 ? 8000 : 2000);
            } else return Result::Travel;
        }
        if(state!=State::Foot) {
            if(askBool(inv,car::PED::IS_PED_ON_FOOT,ped)!=1) return Result::Pause;
            state=State::Foot;
            retry=now+1000;
        }
        if(!*a && !entering) {
            attempts=0; retry=0;
            if(askBool(inv,car::PED::IS_PED_GETTING_INTO_A_VEHICLE,player)==1) {
                detail="installation du conducteur";
                return Result::Waiting;
            }
            return Result::Walk;
        }
        if(now<retry) { if(!attempts) advice="Libère une place passager ou change de voiture."; detail=attempts ? "nouvel essai en attente" : "aucune place libre confirmee"; return Result::Pause; }
        if(attempts>=2) attempts=0;
        advice="Arrête-toi près de ton contact pour le laisser monter.";
        detail="vehicule en mouvement ou indisponible";
        if(askBool(inv,nid::Exists,current)!=1 || !stopped(inv,current)) return Result::Pause;
        advice=nullptr;
        detail="transition pietonne";
        if(askBool(inv,car::PED::IS_PED_GETTING_INTO_A_VEHICLE,ped)!=0 ||
           askBool(inv,car::PED::IS_PED_ON_FOOT,ped)!=1) return Result::Pause;
        if(!driverReady()) {
            detail="joueur non confirme au volant";
            advice="Installe-toi au volant avant de faire monter ton contact.";
            return Result::Pause;
        }
        const auto model=inv.try_call<Word>(nid::Model,current);
        if(!model || !*model) { detail="modele illisible"; return Result::Pause; }
        const auto automobile=inv.try_call<bool>(car::VEHICLE::IS_THIS_MODEL_A_CAR,*model);
        if(!automobile) { detail="type de vehicule illisible"; return Result::Pause; }
        if(!*automobile) { detail="modele non automobile"; advice="Choisis une voiture avec une place passager."; return Result::Pause; }
        const int lock=inv.try_call<int>(car::VEHICLE::GET_VEHICLE_DOOR_LOCK_STATUS,current).value_or(-1);
        if(lock!=0 && lock!=1) { detail="portes verrouillees ou inconnues"; advice="Déverrouille les portes ou change de voiture."; return Result::Pause; }
        detail="vehicule non roulant";
        if(!inv.try_call<bool>(car::VEHICLE::IS_VEHICLE_DRIVEABLE,current,false,false).value_or(false)) return Result::Pause;
        const auto pos=inv.try_call<vise::Vec3>(nid::Coords,current,false);
        const auto at=inv.try_call<vise::Vec3>(nid::Coords,ped,false);
        advice="Rapproche la voiture de ton contact.";
        detail="position ou distance invalide";
        if(!pos || !at || !finite3(*pos) || !finite3(*at) || std::abs(pos->z-at->z)>2.f ||
           std::hypot(pos->x-at->x,pos->y-at->y)>15.f) return Result::Pause;
        advice="Libère une place passager ou change de voiture.";
        const int count=inv.try_call<int>(car::VEHICLE::GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS,current).value_or(0);
        detail="capacite invalide";
        if(count<1 || count>15) return Result::Pause;
        retry=now+1000;
        detail="aucune place libre confirmee";
        // Try another free door first if the previous approach timed out.
        const int first=attempts && same(current,vehicle) ? (seat+1)%count : 0;
        for(int index=0;index<count;++index) {
            const int i=(first+index)%count;
            if(!free(inv,current,i)) continue;
            detail="place ou vehicule modifie";
            if(!same(current,targetCar()) || !stopped(inv,current) || !free(inv,current,i)) return Result::Pause;
            if(!protect(inv,ped)) { detail="protection conducteur indisponible"; return Result::Pause; }
            if(!driverReady()) { detail="changement de conducteur"; return Result::Pause; }
            if(!inv.invoke_void(car::PED::SET_PED_GROUP_MEMBER_PASSENGER_INDEX,ped,i)) return Result::Stop;
            if(!same(current,vehicle)) attempts=0;
            ++attempts;
            driverAway.reset(); seatLost.reset();
            state=State::Boarding;
            vehicle=current;
            seat=i;
            since=now;
            return Result::Travel;
        }
        return Result::Pause;
    }
};
}
