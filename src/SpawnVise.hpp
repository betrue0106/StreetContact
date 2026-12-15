#pragma once
#include "SpawnPacket.hpp"
#include <cstdio>
#include <functional>
#include <string>
#include <tuple>
#include <unordered_map>
#include "PedTask.hpp"
#include "SafePoint.hpp"
#include "Home.hpp"
#include <vise_natives.hpp>

namespace sc::recreate {
namespace sn=vise::natives;
class SpawnVise final : public Provider {
    const Inv& inv_;
    const outfit::Capture& capture_;
    PedTask task_;
    Word active_{};
    Request req_{};
    SpawnContext context_{};
    VerificationWindow verification_{};
    // Keep only session references. Never select, delete or move a bystander.
    std::unordered_map<std::string,Ref> previous_;
    bool enabled_=false, dispatched_=false, uncertain_=false;
    const char* said_=nullptr;
    bool keysLogged_=false;
    mutable unsigned misses_=0;
    Word renderSince_=0;
    // Journal des etapes (diagnostic 5.5.17) : chaque raison n'est ecrite qu'a son changement.
    void note(const char* why) const {
        if(trace && why!=said_) { const_cast<SpawnVise*>(this)->said_=why; trace(why); }
    }
    template<class T> T refuse(const char* why, T value) const { note(why); return value; }
    std::optional<Placement> place() const {
        const auto player=me(inv_);
        if(!player.valid() || askBool(inv_,nid::IsDead,player)!=0 ||
           askBool(inv_,sn::PED::IS_PED_ON_FOOT,player)!=1 ||
           askBool(inv_,sn::ENTITY::IS_ENTITY_IN_AIR,player)!=0) return {};
        auto pos=inv_.try_call<vise::Vec3>(nid::Coords,player,false);
        // Domicile : le joueur doit etre a 30 m de sa porte ; la recherche reste centree sur LUI (C022 : un point
        // a 18 m de la porte pouvait etre a 48 m du joueur, au-dela des controles a 40-45 m). Elle marche ensuite.
        if(door && (!pos || !finite3(*pos) || door->distance({pos->x,pos->y,pos->z})>30.f)) return {};
        if(!pos || !finite3(*pos)) return {};
        // Domicile compris : a 5 m tout est a l'ecran ; elle apparait cachee a 12-25 m de la porte et marche jusqu'a elle.
        placement::HiddenStats st;
        auto v=placement::findHidden(inv_,player,*pos,false,&st);
        if(!v) { v=placement::findNavmesh(inv_,*pos); ++misses_; }  // tout de suite, comme les exemples VODKA
        if(trace && !v && misses_%20==1) {
            char line[160];
            std::snprintf(line,sizeof line,"suivi : endroits refuses (pas de sol %u, hauteur %u, decalage %u, visibles %u, occupes %u)",
                          st.noSafe,st.height,st.drift,st.visible,st.occupied);
            trace(line);
        }
        if(v && misses_) note("suivi : aucun endroit cache, point de navmesh a 8-35 m (methode VODKA)");
        if(!v) return {};
        const float heading=std::atan2(v->x-pos->x,pos->y-v->y)*57.2957795f;
        return Placement{v->x,v->y,v->z,heading<0 ? heading+360.f : heading};
    }
    Cleanup release(Word task, Word token, bool first) {
        if (!active_ || task!=active_ || token!=active_) return Cleanup::Failed;
        if(first) return Cleanup::Pending;
        if(dispatched_ && !uncertain_) {
            Ref late{};
            const auto outcome=task_.release(late);
            if(outcome==Cleanup::Pending) return Cleanup::Pending;
            if(outcome==Cleanup::Failed) uncertain_=true;
            else if(late!=Ref{}) previous_[req_.id]=late;
        }
        const bool ok=inv_.invoke_void(sn::STREAMING::SET_MODEL_AS_NO_LONGER_NEEDED,req_.model);
        active_=0;
        dispatched_=false;
        return ok && !uncertain_ ? Cleanup::Complete : Cleanup::Failed;
    }
public:
    std::function<void(const char*)> trace;
    std::optional<home::Point> door;
    SpawnVise(const Inv& inv,const outfit::Capture& capture):inv_(inv),capture_(capture){}
    bool enable(const vise::Host& host) {
        Word hash{};
        enabled_=host.resolve_native_name("PED::_CREATE_PED_OUTFIT_VARIANT",&hash)==VISE_OK &&
            hash==sn::PED::_CREATE_PED_OUTFIT_VARIANT && task_.enable(capture_);
        return enabled_;
    }
    std::optional<Word> submit(const Request& request) override {
        said_=nullptr;
        keysLogged_=false;
        misses_=0;
        renderSince_=0;
        if(!enabled_) return refuse("creation : desactivee",std::optional<Word>{});
        if(active_) return refuse("creation : une autre est en cours",std::optional<Word>{});
        if(uncertain_) return refuse("creation : bloquee apres un echec incertain",std::optional<Word>{});
        if(!request.token || !request.key.valid()) return refuse("creation : tenue inconnue",std::optional<Word>{});
        if(!inv_.try_call<bool>(sn::STREAMING::IS_MODEL_A_PED,request.model).value_or(false))
            return refuse("creation : modele refuse par le jeu",std::optional<Word>{});
        // Never evict a live or unreadable reference to make room.
        if(previous_.size()>=App::kMax) {
            std::erase_if(previous_,[&](const auto& entry) {
                return askBool(inv_,nid::Exists,handleOf(entry.second))==0;
            });
            if(previous_.size()>=App::kMax) return refuse("creation : trop de recreees",std::optional<Word>{});
        }
        const auto old=previous_.find(request.id);
        if(old!=previous_.end()) {
            if(askBool(inv_,nid::Exists,handleOf(old->second))!=0)
                return refuse("creation : l'ancienne recreee existe encore",std::optional<Word>{});
            previous_.erase(old);
        }
        const auto player=me(inv_);
        if(!player.valid()) return refuse("creation : joueur introuvable",std::optional<Word>{});
        context_={{player.lo,player.hi},{}};
        verification_={};
        req_=request;
        if(!inv_.invoke_void(sn::STREAMING::REQUEST_MODEL,request.model,false))
            return refuse("creation : chargement du modele refuse",std::optional<Word>{});
        note("creation : modele demande");
        active_=request.token;
        return active_;
    }
    Receipt poll(Word task) override {
        Receipt r{active_,task,Stage::Failed};
        if(!active_ || task!=active_ || uncertain_) return refuse("suivi : tache inconnue ou bloquee",r);
        const auto current=me(inv_);
        if(!current.valid()) { r.stage=Stage::Pending; return refuse("suivi : joueur introuvable",r); }
        if(!context_.samePlayer({current.lo,current.hi})) return refuse("suivi : joueur change",r);
        if(!dispatched_) {
            r.stage=Stage::Pending;
            if(!inv_.try_call<bool>(sn::STREAMING::HAS_MODEL_LOADED,req_.model).value_or(false))
                return refuse("suivi : modele en chargement",r);
            const auto point=place();
            if(!point) return refuse(door ? "suivi : aucun endroit cache de 12 a 25 m de la porte" :
                                            "suivi : aucun endroit cache de 12 a 25 m (joueur a pied, au sol ?)",r);
            const auto cells=packet(req_,*point,task_.token());
            if(!cells) { r.stage=Stage::Failed; return refuse("suivi : demande de creation invalide",r); }
            context_.point=*point;
            dispatched_=true;
            const auto raw=std::apply([&](auto... args){
                return inv_.try_call<Word>(sn::PED::_CREATE_PED_OUTFIT_VARIANT,args...);
            },*cells);
            if(!raw) { uncertain_=true; r.stage=Stage::Failed; return refuse("suivi : appel de creation refuse",r); }
            if(!task_.retain(*raw)) { uncertain_=true; r.stage=Stage::Failed; return refuse("suivi : tache de creation non retenue",r); }
            return refuse("suivi : creation lancee",r);
        }
        r.stage=task_.inspect(r.created);
        if (r.stage==Stage::Failed) return refuse("suivi : creation echouee dans le jeu",r);
        if (r.stage!=Stage::Completed || r.created==Ref{}) return refuse("suivi : creation en cours",r);
        if (!verification_.open(GetTickCount64())) { r.stage=Stage::Failed; return refuse("suivi : delai de verification depasse",r); }
        Seen seen{};
        if (!classify(inv_,r.created,seen)) { r.stage=Stage::Pending; return refuse("suivi : personnage cree, lecture en attente",r); }
        if (!seen.female || seen.model!=req_.model) { r.stage=Stage::Failed; return refuse("suivi : personnage cree different (modele)",r); }
        // Essai 5.5.21 : creee, suivie, liee... mais invisible. On attend qu'elle soit prete a l'affichage
        // (6 s au plus) et on la rend visible si le jeu l'a creee cachee. Chaque etat est ecrit dans le journal.
        {
            const auto h=handleOf(r.created);
            if(inv_.try_call<bool>(sn::ENTITY::IS_ENTITY_VISIBLE,h)==std::optional<bool>(false)) {
                inv_.invoke_void(sn::ENTITY::SET_ENTITY_VISIBLE,h,true);
                note("suivi : creee invisible, rendue visible");
            }
            const auto ready=inv_.try_call<bool>(sn::PED::IS_PED_READY_TO_RENDER,h);
            if(ready==std::optional<bool>(false)) {
                const Word t=GetTickCount64();
                if(!renderSince_) renderSince_=t;
                if(t-renderSince_<6000) { r.stage=Stage::Pending; return refuse("suivi : apparence en chargement",r); }
                note("suivi : apparence toujours en chargement apres 6 s, acceptee");
            } else if(ready) note("suivi : prete a l'affichage");
        }
        const auto pos=inv_.try_call<vise::Vec3>(nid::Coords,handleOf(r.created),false);
        if (!pos || !context_.plausible(pos->x,pos->y,pos->z)) { r.stage=Stage::Pending; return refuse("suivi : position du personnage cree en attente",r); }
        Contact c{};
        c.ref=r.created;
        c.model=seen.model;
        c.persisted=false;
        r.key=capture_.sample(inv_,c,44.f);  // creee a 35 m au plus du joueur ; marge avant le controle a 45 m
        if (!r.key.valid()) { r.stage=Stage::Pending; return refuse("suivi : tenue du personnage cree illisible",r); }
        if (r.key!=req_.key) {
            // Essai 5.5.18 : creee avec le bon modele, mais cle differente. On ecrit les deux cles (une fois)
            // pour savoir quels octets changent ; meme table de tenue = meme tenue de base, elle est acceptee.
            if (trace && !keysLogged_) {
                keysLogged_=true;
                const std::string line="suivi : cle enregistree="+req_.key.hex()+" cle creee="+r.key.hex();
                trace(line.c_str());
            }
            if (r.key.table()!=req_.key.table()) {
                r.stage=Stage::Pending;
                return refuse("suivi : tenue du personnage cree differente",r);
            }
            note("suivi : meme tenue de base, details differents : acceptee");
            r.key=req_.key;
        }
        r.inspected=c.ref;
        r.model=c.model;
        return refuse("suivi : personnage cree confirme",r);
    }
    Cleanup close(Word task, Word token) override { return release(task,token,true); }
    Cleanup checkCleanup(Word task, Word token) override { return release(task,token,false); }
};
}
