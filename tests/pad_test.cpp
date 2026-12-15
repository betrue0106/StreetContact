#include "../src/Pad.hpp"
#include "../src/App.hpp"
#include <cassert>
int main(){
 using namespace sc;
 Pad pad;
 constexpr auto a=XINPUT_GAMEPAD_A,b=XINPUT_GAMEPAD_B,up=XINPUT_GAMEPAD_DPAD_UP,down=XINPUT_GAMEPAD_DPAD_DOWN;
 assert(!pad.edge(a,true));assert(!pad.edge(a,false));assert(!pad.edge(0,false));
 App app;app.add({1,2},1,"test",123);app.toggle();
 auto tap=[&](unsigned button){
  unsigned hit=pad.edge(button,false);assert(hit==button);
  assert(!pad.edge(button,false));pad.edge(0,false);
  app.press(hit==a?Key::Enter:hit==b?Key::Back:hit==up?Key::Up:Key::Down,3000);
 };
 tap(a);assert(app.screen==Screen::Detail);
 tap(down);assert(app.button==1);tap(up);tap(a);assert(app.screen==Screen::Thread);
 tap(a);assert(app.at(0).sent);
 tap(b);tap(b);assert(app.open);tap(b);assert(!app.open);
 pad.drain=true;assert(!pad.edge(b,false));pad.edge(0,false);assert(!pad.drain);
 assert(pad.edge(a|b,false)==b);
 puts("Xbox OK");
}
