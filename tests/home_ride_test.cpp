#include "../src/HomeRide.hpp"
#include <cstdlib>
#include <cstdio>
using namespace sc::ride;
#define CHECK(x) do { if(!(x)){ std::fprintf(stderr,"L%d\n",__LINE__); std::exit(1); } } while(false)
void transfers();
int main(){
    transfers();
    Arrival a;
    auto start=[&](bool available=true,bool hidden=true){
        return a.begin(0,"maya",{1,2},{10,20,1},true,available,hidden);
    };
    CHECK(start(false)==Action::Walk);
    CHECK(start(true,false)==Action::Walk);
    CHECK(start()==Action::Book);
    CHECK(start()==Action::None);
    Sample s{a.ticket(),Observation::Passenger,{{3,4},{5,6}},{41,20,1},true,true,true};
    CHECK(a.tick(100,true,s)==Action::None);
    CHECK(a.tick(900,true,s)==Action::None);
    s.position.x=40;
    CHECK(a.tick(1000,true,s)==Action::None);
    s.stopped=false;
    CHECK(a.tick(1500,true,s)==Action::None);
    s.stopped=true;
    s.clearExit=false;
    CHECK(a.tick(2000,true,s)==Action::None);
    s.clearExit=true;
    CHECK(a.tick(2500,true,s)==Action::None);
    CHECK(a.tick(3000,true,s)==Action::Exit);
    CHECK(a.tick(3250,true,s)==Action::None);
    s.status=Observation::OnFoot;
    s.walkable=false;
    CHECK(a.tick(3500,true,s)==Action::None);
    s.walkable=true;
    CHECK(a.tick(3750,true,s)==Action::ReleaseAndWalk);
    CHECK(a.tick(4000,true,s)==Action::None);
    CHECK(start()==Action::Book);
    s.status=Observation::RefusedBeforeBoarding;
    CHECK(a.tick(10,true,s)==Action::None);
    s.ticket=a.ticket();
    CHECK(a.tick(20,true,s)==Action::Walk);
    CHECK(start()==Action::Book);
    CHECK(a.tick(15000,true)==Action::CancelSafely);
    CHECK(start()==Action::Book);
    s.ticket=a.ticket();
    s.status=Observation::Passenger;
    CHECK(a.tick(1,true,s)==Action::None);
    CHECK(a.tick(65000,true)==Action::None);
    CHECK(a.tick(65001,false)==Action::CancelSafely);
    CHECK(start()==Action::Book);
    s.ticket=a.ticket();
    CHECK(a.tick(10,true,s)==Action::None);
    s.car.driver.a++;
    CHECK(a.tick(510,true,s)==Action::CancelSafely);
}
#include "../src/HomeTransfer.hpp"
struct Driver {
    Sample sample{};
    int bookings{}, exits{}, releases{}, cancels{};
    bool visible=false;
    bool available() { return true; }
    bool busy() { return false; }
    bool canBook(const Ticket&) { return !visible; }
    void book(const Ticket& t,sc::Word) {
        ++bookings;
        sample={t,Observation::Passenger,{{3,4},{5,6}},{11,20,1},true,true,true};
    }
    Sample poll(sc::Word) { return sample; }
    void exitPassenger() { ++exits; }
    void release() { ++releases; }
    void cancel() { ++cancels; }
};
void transfers(){
    using namespace sc::invite;
    using E=sc::companion::EventKind;
    for(int scenario=0;scenario<6;++scenario) {
        Driver driver;
        Transfer transfer(driver);
        Inviter i;
        CHECK(i.invite("sc-a",0,true,false,false,0,{},true)==Answer::Accepted);
        i.tick(6000,{true,true});
        CHECK(i.takeIntents().size()==1);
        i.takeLines();
        driver.visible=scenario==1;
        auto a=transfer.start(6000,"sc-a",{1,2},{10,20,1},true);
        if(driver.visible) { CHECK(a==Action::Walk && driver.bookings==0); continue; }
        CHECK(a==Action::Book && driver.bookings==1);
        if(scenario==2) {
            driver.sample.status=Observation::RefusedBeforeBoarding;
            CHECK(transfer.update(6250,true,i)==Action::Walk && driver.releases==1);
            CHECK(i.takeLines().empty());
            continue;
        }
        CHECK(transfer.update(6250,true,i)==Action::None);
        CHECK(i.status("sc-a")==Status::Coming && i.takeLines().size()==1);
        if(scenario>=3) {
            if(scenario==3) i.cancel("sc-a",6300);
            if(scenario==4) driver.sample.status=Observation::Interrupted;
            CHECK(transfer.update(6750,scenario!=5,i)==Action::CancelSafely);
            CHECK(driver.cancels==1 && !driver.exits && !driver.releases);
            i.startAnswered("sc-a",sc::companion::Answer::NotReady,6750);
            CHECK(i.status("sc-a")== (scenario==3 ? Status::Cancelled : Status::Failed));
            continue;
        }
        CHECK(transfer.update(6750,true,i)==Action::Exit && driver.exits==1);
        driver.sample.status=Observation::OnFoot;
        CHECK(transfer.update(7000,true,i)==Action::ReleaseAndWalk && driver.releases==1);
        CHECK(transfer.update(7250,true,i)==Action::None);
        i.onEvent({E::Started,8,"sc-a"},7300);
        i.onEvent({E::OnTheWay,8,"sc-a"},7400);
        CHECK(i.takeLines().empty());
        i.onEvent({E::WithYou,7,"sc-a"},7450);
        CHECK(i.status("sc-a")==Status::Coming);
        i.onEvent({E::WithYou,8,"sc-a"},7500);
        CHECK(i.status("sc-a")==Status::Together && i.takeLines().size()==1);
    }
}
