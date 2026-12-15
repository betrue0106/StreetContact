#include "../src/View.hpp"
#include "../src/Gallery.hpp"
#include "../src/Screen.hpp"
#include <fstream>
#include <filesystem>
#define VERIFY(x) if(!(x))return __LINE__
int main(){
 using namespace sc;
 Assets a;int status=-1;VERIFY(a.load(L".",status)&&status==0);
 auto p=placeFor(2560,1440);VERIFY(p.ok()&&p.h<760);
 ViewState v;v.open=true;v.count=5;
 int k=0;
 for(auto name:{"Maya","Jade","Lina","Chloé","Nora"}){
 v.rows[k]={name,"+1 305-555-014"+std::to_string(k+2),"","Position   X -1224   ·   Y 2872",1797282867,unsigned(k)};++k;
 }
 auto dir=gallery();
 std::filesystem::path newest;
 for(auto& f:std::filesystem::directory_iterator(dir)){
  if(f.path().filename().wstring().starts_with(L"GA4")&&(newest.empty()||f.last_write_time()>std::filesystem::last_write_time(newest)))newest=f.path();
 }
 if(!newest.empty()){
  std::string bytes;VERIFY(jpeg(newest.wstring(),bytes));
  std::filesystem::create_directories("photos");
  auto name="demo-"+std::to_string(GetTickCount64())+".jpg";
  auto file=std::filesystem::path("photos")/name;
  std::ofstream(file,std::ios::binary).write(bytes.data(),bytes.size());
  {Gdiplus::Bitmap im(file.c_str());VERIFY(im.GetWidth()==960&&im.GetHeight()==536);}
  v.rows[0].portrait=name;
 }
 for(int i=0;i<4;i++){
 v.screen=i==0?Screen::List:i==1?Screen::Detail:Screen::Thread;
 v.sent=v.reply=i==3;
 std::vector<unsigned char> data;VERIFY(glass::render(a,v,data));
 VERIFY(data.size()==544*990*4&&data[3]==0&&data[4*544*400+1103]>200);
 std::ofstream("glass"+std::to_string(i)+".raw",std::ios::binary).write((char*)data.data(),data.size());
 }
 if(!v.rows[0].portrait.empty())std::filesystem::remove(std::filesystem::path("photos")/v.rows[0].portrait);
 v.screen=Screen::List;v.count=12;v.sel=11;
 std::vector<unsigned char> data;VERIFY(glass::render(a,v,data));
 unsigned n=0;
 for(auto& f:std::filesystem::directory_iterator(gallery())){
 if(f.path().filename().wstring().starts_with(L"GA4")){
 std::string bytes;if(jpeg(f.path().wstring(),bytes)){++n;if(n>=3)break;}
 }}
 printf("Galerie locale, JPEG valides : %u\n",n);
 VERIFY(n>0);
 return 0;
}
