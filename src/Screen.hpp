#pragma once
#include <algorithm>
namespace sc {
struct Placement{
 double x{},y{},w{},h{};int cw=800,ch=1000;
 bool ok()const{return w>0&&h>0;}
 bool operator==(const Placement&)const=default;
};
inline Placement placeFor(int vw,int vh){
 double h=std::min(vh*.52,vw*.45*1.82),w=h/1.82;
 return {vw*.967-w,(vh-h)/2,w,h,544,990};
}
}
