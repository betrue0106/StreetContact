// Arrivee en voiture de la circulation (TrafficRide.hpp) : faux jeu, arguments compares au releve WalkSpy 0.4.
#include "../src/TrafficLink.hpp"
#include "../src/HomeTransfer.hpp"
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <string_view>
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "failure line %d\n", __LINE__); std::exit(1); } } while(false)
namespace tn = vise::natives;
// Poignees : joueur 7/8, passagere 1/2, voiture 20/21, chauffeur 30/31.
static float carX=180.f, guestX=40.f, carSpeed=12.f;
static bool carOnScreen, guestOnScreen, guestAboard, guestOnFoot=true, driverIsPlayer, mission, seat2Taken, carGone;
static int boardedSeat=-9;
static bool driverSwap;  // un autre conducteur au volant
static unsigned driveOrders, leaves, wanders, pullOvers, blocks, unblocks, keeps, unkeeps;
static vise_status_t VISE_CALL image(void*, vise_target_image_info_v1* info) { info->build={"1.0.2.1",7}; return VISE_OK; }
static vise_status_t VISE_CALL capability(void*, vise_str_view_t, int32_t* yes) { *yes=1; return VISE_OK; }
static vise_status_t VISE_CALL lookup(void*, vise_str_view_t name, uint64_t* hash) {
    const std::string_view n(name.data,name.len);
#define SC_N(x) if(n==#x) { *hash=tn::x; return VISE_OK; }
    SC_N(VEHICLE::GET_CLOSEST_VEHICLE) SC_N(VEHICLE::GET_PED_IN_VEHICLE_SEAT) SC_N(VEHICLE::IS_VEHICLE_SEAT_FREE)
    SC_N(VEHICLE::GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS) SC_N(VEHICLE::IS_VEHICLE_DRIVEABLE) SC_N(VEHICLE::IS_THIS_MODEL_A_CAR)
    SC_N(ENTITY::IS_ENTITY_ON_SCREEN) SC_N(ENTITY::IS_ENTITY_A_MISSION_ENTITY) SC_N(ENTITY::GET_ENTITY_SPEED)
    SC_N(PED::IS_PED_ON_FOOT) SC_N(PED::SET_PED_INTO_VEHICLE) SC_N(PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS)
    SC_N(PED::SET_PED_KEEP_TASK) SC_N(TASK::TASK_VEHICLE_DRIVE_TO_COORD) SC_N(TASK::TASK_LEAVE_VEHICLE)
    SC_N(TASK::TASK_VEHICLE_DRIVE_WANDER) SC_N(VEHICLE::_SET_VEHICLE_CAN_PULL_OVER)
#undef SC_N
    return VISE_ERR_UNAVAILABLE;
}
static bool is(const uint64_t* a, uint64_t lo) { return a[0]==lo && a[1]==lo+1; }
static vise_status_t VISE_CALL simulate(void*, uint64_t hash, vise_native_ctx_v1* ctx) {
    auto& out=ctx->returns;
    const auto& args=ctx->args;
    ctx->return_count=1;
    out[0]=out[1]=0;
    const bool car=is(args,20), guest=is(args,1), driver=is(args,30);
    switch(hash) {
    case sc::nid::PlayerPed: out[0]=7; out[1]=8; ctx->return_count=2; break;
    case tn::VEHICLE::GET_CLOSEST_VEHICLE:
        CHECK(ctx->arg_count==5);
        if(!carGone && (args[4]==70 || args[4]==0)) { out[0]=20; out[1]=21; }
        ctx->return_count=2; break;
    case sc::nid::Exists: out[0]=car ? !carGone : 1; break;
    case sc::nid::IsDead: out[0]=0; break;
    case sc::nid::IsPlayer: out[0]=driver && driverIsPlayer; break;
    case sc::nid::Model: CHECK(car); out[0]=0xABCDEF; break;
    case sc::nid::Coords: {
        const float x=car ? carX : guest ? guestX : 100.f;
        out[0]=std::bit_cast<uint32_t>(x); out[1]=0; ctx->return_count=2; break;
    }
    case tn::ENTITY::IS_ENTITY_ON_SCREEN: out[0]=car ? carOnScreen : guest ? guestOnScreen : 0; break;
    case tn::ENTITY::IS_ENTITY_A_MISSION_ENTITY: out[0]=mission; break;
    case tn::ENTITY::GET_ENTITY_SPEED: CHECK(car); out[0]=std::bit_cast<uint32_t>(carSpeed); break;
    case tn::VEHICLE::IS_THIS_MODEL_A_CAR: CHECK(args[0]==0xABCDEF); out[0]=1; break;
    case tn::VEHICLE::GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS: CHECK(car); out[0]=3; break;
    case tn::VEHICLE::IS_VEHICLE_DRIVEABLE: CHECK(car); out[0]=1; break;
    case tn::VEHICLE::IS_VEHICLE_SEAT_FREE:
        CHECK(car && ctx->arg_count==3);
        out[0]=args[2]==2 ? !seat2Taken : args[2]==1 ? !guestAboard : 0; break;
    case tn::VEHICLE::GET_PED_IN_VEHICLE_SEAT:
        CHECK(car && ctx->arg_count==3);
        if(int(args[2])==-1) { out[0]=driverSwap ? 40 : 30; out[1]=driverSwap ? 41 : 31; }
        else if(guestAboard && int(args[2])==boardedSeat) { out[0]=1; out[1]=2; }
        ctx->return_count=2; break;
    case tn::PED::IS_PED_ON_FOOT: out[0]=guest && guestOnFoot; break;
    case tn::PED::SET_PED_INTO_VEHICLE:
        CHECK(guest && is(args+2,20) && ctx->arg_count==5);
        boardedSeat=int(args[4]); guestAboard=true; guestOnFoot=false; ctx->return_count=0; break;
    case tn::PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS:
        CHECK(ctx->arg_count==3 && (guest || driver)); ++(args[2] ? blocks : unblocks); ctx->return_count=0; break;
    case tn::PED::SET_PED_KEEP_TASK: CHECK(driver && ctx->arg_count==3); ++(args[2] ? keeps : unkeeps); ctx->return_count=0; break;
    case tn::TASK::TASK_VEHICLE_DRIVE_TO_COORD:
        // Ped(2) Vehicle(2) Vector3(2) vitesse modele? style arret p8 = 12 cellules, comme le releve.
        CHECK(driver && is(args+2,20) && ctx->arg_count==12);
        CHECK(std::bit_cast<float>(uint32_t(args[4]))==100.f && std::bit_cast<float>(uint32_t(args[6]))==14.f);
        CHECK(args[9]==0x104083 && std::bit_cast<float>(uint32_t(args[10]))==12.f);
        ++driveOrders; ctx->return_count=0; break;
    case tn::TASK::TASK_LEAVE_VEHICLE:
        // Releve du taxi : (ped, veh, 1, ped nul, 0, 0) = 9 cellules.
        CHECK(guest && is(args+2,20) && ctx->arg_count==9 && args[4]==1 && !args[5] && !args[6] && !args[7] && !args[8]);
        ++leaves; guestAboard=false; guestOnFoot=true; ctx->return_count=0; break;
    case tn::TASK::TASK_VEHICLE_DRIVE_WANDER:
        CHECK(driver && is(args+2,20) && ctx->arg_count==7 && std::bit_cast<float>(uint32_t(args[4]))==35.f && args[5]==0x104083 && args[6]==1);
        ++wanders; ctx->return_count=0; break;
    case tn::VEHICLE::_SET_VEHICLE_CAN_PULL_OVER: CHECK(car && ctx->arg_count==3 && args[2]==1); ++pullOvers; ctx->return_count=0; break;
    default: std::fprintf(stderr,"natif inattendu %llx\n",(unsigned long long)hash); CHECK(false);
    }
    return VISE_OK;
}
int main() {
    vise_host_api_v1 api{};
    api.size=sizeof(api);
    api.abi_major=VISE_ABI_MAJOR;
    api.abi_minor=VISE_ABI_MINOR;
    api.query_capability=capability;
    api.invoke_native=simulate;
    api.target_image=image;
    api.resolve_native_name=lookup;
    const vise::Host host(&api);
    CHECK(!sc::ride::trafficSupported(host));  // 5.5.25 : coupe apres le plantage en jeu ; la suite teste la logique seule
    sc::Inv inv(host);
    sc::ride::TrafficCar taxi(inv);
    unsigned notes=0;
    taxi.trace=[&](const char*){ ++notes; };
    const vise::Vec3 player{0,0,0};
    // Refus : voiture visible, trop proche, chauffeur joueur, voiture de mission.
    carOnScreen=true; CHECK(!taxi.find(player)); carOnScreen=false;
    carX=60.f; CHECK(!taxi.find(player)); carX=180.f;
    driverIsPlayer=true; CHECK(!taxi.find(player)); driverIsPlayer=false;
    mission=true; CHECK(!taxi.find(player)); mission=false;
    // Choix d'une voiture ordinaire a 180 m.
    const auto car=taxi.find(player);
    CHECK(car && car->vehicle==(sc::Ref{20,21}) && car->driver==(sc::Ref{30,31}));
    const sc::ride::Ticket ticket{1,"anna",sc::Ref{1,2},sc::home::Point{100.f,0.f,0.f}};
    // Passagere visible : rien n'est fait.
    guestOnScreen=true; CHECK(!taxi.board(ticket,*car)); CHECK(!guestAboard && !driveOrders); guestOnScreen=false;
    // Montee a l'arriere droite, chauffeur envoye vers la porte avec le style releve.
    CHECK(taxi.board(ticket,*car));
    CHECK(guestAboard && boardedSeat==2 && taxi.seat()==2 && driveOrders==1 && keeps==1 && blocks==2);
    auto s=taxi.observe(ticket,*car);
    CHECK(s.status==sc::ride::Observation::Passenger && !s.stopped && s.position.x==180.f);
    // Avec le controleur de Codex : arret stable pres de la porte, puis descente.
    sc::ride::Arrival arrival;
    CHECK(arrival.begin(1000,"anna",sc::Ref{1,2},ticket.door,true,true,true)==sc::ride::Action::Book);
    const auto booked=arrival.ticket();
    s=taxi.observe(booked,*car);
    CHECK(arrival.tick(1100,true,s)==sc::ride::Action::None);  // en route
    carX=105.f; carSpeed=0.f;
    sc::ride::Action a{};
    for(sc::Word t=1200;t<=2400 && a!=sc::ride::Action::Exit;t+=250) a=arrival.tick(t,true,taxi.observe(booked,*car));
    CHECK(a==sc::ride::Action::Exit);
    CHECK(taxi.exit(booked,*car) && leaves==1 && !guestAboard);
    guestX=104.f;
    a=arrival.tick(2600,true,taxi.observe(booked,*car));
    CHECK(a==sc::ride::Action::ReleaseAndWalk);
    taxi.release(booked,*car);
    CHECK(wanders==1 && pullOvers==1 && unkeeps==1 && unblocks==2 && leaves==1);  // pas de seconde descente
    // Annulation en route : elle descend, le chauffeur repart.
    sc::ride::TrafficCar second(inv);
    guestOnFoot=true; carX=180.f; carSpeed=12.f;
    const auto other=second.find(player);
    CHECK(other && second.board(ticket,*other) && guestAboard);
    CHECK(!second.release(ticket,*other) && guestAboard && leaves==1 && wanders==1);  // en mouvement : rien
    carSpeed=0.f;
    CHECK(second.release(ticket,*other));
    CHECK(!guestAboard && leaves==2 && wanders==2);
    // Abandon : reactions rendues, aucune descente ni conduite.
    const auto unblocksBefore=unblocks, wandersBefore=wanders, leavesBefore=leaves;
    second.abandon(ticket,*other);
    CHECK(unblocks==unblocksBefore+2 && unkeeps>=2 && wanders==wandersBefore && leaves==leavesBefore);
    // Chauffeur change : la paire observee differe, le controleur annulera.
    driverSwap=true;
    CHECK(!(second.observe(ticket,*other).car==*other));
    driverSwap=false;
    // Voiture disparue : aucune voiture trouvee, le controleur passe a pied.
    carGone=true;
    CHECK(!second.find(player));
    CHECK(notes>0);
    // Intégration de l'invitation au pilote réel avec moteur simulé.
    for(bool cancel : {false,true}) {
        using namespace sc::ride;
        carGone=false; carX=260.f; carSpeed=12.f; guestOnFoot=true; guestAboard=false;
        const auto initialLeaves=leaves;
        TrafficLink link(inv,true);
        Transfer transfer(link);
        sc::invite::Inviter i;
        CHECK(i.invite("sc-a",0,true,false,false,0,{},true)==sc::invite::Answer::Accepted);
        i.tick(6000,{true,true});
        CHECK(i.takeIntents().size()==1);
        CHECK(transfer.start(6000,"sc-a",{1,2},ticket.door,true)==Action::Book);
        CHECK(transfer.update(6250,true,i)==Action::None && guestAboard);
        if(cancel) {
            i.cancel("sc-a",6300);
            CHECK(transfer.update(6500,true,i)==Action::CancelSafely);
            link.drain(6750);
            CHECK(guestAboard && leaves==initialLeaves);
        }
        carX=105.f; carSpeed=0.f; guestX=104.f;
        if(cancel) {
            link.drain(7000);
            link.drain(7250);
            link.drain(7500);
            link.drain(7750);
        } else {
            CHECK(transfer.update(7000,true,i)==Action::None);
            CHECK(transfer.update(7500,true,i)==Action::Exit);
            CHECK(transfer.update(7750,true,i)==Action::ReleaseAndWalk);
        }
        CHECK(!guestAboard && !link.busy() && leaves==initialLeaves+1);
    }
    std::puts("Trafic OK");
}
