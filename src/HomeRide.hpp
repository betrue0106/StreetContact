#pragma once
#include "Home.hpp"
#include "probe/TargetProbe.hpp"
#include <string>

namespace sc::ride {
// Une instance par contrôleur. Le pilote conserve la propriété du véhicule.
// Chaque observation est une photographie fraîche, jamais une valeur en cache.
struct Ticket {
    Word serial{};
    std::string contact;
    Ref guest{};
    home::Point door{};
    bool operator==(const Ticket&) const = default;
};
struct Car {
    Ref vehicle{}, driver{};
    bool operator==(const Car&) const = default;
};
enum class State { Idle, Booking, Riding, Exiting };
enum class Action { None, Book, Walk, Exit, ReleaseAndWalk, CancelSafely };
enum class Observation { Unknown, RefusedBeforeBoarding, Passenger, OnFoot, Interrupted };
struct Sample {
    Ticket ticket;
    Observation status{};
    Car car{};
    home::Point position{};
    bool stopped{}, clearExit{}, walkable{};
};
class Arrival {
    State state_{};
    Ticket current_{};
    Car car_{};
    Word serial_{}, since_{};
    std::optional<Word> stoppedAt_;
    Action finish(Action a) {
        state_=State::Idle;
        current_={};
        car_={};
        stoppedAt_.reset();
        return a;
    }
public:
    State state() const { return state_; }
    Ticket ticket() const { return current_; }
    // Seulement pour HomeMeet après confirmation du contact. Le demandeur
    // garde le billet pour le nettoyage, même après une annulation.
    Action begin(Word now, const std::string& id, Ref guest, home::Point door,
                 bool atHome, bool transportAvailable, bool outOfView) {
        if(state_!=State::Idle || !atHome || id.empty() || guest==Ref{} || !door.valid())
            return Action::None;
        if(!transportAvailable || !outOfView) return Action::Walk;
        current_={++serial_,id,guest,door};
        since_=now;
        state_=State::Booking;
        return Action::Book;
    }
    // Appeler à chaque cycle, même sans retour du chauffeur. valid inclut
    // invitation active, même domicile, même contact et joueur à pied sur place.
    Action tick(Word now, bool valid, const Sample& s={}) {
        if(state_==State::Idle) return Action::None;
        const Word limit=state_==State::Riding ? 120000 : 15000;
        if(!valid || now<since_ || now-since_>=limit)
            return finish(Action::CancelSafely);
        if(s.ticket!=current_) return Action::None;
        if(s.status==Observation::Interrupted) return finish(Action::CancelSafely);
        if(state_==State::Booking) {
            if(s.status==Observation::RefusedBeforeBoarding)
                return finish(Action::Walk);
            if(s.status!=Observation::Passenger || s.car.vehicle==Ref{} ||
               s.car.driver==Ref{} || s.car.driver==current_.guest ||
               s.car.vehicle==current_.guest || s.car.vehicle==s.car.driver)
                return Action::None;
            car_=s.car;
            state_=State::Riding;
            since_=now;
        }
        const bool closeToDoor=s.position.valid() && current_.door.distance(s.position)<=30.f;
        if(s.status==Observation::Unknown) {
            stoppedAt_.reset();
            return Action::None;
        }
        if(s.car!=car_) return finish(Action::CancelSafely);
        if(state_==State::Exiting) {
            if(s.status==Observation::OnFoot && closeToDoor && s.walkable)
                return finish(Action::ReleaseAndWalk);
            return Action::None;
        }
        if(s.status!=Observation::Passenger) return finish(Action::CancelSafely);
        if(!closeToDoor || !s.stopped || !s.clearExit) stoppedAt_.reset();
        else if(!stoppedAt_ || now<*stoppedAt_ || now-*stoppedAt_>1000) stoppedAt_=now;
        else if(now-*stoppedAt_>=500) {
            state_=State::Exiting;
            since_=now;
            return Action::Exit;
        }
        return Action::None;
    }
};
}

