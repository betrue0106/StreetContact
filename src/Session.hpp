#pragma once
#include "probe/TargetProbe.hpp"
namespace sc {
// 3.0.1 : rayon provisoire 5 unites (2.6b1 : 2,10 et 3,78 observes). Limite incluse.
constexpr double kMaxDistance = 5.0;
inline bool withinRadius(double d2) { return d2 >= 0.0 && d2 <= kMaxDistance * kMaxDistance; }
struct Person {
    Ref ref;
    Word model;
    bool operator==(const Person& x)const{return ref==x.ref && model==x.model;}
};
struct Entry {Person person{}; bool sent=false;};
struct Session {
    std::array<Entry,4> entries{};
    unsigned count=0,current=0;
    bool open=false;
    std::optional<Person> selected;
    Word start=0;
    // 2.9 : ajout par photo. Meme regle de doublon (reference + modele) et meme capacite que step().
    const char* add(const Person& p){
        for(unsigned i=0;i<count;i++) if(entries[i].person==p){current=i;return "Deja dans tes contacts.";}
        if(count==entries.size()) return "Repertoire de test complet.";
        current=count++;
        entries[current]=Entry{p,false};
        return "Contact enregistre !";
    }
    template<class Read>
    const char* step(Word ms,bool focus,bool lt,unsigned keys,Read read){
        if(!focus){open=false;selected.reset();return nullptr;}
        if(!lt || ms<start || ms-start>=10000) selected.reset();
        if(keys==4){open=!open;selected.reset();return nullptr;}
        if(keys!=1 && keys!=2) return nullptr;
        if(open){
            if(count && keys==1) current=(current+1)%count;
            if(count && keys==2) entries[current].sent=true;
            return nullptr;
        }
        if(!lt) return "Maintiens LT sur une passante.";
        if(keys==2 && !selected) return "Selectionne avec LT + F1 avant de demander.";
        auto next=read();
        auto prior=selected;
        selected.reset();
        if(!next) return "Aucune passante admissible detectee.";
        if(keys==2 && !(*next==*prior)) return "La cible a change. Demande annulee.";
        for(unsigned i=0;i<count;i++){
            if(entries[i].person==*next){
                current=i; open=true; return "Deja dans les contacts.";
            }
        }
        if(count==entries.size()) return "Repertoire de test complet.";
        if(keys==1){selected=next;start=ms;return nullptr;}
        current=count++;
        entries[current].person=*next;
        open=true;
        return "Reponse simulee : Oui, voici mon numero !";
    }
};
}
