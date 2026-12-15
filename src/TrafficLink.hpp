#pragma once
#include "TrafficRide.hpp"
namespace sc::ride {
class TrafficLink {
    const Inv& inv_;
    bool enabled_;
    Ticket t_{};
    Car c_{};
    bool refused_=false, failed_=false, exiting_=false;
    std::optional<Word> cancelSince_;
    Word due_=0;
    bool sameDriver() const {
        const auto h=inv_.try_call<vise::NativeHandle>(tn::VEHICLE::GET_PED_IN_VEHICLE_SEAT,handleOf(c_.vehicle),-1);
        return h && h->valid() && Ref{h->lo,h->hi}==c_.driver && askBool(inv_,nid::IsPlayer,*h)==0;
    }
    void reset() {
        t_={}; c_={}; refused_=failed_=exiting_=false;
        cancelSince_.reset(); due_=0;
    }
    void abandon() {
        // Aucun ordre de descente ou de conduite si le véhicule a changé.
        if(c_.vehicle!=Ref{}) {
            inv_.invoke_void(tn::PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS,handleOf(t_.guest),false);
            if(sameDriver()) {
                inv_.invoke_void(tn::PED::SET_PED_KEEP_TASK,handleOf(c_.driver),false);
                inv_.invoke_void(tn::PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS,handleOf(c_.driver),false);
            }
        }
        reset();
    }
public:
    TrafficCar car;
    TrafficLink(const Inv& inv,bool enabled) : inv_(inv),enabled_(enabled),car(inv) {}
    bool available() const { return enabled_; }
    bool busy() const { return t_.serial!=0; }
    bool canBook(const Ticket& t) const {
        const auto h=handleOf(t.guest);
        return h.valid() && askBool(inv_,tn::ENTITY::IS_ENTITY_ON_SCREEN,h)==0 &&
            askBool(inv_,tn::PED::IS_PED_ON_FOOT,h)==1;
    }
    void book(const Ticket& t,Word) {
        t_=t;
        const auto pos=inv_.try_call<vise::Vec3>(nid::Coords,me(inv_),false);
        if(!pos || !home::Point{pos->x,pos->y,pos->z}.valid()) { refused_=true; return; }
        const auto found=car.find(*pos);
        if(!found) { refused_=true; return; }
        c_=*found;
        if(!sameDriver() || !canBook(t)) { refused_=true; return; }
        if(!car.board(t,c_)) {
            if(car.seat()<0 && askBool(inv_,tn::PED::IS_PED_ON_FOOT,handleOf(t.guest))==1)
                refused_=true;
            else failed_=true;
        }
    }
    Sample poll(Word) {
        if(refused_) return {t_,Observation::RefusedBeforeBoarding};
        if(failed_ || !sameDriver()) return {t_,Observation::Interrupted};
        auto s=car.observe(t_,c_);
        if(s.clearExit)
            s.clearExit=inv_.try_call<bool>(tn::VEHICLE::IS_VEHICLE_DRIVEABLE,handleOf(c_.vehicle),false,false).value_or(false);
        return s;
    }
    void exitPassenger() {
        if(!exiting_ && sameDriver()) exiting_=car.exit(t_,c_);
        if(!exiting_) failed_=true;
    }
    void release() {
        if(refused_) { reset(); return; }
        if(sameDriver() && car.observe(t_,c_).status==Observation::OnFoot) {
            car.release(t_,c_);
            reset();
        } else abandon();
    }
    void cancel() {
        if(refused_) reset();
        // Le prochain drain vérifie l'arrêt avant toute demande de sortie.
    }
    void drain(Word now) {
        if(!busy() || now<due_) return;
        due_=now+250;
        if(!cancelSince_) cancelSince_=now;
        if(now-*cancelSince_>=15000 || !sameDriver()) { abandon(); return; }
        auto s=car.observe(t_,c_);
        if(s.status==Observation::OnFoot) { release(); return; }
        if(!exiting_ && s.status==Observation::Passenger && s.stopped && s.clearExit &&
           inv_.try_call<bool>(tn::VEHICLE::IS_VEHICLE_DRIVEABLE,handleOf(c_.vehicle),false,false).value_or(false))
            exitPassenger();
    }
    void shutdown() { if(busy()) abandon(); }
};
}
