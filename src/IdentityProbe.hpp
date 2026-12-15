#pragma once
// Mesure d'identite (5.5.15) : ce que le jeu sait d'une passante au moment ou elle est enregistree (F2).
// LECTURE SEULE : aucune native ne modifie le jeu, rien n'est enregistre dans contacts.json.
// Le resultat est seulement ecrit dans vise.log, pour choisir ensuite ce que la fiche affichera.
// Chaque native est verifiee (nom -> meme hash dans le catalogue 1.0.2.1) avant tout appel.
// Le texte du nom est lu sous protection SEH, borne a 64 octets, puis filtre : jamais de lecture libre.
#include "PhotoVise.hpp"
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <string>
namespace sc::identity {
struct Native {
    const char* name;
    std::uint64_t hash;
    unsigned cells;  // cellules d'arguments attendues (Entity = 2)
};
// Signatures relevees dans le catalogue ragetools (15/12/2026), meme ordre que les champs de Reading.
inline constexpr Native kNatives[] = {
    {"PLAYER::GET_DISCOVERABLE_NAME_HASH_AND_TYPE_FOR_ENTITY", 0xC4007492FEC69C85ull, 3},  // (Entity, Hash*) -> Hash
    {"PLAYER::_GET_DISCOVERABLE_NAME_STRING_FOR_ENTITY", 0x08B4C7DCDAD55422ull, 3},       // (Entity, BOOL) -> char*
    {"PLAYER::_GET_DISCOVERABLE_NAME_HASH_FOR_MODEL", 0xDA2DD28D9463378Aull, 1},          // (model) -> int
    {"AUDIO::GET_AMBIENT_VOICE_NAME_HASH", 0xAB0564C417F0A05Full, 2},                     // (Ped) -> Hash
    {"PED::_GET_PED_PERSONALITY", 0xD7A983AE08CAD2D6ull, 2},                               // (Ped) -> Hash
    {"PED::_GET_PED_INTERACTION_PERSONALITY", 0x4507736D2852C381ull, 2},                   // (Ped) -> Hash
    {"PED::_GET_PED_HEIGHT", 0x8DEE048BE2B6E330ull, 2},                                    // (Ped) -> float
    {"ENTITY::_GET_ENTITY_MASS", 0xA558E927B96DD88Cull, 2},                                // (Entity) -> float
};
enum Index { NameHash, NameText, ModelName, Voice, Personality, Interaction, Height, Mass, kCount };
// Natives confirmees par le jeu (bit i = kNatives[i]) : les autres ne sont jamais appelees.
inline unsigned verify(const vise::Host& host) {
    unsigned ok = 0;
    for (unsigned i = 0; i < kCount; ++i) {
        std::uint64_t h = 0;
        if (host.resolve_native_name(kNatives[i].name, &h) == VISE_OK && h == kNatives[i].hash) ok |= 1u << i;
    }
    return ok;
}
// Copie protegee d'un texte renvoye par le jeu : false si l'adresse est illisible.
// Aucune variable a destructeur ici (exigence de __try).
inline bool copyText(std::uint64_t address, char* out, unsigned size) {
    if (!out || size < 2) return false;
    out[0] = 0;
    if (address < 0x10000) return false;
    __try {
        const auto* s = reinterpret_cast<const volatile char*>(address);
        for (unsigned i = 0; i + 1 < size; ++i) {
            out[i] = s[i];
            if (!out[i]) return true;
        }
        out[size - 1] = 0;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out[0] = 0;
        return false;
    }
}
// Un prenom plausible : lettres (UTF-8 accepte), espace, tiret, apostrophe ; 2 a 40 octets.
inline bool plausibleName(const std::string& s) {
    if (s.size() < 2 || s.size() > 40) return false;
    for (const unsigned char c : s)
        if (!(c >= 0x80 || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == ' ' || c == '-' || c == '\''))
            return false;
    return true;
}
struct Reading {
    unsigned verified = 0;
    std::uint32_t nameHash = 0, nameType = 0, modelName = 0, voice = 0, personality = 0, interaction = 0;
    float height = -1, mass = -1;
    std::string text[2];        // texte du nom (drapeau false, puis true), vide si absent
    std::string raw[2];         // premiers octets a l'adresse renvoyee, en hexadecimal (diagnostic)
    bool called[kCount]{};      // appel effectivement fait et accepte
};
inline std::string hexOf(const char* bytes, unsigned n) {
    std::string out;
    char b[4];
    for (unsigned i = 0; i < n; ++i) {
        std::snprintf(b, sizeof b, "%02X", static_cast<unsigned char>(bytes[i]));
        out += b;
    }
    return out;
}
inline Reading read(const Inv& inv, unsigned verified, const Ref& ref, std::uint32_t model) {
    Reading r;
    r.verified = verified;
    const auto e = handleOf(ref);
    const auto has = [&](Index i) { return (verified >> i) & 1u; };
    if (has(NameHash)) {
        alignas(16) std::uint64_t type[2]{};  // sortie Hash* : tampon aligne, remis a zero
        if (const auto v = inv.try_call<std::uint32_t>(kNatives[NameHash].hash, e, &type[0])) {
            r.nameHash = *v;
            r.nameType = static_cast<std::uint32_t>(type[0]);
            r.called[NameHash] = true;
        }
    }
    if (has(NameText))
        for (int flag = 0; flag < 2; ++flag)
            if (const auto p = inv.try_call<std::uint64_t>(kNatives[NameText].hash, e, flag == 1)) {
                r.called[NameText] = true;
                char buf[65]{};
                if (copyText(*p, buf, sizeof buf)) {
                    std::string s(buf);
                    r.raw[flag] = hexOf(buf, 16);
                    if (plausibleName(s)) r.text[flag] = s;
                } else if (*p) {
                    r.raw[flag] = "illisible";
                }
            }
    if (has(ModelName))
        if (const auto v = inv.try_call<std::uint32_t>(kNatives[ModelName].hash, model)) {
            r.modelName = *v;
            r.called[ModelName] = true;
        }
    const auto hash = [&](Index i, std::uint32_t& out) {
        if (!has(i)) return;
        if (const auto v = inv.try_call<std::uint32_t>(kNatives[i].hash, e)) {
            out = *v;
            r.called[i] = true;
        }
    };
    hash(Voice, r.voice);
    hash(Personality, r.personality);
    hash(Interaction, r.interaction);
    const auto real = [&](Index i, float& out) {
        if (!has(i)) return;
        if (const auto v = inv.try_call<float>(kNatives[i].hash, e)) {
            out = *v;
            r.called[i] = true;
        }
    };
    real(Height, r.height);
    real(Mass, r.mass);
    return r;
}
}  // namespace sc::identity
