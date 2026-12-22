#include "server/routes.h"
#include "storage/files.h"
#include <sys/stat.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace api {
static int hex(char c) {
    if(c>='0' && c<='9')return c-'0';
    if(c>='a' && c<='f')return c-'a'+10;
    if(c>='A' && c<='F')return c-'A'+10;
    return -1;
}
bool param(const char* url,const char* key,char* out,size_t cap) {
    const char* q=strchr(url,'?'); if(!q || !cap)return false;
    size_t k=strlen(key); bool found=false;
    for(++q;*q;) {
        const char* end=strchr(q,'&'); if(!end)end=q+strlen(q);
        const char* eq=(const char*)memchr(q,'=',end-q);
        if(eq && (size_t)(eq-q)==k && !memcmp(q,key,k)) {
            if(found)return false;
            found=true; size_t n=0;
            for(const char* p=eq+1;p<end;++p) {
                unsigned char c=*p;
                if(c=='%') {
                    if(end-p<3)return false;
                    int a=hex(p[1]),b=hex(p[2]); if(a<0 || b<0)return false;
                    c=(a<<4)|b; p+=2;
                } else if(c=='+')c=' ';
                if(!c || n+1>=cap)return false;
                out[n++]=c;
            }
            out[n]=0;
        }
        q=*end?end+1:end;
    }
    return found;
}
static bool endpoint(const char* url,const char* route) {
    size_t n=strlen(route); return !strncmp(url,route,n) && (url[n]==0 || url[n]=='?');
}
bool route(const char* method,const char* url,char* body,size_t cap,const char*& status) {
    bool get=!strcmp(method,"GET"), post=!strcmp(method,"POST");
    char path[files::PathMax+1]="", name[files::NameMax+1]="", off[16]="0";
    status="400 Bad Request";
    snprintf(body,cap,"{\"error\":\"invalid_request\"}");
    if(get && endpoint(url,"/api/storage")) {
        uint64_t freeBytes,total;
        if(!files::space(freeBytes,total)) { status="503 Service Unavailable"; return true; }
        snprintf(body,cap,"{\"free\":%llu,\"total\":%llu}",(unsigned long long)freeBytes,(unsigned long long)total);
        status="200 OK"; return true;
    }
    if(get && endpoint(url,"/api/files")) {
        if(!param(url,"path",path,sizeof(path)) || !files::validPath(path))return true;
        unsigned long offset=0;
        if(strchr(url,'&')) {
            if(!param(url,"offset",off,sizeof(off)) || !*off || strspn(off,"0123456789")!=strlen(off))return true;
            offset=strtoul(off,nullptr,10); if(offset>1000000)return true;
        }
        int next;
        if(!files::list(path,(unsigned)offset,body,cap,next)) { status="404 Not Found"; snprintf(body,cap,"{\"error\":\"directory_unavailable\"}"); return true; }
        status="200 OK"; return true;
    }
    bool exists=get && endpoint(url,"/api/exists");
    bool mkdir=post && endpoint(url,"/api/mkdir");
    bool clean=post && endpoint(url,"/api/cleanup");
    bool restore=post && endpoint(url,"/api/restore");
    if(exists || mkdir || clean || restore) {
        char full[files::PathMax+110];
        if(!param(url,"path",path,sizeof(path)) || !param(url,"name",name,sizeof(name)) ||
           !files::fullPath(full,sizeof(full),path,name))return true;
        if(exists) {
            struct stat st;
            if(!stat(full,&st))snprintf(body,cap,"{\"exists\":true,\"directory\":%s}",S_ISDIR(st.st_mode)?"true":"false");
            else if(errno==ENOENT)snprintf(body,cap,"{\"exists\":false}");
            else { status="500 Internal Server Error"; return true; }
        } else if(mkdir) {
            if(!files::mkdirAt(path,name)) { status="409 Conflict"; snprintf(body,cap,"{\"error\":\"mkdir_failed\"}"); return true; }
            snprintf(body,cap,"{\"ok\":true}");
        } else if(restore) {
            if(!files::restoreBackup(path,name)) { status="409 Conflict"; snprintf(body,cap,"{\"error\":\"restore_failed\"}"); return true; }
            snprintf(body,cap,"{\"ok\":true}");
        } else {
            if(!files::removePartial(path,name)) { status="409 Conflict"; snprintf(body,cap,"{\"error\":\"cleanup_failed\"}"); return true; }
            snprintf(body,cap,"{\"ok\":true}");
        }
        status="200 OK"; return true;
    }
    return false;
}
}
