#include "../src/App.hpp"
#include <iostream>
#define CHECK(x) do { if(!(x)){std::cerr<<"Failure line "<<__LINE__<<"\n";return 1;} }while(false)
int main() {
    using namespace sc;
    App a;
    CHECK(!a.press(Key::Down, 0));                       // fermee : touche non utilisee
    a.toggle(); CHECK(a.open && a.screen == Screen::List);
    CHECK(a.press(Key::Enter, 0) && a.screen == Screen::List);   // liste vide : rien
    CHECK(a.add({1, 2}, 7) == 0 && a.add({1, 3}, 8) == 1 && a.add({1, 2}, 7) == -1);
    CHECK(a.at(0).look == 0 && a.at(1).look == 1);
    a.press(Key::Down, 0); a.press(Key::Down, 0); CHECK(a.sel == 1);   // borne basse
    a.press(Key::Up, 0); a.press(Key::Up, 0); CHECK(a.sel == 0);       // borne haute
    a.press(Key::Down, 0); a.press(Key::Enter, 0); CHECK(a.screen == Screen::Detail && a.button == 0);
    a.press(Key::Enter, 0); CHECK(a.screen == Screen::Thread);
    a.press(Key::Enter, 1000); CHECK(a.at(1).sent && !a.replied(1, 3499) && a.replied(1, 3500));
    a.press(Key::Enter, 9000); CHECK(a.at(1).sentAt == 1000);           // un seul envoi
    a.press(Key::Back, 0); CHECK(a.screen == Screen::Detail);
    a.press(Key::Down, 0); a.press(Key::Enter, 0); CHECK(a.confirmDelete && a.count() == 2);
    a.press(Key::Up, 0); CHECK(!a.confirmDelete);                       // changer de bouton annule
    a.press(Key::Down, 0); a.press(Key::Enter, 0); a.press(Key::Enter, 0);
    CHECK(a.count() == 1 && a.screen == Screen::List && a.sel == 0 && a.at(0).look == 0);
    CHECK(a.add({1, 9}, 9) == 1 && a.at(1).look == 1);                  // avatar libere reutilise
    a.press(Key::Back, 0); CHECK(!a.open);
    for (unsigned i = 0; i < 20; ++i) a.add({2, i}, 5);
    CHECK(a.count() == App::kMax && a.add({3, 3}, 3) == -2);
    a.toggle(); for (int i = 0; i < 11; ++i) a.press(Key::Down, 0);
    CHECK(a.sel == 11 && a.scroll == 3);                                 // defilement : 9 lignes visibles
    for (int i = 0; i < 11; ++i) a.press(Key::Up, 0);
    CHECK(a.sel == 0 && a.scroll == 0);
    std::cout << "app OK\n";
}
