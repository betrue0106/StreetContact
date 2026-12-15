#include "../src/probe/Watch.hpp"
#include "../src/Session.hpp"
#include <iostream>
#include <string>
#define CHECK(x) do { if(!(x)){std::cerr<<"Failure line "<<__LINE__<<"\n";return 1;} }while(false)
int main(){
    using namespace sc;
    Every e(500);
    CHECK(e.due(1000)); CHECK(!e.due(1499)); CHECK(e.due(1500)); CHECK(!e.due(1700));
    CHECK(e.due(100));                         // horloge qui recule : on repart
    Watched w; long long prev=-7;
    CHECK(!w.known());
    CHECK(w.update(12,prev) && prev==0 && w.known());   // premier releve = changement
    CHECK(!w.update(12,prev) && prev==12);
    CHECK(w.update(13,prev) && prev==12 && w.value()==13);
    CHECK(w.update(11,prev) && prev==13);      // photo supprimee : changement, pas une nouvelle photo
    RecentSighting rs; Ms age=0; Ref x{1,2}, y{1,3};
    CHECK(!rs.recent(100,2000,age));
    CHECK(rs.see(x,1000)); CHECK(!rs.see(x,1250));        // meme personne : pas de nouveau journal
    CHECK(rs.recent(3000,2000,age) && age==1750 && *rs.recent(3000,2000,age)==x);
    CHECK(!rs.recent(3300,2000,age));                     // trop vieux
    CHECK(rs.see(y,4000) && *rs.recent(4100,2000,age)==y);
    CHECK(!rs.recent(3000,2000,age));                     // horloge qui recule
    rs.clear(); CHECK(!rs.recent(4100,2000,age));
    RecentPerson rp; Seen out; Ms ag=0;
    CHECK(!rp.recent(10,2000,out,ag));
    rp.see(Seen{{1,2},42,true},1000);
    CHECK(rp.recent(2900,2000,out,ag) && out.female && out.model==42 && ag==1900);
    CHECK(!rp.recent(3001,2000,out,ag));
    rp.clear(); CHECK(!rp.recent(1500,2000,out,ag));
    Session se; Person p1{{1,2},42}, p2{{1,3},42};
    CHECK(std::string(se.add(p1))=="Contact enregistre !" && se.count==1);
    CHECK(std::string(se.add(p1))=="Deja dans tes contacts." && se.count==1);
    CHECK(std::string(se.add(p2))=="Contact enregistre !" && se.count==2 && se.current==1);
    se.add(Person{{1,4},1}); se.add(Person{{1,5},1});
    CHECK(std::string(se.add(Person{{1,6},1}))=="Repertoire de test complet." && se.count==4);
    RecentPerson h; Seen A{{1,2},7,true}, Bp{{1,9},7,true};
    h.see(A,1000); h.see(A,1250); h.see(A,1500); h.see(A,2000); CHECK(h.held()==1000);
    h.see(A,3000); CHECK(h.held()==0);                    // trou > 750 ms : on recommence
    h.see(Bp,3250); CHECK(h.held()==0);                   // autre personne : on recommence
    CHECK(isPortrait(2.11,1000) && isPortrait(1.19,4000) && isPortrait(2.5,1000));
    CHECK(!isPortrait(2.6,5000) && !isPortrait(1.0,999) && !isPortrait(-1.0,5000));
    Confirm c; Seen got;
    CHECK(!c.armed(0)); c.arm(A,1000); CHECK(c.armed(5999) && c.armed(6000));
    CHECK(c.take(6000,got) && got.ref==A.ref && !c.armed(6000));   // une seule fois
    c.arm(A,1000); CHECK(!c.take(6001,got));              // trop tard
    std::cout<<"watch OK\n";
}
