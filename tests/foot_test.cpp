#include "../src/CompanionVise.hpp"
#include "../src/GameClock.hpp"
#include "../src/OutfitCapture.hpp"
#include <bit>
#include <cstdio>
#include <cstdlib>
using namespace sc::companion;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "failure line %d\n", __LINE__); std::exit(1); } } while(false)
static unsigned alphaResets, visibleResets;
static bool loading, protectedPed, ownMission;  // ownMission : entite de mission creee par le mod
static bool driving, aboard, full, locked, race, openingDoor, wall, passengerDoor, rightSide;
static unsigned entries, exits, seatReads;
static bool switched;
static float speed,lastPace;
static bool groupTest,joined,atWheel,driverDoor;
static int actualSeat=1;
static unsigned joins,leaves;
static bool bothSeats,nonCar,noShuffle,otherDriver;
static unsigned lastSeat;
static float pedX=5.f;
static bool visible,occupied,navReady;
static unsigned relocations,fastOrders,directMoves;
static int clockHour=23, clockMinute=59;
static bool rollover;
static unsigned follows, holds;
static bool changed, missing;
static bool buddyOn, accompanied;
static unsigned ownLeaves;
static bool stickyBuddy, extraBlip; static unsigned extraSteps;
static unsigned buddyCalls, unblocked, wanders, released, givenBack;
static vise_status_t VISE_CALL image(void*, vise_target_image_info_v1* info) {
    info->build = {"1.0.2.1",7};
    return VISE_OK;
}
static vise_status_t VISE_CALL lookup(void*, vise_str_view_t name, uint64_t* hash) {
    if (missing) return VISE_ERR_UNAVAILABLE;
    const std::string_view n(name.data, name.len);
    if (n=="PED::_GET_EQUIPPED_OUTFIT_FOR_PED") *hash=vn::PED::_GET_EQUIPPED_OUTFIT_FOR_PED;
    else if (n=="ENTITY::_GET_ENTITY_APPEARANCE_HASH") *hash=vn::ENTITY::_GET_ENTITY_APPEARANCE_HASH;
    else if (n=="CLOCK::GET_CLOCK_HOURS") *hash=vn::CLOCK::GET_CLOCK_HOURS;
    else if (n=="CLOCK::GET_CLOCK_MINUTES") *hash=vn::CLOCK::GET_CLOCK_MINUTES;
    else return VISE_ERR_UNAVAILABLE;
    return VISE_OK;
}
static vise_status_t VISE_CALL capability(void*, vise_str_view_t, int32_t* yes) {
    *yes = 1;
    return VISE_OK;
}
static vise_status_t VISE_CALL simulate(void*, uint64_t hash, vise_native_ctx_v1* ctx) {
    using namespace sc::nid;
    auto& out = ctx->returns;
    const auto& args = ctx->args;
    ctx->return_count = 1;
    switch (hash) {
    case vn::PED::IS_PED_IN_GROUP: CHECK(ctx->arg_count==3); out[0]=!groupTest || joined || args[0]==7 || (accompanied && args[0]==1); break;
    case vn::PED::SET_PED_AS_GROUP_MEMBER:
        CHECK(groupTest && !joined && args[0]==1 && args[2]==44);
        joined=true; ++joins; break;
    case vn::PED::REMOVE_PED_FROM_GROUP:
        if(accompanied) { CHECK(!joined && args[0]==1); accompanied=false; ++ownLeaves; ctx->return_count=0; break; }
        CHECK(groupTest && joined && args[0]==1);
        joined=false; ++leaves; break;
    case vn::PED::GET_PED_GROUP_INDEX:
        if(groupTest && accompanied && args[0]==1) { out[0]=60; out[1]=61; ctx->return_count=2; break; }
        if(groupTest && !joined && args[0]==1) { out[0]=out[1]=0; ctx->return_count=2; break; }
        out[0]=44; out[1]=45; ctx->return_count=2; break;
    case vn::PED::DOES_GROUP_EXIST: out[0]=1; break;
    case vn::PED::_SET_BLOCK_EVENTS_FOR_BUDDY_PEDS:
        // Meme forme que l'appel du jeu pour Lucia : (joueur, compagnon, 1, 0) puis (joueur, compagnon, 0, 0).
        CHECK(groupTest && joined && ctx->arg_count==6 && args[0]==7 && args[1]==8 && args[2]==1 && args[3]==2 && args[5]==0);
        CHECK(args[4]==(buddyOn ? 0u : 1u));
        buddyOn=args[4]==1; ++buddyCalls; ctx->return_count=0; break;
    case vn::PED::_ARE_BOTH_PEDS_IN_SAME_BUDDY_GROUP:
        CHECK(ctx->arg_count==4 && args[0]==7 && args[2]==1); out[0]=buddyOn || stickyBuddy; break;
    // Retraits supplementaires : le jeu ne libere qu'au 2e (suiveur), et jamais le joueur seul.
    case vn::PED::_REMOVE_FOLLOWER_FROM_PED:
        CHECK(ctx->arg_count==6 && args[4]==0 && args[5]==0); ++extraSteps;
        if(args[0]==7 && args[2]==1) stickyBuddy=false;
        ctx->return_count=0; break;
    case vn::PED::_BUDDY_CLEAR_PEDS: CHECK(ctx->arg_count==2 && args[0]==1); ++extraSteps; ctx->return_count=0; break;
    case vn::PED::_SET_PED_PLAYER_ALLY: CHECK(ctx->arg_count==3 && args[0]==1 && args[2]==0); ctx->return_count=0; break;
    case vn::PED::_SET_ENABLE_BUDDY_MODE:
        CHECK(!buddyOn && ctx->arg_count==3 && args[0]==1 && args[1]==2 && args[2]==0); ++released; ctx->return_count=0; break;
    case vn::PED::_BUDDY_REMOVE_PED:
        CHECK(!buddyOn && ctx->arg_count==4);
        if(args[0]==1) { CHECK(args[2]==7); ++extraSteps; ctx->return_count=0; break; }  // ordre inverse
        CHECK(args[0]==7 && args[1]==8 && args[2]==1 && args[3]==2); ++released; ctx->return_count=0; break;
    case vn::PED::_CLEAR_BUDDY_BLIP:
        CHECK(!buddyOn && ctx->arg_count==2 && args[0]==1 && args[1]==2);
        if(!extraBlip) ++released;
        ctx->return_count=0; break;
    case vn::PED::_HAS_BUDDY_GROUP:
        CHECK(ctx->arg_count==2 && args[0]==1); out[0]=0; break;
    case vn::PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS:
        CHECK(!buddyOn && ctx->arg_count==3 && args[0]==1 && args[1]==2 && args[2]==0); ++unblocked; ctx->return_count=0; break;
    case vn::ENTITY::SET_PED_AS_NO_LONGER_NEEDED: {
        // 5.5.26 : seulement pour une passante recreee par le mod, reference passee par pointeur aligne.
        CHECK(ctx->arg_count==1 && args[0]!=0 && args[0]%16==0);
        const auto* h=reinterpret_cast<const std::uint64_t*>(static_cast<std::uintptr_t>(args[0]));
        CHECK(h[0]==1 && h[1]==2); ++givenBack; ctx->return_count=0; break;
    }
    case vn::TASK::TASK_WANDER_STANDARD:
        CHECK(!buddyOn && !joined && ctx->arg_count==4 && args[0]==1 && args[1]==2); ++wanders; ctx->return_count=0; break;
    case vn::PED::GET_PED_AS_GROUP_LEADER:
        if(args[0]==60) { out[0]=70; out[1]=71; ctx->return_count=2; break; }
        out[0]=groupTest?7:1; out[1]=groupTest?8:2; ctx->return_count=2; break;
    case vn::CLOCK::GET_CLOCK_HOURS: out[0]=clockHour; break;
    case vn::CLOCK::GET_CLOCK_MINUTES: out[0]=clockMinute; if (rollover) clockHour=0; break;
    case vn::DLC::GET_IS_LOADING_SCREEN_ACTIVE: out[0] = loading; break;
    case vn::STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS:
    case vn::ANIMSCENE::_IS_CUTSCENE_PLAYING:
    case IsDead: case IsMale: case IsPlayer: out[0] = 0; break;
    case vn::PED::IS_PED_IN_ANY_VEHICLE: out[0]=args[0]==7 ? driving : aboard; break;
    case vn::PED::GET_VEHICLE_PED_IS_USING: out[0]=(switched && args[0]==7)?32:30; out[1]=31; ctx->return_count=2; break;
    case vn::PED::GET_VEHICLE_PED_IS_ENTERING:
        CHECK(driverDoor && args[0]==7 && ctx->arg_count==3);
        out[0]=30; out[1]=31; ctx->return_count=2; break;
    case vn::PED::GET_SEAT_PED_IS_TRYING_TO_ENTER:
        CHECK(driverDoor && args[0]==7); out[0]=UINT32_MAX; break;
    case vn::PED::IS_PED_GETTING_INTO_A_VEHICLE: out[0]=openingDoor || (args[0]==7 && driverDoor) || (args[0]==1 && passengerDoor); break;
    case vn::VEHICLE::IS_THIS_MODEL_A_CAR:
        CHECK(ctx->arg_count==1 && args[0]==99);
        out[0]=!nonCar; break;
    case vn::VEHICLE::GET_VEHICLE_DOOR_LOCK_STATUS: out[0]=locked?2:1; break;
    case vn::VEHICLE::IS_VEHICLE_DRIVEABLE: out[0]=1; break;
    case vn::VEHICLE::GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS: out[0]=2; break;
    case vn::VEHICLE::IS_VEHICLE_SEAT_FREE:
        CHECK(args[2]<2);
        out[0]=!full && (bothSeats || args[2]==1) && (!race || ++seatReads==1);
        break;
    case vn::PED::GET_PED_CONFIG_FLAG:
        CHECK(args[2]==51);
        out[0]=noShuffle; break;
    case vn::PED::SET_PED_CONFIG_FLAG:
        CHECK(args[2]==51);
        noShuffle=args[3]!=0; break;
    case vn::VEHICLE::GET_DRIVER_OF_VEHICLE:
        CHECK(ctx->arg_count==2); {
            out[0]=driverDoor?0:atWheel?1:otherDriver?3:7; out[1]=driverDoor?0:atWheel?2:8; ctx->return_count=2; break;
        }
    case vn::VEHICLE::GET_PED_IN_VEHICLE_SEAT:
        CHECK(args[2]<2);
        out[0]=aboard && !atWheel && args[2]==actualSeat?1:0; out[1]=out[0]?2:0; ctx->return_count=2; break;
    case vn::ENTITY::GET_ENTITY_SPEED: out[0]=std::bit_cast<uint32_t>(speed); break;
    case vn::TASK::TASK_ENTER_VEHICLE: CHECK(false); break;
    case vn::PED::SET_PED_GROUP_MEMBER_PASSENGER_INDEX:
        CHECK(joined && noShuffle && !otherDriver && !loading && (driving || driverDoor) && !aboard && !full && !locked && !race && speed==0);
        CHECK(ctx->arg_count==3 && args[0]==1 && args[1]==2);
        CHECK(args[2]==1 || (bothSeats && args[2]==0));
        lastSeat=unsigned(args[2]); ++entries; break;
    case vn::TASK::TASK_LEAVE_ANY_VEHICLE:
        CHECK((!driving || switched) && aboard && speed==0 && ctx->arg_count==4 && args[0]==1 && args[1]==2);
        ++exits; break;
    case PlayerPed: out[0] = 7; out[1] = 8; ctx->return_count = 2; break;
    case Exists: case IsPed: case IsHuman: out[0]=1; break;
    case vn::ENTITY::HAS_ENTITY_CLEAR_LOS_TO_ENTITY: out[0] = !wall; break;
    case Model: out[0] = 99; break;
    case vn::PED::_GET_EQUIPPED_OUTFIT_FOR_PED:
        CHECK(!missing && ctx->arg_count == 2 && args[0]==1 && args[1]==2);
        out[0]=0xf0000088u; break;
    case vn::ENTITY::_GET_ENTITY_APPEARANCE_HASH:
        CHECK(!missing && ctx->arg_count==2);
        out[0]=changed ? 888 : 777; break;
    case vn::ENTITY::IS_ENTITY_A_MISSION_ENTITY: out[0] = protectedPed || ownMission; break;
    case vn::ENTITY::IS_ENTITY_VISIBLE: out[0]=!ownMission || visibleResets; break;
    case vn::PED::IS_PED_READY_TO_RENDER: out[0]=1; break;
    case vn::ENTITY::GET_ENTITY_ALPHA: out[0]=ownMission && !alphaResets ? 0 : 255; break;
    case vn::ENTITY::RESET_ENTITY_ALPHA:
        CHECK(!loading && ownMission && args[0]==1 && args[1]==2);
        ++alphaResets; break;
    case vn::ENTITY::SET_ENTITY_VISIBLE:
        CHECK(!loading && ownMission && args[0]==1 && args[1]==2 && args[2]==1);
        ++visibleResets; break;
    case vn::ENTITY::IS_ENTITY_ON_SCREEN: out[0]=visible; break;
    case vn::ENTITY::IS_ENTITY_IN_WATER:
    case vn::ENTITY::IS_ENTITY_IN_AIR:
    case vn::PED::IS_PED_RAGDOLL:
    case vn::CAMERA::IS_SPHERE_VISIBLE: out[0]=0; break;
    case vn::PED::IS_PED_ON_FOOT:
    case vn::ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY: out[0]=1; break;
    case vn::PATH::GET_SAFE_COORD_FOR_PED: {
        CHECK(ctx->arg_count==5);
        auto* point=reinterpret_cast<float*>(args[3]);
        point[0]=std::bit_cast<float>(uint32_t(args[0]));
        point[1]=std::bit_cast<float>(uint32_t(args[0]>>32));
        point[2]=0;
        out[0]=1;
        break;
    }
    case vn::PATH::IS_NAVMESH_LOADED_IN_AREA: out[0]=navReady; break;
    case vn::MISC::IS_POSITION_OCCUPIED: out[0]=occupied; break;
    case vn::ENTITY::SET_ENTITY_COORDS:
        CHECK(ctx->arg_count==9 && args[0]==1 && args[1]==2);
        CHECK(!loading && !protectedPed && !visible && !occupied && navReady);
        if(std::bit_cast<float>(uint32_t(args[2]>>32))==-5.f) {
            ++directMoves;
            pedX=std::bit_cast<float>(uint32_t(args[2]));
            break;
        }
        CHECK(std::bit_cast<float>(uint32_t(args[2]>>32))==-9.f);
        ++relocations;
        break;
    case vn::ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS:
        CHECK(args[0]==7 && ctx->arg_count==4);
        out[0]=std::bit_cast<uint32_t>(rightSide ? pedX : -pedX);
        out[1]=0; ctx->return_count=2; break;
    case Coords:
        out[0] = std::bit_cast<uint32_t>(args[0] == 7 ? 0.f : pedX);
        out[1] = 0;
        ctx->return_count = 2;
        break;
    case vn::TASK::TASK_GO_TO_COORD_ANY_MEANS:
        CHECK(ctx->arg_count==10 && args[0]==1 && args[1]==2);
        CHECK(std::bit_cast<float>(uint32_t(args[2]))==30.f);
        break;
    case vn::TASK::TASK_FOLLOW_TO_OFFSET_OF_ENTITY:
        CHECK(!loading && !protectedPed && ctx->arg_count == 14);
        CHECK(args[0]==1 && args[1]==2 && args[2]==7 && args[3]==8 && (args[7]==4500 || args[7]==12000 || args[7]==1800));
        if(std::bit_cast<float>(uint32_t(args[6]))==3.5f) ++fastOrders;
        if (pedX==5.f && holds==1)
            CHECK(std::bit_cast<float>(uint32_t(args[4]>>32))==-0.5f);
        lastPace=std::bit_cast<float>(uint32_t(args[6]));
        if (pedX==1.f) {
            CHECK(std::bit_cast<float>(uint32_t(args[4]))==0.73f);
            CHECK(std::bit_cast<float>(uint32_t(args[4]>>32))==0.f);
            CHECK(std::bit_cast<float>(uint32_t(args[6]))>=1.15f);
        }
        if(args[7]==1800) {
            CHECK(joined && !driving && !aboard && !openingDoor && !passengerDoor && !wall);
            CHECK(std::bit_cast<float>(uint32_t(args[4]))==(rightSide ? 0.70f : -0.70f));
            CHECK(lastPace<=1.88f);
        }
        ++follows;
        break;
    case vn::TASK::TASK_STAND_STILL:
        CHECK(!loading && !protectedPed && ctx->arg_count==3 && (args[2]==4500 || args[2]==750));
        ++holds;
        break;
    default: CHECK(false);
    }
    return VISE_OK;
}
int main() {
    vise_host_api_v1 api{};
    api.size = sizeof(api);
    api.abi_major = VISE_ABI_MAJOR;
    api.abi_minor = VISE_ABI_MINOR;
    api.query_capability = capability;
    api.invoke_native = simulate;
    api.target_image = image;
    api.resolve_native_name = lookup;
    const vise::Host host(&api);
    CHECK(!supported(host));
    sc::Inv inv(host);
    CHECK(!sc::outfit::Capture{}.enable(host));
    CHECK(sc::clockAvailable(host));
    CHECK(sc::gameMinuteOfDay(inv)==1439);
    rollover=true;
    CHECK(!sc::gameMinuteOfDay(inv));
    rollover=false;
    clockMinute=60;
    CHECK(!sc::gameMinuteOfDay(inv));
    clockMinute=0;
    CHECK(sc::gameMinuteOfDay(inv)==0);
    missing=true;
    CHECK(!sc::clockAvailable(host));
    missing=false;
    FootPort port(inv);
    Bridge bridge(port);
    sc::App app;
    CHECK(app.add({1,2},99,"anna")==0);
    missing=true;
    CHECK(sc::captureAppearance(host,inv,app.at(0)).empty());
    missing=false;
    const auto sample=sc::captureAppearance(host,inv,app.at(0));
    CHECK(sample.outfit==0xf0000088u && sample.visual==777);
    app.edit(0).meet.appearance=sample;
    auto restored=app.at(0);
    restored.persisted=true;
    CHECK(sc::captureAppearance(host,inv,restored).empty());
    changed=true;
    CHECK(port.acquire({91,{1,2},99,sample})==Reason::IdentityUncertain);
    CHECK(!follows && !holds);
    changed=false;
    pedX=32.f;
    CHECK(port.acquire({92,{1,2},99,sample})==Reason::None);
    CHECK(port.acquire({93,{1,2},99,{}})==Reason::IdentityUncertain);
    changed=true;
    CHECK(port.acquire({94,{1,2},99,sample})==Reason::IdentityUncertain);
    changed=false;
    pedX=46.f;
    CHECK(port.acquire({95,{1,2},99,sample})==Reason::IdentityUncertain);
    port.catchUp=navReady=true;
    pedX=260.f;
    changed=true;
    CHECK(port.acquire({96,{1,2},99,sample})==Reason::IdentityUncertain && !directMoves);
    changed=false;
    occupied=true;
    CHECK(port.acquire({97,{1,2},99,sample})==Reason::IdentityUncertain && !directMoves);
    occupied=false;
    CHECK(port.acquire({98,{1,2},99,sample})==Reason::None && directMoves==1);
    pedX=300.f;
    port.destination=sc::home::Point{30,0,0};
    CHECK(port.acquire({99,{1,2},99,sample,Mode::HomeMeet})==Reason::None && directMoves==2 && pedX==30.f);
    port.destination.reset();
    port.reset();
    port.catchUp=navReady=false;
    pedX=5.f;
    bridge.enable(true,0);
    const Intent start{IntentKind::Start,"anna"};
    loading=true;
    CHECK(bridge.request(start,1)==Answer::Accepted);
    bridge.step(app,1);
    CHECK(bridge.state().phase()==Phase::Idle);
    loading=false;
    CHECK(bridge.request(start,2)==Answer::Accepted);
    bridge.step(app,2);
    CHECK(bridge.state().phase()==Phase::Approach);
    for(unsigned t=250;t<=4000;t+=250) bridge.step(app,port.now=t);
    CHECK(follows==2 && !holds);
    CHECK(bridge.request({IntentKind::Wait,"anna"},4100)==Answer::Accepted);
    bridge.step(app,port.now=4100);
    CHECK(holds==1);
    protectedPed=true;
    bridge.step(app,port.now=8200);
    CHECK(bridge.state().phase()==Phase::Idle && holds==1 && follows==2);
    protectedPed=false;
    const Intent homeStart{IntentKind::Start,"anna",Mode::HomeMeet};
    CHECK(bridge.request(homeStart,8300)==Answer::Accepted);
    bridge.step(app,port.now=8300);
    CHECK(bridge.state().phase()==Phase::Idle);
    port.destination=sc::home::Point{30.01f,0,0};
    CHECK(!port.atHome());
    port.destination=sc::home::Point{30,0,0};
    CHECK(port.atHome());
    pedX=76.f;
    CHECK(!port.availableAtDoor(app.at(0)));
    pedX=5.f;
    CHECK(port.availableAtDoor(app.at(0)));
    CHECK(bridge.request(homeStart,8400)==Answer::Accepted);
    bridge.step(app,port.now=8400);
    bridge.step(app,port.now=8650);
    CHECK(bridge.state().phase()==Phase::Approach);
    pedX=28.5f;
    bridge.step(app,port.now=8900);
    CHECK(bridge.state().phase()==Phase::Wait && holds==2);
    CHECK(bridge.shutdown(9300));
    port.catchUp=true;
    for(unsigned scenario=0;scenario<7;++scenario) {
        port.reset();
        pedX=5.f;
        const Binding b{99,{1,2},99,sample,Mode::JoinMe,scenario!=0};
        CHECK(port.acquire(b)==Reason::None);
        visible=scenario==1;
        occupied=scenario==2;
        navReady=scenario!=3;
        Command move{};
        move.encounter=b.encounter;
        move.kind=scenario==4 ? CommandKind::Hold : CommandKind::Follow;
        port.now=10000;
        CHECK(port.execute(b,move));
        pedX=25.f;
        changed=scenario==5;
        for(unsigned t=10000;t<=23000;t+=250) {
            port.now=t;
            CHECK(port.observe(b).playerOk);
            CHECK(port.renew(b));
            if(t<16000) CHECK(!relocations);
        }
        changed=false;
        CHECK(relocations==(scenario==6 ? 1u : 0u));
    }
    CHECK(fastOrders>0);
    // Real bridge path: an interrupted interval does not count towards recovery.
    Bridge recovery(port);
    recovery.enable(true,24000);
    app.edit(0).recreated=true;
    ownMission=true;  // 5.5.21 : recreee par le mod = entite de mission, mais pas protegee pour autant
    pedX=5.f;
    CHECK(recovery.request(start,24001)==Answer::Accepted);
    recovery.step(app,port.now=24001);
    recovery.step(app,port.now=24250);
    pedX=27.f;
    for(unsigned t=24500;t<=35000;t+=250) {
        loading=t==28500;
        recovery.step(app,port.now=t);
        if(t<34750) CHECK(relocations==1);
    }
    CHECK(relocations==2);
    CHECK(recovery.state().phase()!=Phase::Idle);  // toujours prise en charge malgre le marqueur de mission
    CHECK(alphaResets==1 && visibleResets==1);
    ownMission=false;
    CHECK(recovery.shutdown(35500));
    app.edit(0).recreated=false;  // la suite teste une passante empruntee (dont une vraie entite de mission)
    Delay delay{};
    for(unsigned t=0;t<=10000;t+=250) CHECK(!delay.due(t,40.f-float(t)/1000));
    CHECK(!delay.due(20000,30.f));
    CHECK(!delay.due(20100,17.f));
    port.vehicles=true;
    groupTest=port.nativeGroup=true;
    Bridge ride(port,walkingConfig());
    ride.enable(true,36000);
    pedX=1.f;
    CHECK(ride.request(start,36000)==Answer::Accepted);
    auto stepRide=[&](unsigned t){ride.step(app,port.now=t);};
    stepRide(36000);
    stepRide(36250);
    const auto onFootOrders=follows;
    driving=true;
    nonCar=true; stepRide(36300); CHECK(!entries); nonCar=false;
    locked=true; stepRide(36500);
    locked=false; speed=3.f; stepRide(36750);
    speed=0; full=true; stepRide(37000);
    full=false; race=true; stepRide(38000);
    CHECK(!entries && seatReads==2);
    race=false; stepRide(39000); stepRide(39500);
    CHECK(entries==1 && follows==onFootOrders);
    aboard=true;
    speed=15.f;
    for(unsigned t=40000;t<=65000;t+=250) stepRide(t);
    CHECK(ride.state().phase()==Phase::Follow && entries==1 && !exits && follows==onFootOrders);
    driving=false; stepRide(65250);
    CHECK(!exits);
    speed=0; stepRide(65500); stepRide(65750);
    CHECK(exits==1 && follows==onFootOrders);
    aboard=false; stepRide(66000);
    CHECK(joined && follows==onFootOrders && exits==1 && entries==1);
    CHECK(!noShuffle);
    CHECK(ride.shutdown(66250));
    joined=true;
    Passenger cancel;
    driving=true;
    const vise::NativeHandle driver{7,8},passenger{1,2};
    CHECK(cancel.update(inv,driver,passenger,67000,true)==Passenger::Result::Travel);
    CHECK(entries==2);
    driving=false;
    CHECK(cancel.update(inv,driver,passenger,67250,true)==Passenger::Result::Walk);
    CHECK(exits==1 && !cancel.riding());
    for(unsigned scenario=0;scenario<5;++scenario) {
        joined=noShuffle=false;
        Bridge ending(port,walkingConfig());
        const auto startTime=70000+scenario*4000;
        ending.enable(true,startTime);
        driving=false;
        CHECK(ending.request(start,startTime)==Answer::Accepted);
        ending.step(app,port.now=startTime);
        ending.step(app,port.now=startTime+250);
        driving=true;
        const auto before=entries;
        ending.step(app,port.now=startTime+500);
        CHECK(entries==before+1);
        const auto held=holds;
        protectedPed=scenario==1;
        openingDoor=scenario==2;
        changed=scenario==3;
        loading=scenario==4;
        CHECK(ending.request({IntentKind::End,"anna"},startTime+750)==Answer::Accepted);
        ending.step(app,port.now=startTime+750);
        if(loading) {
            CHECK(holds==held);
            loading=false;
            ending.step(app,port.now=startTime+1000);
        }
        CHECK(ending.state().phase()==Phase::Idle);
        CHECK(holds==held+unsigned(scenario==0 || scenario==4));
        CHECK(exits==1 && entries==before+1);
        protectedPed=openingDoor=changed=false;
    }
    driving=false;
    joined=noShuffle=false;
    Bridge resume(port,walkingConfig());
    resume.enable(true,92000);
    CHECK(resume.request(start,92000)==Answer::Accepted);
    resume.step(app,port.now=92000);
    resume.step(app,port.now=92250);
    const auto walking=follows;
    driving=full=true;
    resume.step(app,port.now=92500);
    driving=full=false;
    resume.step(app,port.now=92750);
    CHECK(joined && follows==walking);
    driving=true;
    resume.step(app,port.now=93000);
    aboard=true;
    resume.step(app,port.now=93250);
    switched=true;
    speed=12.f;
    resume.step(app,port.now=93500);
    CHECK(exits==1);
    speed=0;
    resume.step(app,port.now=93750);
    resume.step(app,port.now=94000);
    CHECK(exits==2);
    CHECK(resume.shutdown(94250));
    groupTest=port.nativeGroup=false;
    driving=switched=aboard=false;
    const Binding oldBinding{201,{1,2},99,sample},newBinding{202,{1,2},99,sample};
    const auto sent=follows;
    CHECK(port.acquire(oldBinding)==Reason::None);
    Command release{};
    release.kind=CommandKind::Release;
    release.encounter=201;
    CHECK(port.execute(oldBinding,release));
    Command follow{};
    follow.kind=CommandKind::Follow;
    follow.encounter=201;
    CHECK(!port.execute(oldBinding,follow));
    CHECK(port.acquire(newBinding)==Reason::None);
    CHECK(!port.execute(newBinding,release) && !port.execute(oldBinding,release));
    CHECK(!port.execute(newBinding,follow));
    follow.encounter=202;
    CHECK(!port.execute({202,{3,4},99,sample},follow));
    CHECK(port.execute(newBinding,follow) && follows==sent+1);
    release.encounter=202;
    CHECK(port.execute(newBinding,release) && !port.execute(newBinding,follow));
    CHECK(groupRole(inv,{1,2})==GroupRole::Leader);
    CHECK(groupRole(inv,{2,3})==GroupRole::Member);
    Bridge couple(port,walkingConfig());
    couple.enable(true,100000);
    const auto heldBefore=holds;
    pedX=1.f;
    CHECK(couple.request(start,100000)==Answer::Accepted);
    couple.step(app,port.now=100000);
    couple.step(app,port.now=100250);
    CHECK(couple.state().phase()==Phase::Follow && holds==heldBefore);
    const auto slow=lastPace;
    const auto atRest=follows;
    speed=1.6f;
    couple.step(app,port.now=100350);
    CHECK(follows==atRest+1);
    for(unsigned t=100500;t<=102500;t+=250) couple.step(app,port.now=t);
    CHECK(follows==atRest+1);
    CHECK(lastPace>slow && lastPace<=1.85f);
    speed=0;
    for(unsigned t=102750;t<=104500;t+=250) couple.step(app,port.now=t);
    CHECK(lastPace==slow);
    const auto stableOrders=follows;
    for(unsigned t=104750;t<=110000;t+=250) {
        pedX=(t%1000<500) ? 2.f : 1.f;
        couple.step(app,port.now=t);
    }
    CHECK(follows==stableOrders);
    pedX=1.f;
    groupTest=port.nativeGroup=true;
    CHECK(couple.request({IntentKind::Wait,"anna"},110050)==Answer::Accepted);
    couple.step(app,port.now=110050);
    CHECK(couple.request({IntentKind::Follow,"anna"},110150)==Answer::Accepted);
    couple.step(app,port.now=110150);
    CHECK(joined);
    driving=full=true;
    Passenger blocked;
    full=false;
    otherDriver=true;
    const auto prevented=entries;
    CHECK(blocked.update(inv,driver,passenger,500,true)==Passenger::Result::Waiting);
    CHECK(entries==prevented);
    otherDriver=false;
    full=true;
    CHECK(blocked.update(inv,driver,passenger,1000,true)==Passenger::Result::Waiting);
    CHECK(!blocked.takeHint());
    CHECK(blocked.update(inv,driver,passenger,9200,true)==Passenger::Result::Waiting);
    CHECK(blocked.takeHint() && !blocked.takeHint());
    CHECK(blocked.update(inv,driver,passenger,120000,true)==Passenger::Result::Waiting);
    CHECK(!blocked.takeHint());
    const auto prior=entries;
    for(unsigned t=110250;t<=127000;t+=250) couple.step(app,port.now=t);
    CHECK(couple.state().phase()==Phase::Follow && entries==prior);
    full=false;
    for(unsigned t=127250;t<=129000;t+=250) couple.step(app,port.now=t);
    CHECK(entries==prior+1);
    bothSeats=true;
    for(unsigned t=129250;t<=144000;t+=250) couple.step(app,port.now=t);
    CHECK(entries==prior+1 && lastSeat==1);
    bothSeats=false;
    for(unsigned t=144250;t<=164000;t+=250) couple.step(app,port.now=t);
    CHECK(entries==prior+1);
    aboard=true;
    couple.step(app,port.now=164250);
    driving=false;
    couple.step(app,port.now=164500);
    CHECK(exits==2);
    driving=true;
    couple.step(app,port.now=164600);
    aboard=false;
    couple.step(app,port.now=164700);
    aboard=true;
    couple.step(app,port.now=164800);
    CHECK(entries==prior+1 && exits==2);
    driving=false;
    couple.step(app,port.now=165000);
    couple.step(app,port.now=165500);
    CHECK(exits==3);
    aboard=false;
    const auto beforeResume=follows;
    couple.step(app,port.now=165750);
    CHECK(joined && follows==beforeResume);
    CHECK(couple.shutdown(166000));
    groupTest=port.nativeGroup=true;
    joins=leaves=0;
    Bridge group(port,walkingConfig());
    group.enable(true,170000);
    CHECK(group.request(start,170000)==Answer::Accepted);
    group.step(app,port.now=170000);
    group.step(app,port.now=170100);
    CHECK(joined && joins==1);
    auto walkingOrders=follows;
    port.closeGroup=true;
    speed=1.5f;
    for(unsigned t=170200;t<174000;t+=100) group.step(app,port.now=t);
    CHECK(joined && follows==walkingOrders && joins==1);
    pedX=2.2f;
    for(unsigned t=174000;t<174500;t+=100) group.step(app,port.now=t);
    CHECK(follows==walkingOrders);
    group.step(app,port.now=174500);
    CHECK(joined && follows==walkingOrders+1 && joins==1);
    for(unsigned t=174600;t<177500;t+=100) group.step(app,port.now=t);
    CHECK(follows==walkingOrders+1);
    wall=true;
    for(unsigned t=177500;t<179000;t+=100) group.step(app,port.now=t);
    wall=false;
    passengerDoor=true;
    for(unsigned t=179000;t<180200;t+=100) group.step(app,port.now=t);
    CHECK(follows==walkingOrders+1);
    passengerDoor=false;
    rightSide=true;
    for(unsigned t=180200;t<181400;t+=100) group.step(app,port.now=t);
    CHECK(follows==walkingOrders+2 && joined);
    speed=0;
    for(unsigned t=181400;t<183900;t+=100) group.step(app,port.now=t);
    CHECK(follows==walkingOrders+2);
    pedX=1.f;
    group.step(app,port.now=183900);
    CHECK(group.request({IntentKind::Wait,"anna"},184000)==Answer::Accepted);
    group.step(app,port.now=184000);
    CHECK(!joined && leaves==1);
    CHECK(group.request({IntentKind::Follow,"anna"},184200)==Answer::Accepted);
    group.step(app,port.now=184200);
    CHECK(joined && joins==2);
    CHECK(group.request({IntentKind::End,"anna"},184400)==Answer::Accepted);
    group.step(app,port.now=184400);
    CHECK(!joined && leaves==2);
    CHECK(group.request(start,185000)==Answer::Accepted);
    group.step(app,port.now=185000);
    group.step(app,port.now=185100);
    CHECK(joined);
    // Fresh seat policy for this scenario. Earlier protected peds cannot be modified.
    noShuffle=false;
    const auto carEntries=entries, carExits=exits;
    driverDoor=true;
    group.step(app,port.now=185200);
    driverDoor=false;
    driving=true;
    group.step(app,port.now=185250);
    CHECK(joined && leaves==2 && entries==carEntries+1 && noShuffle);
    aboard=atWheel=true;
    driving=false;
    speed=4.f;
    group.step(app,port.now=185300);
    CHECK(exits==carExits);
    speed=0;
    group.step(app,port.now=185400);
    CHECK(exits==carExits+1);
    group.step(app,port.now=185500);
    CHECK(exits==carExits+1);
    aboard=atWheel=false;
    group.step(app,port.now=185600);
    CHECK(!noShuffle);
    CHECK(group.shutdown(185700));
    CHECK(!joined);
    const auto count=entries;
    Passenger isolated;
    driving=true;
    CHECK(isolated.update(inv,driver,passenger,186000,false)==Passenger::Result::Waiting);
    CHECK(entries==count);
    joined=aboard=true;
    actualSeat=0;
    Passenger early;
    CHECK(early.update(inv,driver,passenger,186100,true)==Passenger::Result::Travel);
    CHECK(early.riding() && early.seatIndex()==0 && entries==count);
    aboard=false;
    Passenger alternate;
    CHECK(alternate.update(inv,driver,passenger,186200,true)==Passenger::Result::Travel);
    CHECK(alternate.seatIndex()==1 && entries==count+1);
    aboard=true;
    CHECK(alternate.update(inv,driver,passenger,186300,true)==Passenger::Result::Travel);
    CHECK(alternate.riding() && alternate.seatIndex()==0 && entries==count+1);
    // Lien buddy (5.5.12) : pose des l'approche, aucun ordre de marche ensuite, arrivee a ~2 m, liberation propre.
    driving=aboard=joined=switched=false;
    actualSeat=1;
    port.vehicles=false;
    groupTest=port.nativeGroup=port.buddy=true;
    pedX=12.f;
    const auto unblocked0=unblocked, wanders0=wanders;  // 5.5.27 : les scenarios precedents liberent aussi
    Bridge linked(port,walkingConfig());
    linked.enable(true,200000);
    CHECK(linked.request(start,200000)==Answer::Accepted);
    for(unsigned t=200000;t<=201000;t+=250) linked.step(app,port.now=t);
    CHECK(joined && buddyOn && buddyCalls==1);
    const auto ordersLinked=follows;
    for(unsigned t=201250;t<=204000;t+=250) { pedX=std::max(1.8f,pedX-1.f); linked.step(app,port.now=t); }
    CHECK(follows==ordersLinked);                 // le jeu l'amene : aucun ordre par-dessus
    CHECK(linked.state().phase()==Phase::Follow); // 1,8 m liee = arrivee
    CHECK(linked.request({IntentKind::End,"anna"},204250)==Answer::Accepted);
    for(unsigned t=204250;t<=205000;t+=250) linked.step(app,port.now=t);
    CHECK(linked.state().phase()==Phase::Idle);
    CHECK(!buddyOn && !joined && buddyCalls==2 && unblocked==unblocked0+1 && wanders==wanders0+1 && released==3);
    CHECK(linked.shutdown(205250));
    // Liberation tenace (5.5.17) : encore liee apres les retraits de base ; les retraits suivants s'arretent
    // des que la relecture confirme la sortie (ici au 2e : "suiveur"), sans jamais vider la liste du joueur.
    port.releaseExtra=true;
    extraBlip=true;
    pedX=12.f;
    Bridge sticky(port,walkingConfig());
    sticky.enable(true,206000);
    CHECK(sticky.request(start,206000)==Answer::Accepted);
    for(unsigned t=206000;t<=207000;t+=250) sticky.step(app,port.now=t);
    CHECK(joined && buddyOn);
    stickyBuddy=true;
    CHECK(sticky.request({IntentKind::End,"anna"},207250)==Answer::Accepted);
    for(unsigned t=207250;t<=208000;t+=250) sticky.step(app,port.now=t);
    CHECK(sticky.state().phase()==Phase::Idle && !stickyBuddy && extraSteps==2 && !joined);
    CHECK(sticky.shutdown(208250));
    // Passante accompagnee (5.5.16) : elle quitte son groupe d'origine, puis se lie au joueur.
    pedX=12.f;
    accompanied=true;
    Bridge paired(port,walkingConfig());
    paired.enable(true,210000);
    CHECK(paired.request(start,210000)==Answer::Accepted);
    for(unsigned t=210000;t<=211000;t+=250) paired.step(app,port.now=t);
    CHECK(!accompanied && ownLeaves==1 && joined && buddyOn);
    CHECK(paired.request({IntentKind::End,"anna"},211250)==Answer::Accepted);
    for(unsigned t=211250;t<=212000;t+=250) paired.step(app,port.now=t);
    CHECK(paired.state().phase()==Phase::Idle && !buddyOn && !joined && ownLeaves==1);
    CHECK(paired.shutdown(212250));
    // Passante recreee (5.5.23, essai 5.5.22) : entite de mission creee par le mod. Attends ici, Suis-moi, puis
    // Terminer : elle doit quitter le groupe et le lien compagnon, et repartir se promener.
    pedX=12.f;
    app.edit(0).recreated=true;
    ownMission=true;
    const auto wandersBefore=wanders;
    const auto givenBefore=givenBack;
    Bridge rebuilt(port,walkingConfig());
    rebuilt.enable(true,214000);
    CHECK(rebuilt.request(start,214000)==Answer::Accepted);
    for(unsigned t=214000;t<=216000;t+=250) { pedX=std::max(1.8f,pedX-2.f); rebuilt.step(app,port.now=t); }
    CHECK(joined && buddyOn && rebuilt.state().phase()==Phase::Follow);
    CHECK(rebuilt.request({IntentKind::Wait,"anna"},216250)==Answer::Accepted);
    for(unsigned t=216250;t<=217000;t+=250) rebuilt.step(app,port.now=t);
    CHECK(!joined && !buddyOn);
    CHECK(rebuilt.request({IntentKind::Follow,"anna"},217250)==Answer::Accepted);
    for(unsigned t=217250;t<=218000;t+=250) rebuilt.step(app,port.now=t);
    CHECK(joined && buddyOn);
    CHECK(rebuilt.request({IntentKind::End,"anna"},218250)==Answer::Accepted);
    for(unsigned t=218250;t<=219000;t+=250) rebuilt.step(app,port.now=t);
    CHECK(rebuilt.state().phase()==Phase::Idle && !joined && !buddyOn && wanders==wandersBefore+1);
    CHECK(givenBack==givenBefore+1);  // 5.5.26 : rendue au jeu, plus figee
    CHECK(rebuilt.shutdown(219250));
    {
        // 5.5.27 : recreee, venue au domicile sans entrer dans le groupe (essai 5.5.26 : figee dans le hall).
        // La fin doit lui donner une promenade, la rendre au jeu, et ne pas l'effacer par un arret de 750 ms.
        port.reset();
        pedX=5.f;
        port.destination=sc::home::Point{30,0,0};
        const Binding hb{98,{1,2},99,sample,Mode::HomeMeet,true};
        CHECK(port.acquire(hb)==Reason::None);
        const auto w0=wanders, g0=givenBack, h0=holds;
        Command rel{};
        rel.encounter=hb.encounter;
        rel.kind=CommandKind::Release;
        CHECK(port.execute(hb,rel));
        CHECK(wanders==w0+1 && givenBack==g0+1 && holds==h0);
        port.destination.reset();
    }
    ownMission=false;
    app.edit(0).recreated=false;
    std::puts("FootPort OK");
}
