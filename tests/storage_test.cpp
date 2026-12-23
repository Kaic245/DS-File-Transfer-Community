#include "storage/files.h"
#include "storage/upload.h"
#include "server/routes.h"
#include <cassert>
#include <cstring>
#include <cstdio>
#include <fstream>
#include <string>
#include <sys/stat.h>
using namespace std;
static string readFile(const char* path) { ifstream f(path,ios::binary);return string(istreambuf_iterator<char>(f),{}); }
static void writeFile(const char* path,const char* data) { ofstream f(path,ios::binary);f<<data; }
int main(int argc, char** argv) {
    bool dsi=argc>1 && !strcmp(argv[1],"sd");
    assert(files::selectDevice(dsi?files::Device::DsiSd:files::Device::Flashcart));
    assert(!strcmp(files::root(),dsi?"sd:/":"fat:/"));
    assert(!mkdir(dsi?"sd:":"fat:",0777));
    assert(files::validName("game.nds"));
    assert(!files::validName("..") && !files::validName("a/b") && !files::validName("x:"));
    assert(files::validPath("") && files::validPath("Games/DS"));
    assert(!files::validPath("../Games") && !files::validPath("/Games") && !files::validPath("Games//DS"));
    char p[230];assert(api::param("/api/files?path=My%20Games&offset=0","path",p,sizeof(p)) && !strcmp(p,"My Games"));
    assert(!api::param("/?path=%00","path",p,sizeof(p)));
    assert(!api::param("/?path=a&path=b","path",p,sizeof(p)));
    assert(files::mkdirAt("","Games"));
    uint64_t freeBytes=0,total=0;assert(files::space(freeBytes,total) && total && freeBytes);
    const char* data="123456789";
    assert(storage::beginVerified("Games","test.nds",false,0xcbf43926,9)==storage::UploadOpen::Ok);
    assert(storage::writeUpload(data,4) && storage::writeUpload(data+4,5) && storage::sealUpload());
    storage::Verify v;do{v=storage::verifyStep();}while(v==storage::Verify::Pending);
    assert(v==storage::Verify::Done && readFile((string(files::root())+"Games/test.nds").c_str())==data);
    assert(storage::beginVerified("Games","test.nds",false,0,1)==storage::UploadOpen::Exists);
    assert(storage::beginVerified("Games","test.nds",true,0,1)==storage::UploadOpen::Ok);
    assert(storage::writeUpload("x",1) && storage::sealUpload());
    do{v=storage::verifyStep();}while(v==storage::Verify::Pending);
    assert(v==storage::Verify::Failed && readFile((string(files::root())+"Games/test.nds").c_str())==data);
    assert(storage::beginVerified("Games","test.nds",true,0,0)==storage::UploadOpen::Ok);
    assert(storage::sealUpload());do{v=storage::verifyStep();}while(v==storage::Verify::Pending);
    assert(v==storage::Verify::Done && readFile((string(files::root())+"Games/test.nds").c_str()).empty());
    assert(storage::beginVerified("Games","cancel.nds",false,0,8)==storage::UploadOpen::Ok);
    assert(storage::writeUpload("abc",3));storage::abortUpload();
    struct stat st;assert(stat((string(files::root())+"Games/cancel.nds.part").c_str(),&st)!=0);
    writeFile((string(files::root())+"Games/stale.part").c_str(),"partial");
    char json[12000];int next;assert(files::list("Games",0,json,sizeof(json),next));
    assert(strstr(json,"stale.part") && strstr(json,"test.nds"));
    assert(files::removePartial("Games","stale.part"));
    writeFile((string(files::root())+"Games/recover.nds.bak").c_str(),"backup");
    assert(files::restoreBackup("Games","recover.nds.bak"));
    writeFile((string(files::root())+"Games/recover.nds.bak").c_str(),"other");
    assert(!files::restoreBackup("Games","recover.nds.bak"));
    assert(readFile((string(files::root())+"Games/recover.nds").c_str())=="backup");
    puts("Storage and route tests passed");
}
