#include "network/wifi_test.h"
#include <dswifi9.h>
#include <string.h>

namespace network {
// The wireless driver may retain these pointers while connecting.
static WlanBssDesc selected;
static WlanAuthData auth;

bool initialize() { return Wifi_InitDefault(INIT_ONLY); }

bool beginScan()
{
    static WlanBssScanFilter filter = {};
    filter.channel_mask = UINT32_MAX;
    memset(filter.target_bssid, 0xff, sizeof(filter.target_bssid));
    return wfcBeginScan(&filter);
}

const WlanBssDesc* scanResults(unsigned* count)
{
    return wfcGetScanBssList(count);
}

bool isOpen(const WlanBssDesc& ap)
{
    return ap.auth_mask == 0 || ap.auth_mask == (1u << WlanBssAuthType_Open);
}

bool connect(const WlanBssDesc& ap)
{
    if (!isOpen(ap) || !ap.ssid_len) return false;
    selected = ap;
    selected.auth_type = WlanBssAuthType_Open;
    memset(&auth, 0, sizeof(auth));
    return wfcBeginConnect(&selected, &auth);
}

int status() { return Wifi_AssocStatus(); }
unsigned long ipAddress() { return Wifi_GetIP(); }
void disconnect() { Wifi_DisconnectAP(); }
}
