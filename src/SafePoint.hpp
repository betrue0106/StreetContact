#pragma once
#include "PhotoVise.hpp"
#include <vise_natives.hpp>
#include <initializer_list>
#include <optional>
namespace sc::placement {
namespace sn=vise::natives;
inline std::optional<vise::Vec3> find(const Inv& inv, vise::NativeHandle player, vise::Vec3 pos,
                                      float radius, const vise::NativeHandle* ped=nullptr) {
        for(auto offset : {vise::Vec3{0,-radius,0},vise::Vec3{0,radius,0},vise::Vec3{-radius,0,0},vise::Vec3{radius,0,0}}) {
            vise::Vec3 nearPoint{pos.x+offset.x,pos.y+offset.y,pos.z};
            alignas(16) float out[16]{NAN,NAN,NAN,NAN,NAN};
            if(!inv.try_call<bool>(sn::PATH::GET_SAFE_COORD_FOR_PED,nearPoint,true,out+0,0).value_or(false)) continue;
            const vise::Vec3 v{out[0],out[1],out[2]};
            if(!finite3(v) || std::abs(v.z-pos.z)>1.5f ||
               std::hypot(v.x-nearPoint.x,v.y-nearPoint.y)>1.5f ||
               inv.try_call<bool>(sn::CAMERA::IS_SPHERE_VISIBLE,v,1.8f).value_or(true) ||
               inv.try_call<bool>(sn::MISC::IS_POSITION_OCCUPIED,v,1.2f,false,true,true,false,false,player,false).value_or(true)) continue;
            if (ped && !inv.try_call<bool>(sn::PATH::IS_NAVMESH_LOADED_IN_AREA,v,*ped).value_or(false)) continue;
            return v;
        }
        return {};
    }
// Recreation (5.5.17) : a 5 m tout point est a l'ecran (essai en jeu : 60 s sans endroit). On cherche donc
// un endroit cache de 12 a 25 m, dans huit directions ; elle rejoint ensuite le joueur a pied.
// 5.5.19 : en terrain ouvert, aucun endroit cache (essai en jeu) -> secours : 30 a 42 m, meme visible.
struct HiddenStats { unsigned noSafe=0, height=0, drift=0, visible=0, occupied=0; };
inline std::optional<vise::Vec3> findHidden(const Inv& inv, vise::NativeHandle player, vise::Vec3 pos,
                                            bool farFallback=false, HiddenStats* stats=nullptr) {
    constexpr float kDirs[8][2]{{0,1},{.7071f,.7071f},{1,0},{.7071f,-.7071f},{0,-1},{-.7071f,-.7071f},{-1,0},{-.7071f,.7071f}};
    HiddenStats local;
    HiddenStats& st=stats ? *stats : local;
    const std::initializer_list<float> closeRing{12.f, 18.f, 25.f}, wideRing{30.f, 36.f, 42.f};
    for (const float radius : farFallback ? wideRing : closeRing)
        for (const auto& d : kDirs) {
            const vise::Vec3 nearPoint{pos.x + d[0] * radius, pos.y + d[1] * radius, pos.z};
            alignas(16) float out[16]{NAN,NAN,NAN,NAN,NAN};
            if(!inv.try_call<bool>(sn::PATH::GET_SAFE_COORD_FOR_PED,nearPoint,true,out+0,0).value_or(false)) { ++st.noSafe; continue; }
            const vise::Vec3 v{out[0],out[1],out[2]};
            if(!finite3(v) || std::abs(v.z-pos.z)>(farFallback ? 6.f : 3.f)) { ++st.height; continue; }
            if(std::hypot(v.x-nearPoint.x,v.y-nearPoint.y)>(farFallback ? 8.f : 4.f) || std::hypot(v.x-pos.x,v.y-pos.y)<10.f) { ++st.drift; continue; }
            if(!farFallback && inv.try_call<bool>(sn::CAMERA::IS_SPHERE_VISIBLE,v,1.8f).value_or(true)) { ++st.visible; continue; }
            if(inv.try_call<bool>(sn::MISC::IS_POSITION_OCCUPIED,v,1.2f,false,true,true,false,false,player,false).value_or(true)) { ++st.occupied; continue; }
            return v;
        }
    return {};
}
// Methode des exemples VODKA (ped_companions.luau, teleportation) : point de navmesh le plus proche, sans
// exigence de cachette. Simple et toujours disponible ; elle apparait a 15-30 m et rejoint le joueur a pied.
inline std::optional<vise::Vec3> findNavmesh(const Inv& inv, vise::Vec3 pos) {
    constexpr float kDirs[8][2]{{0,-1},{-.7071f,-.7071f},{.7071f,-.7071f},{-1,0},{1,0},{-.7071f,.7071f},{.7071f,.7071f},{0,1}};
    for (const float radius : {18.f, 28.f, 12.f})
        for (const auto& d : kDirs) {
            const vise::Vec3 probe{pos.x + d[0] * radius, pos.y + d[1] * radius, pos.z};
            const auto v = inv.try_call<vise::Vec3>(sn::PATH::_FIND_CLOSEST_NAVMESH_POINT, probe, 10.f, 0);
            if (!v || !finite3(*v) || (std::abs(v->x) < .01f && std::abs(v->y) < .01f)) continue;
            const float flat = std::hypot(v->x - pos.x, v->y - pos.y);
            if (flat < 8.f || flat > 35.f || std::abs(v->z - pos.z) > 8.f) continue;  // capture a 44 m, controle a 45 m
            return vise::Vec3{v->x, v->y, v->z + .5f};
        }
    return {};
}
}
