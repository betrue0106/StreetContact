#pragma once
#include <algorithm>
#include "EncounterBridge.hpp"
#include "Home.hpp"
#include "SafePoint.hpp"
#include "Passenger.hpp"
#include "PhotoVise.hpp"
#include "AppearanceVise.hpp"
#include <vise_natives.hpp>
#include <cstdio>

namespace sc::companion {
// Experimental, opt-in. Argument layouts cross-checked against ViceNET 06eac589,
// plugin/third_party/vicehook/natives.h. No ownership flags, deletion or global task reset.
namespace vn = vise::natives;
inline bool supported(const vise::Host& host) {
    vise_target_image_info_v1 info{};
    info.size = sizeof(info);
    if (host.target_image(&info) != VISE_OK || !info.build.data || info.build.len > 96 ||
        std::string_view(info.build.data, info.build.len) != vn::kBuild) return false;
    auto match = [&](const char* name, Word expected) {
        Word actual{};
        return host.resolve_native_name(name, &actual) == VISE_OK && actual == expected;
    };
#define SC_CHECK_NATIVE(n) match(#n, vn::n)
    return SC_CHECK_NATIVE(TASK::TASK_FOLLOW_TO_OFFSET_OF_ENTITY) && SC_CHECK_NATIVE(TASK::TASK_STAND_STILL) &&
           SC_CHECK_NATIVE(ENTITY::IS_ENTITY_A_MISSION_ENTITY) && SC_CHECK_NATIVE(ENTITY::HAS_ENTITY_CLEAR_LOS_TO_ENTITY) &&
           SC_CHECK_NATIVE(PED::IS_PED_IN_ANY_VEHICLE) && SC_CHECK_NATIVE(DLC::GET_IS_LOADING_SCREEN_ACTIVE) &&
           SC_CHECK_NATIVE(ANIMSCENE::_IS_CUTSCENE_PLAYING) && SC_CHECK_NATIVE(STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS);
#undef SC_CHECK_NATIVE
}
inline bool catchUpSupported(const vise::Host& host) {
    auto match=[&](const char* name,Word expected) {
        Word actual{};
        return host.resolve_native_name(name,&actual)==VISE_OK && actual==expected;
    };
#define SC_CATCH(n) match(#n,vn::n)
    return SC_CATCH(ENTITY::SET_ENTITY_COORDS) && SC_CATCH(ENTITY::IS_ENTITY_ON_SCREEN) &&
        SC_CATCH(ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY) && SC_CATCH(ENTITY::IS_ENTITY_IN_WATER) &&
        SC_CATCH(ENTITY::IS_ENTITY_IN_AIR) && SC_CATCH(PED::IS_PED_RAGDOLL) && SC_CATCH(PED::IS_PED_ON_FOOT) &&
        SC_CATCH(PATH::IS_NAVMESH_LOADED_IN_AREA) && SC_CATCH(PATH::GET_SAFE_COORD_FOR_PED) &&
        SC_CATCH(CAMERA::IS_SPHERE_VISIBLE) && SC_CATCH(MISC::IS_POSITION_OCCUPIED);
#undef SC_CATCH
}
struct Delay {
    Ms since{}, last{}, cooldown{};
    float baseline{};
    bool tracking=false;
    bool due(Ms now,float gap) {
        if (!(gap>=18.f && gap<=75.f) || now<cooldown) { tracking=false; return false; }
        if (!tracking || now<last || now-last>1000 || gap<=baseline-1.f) {
            tracking=true;
            since=now;
            baseline=gap;
        }
        last=now;
        if(now-since<6000) return false;
        tracking=false;
        return true;
    }
};
inline Config walkingConfig() {
    Config cfg{};
    cfg.sideBySide=true;
    cfg.stopAt=1.25f;
    cfg.resumeAt=1.85f;
    return cfg;
}
enum class GroupRole { Unknown, Alone, Leader, Member };
inline bool groupSupported(const vise::Host& host) {
    auto has=[&](const char* name,Word expected) {
        Word actual{};
        return host.resolve_native_name(name,&actual)==VISE_OK && actual==expected;
    };
    return has("PED::IS_PED_IN_GROUP",vn::PED::IS_PED_IN_GROUP) &&
        has("PED::GET_PED_GROUP_INDEX",vn::PED::GET_PED_GROUP_INDEX) &&
        has("PED::DOES_GROUP_EXIST",vn::PED::DOES_GROUP_EXIST) &&
        has("PED::GET_PED_AS_GROUP_LEADER",vn::PED::GET_PED_AS_GROUP_LEADER);
}
inline GroupRole groupRole(const Inv& inv,Ref ref) {
    const auto ped=handleOf(ref);
    const auto member=inv.try_call<bool>(vn::PED::IS_PED_IN_GROUP,ped,false);
    if(!member) return GroupRole::Unknown;
    const auto group=inv.try_call<vise::NativeHandle>(vn::PED::GET_PED_GROUP_INDEX,ped);
    if(!group) return GroupRole::Unknown;
    if(!group->valid()) return *member ? GroupRole::Unknown : GroupRole::Alone;
    if(askBool(inv,vn::PED::DOES_GROUP_EXIST,*group)!=1) return GroupRole::Unknown;
    const auto leader=inv.try_call<vise::NativeHandle>(vn::PED::GET_PED_AS_GROUP_LEADER,*group);
    if(!leader || !leader->valid()) return GroupRole::Unknown;
    return *leader==ped ? GroupRole::Leader : GroupRole::Member;
}
inline bool membershipSupported(const vise::Host& host) {
    Word h{};
    return groupSupported(host) &&
        host.resolve_native_name("PED::SET_PED_AS_GROUP_MEMBER",&h)==VISE_OK && h==vn::PED::SET_PED_AS_GROUP_MEMBER &&
        host.resolve_native_name("PED::REMOVE_PED_FROM_GROUP",&h)==VISE_OK && h==vn::PED::REMOVE_PED_FROM_GROUP;
}
class FootPort {
    const Inv& inv_;
    using Handle=vise::NativeHandle;
    Ms nextRenderCheck_=0;
    int previousRender_=-1;
    unsigned renderChecks_=0;
    bool correctedAlpha_=false, correctedVisible_=false;
    void checkRender(const Binding& b,float distance) {
        if(!b.created || !owns(b) || !valid_ || renderChecks_>=20 || now<nextRenderCheck_) return;
        nextRenderCheck_=now+1000;
        ++renderChecks_;
        const auto h=handleOf(b.ref);
        const auto visible=inv_.try_call<bool>(vn::ENTITY::IS_ENTITY_VISIBLE,h);
        const auto ready=inv_.try_call<bool>(vn::PED::IS_PED_READY_TO_RENDER,h);
        const int alpha=inv_.try_call<int>(vn::ENTITY::GET_ENTITY_ALPHA,h).value_or(-1);
        const int v=visible ? int(*visible) : -1;
        const int r=ready ? int(*ready) : -1;
        const int state=(v+1)*1000+(r+1)*300+std::clamp(alpha,-1,255)+1;
        if(traceAcquire && (previousRender_!=state || renderChecks_==5 || renderChecks_==20)) {
            char line[120];
            std::snprintf(line,sizeof line,"rendu cree visible=%d pret=%d alpha=%d mesure=%u",v,r,alpha,renderChecks_);
            traceAcquire(line,distance);
        }
        previousRender_=state;
        // Only correct a confirmed invisible state after loading, never a partial fade.
        if(r!=1 || renderChecks_<2 || (v!=0 && alpha!=0) ||
           (!b.appearance.empty() && !b.appearance.matches(readAppearance(inv_,b.ref,b.appearance)))) return;
        if(v==0 && !correctedVisible_) {
            correctedVisible_=true;
            inv_.invoke_void(vn::ENTITY::SET_ENTITY_VISIBLE,h,true);
        }
        if(alpha==0 && !correctedAlpha_) {
            correctedAlpha_=true;
            inv_.invoke_void(vn::ENTITY::RESET_ENTITY_ALPHA,h);
        }
    }
    Handle joined_{};
    bool triedGroup_=false;
    bool buddied_=false;  // lien buddy pose par nous sur ce contact
    bool freeAfter_=false;  // lien retire : lui rendre une promenade a la liberation
    Ms nextJoinTry_=0;
    static constexpr float kBuddyJoinAt=25.f;  // adhesion des l'approche (essai 5.5.11 : 52 s pour 12 m sans lien)
    bool ledByPlayer(Handle g) const {
        if(!g.valid() || askBool(inv_,vn::PED::DOES_GROUP_EXIST,g)!=1) return false;
        const auto leader=inv_.try_call<Handle>(vn::PED::GET_PED_AS_GROUP_LEADER,g);
        return leader && *leader==player_;
    }
    // Passante accompagnee (groupe du jeu, couple d'amis...) : elle quitte son groupe d'origine pour te suivre.
    // Jamais si elle est deja dans le groupe du joueur ; confirme par relecture (elle doit etre seule ensuite).
    bool leaveOwnGroup(Handle ped,Handle playerGroup) {
        // Meme forme d'appel que groupRole : (Ped, BOOL).
        const auto member=inv_.try_call<bool>(vn::PED::IS_PED_IN_GROUP,ped,false);
        if(!member || !*member) return false;
        const auto own=inv_.try_call<Handle>(vn::PED::GET_PED_GROUP_INDEX,ped);
        if(!own || *own==playerGroup) return false;
        if(!inv_.invoke_void(vn::PED::REMOVE_PED_FROM_GROUP,ped)) return false;
        const auto still=inv_.try_call<bool>(vn::PED::IS_PED_IN_GROUP,ped,false);
        const bool alone=still && !*still;
        if(traceGroup) traceGroup(alone ? "sortie de son groupe d'origine" : "sortie de son groupe d'origine non confirmee");
        return alone;
    }
    // Retire le lien buddy et rend au contact ses reactions normales (meme poignee, donc meme personne).
    // Le jeu libere ses passants ainsi : SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(ped, 0) (WalkSpy, 15/12).
    void unbuddy(Handle ped) {
        if(!buddied_) return;
        const bool off=inv_.invoke_void(vn::PED::_SET_BLOCK_EVENTS_FOR_BUDDY_PEDS,player_,ped,false,false);
        const bool events=inv_.invoke_void(vn::PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS,ped,false);
        // (0,0) ne suffit pas (essai 5.5.13) : elle restait coequipiere pour le jeu (point turquoise sur la carte,
        // taxi refuse). On la sort vraiment du mode compagnon, de la liste du joueur et on retire son point.
        const bool mode=inv_.invoke_void(vn::PED::_SET_ENABLE_BUDDY_MODE,ped,false);
        const bool list=inv_.invoke_void(vn::PED::_BUDDY_REMOVE_PED,player_,ped);
        const bool blip=inv_.invoke_void(vn::PED::_CLEAR_BUDDY_BLIP,ped);
        auto still=inv_.try_call<bool>(vn::PED::_ARE_BOTH_PEDS_IN_SAME_BUDDY_GROUP,player_,ped);
        // Essai 5.5.16 : malgre ces appels, elle restait dans le groupe compagnon du joueur (point turquoise,
        // taxi bloque). Retraits supplementaires, un par un, arretes des que la relecture confirme la sortie.
        // Aucun ne touche le joueur seul : Lucia, si elle est compagne, n'est jamais retiree.
        const auto step=[&](const char* label,auto&& call) {
            if(!still || !*still) return;
            const bool ok=call();
            still=inv_.try_call<bool>(vn::PED::_ARE_BOTH_PEDS_IN_SAME_BUDDY_GROUP,player_,ped);
            if(traceGroup) {
                char line[120];
                std::snprintf(line,sizeof line,"retrait %s : %s",label,
                              !ok ? "appel refuse" : !still ? "lecture indisponible" : *still ? "encore liee" : "sortie confirmee");
                traceGroup(line);
            }
        };
        if(releaseExtra) {
            step("inverse",[&]{ return inv_.invoke_void(vn::PED::_BUDDY_REMOVE_PED,ped,player_); });
            step("suiveur",[&]{ return inv_.invoke_void(vn::PED::_REMOVE_FOLLOWER_FROM_PED,player_,ped,false,false); });
            step("suiveur inverse",[&]{ return inv_.invoke_void(vn::PED::_REMOVE_FOLLOWER_FROM_PED,ped,player_,false,false); });
            step("liste de la passante",[&]{ return inv_.invoke_void(vn::PED::_BUDDY_CLEAR_PEDS,ped); });
            const bool ally=inv_.invoke_void(vn::PED::_SET_PED_PLAYER_ALLY,ped,false);
            inv_.invoke_void(vn::PED::_CLEAR_BUDDY_BLIP,ped);
            if(traceGroup) traceGroup(ally ? "alliee du joueur : non" : "alliee du joueur : appel refuse");
        }
        const auto group=inv_.try_call<bool>(vn::PED::_HAS_BUDDY_GROUP,ped);
        buddied_=false;
        freeAfter_=true;
        if(traceGroup) {
            traceGroup(off && events && mode && list && blip ? "lien buddy retire" : "retrait du lien buddy incomplet");
            traceGroup(!still || !group ? "liberation : lecture indisponible" :
                       *still ? "liberation : encore dans le groupe compagnon du joueur" :
                       *group ? "liberation : sortie du joueur, groupe compagnon encore attache" :
                                "liberation : plus aucun lien compagnon");
        }
    }
    bool detach(const Binding& b) {
        if(!joined_.valid()) return true;
        const auto ped=handleOf(b.ref);
        unbuddy(ped);
        const auto g=inv_.try_call<Handle>(vn::PED::GET_PED_GROUP_INDEX,ped);
        if(!g) return false;
        if(*g==joined_) {
            if(!ledByPlayer(*g) || !inv_.invoke_void(vn::PED::REMOVE_PED_FROM_GROUP,ped)) return false;
            const auto after=inv_.try_call<Handle>(vn::PED::GET_PED_GROUP_INDEX,ped);
            if(!after || *after==joined_) return false;
        }
        joined_={};
        if(traceGroup) traceGroup("fin du suivi en groupe");
        return true;
    }
    bool join(const Binding& b,float maxGap=2.f,bool once=true) {
        if(!nativeGroup || triedGroup_ || !valid_ || !owns(b) || approachingHome_ || gap_>maxGap) return false;
        if(once) triedGroup_=true;
        const auto ped=handleOf(b.ref);
        const auto g=inv_.try_call<Handle>(vn::PED::GET_PED_GROUP_INDEX,player_);
        if(!g || !ledByPlayer(*g) || !onFoot(player_) || !onFoot(ped) ||
           askBool(inv_,vn::PED::IS_PED_GETTING_INTO_A_VEHICLE,player_)!=0 ||
           (!b.appearance.empty() && !b.appearance.matches(readAppearance(inv_,b.ref,b.appearance))) ||
           (groupRole(inv_,b.ref)!=GroupRole::Alone && !leaveOwnGroup(ped,*g))) {
            if(traceGroup) traceGroup("groupe indisponible, suivi classique");
            return false;
        }
        if(!inv_.invoke_void(vn::PED::SET_PED_AS_GROUP_MEMBER,ped,*g)) return false;
        const auto current=inv_.try_call<Handle>(vn::PED::GET_PED_GROUP_INDEX,ped);
        if(!current || *current!=*g) {
            if(traceGroup) traceGroup("adhesion non confirmee");
            return false;
        }
        joined_=*g;
        task_.reset();
        waitingHome_=false;
        if(traceGroup) traceGroup("adhesion confirmee, marche native");
        if(buddy) {
            // Meme sequence que le jeu pour Lucia (WalkSpy, 15/12) : groupe du joueur, puis lien buddy (joueur, compagnon, 1, 0).
            buddied_=inv_.invoke_void(vn::PED::_SET_BLOCK_EVENTS_FOR_BUDDY_PEDS,player_,ped,true,false);
            const auto same=buddied_ ? inv_.try_call<bool>(vn::PED::_ARE_BOTH_PEDS_IN_SAME_BUDDY_GROUP,player_,ped) : std::nullopt;
            if(traceGroup) traceGroup(!buddied_ ? "lien buddy refuse" : !same ? "lien buddy pose, lecture indisponible" :
                                      *same ? "lien buddy confirme" : "lien buddy pose, non confirme");
        }
        return true;
    }
    bool approachingHome_ = false, waitingHome_=false;
    Delay delay_;
    Passenger passenger_;
    bool allowTravel_=false, interrupted_=false;
    float gap_=0;
    float speed_=0, issuedPace_=0;
    bool moving_=false, startWalk_=false;
    std::optional<Ms> wideSince_;
    Ms nextNudge_=0, nextSample_=0;
    bool clearWalk_=false;
    float rawSpeed_=0.f, side_=1.f;
    void closeWalk(const Binding& b) {
        if(traceWalk && now>=nextSample_ && rawSpeed_>0.20f) {
            traceWalk("groupe",gap_,rawSpeed_);
            nextSample_=now+2500;
        }
        if(buddied_ || !closeGroup || !valid_ || !clearWalk_ || approachingHome_ || waitingHome_ ||
           rawSpeed_<0.35f || rawSpeed_>2.05f || gap_<1.20f || gap_>6.f ||
           std::abs(last_.z-current_.z)>0.55f || !allowTravel_ || now<nextNudge_) {
            wideSince_.reset();
            return;
        }
        if(!wideSince_ || now<*wideSince_) wideSince_=now;
        if(now-*wideSince_<500) return;
        const auto ped=handleOf(b.ref);
        if(askBool(inv_,vn::PED::IS_PED_ON_FOOT,player_)!=1 ||
           askBool(inv_,vn::PED::IS_PED_ON_FOOT,ped)!=1 ||
           askBool(inv_,vn::PED::IS_PED_GETTING_INTO_A_VEHICLE,player_)!=0 ||
           askBool(inv_,vn::PED::IS_PED_GETTING_INTO_A_VEHICLE,ped)!=0) {
            wideSince_.reset();
            return;
        }
        const auto local=inv_.try_call<vise::Vec3>(vn::ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS,player_,last_);
        wideSince_.reset();
        if(!local || !finite3(*local) || local->y>0.55f ||
           std::abs(std::hypot(local->x,local->y)-gap_)>0.4f) return;
        if(std::abs(local->x)>0.30f) side_=local->x<0 ? -1.f : 1.f;
        const vise::Vec3 target{side_*0.70f,0.10f,0.f};
        const float pace=std::clamp(rawSpeed_+std::clamp((gap_-0.8f)*0.22f,0.12f,0.36f),1.05f,1.88f);
        nextNudge_=now+3100;
        if(inv_.invoke_void(vn::TASK::TASK_FOLLOW_TO_OFFSET_OF_ENTITY,ped,player_,target,pace,
                            1800,0.13f,true,false,false,false,false) && traceWalk)
            traceWalk(side_<0 ? "rapprochement gauche":"rapprochement droite",gap_,pace);
    }
    std::optional<Ms> quiet_, lag_;
    void resetStride() {
        wideSince_.reset(); nextNudge_=nextSample_=0; clearWalk_=false; rawSpeed_=0;
        moving_=startWalk_=false;
        quiet_.reset();
        lag_.reset();
        speed_=0;
    }
    bool behind_=false, issuedBehind_=false;
    const char* lastStatus_=nullptr;
    float paceForWalk() const {
        const float bonus=std::clamp((gap_-1.25f)*0.085f,0.f,0.38f);
        const float limit=speed_>2.2f ? 3.5f : std::clamp(speed_+0.22f,1.55f,1.88f);
        const float base=std::min(limit,std::max(1.15f,speed_+0.05f)+bonus);
        return std::min(3.5f,base+std::max(0.f,gap_-9.f)*0.22f);
    }
    bool grounded(vise::NativeHandle h) const {
        return askBool(inv_,vn::PED::IS_PED_ON_FOOT,h)==1 &&
            askBool(inv_,vn::ENTITY::IS_ENTITY_IN_AIR,h)==0 &&
            askBool(inv_,vn::ENTITY::IS_ENTITY_IN_WATER,h)==0 &&
            askBool(inv_,vn::PED::IS_PED_RAGDOLL,h)==0 &&
            askBool(inv_,vn::ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY,h)==1;
    }
    bool bringLive(const Binding& b) {
        const auto ped=handleOf(b.ref);
        if(!catchUp || b.created || b.appearance.empty() || !worldReady() ||
           !grounded(player_) || !onFoot(ped) || askBool(inv_,vn::PED::IS_PED_ON_FOOT,ped)!=1 ||
           askBool(inv_,vn::PED::IS_PED_RAGDOLL,ped)!=0 ||
           askBool(inv_,vn::ENTITY::IS_ENTITY_ON_SCREEN,ped)!=0 ||
           askBool(inv_,vn::ENTITY::IS_ENTITY_A_MISSION_ENTITY,ped)!=0) return false;
        const auto center=approachingHome_ && destination ?
            vise::Vec3{destination->x,destination->y,destination->z} : current_;
        // Use the exact live handle. No search by model, no second spawn.
        for(auto d : {vise::Vec3{0,-5,0},vise::Vec3{5,0,0},vise::Vec3{-5,0,0},vise::Vec3{0,5,0}}) {
            const vise::Vec3 probe{center.x+d.x,center.y+d.y,center.z};
            alignas(16) float out[16]{NAN,NAN,NAN};
            if(!inv_.try_call<bool>(vn::PATH::GET_SAFE_COORD_FOR_PED,probe,true,out+0,0).value_or(false)) continue;
            const vise::Vec3 point{out[0],out[1],out[2]};
            if(!finite3(point) || delta(point,probe)>2.f || delta(point,current_)<2.f ||
               !inv_.try_call<bool>(vn::PATH::IS_NAVMESH_LOADED_IN_AREA,point,ped).value_or(false) ||
               inv_.try_call<bool>(vn::MISC::IS_POSITION_OCCUPIED,point,1.2f,false,true,true,false,false,player_,false).value_or(true)) continue;
            if(!b.appearance.matches(readAppearance(inv_,b.ref,b.appearance))) return false;
            if(traceAcquire) traceAcquire("rappel direct du contact existant",gap_);
            return inv_.invoke_void(vn::ENTITY::SET_ENTITY_COORDS,ped,point,false,false,false,false,0.f);
        }
        return false;
    }
    bool recover(const Binding& b) {
        const auto ped=handleOf(b.ref);
        if (!worldReady() || !grounded(player_) || !grounded(ped) ||
            askBool(inv_,vn::ENTITY::IS_ENTITY_ON_SCREEN,ped)!=0 ||
            inv_.try_call<bool>(vn::CAMERA::IS_SPHERE_VISIBLE,last_,1.8f).value_or(true) ||
            !b.appearance.matches(readAppearance(inv_,b.ref,b.appearance))) return false;
        const auto point=placement::find(inv_,player_,current_,9.f,&ped);
        if (!point) return false;
        // An ambiguous return must never trigger a second immediate relocation.
        delay_.cooldown=now+30000;
        if (!inv_.invoke_void(vn::ENTITY::SET_ENTITY_COORDS,ped,*point,false,false,false,false,0.f)) return false;
        gap_=delta(*point,current_);
        last_=*point;
        return true;
    }
    vise::NativeHandle player_{};
    vise::Vec3 last_{}, target_{}, current_{};
    std::uint64_t id_ = 0;
    Ref boundRef_{};
    bool owns(const Binding& b) const {
        return id_ && id_==b.encounter && boundRef_==b.ref;
    }
    Ms issued_ = 0;
    std::optional<CommandKind> task_;
    bool valid_ = false, previous_ = false;
    static float delta(vise::Vec3 a, vise::Vec3 b) {
        return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z);
    }
    bool onFoot(vise::NativeHandle p) const {
        return !inv_.try_call<bool>(vn::PED::IS_PED_IN_ANY_VEHICLE, p, false, false, false).value_or(true);
    }
    bool issue(const Binding& b, CommandKind kind) {
        if (!valid_ || !owns(b)) return false;
        const int duration = kind==CommandKind::Follow && !approachingHome_ ? 12000 : 4500;
        const auto ped = handleOf(b.ref);
        if (approachingHome_ && kind!=CommandKind::Hold) {
            if (!destination) return false;
            const vise::Vec3 door{destination->x,destination->y,destination->z};
            const bool ok=inv_.invoke_void(vn::TASK::TASK_GO_TO_COORD_ANY_MEANS,ped,door,1.35f,
                                           vise::NativeHandle{},false,786603u,-1.f);
            if(ok) { issued_=now; task_=kind; }
            return ok;
        }

        const auto offset=approachingHome_ ? vise::Vec3{0.f,-0.5f,0.f} : behind_ ? vise::Vec3{0.f,-0.95f,0.f} : vise::Vec3{0.73f,0.f,0.f};
        const float pace=approachingHome_ ? 2.f : paceForWalk();
        const bool ok = kind == CommandKind::Hold
            ? inv_.invoke_void(vn::TASK::TASK_STAND_STILL, ped, duration)
            : inv_.invoke_void(vn::TASK::TASK_FOLLOW_TO_OFFSET_OF_ENTITY, ped, player_,
                               offset, pace, duration, approachingHome_ ? 0.75f : 0.17f, true, false, false, false, false);
        task_.reset();
        if (ok) { startWalk_=false; lag_.reset(); issuedPace_=pace; issuedBehind_=behind_; issued_ = now; target_ = current_; task_ = kind; }
        return ok;
    }
public:
    explicit FootPort(const Inv& inv) : inv_(inv) {}
    const char* takeCarHint() { return passenger_.takeHint(); }
    bool closeGroup=false;
    bool nativeGroup=false;
    bool buddy=false;  // option buddy_natif
    bool releaseExtra=false;  // retraits supplementaires du lien compagnon (natives confirmees au demarrage)
    void (*traceGroup)(const char*)=nullptr;
    bool vehicles=false;
    void (*traceWalk)(const char*,float,float)=nullptr;
    void (*traceAcquire)(const char*,float)=nullptr;
    void (*traceCar)(const char*,int)=nullptr;
    void setTravelAllowed(bool allow) { allowTravel_=allow; }
    bool catchUp=false;
    Ms now = 0;
    std::optional<home::Point> destination;
    bool atHome() const {
        if (!destination || !worldReady()) return false;
        const auto p=me(inv_);
        if (!p.valid() || !onFoot(p) || askBool(inv_,nid::IsDead,p)!=0) return false;
        const auto v=inv_.try_call<vise::Vec3>(nid::Coords,p,false);
        return v && finite3(*v) && destination->distance({v->x,v->y,v->z})<=30.f;
    }
    bool availableAtDoor(const Contact& c) const {
        if(!destination || c.persisted || !worldReady()) return false;
        Seen s{};
        if(!classify(inv_,c.ref,s) || !s.female || s.model!=c.model) return false;
        const auto e=handleOf(c.ref);
        if(!onFoot(e) || (!c.recreated && askBool(inv_,vn::ENTITY::IS_ENTITY_A_MISSION_ENTITY,e)!=0)) return false;
        const auto v=inv_.try_call<vise::Vec3>(nid::Coords,e,false);
        return v && finite3(*v) && (destination->distance({v->x,v->y,v->z})<=45.f ||
            (catchUp && !c.recreated && !c.meet.appearance.empty() &&
             c.meet.appearance.matches(readAppearance(inv_,c.ref,c.meet.appearance))));
    }
    bool worldReady() const {
        return inv_.ready() && !inv_.try_call<bool>(vn::DLC::GET_IS_LOADING_SCREEN_ACTIVE).value_or(true) &&
            !inv_.try_call<bool>(vn::STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS).value_or(true) &&
            !inv_.try_call<bool>(vn::ANIMSCENE::_IS_CUTSCENE_PLAYING).value_or(true);
    }
    Observation observe(const Binding& b) {
        Observation o{b.encounter, false, false};
        valid_ = false;
        if (!worldReady()) return o;
        o.worldReady = true;
        const auto p = me(inv_), e = handleOf(b.ref);
        const bool travel=vehicles && allowTravel_ && id_==b.encounter && id_ && !approachingHome_;
        if (!p.valid() || askBool(inv_, nid::IsDead, p) != 0 || (!travel && !waitingHome_ && !onFoot(p))) return o;
        if (previous_ && (player_.lo != p.lo || player_.hi != p.hi)) { o.presence = Presence::Lost; return o; }
        o.playerOk = true;
        Seen s{};
        if (!classify(inv_, b.ref, s) || !s.female || s.model != b.model) {
            o.presence = Presence::Lost;
            return o;
        }
        // Une passante recreee par le mod est une entite de mission : c'est la notre (b.created, poignee exacte
        // rendue par la tache de creation), pas une mission du jeu. Essai 5.5.20 : refusee a tort (raison 6).
        if ((!b.created && askBool(inv_, vn::ENTITY::IS_ENTITY_A_MISSION_ENTITY, e) != 0) || (!travel && !onFoot(e))) {
            o.presence = Presence::Protected;
            return o;
        }
        if(joined_.valid()) {
            const auto g=inv_.try_call<Handle>(vn::PED::GET_PED_GROUP_INDEX,e);
            if(!g) { o.playerOk=false; return o; }
            if(!b.appearance.empty() && !b.appearance.matches(readAppearance(inv_,b.ref,b.appearance))) {
                o.presence=Presence::Lost;
                return o;
            }
            if(*g!=joined_) {
                joined_={};
                unbuddy(e);
                if(g->valid()) { o.presence=Presence::Protected; return o; }
                interrupted_=true;
            } else if(!ledByPlayer(*g)) { o.presence=Presence::Protected; return o; }
            else if(travel && askBool(inv_,vn::PED::IS_PED_GETTING_INTO_A_VEHICLE,p)==1 &&
                    !passenger_.guardGroup(inv_,e)) {
                o.playerOk=false;
                return o;
            }
        }
        if (travel) {
            const auto outcome=passenger_.update(inv_,p,e,now,joined_.valid());
            if(traceCar && lastStatus_!=passenger_.status()) {
                lastStatus_=passenger_.status();
                traceCar(lastStatus_,passenger_.seatIndex());
            }
            if (outcome!=Passenger::Result::Walk) {
                resetStride();
                interrupted_=true;
                task_.reset();
                delay_.tracking=false;
                o.travelling=outcome==Passenger::Result::Travel || outcome==Passenger::Result::Waiting;
                o.playerOk=o.travelling;
                o.passengerConfirmed=outcome==Passenger::Result::Travel && passenger_.riding();
                if(outcome==Passenger::Result::Stop) o.presence=Presence::Protected;
                return o;
            }
        }
        const auto a = inv_.try_call<vise::Vec3>(nid::Coords, e, false);
        const auto q = inv_.try_call<vise::Vec3>(nid::Coords, p, false);
        if (!a || !q || !finite3(*a) || !finite3(*q)) { o.playerOk = false; return o; }
        o.distance = delta(*a, *q);
        if (approachingHome_ || waitingHome_) {
            if (!destination) {
                o.playerOk=false;
                return o;
            }
            o.distance=destination->distance({a->x,a->y,a->z});
        }
        o.companionMoved = previous_ ? delta(*a, last_) : 0;
        o.playerMoved = task_ && !approachingHome_ && !waitingHome_ ? delta(*q, target_) : 0;
        o.reachable = (approachingHome_ || waitingHome_) ? std::abs(a->z-destination->z)<1.5f : std::abs(a->z - q->z) < 1.8f &&
            inv_.try_call<bool>(vn::ENTITY::HAS_ENTITY_CLEAR_LOS_TO_ENTITY, e, p, 17, false).value_or(false);
        previous_ = true;
        player_ = p;
        current_ = *q;
        last_ = *a;
        o.resumeFoot=interrupted_;
        interrupted_=false;
        clearWalk_=o.reachable;
        gap_=o.distance;
        // Liee par le jeu, elle se place elle-meme a sa distance de compagne (1 a 2 m) : pour le controleur, c'est
        // l'arrivee. Sans cela, l'approche attendrait 1,25 m qui peut ne jamais venir. La mesure reelle reste dans gap_.
        if(buddied_ && o.distance<=2.5f) o.distance=std::min(o.distance,1.2f);
        if(!approachingHome_ && !waitingHome_) {
            const auto v=inv_.try_call<float>(vn::ENTITY::GET_ENTITY_SPEED,p);
            const float measured=v && std::isfinite(*v) ? std::clamp(*v,0.f,4.f) : 0.f;
            rawSpeed_=measured;
            startWalk_=false;
            if(measured>=0.25f) {
                quiet_.reset();
                startWalk_=!moving_ && task_==CommandKind::Follow;
                moving_=true;
            } else if(measured<0.12f) {
                if(!quiet_ || now<*quiet_) quiet_=now;
                if(now-*quiet_>=250) moving_=false;
            }
            speed_=startWalk_ ? measured : measured<0.15f ? 0.f : speed_+0.45f*(measured-speed_);
            if(task_==CommandKind::Follow && measured>=0.35f && gap_>1.15f && gap_<5.f &&
               o.companionMoved<0.025f && o.reachable) {
                if(!lag_ || now<*lag_) lag_=now;
            } else lag_.reset();
            behind_=!o.reachable && gap_>1.3f;
        }
        valid_ = std::isfinite(o.distance) && o.distance <= (catchUp && b.created ? 75.f : 45.f);
        checkRender(b,o.distance);
        return o;
    }
    Reason acquire(const Binding& b) {
        reset();
        approachingHome_=b.mode==Mode::HomeMeet;
        if (approachingHome_ && !atHome()) return Reason::PlayerUnavailable;
        auto o = observe(b);
        if (o.presence == Presence::Protected) return Reason::Protected;
        auto reject=[&](const char* reason) {
            if(traceAcquire) traceAcquire(reason,o.distance);
            return Reason::IdentityUncertain;
        };
        if (o.presence==Presence::Lost) return reject("reference ou modele invalide");
        if (!o.playerOk || !o.worldReady) return reject("joueur ou position indisponible");
        if (std::isfinite(o.distance) && o.distance>45.f && bringLive(b)) {
            o=observe(b);
            if(o.presence!=Presence::Present || !o.worldReady || !o.playerOk || !valid_ || o.distance>8.f)
                return reject("rappel direct non confirme");
        }
        if (!valid_ || o.distance>45.f) return reject("hors du rayon de 45 m");
        // Visibility controls arrival, not the identity of an already matched contact.
        if (!b.appearance.empty()) {
            if (!b.appearance.matches(readAppearance(inv_, b.ref, b.appearance)))
                return reject("apparence absente ou differente");
        } else if (!approachingHome_ && (!o.reachable || o.distance>8.f)) {
            return reject("apparence inconnue et contact hors de vue ou au-dela de 8 m");
        }
        if(traceAcquire) traceAcquire("contact valide",o.distance);
        id_ = b.encounter;
        boundRef_=b.ref;
        return Reason::None;
    }
    bool execute(const Binding& b, const Command& cmd) {
        // An old command must not move or release the next encounter.
        if (!owns(b) || cmd.encounter!=id_) return false;
        if (cmd.kind == CommandKind::Release) {
            bool wandering=false;
            // 5.5.27 : une passante recreee venue au domicile n'est jamais entree dans le groupe ; la liberation
            // etait sautee et elle restait figee dans le hall (essai 5.5.26). On la libere aussi dans ce cas.
            if (cmd.releaseMode==ReleaseMode::Normal &&
                (joined_.valid() || passenger_.boarding() || passenger_.changedSeatFlag() || b.created) &&
                worldReady()) {
                Seen s{};
                if (classify(inv_,b.ref,s) && s.female && s.model==b.model &&
                    // 5.5.23 : notre propre recreation est une entite de mission ; sans cette exception la
                    // liberation etait sautee et elle restait liee au joueur apres la fin (essai 5.5.22).
                    (b.created || askBool(inv_,vn::ENTITY::IS_ENTITY_A_MISSION_ENTITY,handleOf(b.ref))==0) &&
                    (b.appearance.empty() || b.appearance.matches(readAppearance(inv_,b.ref,b.appearance))))
                {
                    if(!detach(b)) return false;
                    passenger_.stopApproach(inv_,handleOf(b.ref));
                    passenger_.restore(inv_,handleOf(b.ref));
                    // Sans tache apres le groupe et le lien buddy, elle restait figee (essai 5.5.11) : promenade normale.
                    // 5.5.26 : une passante recreee par le mod restait figee apres la fin (essai 5.5.25, aucune
                    // promenade journalisee) : la promenade est tentee pour elle meme sans lien retire, chaque echec
                    // est note, puis elle est rendue au jeu comme un passant ordinaire.
                    const auto ped=handleOf(b.ref);
                    if(freeAfter_ || b.created) {
                        const int foot=askBool(inv_,vn::PED::IS_PED_ON_FOOT,ped);
                        const bool walk=foot==1 && inv_.invoke_void(vn::TASK::TASK_WANDER_STANDARD,ped,10.f,10);
                        if(walk) { task_.reset(); wandering=true; }
                        if(traceGroup) traceGroup(walk ? "contact rendu a la promenade" :
                                                  foot!=1 ? "promenade impossible : pas a pied" : "promenade refusee par le jeu");
                    }
                    if(b.created) {
                        inv_.invoke_void(vn::PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS,ped,false);
                        // Comme le jeu a la fin d'une course de taxi (WalkSpy 0.4) : reference passee par pointeur
                        // aligne. Elle redevient un passant que le jeu gere et fait disparaitre au loin.
                        alignas(16) Handle own=ped;
                        const bool given=inv_.invoke_void(vn::ENTITY::SET_PED_AS_NO_LONGER_NEEDED,&own);
                        if(traceGroup) traceGroup(given ? "passante recreee rendue au jeu" : "rendu au jeu refuse");
                    }
                }
            }
            // L'arret de 750 ms effacait la promenade qu'on vient de donner : jamais apres une promenade.
            if (!wandering && (approachingHome_ || task_==CommandKind::Follow) && task_ && valid_ && cmd.releaseMode==ReleaseMode::Normal &&
                worldReady() && onFoot(handleOf(b.ref)))
                inv_.invoke_void(vn::TASK::TASK_STAND_STILL,handleOf(b.ref),750);
            reset();
            return true;
        }
        if (cmd.kind!=CommandKind::GoToPlayer && cmd.kind!=CommandKind::Follow && cmd.kind!=CommandKind::Hold)
            return false;
        if(cmd.kind==CommandKind::Hold && joined_.valid()) {
            if(!valid_ || !detach(b)) return false;
            triedGroup_=false;
        }
        if(cmd.kind==CommandKind::Follow && (joined_.valid() || join(b))) return true;
        // Lien buddy : le jeu amene lui-meme le contact au joueur, comme Lucia. Aucun ordre de marche par-dessus.
        if(cmd.kind==CommandKind::GoToPlayer && buddy && (joined_.valid() || join(b,kBuddyJoinAt,false))) return true;
        // The native tracks a moving target. Do not restart its gait on a proximity crossing.
        if (cmd.kind==CommandKind::Follow && task_==cmd.kind && valid_ && !waitingHome_ &&
            !approachingHome_ && gap_<5.f && now>=issued_ && now-issued_<10500) return true;
        const bool ok=issue(b, cmd.kind);
        if (ok && cmd.kind==CommandKind::Hold && approachingHome_) {
            approachingHome_=false;
            waitingHome_=true;
        }
        if(ok && cmd.kind==CommandKind::Follow) waitingHome_=false;
        return ok;
    }
    bool renew(const Binding& b) {
        if (!owns(b)) return false;
        if(joined_.valid()) { closeWalk(b); return true; }
        if(buddy && task_==CommandKind::GoToPlayer && valid_ && now>=nextJoinTry_ && gap_<=kBuddyJoinAt) {
            nextJoinTry_=now+2000;
            if(join(b,kBuddyJoinAt,false)) return true;
        }
        if (approachingHome_) return true; // Fixed coordinate task persists until arrival or controller retry.
        if (!valid_ || !task_ || now < issued_) { delay_.tracking=false; return true; }
        if (*task_==CommandKind::Hold || !catchUp || !b.created || b.mode!=Mode::JoinMe ||
            b.appearance.empty() || b.encounter!=id_) delay_.tracking=false;
        else if (delay_.due(now,gap_) && recover(b)) return issue(b,*task_);
        if (*task_==CommandKind::Follow && (startWalk_ ||
            (lag_ && now>=*lag_ && now-*lag_>=400 && now-issued_>=1000))) {
            if(traceWalk) traceWalk(startWalk_?"depart":"relance",gap_,speed_);
            return issue(b,*task_);
        }
        const bool changeSpeed=*task_!=CommandKind::Hold && !approachingHome_ &&
            (std::abs(paceForWalk()-issuedPace_)>0.31f || behind_!=issuedBehind_);
        const unsigned refresh=*task_==CommandKind::Follow ? 10500u : 3600u;
        if (now-issued_ < (changeSpeed ? 1250u : refresh)) return true;
        return issue(b, *task_);
    }
    void pauseRecovery() { delay_.tracking=false; }
    void reset() { nextRenderCheck_=0; previousRender_=-1; renderChecks_=0; correctedAlpha_=correctedVisible_=false; side_=1.f; joined_={}; buddied_=freeAfter_=false; nextJoinTry_=0; triedGroup_=false; resetStride(); waitingHome_=false; passenger_={}; interrupted_=allowTravel_=false; delay_={}; speed_=issuedPace_=0; behind_=issuedBehind_=false; lastStatus_=nullptr; approachingHome_=false; id_ = 0; boundRef_={}; previous_ = valid_ = false; task_.reset(); }
};
}  // namespace sc::companion
