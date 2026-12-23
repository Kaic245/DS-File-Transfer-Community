#include "storage/files.h"
#include <dirent.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

namespace files {
static Device activeDevice = Device::Flashcart;
const char* root() { return activeDevice == Device::DsiSd ? "sd:/" : "fat:/"; }
// Select only during startup, before any file handles are opened.
bool selectDevice(Device device) {
    if (device != Device::Flashcart && device != Device::DsiSd) return false;
    activeDevice = device;
    return true;
}
bool validName(const char* s) {
    if (!s || !*s || strlen(s)>NameMax || !strcmp(s,".") || !strcmp(s,"..")) return false;
    size_t n=strlen(s);
    if (s[n-1]=='.' || s[n-1]==' ') return false;
    for (const unsigned char* p=(const unsigned char*)s; *p; ++p)
        if (*p<32 || *p==127 || strchr("/\\:*?\"<>|",*p)) return false;
    return true;
}
bool validPath(const char* s) {
    if (!s || strlen(s)>PathMax) return false;
    if (!*s) return true;
    const char* start=s;
    for (const char* p=s;;++p) {
        if (*p=='/' || !*p) {
            size_t n=p-start; char part[NameMax+1];
            if (!n || n>NameMax) return false;
            memcpy(part,start,n); part[n]=0;
            if (!validName(part)) return false;
            if (!*p) return true;
            start=p+1;
        }
    }
}
bool fullPath(char* out,size_t size,const char* path,const char* name) {
    if (!validPath(path) || (name && !validName(name))) return false;
    int n=snprintf(out,size,"%s%s%s%s",root(),path,*path && name?"/":"",name?name:"");
    return n>=0 && (size_t)n<size;
}
bool space(uint64_t& freeBytes,uint64_t& totalBytes) {
    struct statvfs v;
    if (statvfs(root(),&v)) return false;
    uint64_t unit=v.f_frsize?v.f_frsize:v.f_bsize;
    freeBytes=(uint64_t)v.f_bavail*unit; totalBytes=(uint64_t)v.f_blocks*unit;
    return true;
}
bool mkdirAt(const char* path,const char* name) {
    char full[PathMax+110];
    return fullPath(full,sizeof(full),path,name) && mkdir(full,0777)==0;
}
static bool append(char*& p,size_t& left,const char* s) {
    size_t n=strlen(s); if(n>=left)return false;
    memcpy(p,s,n); p+=n; left-=n; *p=0; return true;
}
static bool quoted(char*& p,size_t& left,const char* s) {
    if(!append(p,left,"\""))return false;
    for(const unsigned char* c=(const unsigned char*)s;*c;++c) {
        char b[8];
        if (*c<32) snprintf(b,sizeof(b),"\\u%04x",*c);
        else if (*c=='"' || *c=='\\') { b[0]='\\'; b[1]=*c; b[2]=0; }
        else { b[0]=*c; b[1]=0; }
        if(!append(p,left,b))return false;
    }
    return append(p,left,"\"");
}
bool list(const char* path,unsigned offset,char* out,size_t cap,int& next) {
    char full[PathMax+110];
    if (!fullPath(full,sizeof(full),path,nullptr) || cap<32) return false;
    DIR* d=opendir(full); if(!d)return false;
    char* p=out; size_t left=cap; *p=0;
    bool ok=append(p,left,"{\"entries\":["); unsigned seen=0,count=0; next=-1;
    struct dirent* e;
    while(ok && (e=readdir(d))) {
        if(!strcmp(e->d_name,".") || !strcmp(e->d_name,"..") || !validName(e->d_name))continue;
        if(seen++<offset)continue;
        if(count==12) { next=offset+count; break; }
        char item[PathMax+110]; struct stat st;
        if(!fullPath(item,sizeof(item),path,e->d_name) || stat(item,&st))continue;
        char meta[140]; snprintf(meta,sizeof(meta),",\"directory\":%s,\"partial\":%s,\"backup\":%s,\"size\":%llu}",
            S_ISDIR(st.st_mode)?"true":"false",
            strlen(e->d_name)>=5 && !strcmp(e->d_name+strlen(e->d_name)-5,".part")?"true":"false",
            strlen(e->d_name)>=4 && !strcmp(e->d_name+strlen(e->d_name)-4,".bak")?"true":"false",
            (unsigned long long)(S_ISDIR(st.st_mode)?0:st.st_size));
        ok=append(p,left,count?",{\"name\":":"{\"name\":") && quoted(p,left,e->d_name) && append(p,left,meta);
        ++count;
    }
    closedir(d);
    char end[48]; snprintf(end,sizeof(end),"],\"next\":%d}",next);
    return ok && append(p,left,end);
}
bool restoreBackup(const char* path,const char* name) {
    size_t n=name?strlen(name):0;
    if(n<=4 || strcmp(name+n-4,".bak") || !validName(name))return false;
    char original[NameMax+1], src[PathMax+110], dst[PathMax+110];
    memcpy(original,name,n-4); original[n-4]=0;
    if(!fullPath(src,sizeof(src),path,name) || !fullPath(dst,sizeof(dst),path,original))return false;
    struct stat st;
    if(stat(src,&st) || !S_ISREG(st.st_mode))return false;
    if(!stat(dst,&st) || errno!=ENOENT)return false;
    return rename(src,dst)==0;
}
bool removePartial(const char* path,const char* name) {
    char full[PathMax+110]; size_t n=name?strlen(name):0;
    return n>=5 && !strcmp(name+n-5,".part") && fullPath(full,sizeof(full),path,name) && unlink(full)==0;
}
}

namespace files {
int directories(const char* path,unsigned offset,char names[6][101],bool& more) {
    char full[PathMax+110]; more=false;
    if(!fullPath(full,sizeof(full),path,nullptr))return -1;
    DIR* d=opendir(full); if(!d)return -1;
    unsigned seen=0; int count=0; struct dirent* e;
    while((e=readdir(d))) {
        if(!validName(e->d_name))continue;
        char child[PathMax+110]; struct stat st;
        if(!fullPath(child,sizeof(child),path,e->d_name) || stat(child,&st) || !S_ISDIR(st.st_mode))continue;
        if(seen++<offset)continue;
        if(count==6) { more=true; break; }
        snprintf(names[count++],101,"%s",e->d_name);
    }
    closedir(d); return count;
}
}
