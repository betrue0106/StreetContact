// Test hors jeu 5.3 : fronts montants de la manette, et lecture partagee d'une photo de galerie.
#include "../src/PadVise.hpp"
#include "../src/Gallery.hpp"
#include <iostream>
int main(){
 int f=0;
 sc::Pad p;
 p.sync(sc::PAccept);                                   // A deja tenu a l'ouverture
 if(p.edges(sc::PAccept)!=0)++f;                        // ne compte pas
 if(p.edges(0)!=0)++f;
 if(p.edges(sc::PDown)!=sc::PDown)++f;                  // appui
 if(p.edges(sc::PDown)!=0)++f;                          // maintenu : une seule fois
 if(p.edges(sc::PDown|sc::PBack)!=sc::PBack)++f;
 // galerie : dossier trouve sans identifiant code en dur, et lecture pendant que le fichier est ouvert en ecriture ailleurs
 auto g=sc::gallery();
 std::wcout<<L"galerie : "<<(g.empty()?L"(aucune)":g)<<L"\n";
 wchar_t tmp[MAX_PATH];GetTempPathW(MAX_PATH,tmp);
 std::wstring t=std::wstring(tmp)+L"sc53_share_test.bin";
 HANDLE w=CreateFileW(t.c_str(),GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,CREATE_ALWAYS,0,nullptr);
 DWORD n=0;WriteFile(w,"abcd",4,&n,nullptr);
 std::string out;
 if(!sc::readShared(t,out)||out!="abcd")++f;           // lecture pendant que le "jeu" ecrit
 if(!WriteFile(w,"ef",2,&n,nullptr))++f;               // et le "jeu" peut encore ecrire
 CloseHandle(w);DeleteFileW(t.c_str());
 std::cout<<(f?"ECHECS ":"OK ")<<f<<"\n";return f;
}
