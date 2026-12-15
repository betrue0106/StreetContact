#pragma once
#include <windows.h>
#include <Xinput.h>
#pragma comment(lib,"Xinput9_1_0.lib")
namespace sc {
struct Pad {
 static constexpr unsigned mask=XINPUT_GAMEPAD_DPAD_UP|XINPUT_GAMEPAD_DPAD_DOWN|XINPUT_GAMEPAD_A|XINPUT_GAMEPAD_B;
 unsigned previous=0;
 int slot=-1;
 bool armed=false,drain=false;
 unsigned edge(unsigned buttons,bool start){
  buttons&=mask;
  if(start){armed=false;drain=false;}
  auto hit=buttons&~previous;previous=buttons;
  if(!buttons){armed=true;drain=false;}
  if(!armed||drain)return 0;
  if(hit&XINPUT_GAMEPAD_B)return XINPUT_GAMEPAD_B;
  if(hit&XINPUT_GAMEPAD_A)return XINPUT_GAMEPAD_A;
  if(hit&XINPUT_GAMEPAD_DPAD_UP)return XINPUT_GAMEPAD_DPAD_UP;
  return hit&XINPUT_GAMEPAD_DPAD_DOWN;
 }
 unsigned read(bool start){
  XINPUT_STATE s{};
  if(slot<0||XInputGetState(DWORD(slot),&s)!=ERROR_SUCCESS){
   slot=-1;armed=false;drain=false;previous=0;
   for(int i=0;i<4;i++)if(XInputGetState(DWORD(i),&s)==ERROR_SUCCESS){slot=i;break;}
   if(slot<0)return 0;
  }
  return edge(s.Gamepad.wButtons,start);
 }
};
}
