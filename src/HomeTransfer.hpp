#pragma once
#include "HomeRide.hpp"
#include "Invite.hpp"

namespace sc::ride {
// Le pilote traite ses propres ressources. La fiche reste liée à la même
// passagère jusqu'au transfert à la marche ou à la fin de l'annulation.
template<class Driver>
class Transfer {
    Driver& car_;
    Arrival trip_;
public:
    explicit Transfer(Driver& driver) : car_(driver) {}
    bool active() const { return trip_.state()!=State::Idle; }
    Ticket ticket() const { return trip_.ticket(); }
    Action start(Word now,const std::string& id,Ref guest,home::Point door,bool atHome) {
        if(active() || car_.busy()) return Action::None;
        auto result=trip_.begin(now,id,guest,door,atHome,car_.available(),true);
        if(result!=Action::Book) return result;
        const auto t=ticket();
        // L'adaptateur doit vérifier le hors-champ sur la référence exacte.
        if(!car_.canBook(t))
            return trip_.tick(now,true,{t,Observation::RefusedBeforeBoarding});
        car_.book(t,now);
        return Action::Book;
    }
    Action update(Word now,bool valid,invite::Inviter& invites) {
        if(!active()) return Action::None;
        const auto t=ticket();
        valid=valid && invites.atHome() && invites.activeContact()==t.contact;
        const auto before=trip_.state();
        const auto a=trip_.tick(now,valid,valid ? car_.poll(now) : Sample{});
        if(before==State::Booking && trip_.state()==State::Riding)
            invites.departedByCar(t.contact);
        switch(a) {
        case Action::Exit: car_.exitPassenger(); break;
        case Action::Walk:
        case Action::ReleaseAndWalk: car_.release(); break;
        case Action::CancelSafely: car_.cancel(); break;
        default: break;
        }
        return a;
    }
};
}
