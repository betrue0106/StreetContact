#pragma once
#include "Store.hpp"
#include <mmsystem.h>
namespace sc {
inline uint64_t stamp(FILETIME ft){return (uint64_t(ft.dwHighDateTime)<<32)|ft.dwLowDateTime;}
inline uint64_t wall(){FILETIME ft;GetSystemTimeAsFileTime(&ft);return stamp(ft);}
// Lecture en partage complet : le jeu peut ecrire, renommer ou supprimer le fichier pendant qu'on le lit.
inline bool readShared(const std::wstring& file,std::string& out){
 HANDLE h=CreateFileW(file.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
 if(h==INVALID_HANDLE_VALUE)return false;
 LARGE_INTEGER size{};bool ok=GetFileSizeEx(h,&size)&&size.QuadPart>0&&size.QuadPart<=(8ll<<20);
 if(ok){out.resize(size_t(size.QuadPart));DWORD n=0;ok=ReadFile(h,out.data(),DWORD(out.size()),&n,nullptr)&&n==out.size();}
 CloseHandle(h);return ok;
}
// Dossier de la galerie : %APPDATA%\app.skuza.vodka\data\<profil>\storage, celui dont la photo GA4* est la plus recente.
inline std::wstring gallery(){
 wchar_t dir[1024]{};
 auto n=GetEnvironmentVariableW(L"APPDATA",dir,1024);
 if(!n||n>=1024)return {};
 const std::wstring root=std::wstring(dir)+L"\\app.skuza.vodka\\data";
 std::wstring best;uint64_t bestTime=0;
 WIN32_FIND_DATAW p{};HANDLE ps=FindFirstFileW((root+L"\\*").c_str(),&p);
 if(ps==INVALID_HANDLE_VALUE)return {};
 do{
  if(!(p.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)||(p.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)||p.cFileName[0]==L'.')continue;
  const std::wstring st=root+L"\\"+p.cFileName+L"\\storage";
  WIN32_FIND_DATAW f{};HANDLE fs=FindFirstFileW((st+L"\\GA4*_*").c_str(),&f);
  if(fs==INVALID_HANDLE_VALUE)continue;
  do{ if(stamp(f.ftLastWriteTime)>bestTime){bestTime=stamp(f.ftLastWriteTime);best=st;} }while(FindNextFileW(fs,&f));
  FindClose(fs);
 }while(FindNextFileW(ps,&p));
 FindClose(ps);return best;
}
inline bool jpeg(const std::wstring& file,std::string& bytes){
 std::string b;
 if(!readShared(file,b)||b.size()<404||b.compare(0,4,"ASAV")||b.compare(384,4,"JPEG"))return false;
 unsigned len=0;memcpy(&len,b.data()+392,4);
 if(len<8||len>b.size()-396||b.compare(396,3,"\xff\xd8\xff")||b.compare(394+len,2,"\xff\xd9"))return false;
 bytes=b.substr(396,len);return true;
}
inline std::wstring uniquePhoto(const std::wstring& path,uint64_t time){
 if(path.empty())return {};
 WIN32_FIND_DATAW f{};HANDLE search=FindFirstFileW((path+L"\\GA4*_*").c_str(),&f);
 if(search==INVALID_HANDLE_VALUE)return {};
 std::wstring selected;
 do{
  auto when=stamp(f.ftLastWriteTime);
  if(when+18000000ULL<time||when>time+20000000ULL||f.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY))continue;
  if(!selected.empty()){selected.clear();break;}
  selected=path+L"\\"+f.cFileName;
 }while(FindNextFileW(search,&f));
 FindClose(search);return selected;
}
inline bool copyPhoto(const std::wstring& dest,uint64_t time,const std::string& id){
 if(!validId(id))return false;   // l'id devient un nom de fichier : jamais de chemin hors du dossier photos
 std::string bytes;
 auto file=uniquePhoto(gallery(),time);
 if(file.empty()||!jpeg(file,bytes))return false;
 CreateDirectoryW((dest+L"\\photos").c_str(),nullptr);
 auto name=dest+L"\\photos\\"+std::wstring(id.begin(),id.end())+L".jpg";
 auto h=CreateFileW(name.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
 if(h==INVALID_HANDLE_VALUE)return false;
 DWORD n=0;bool ok=WriteFile(h,bytes.data(),DWORD(bytes.size()),&n,nullptr)&&n==bytes.size()&&FlushFileBuffers(h);
 CloseHandle(h);if(!ok)DeleteFileW(name.c_str());return ok;
}
}
