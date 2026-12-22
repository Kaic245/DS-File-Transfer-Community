#pragma once

#include <wfc.h>

namespace network {
bool initialize();
bool beginScan();
const WlanBssDesc* scanResults(unsigned* count);
bool isOpen(const WlanBssDesc& ap);
bool connect(const WlanBssDesc& ap);
int status();
unsigned long ipAddress();
void disconnect();
}
