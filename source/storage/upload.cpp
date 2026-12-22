#include "storage/upload.h"
#include "storage/files.h"
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

namespace storage {
static int fd=-1, reader=-1;
static char target[340], part[346], backup[346];
static bool owned, replaceExisting, verified;
static uint32_t expectedCrc, expectedSize, readSize, crc;
alignas(32) static unsigned char buffer[32768];
static size_t buffered;
static uint32_t table[256];
static bool ready;
static void initCrc() {
    if(ready)return;
    for(unsigned i=0;i<256;++i) { uint32_t c=i; for(int j=0;j<8;++j)c=(c>>1)^(0xedb88320u & (0u-(c&1))); table[i]=c; }
    ready=true;
}
static int exists(const char* p) {
    struct stat st; if(!stat(p,&st))return 1; return errno==ENOENT?0:-1;
}
FileCheck checkFile(const char* name) {
    char p[340]; if(!files::fullPath(p,sizeof(p),"",name))return FileCheck::Failed;
    int e=exists(p); return e==1?FileCheck::Exists:e==0?FileCheck::Available:FileCheck::Failed;
}
static UploadOpen begin(const char* path,const char* name,bool replace,uint32_t sum,uint32_t size,bool check) {
    if(fd>=0 || reader>=0 || owned || !files::fullPath(target,sizeof(target),path,name))return UploadOpen::Failed;
    if(snprintf(part,sizeof(part),"%s.part",target)>=(int)sizeof(part) ||
       snprintf(backup,sizeof(backup),"%s.bak",target)>=(int)sizeof(backup))return UploadOpen::Failed;
    int e=exists(target);
    if(e<0)return UploadOpen::Failed;
    if(e) {
        struct stat st;
        if(stat(target,&st) || !S_ISREG(st.st_mode))return UploadOpen::Failed;
    }
    if(e && !replace)return UploadOpen::Exists;
    if(exists(part)!=0 || exists(backup)!=0)return UploadOpen::Stale;
    uint64_t freeBytes,totalBytes;
    if(check) {
        if(!files::space(freeBytes,totalBytes))return UploadOpen::Failed;
        if(freeBytes<size)return UploadOpen::NoSpace;
    }
    fd=open(part,O_WRONLY|O_CREAT|O_EXCL,0666);
    if(fd<0)return UploadOpen::Failed;
    owned=true; buffered=0; replaceExisting=replace; verified=check;
    expectedCrc=sum; expectedSize=size; readSize=0; crc=~0u; initCrc();
    return UploadOpen::Ok;
}
UploadOpen beginUpload(const char* name) { return begin("",name,false,0,0,false); }
UploadOpen beginVerified(const char* path,const char* name,bool replace,uint32_t sum,uint32_t size) {
    return begin(path,name,replace,sum,size,true);
}
static bool flush() {
    size_t off=0;
    while(off<buffered) { ssize_t n=write(fd,buffer+off,buffered-off); if(n<=0)return false; off+=n; }
    buffered=0; return true;
}
bool writeUpload(const void* data,size_t size) {
    if(fd<0)return false;
    const unsigned char* p=(const unsigned char*)data;
    while(size) {
        size_t n=sizeof(buffer)-buffered; if(n>size)n=size;
        memcpy(buffer+buffered,p,n); buffered+=n; p+=n; size-=n;
        if(buffered==sizeof(buffer) && !flush())return false;
    }
    return true;
}
static bool closeWriter() {
    if(fd<0)return false;
    bool ok=flush(); if(close(fd))ok=false; fd=-1; return ok;
}
static bool commit() {
    int e=exists(target);
    if(e<0 || (e && !replaceExisting))return false;
    if(e) { struct stat st; if(stat(target,&st) || !S_ISREG(st.st_mode))return false; }
    bool moved=false;
    if(e) {
        if(exists(backup)!=0 || rename(target,backup))return false;
        moved=true;
    }
    if(rename(part,target)) {
        if(moved)rename(backup,target); // retain backup if rollback fails
        return false;
    }
    owned=false;
    if(moved)remove(backup); // a failed removal leaves a recoverable backup
    return true;
}
bool finishUpload() {
    if(!closeWriter() || !commit()) { abortUpload(); return false; }
    return true;
}
bool finishTemporary() {
    bool ok=closeWriter(); if(owned && remove(part))ok=false; owned=false; return ok;
}
bool sealUpload() {
    if(!closeWriter()) { abortUpload(); return false; }
    reader=open(part,O_RDONLY);
    if(reader<0) { abortUpload(); return false; }
    return true;
}
Verify verifyStep() {
    if(reader<0)return Verify::Failed;
    unsigned char chunk[8192];
    ssize_t n=read(reader,chunk,sizeof(chunk));
    if(n<0) { abortUpload(); return Verify::Failed; }
    if(n) {
        if((uint64_t)readSize+(unsigned)n>expectedSize) { abortUpload(); return Verify::Failed; }
        for(ssize_t i=0;i<n;++i)crc=table[(crc^chunk[i])&255]^(crc>>8);
        readSize+=(unsigned)n; return Verify::Pending;
    }
    bool ok=close(reader)==0; reader=-1;
    ok=ok && readSize==expectedSize && ~crc==expectedCrc && commit();
    if(!ok) { abortUpload(); return Verify::Failed; }
    return Verify::Done;
}
void abortUpload() {
    if(fd>=0)close(fd); fd=-1;
    if(reader>=0)close(reader); reader=-1;
    buffered=0;
    if(owned)remove(part);
    owned=false;
}
}
