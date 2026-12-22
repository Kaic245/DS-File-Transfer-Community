#pragma once
#include <stddef.h>
namespace api {
// Decode one query parameter. Reject malformed escapes and duplicate parameters.
bool param(const char* url,const char* key,char* out,size_t cap);
bool route(const char* method,const char* url,char* body,size_t cap,const char*& status);
}
