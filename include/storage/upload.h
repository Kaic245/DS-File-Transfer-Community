#pragma once
#include <stdint.h>
#include <stddef.h>
namespace storage {
enum class UploadOpen { Ok, Exists, Failed, NoSpace, Stale };
enum class FileCheck { Available, Exists, Failed };
enum class Verify { Pending, Done, Failed };
FileCheck checkFile(const char* name);
UploadOpen beginUpload(const char* name);
UploadOpen beginVerified(const char* path,const char* name,bool replace,uint32_t crc,uint32_t size);
bool writeUpload(const void* data,size_t size);
bool finishUpload();
bool finishTemporary();
bool sealUpload();
Verify verifyStep();
void abortUpload();
}
