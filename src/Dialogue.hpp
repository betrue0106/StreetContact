#pragma once
#include <cstdint>
#include <string>
#include <string_view>

namespace sc::dialogue {
constexpr unsigned tone(std::string_view id) {
    std::uint32_t h=2166136261u;
    for(char ch:id) h=(h^static_cast<unsigned char>(ch))*16777619u;
    return h%3;
}
constexpr unsigned delay(std::string_view id) {
    constexpr unsigned ms[]{4000,8000,6000};
    return ms[tone(id)];
}
// Caractere lu dans le jeu (personnalite d'interaction) : il choisit son ton quand il est connu.
inline constexpr std::uint32_t kTimid=0x6AA2F27Eu;       // joaat("timid")
inline constexpr std::uint32_t kAggressive=0xC91D8B07u;  // joaat("aggressive")
// 0 chaleureuse, 1 sobre, 2 taquine. Timide : sobre ; tout autre caractere connu : taquine ; inconnu : selon l'id.
constexpr unsigned toneFor(std::string_view id,std::uint32_t character) {
    return character==kTimid ? 1u : character ? 2u : tone(id);
}
// 5.5.28 : 5 repliques par ton (cle.T, puis cle.T.2 a cle.T.5). salt = nombre de messages deja echanges :
// la replique tourne d'un message a l'autre, et deux contacts du meme caractere ne parlent pas pareil.
inline std::string variant(std::string_view key,std::string_view id,std::uint32_t character=0,std::size_t salt=0) {
    std::string base=std::string(key)+"."+char('1'+toneFor(id,character));
    std::uint32_t h=2166136261u;
    for(char ch:id) h=(h^static_cast<unsigned char>(ch))*16777619u;
    const unsigned n=unsigned((salt+(h>>8))%5u);
    return n==0 ? base : base+"."+char('1'+n);
}
enum class Reply { None, Greeting, After, Available, Busy };
struct Pending {
    Reply kind=Reply::None;
    std::uint64_t due=0;
    void greeting(std::string_view id,std::uint64_t now) { kind=Reply::Greeting; due=now+delay(id); }
    void after(std::uint64_t now) { kind=Reply::After; due=now+60000; }
    // Reponse a "Contacter" : dispo (les choix de rendez-vous s'ouvrent) ou pas dispo.
    void contact(std::string_view id,std::uint64_t now,bool yes) { kind=yes?Reply::Available:Reply::Busy; due=now+delay(id); }
    bool awaiting() const { return kind==Reply::Greeting || kind==Reply::Available || kind==Reply::Busy; }
    bool typing(std::uint64_t now) const { return kind!=Reply::None && now<due && due-now<=2000; }
    const char* take(std::uint64_t now) {
        if(kind==Reply::None || now<due) return nullptr;
        const auto key=kind==Reply::Greeting ? "message.her" : kind==Reply::After ? "meet.after" :
                       kind==Reply::Available ? "contact.yes" : "contact.no";
        *this={};
        return key;
    }
};
}
