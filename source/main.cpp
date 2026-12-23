#include <nds.h>
#include <dswifi9.h>
#include <calico/nds/wlmgr.h>
#include <stdio.h>
#include <string.h>
#include "network/wifi_test.h"
#include "server/http_test.h"
#include "ui/dashboard.h"
#include "storage/files.h"
#include "storage/storage_test.h"

static WlanBssDesc networks[32];
static unsigned visible[32], count, visibleCount, selected, first;
static bool secured;

static void filterNetworks()
{
    visibleCount = selected = first = 0;
    for (unsigned i = 0; i < count; ++i)
        if (network::isOpen(networks[i]) != secured)
            visible[visibleCount++] = i;
}

static void disconnectIfActive()
{
    WlMgrState radio = wlmgrGetState();
    if (radio == WlMgrState_Associating || radio == WlMgrState_Associated)
        network::disconnect();
}

int main()
{
    ui::init();
    if (!storage::initialize()) {
        const char* lines[]={storage::lastError(),"Check SD or flashcart"};
        ui::top("","STORAGE ERROR","",0,0,false,false);
        ui::menu("Storage unavailable",lines,2,0,"Restart the console");
        while (pmMainLoop()) swiWaitForVBlank();
        return 1;
    }
    if (!network::initialize()) {
        const char* lines[]={"Restart the console"};
        ui::top("","WIFI ERROR","",0,0,false,false);
        ui::menu("Wi-Fi unavailable",lines,1,0,"");
        while (pmMainLoop()) swiWaitForVBlank();
        return 1;
    }

    enum State { Preparing, Scanning, Selecting, Connecting, Connected, Recovering, Failed, Browsing, Recent };
    State state = Preparing;
    unsigned frames = 0, lastHttpRevision = 0, lostFrames = 0;
    bool redraw = true;
    bool portuguese=false, moreDirs=false;
    unsigned menuSel=0, dirSel=0, dirOffset=0;
    char browsePath[files::PathMax+1]="", dirNames[6][101] = {};
    int dirCount=0;
    auto tr = [&](const char* en,const char* pt) { return portuguese?pt:en; };
    auto loadDirs = [&]() {
        dirCount=files::directories(browsePath,dirOffset,dirNames,moreDirs);
        if(dirCount<0)dirCount=0;
        dirSel=0; redraw=true;
    };
    unsigned drops = 0, retryDelay = 300;
    int lastStatus = 0;
    bool serverReady = false, qrReady = false, reconnecting = false;
    char url[40] = {}, target[33] = {};
    unsigned targetLength = 0;
    unsigned long currentIp = 0;

    auto scheduleRetry = [&]() {
        http::stop();
        // The dashboard redraws the QR when the address changes.
        serverReady = qrReady = false;
        disconnectIfActive();
        reconnecting = true;
        state = Recovering;
        frames = 0;
        redraw = true;
    };
    auto activateServer = [&]() {
        unsigned long ip = network::ipAddress();
        currentIp = ip;
        snprintf(url, sizeof(url), "http://%lu.%lu.%lu.%lu:8080",
            ip & 255, (ip >> 8) & 255, (ip >> 16) & 255, (ip >> 24) & 255);
        serverReady = http::start();
        qrReady = serverReady;
        lastHttpRevision = 0;
        redraw = true;
    };

    while (pmMainLoop()) {
        swiWaitForVBlank();
        scanKeys();
        unsigned keys = keysDown();
        if(keys & KEY_TOUCH) {
            touchPosition touch; touchRead(&touch);
            if(touch.py>=178) keys |= KEY_X;
            else if(touch.py>=31 && touch.py<175) {
                unsigned row=(touch.py-31)/18;
                if(state==Selecting && row<8 && first+row<visibleCount) {
                    selected=first+row; keys|=KEY_A; redraw=true;
                } else if(state==Connected && row<3) {
                    menuSel=row; keys|=KEY_A; redraw=true;
                } else if(state==Browsing && row<(unsigned)dirCount+2) {
                    dirSel=row; keys|=KEY_A; redraw=true;
                }
            }
        }
        if(keys & KEY_X) { portuguese=!portuguese; redraw=true; }
        if (state == Recovering) {
            if (++frames >= retryDelay) {
                frames = 0;
                state = Preparing;
                redraw = true;
            }
        } else if (state == Preparing) {
            if (network::beginScan()) {
                state = Scanning;
                frames = 0;
                redraw = true;
            } else if (++frames > 300) {
                if (reconnecting) scheduleRetry();
                else { state = Failed; redraw = true; }
            }
        } else if (state == Scanning) {
            unsigned found = 0;
            const WlanBssDesc* list = network::scanResults(&found);
            if (list) {
                count = found > 32 ? 32 : found;
                if (count) memcpy(networks, list, count * sizeof(networks[0]));
                filterNetworks();
                if (reconnecting) {
                    bool started = false;
                    for (unsigned i = 0; i < count; ++i) {
                        const WlanBssDesc& ap = networks[i];
                        if (network::isOpen(ap) && ap.ssid_len == targetLength &&
                            !memcmp(ap.ssid, target, targetLength) && network::connect(ap)) {
                            started = true;
                            break;
                        }
                    }
                    if (started) { state = Connecting; frames = 0; redraw = true; }
                    else scheduleRetry();
                } else { state = Selecting; redraw = true; }
            } else if (++frames > 600) {
                if (reconnecting) scheduleRetry();
                else { state = Failed; redraw = true; }
            }
        } else if (state == Selecting) {
            if (keys & KEY_B) {
                secured = !secured;
                filterNetworks();
                redraw = true;
            }
            if ((keys & KEY_UP) && selected > 0) {
                --selected;
                if (selected < first) first = selected;
                redraw = true;
            }
            if ((keys & KEY_DOWN) && selected + 1 < visibleCount) {
                ++selected;
                if (selected >= first + 8) first = selected - 7;
                redraw = true;
            }
            if ((keys & KEY_A) && visibleCount && !secured &&
                networks[visible[selected]].ssid_len) {
                const WlanBssDesc& ap = networks[visible[selected]];
                targetLength = ap.ssid_len;
                memcpy(target, ap.ssid, targetLength);
                target[targetLength] = 0;
                reconnecting = false;
                retryDelay = 300;
                state = network::connect(ap) ? Connecting : Failed;
                frames = 0;
                redraw = true;
            }
        } else if (state == Connecting) {
            int status = network::status();
            if (status == ASSOCSTATUS_ASSOCIATED && network::ipAddress()) {
                state = Connected;
                reconnecting = false;
                retryDelay = 300;
                lostFrames = 0;
                activateServer();
            } else if (++frames > 1800 ||
                       (frames > 180 && status == ASSOCSTATUS_DISCONNECTED)) {
                lastStatus = status;
                if (reconnecting) {
                    retryDelay = retryDelay < 900 ? retryDelay * 2 : 1800;
                    scheduleRetry();
                } else {
                    disconnectIfActive();
                    state = Failed;
                    redraw = true;
                }
            }
        } else if (state == Connected) {
            int status = network::status();
            if (status != ASSOCSTATUS_ASSOCIATED || !network::ipAddress()) {
                lastStatus = status;
                if (++lostFrames == 1) redraw = true;
                if (lostFrames >= 180) {
                    ++drops;
                    scheduleRetry();
                }
            } else {
                if (lostFrames || currentIp != network::ipAddress()) {
                    lostFrames = 0;
                    if (currentIp != network::ipAddress()) {
                        http::stop();
                        activateServer();
                    }
                    redraw = true;
                }
                if (serverReady) {
                    http::setWifiInfo(drops, wlmgrGetSignalStrength());
                    http::poll();
                    if (lastHttpRevision != http::diagnostics().revision) {
                        lastHttpRevision = http::diagnostics().revision;
                        redraw = true;
                    }
                }
            }
        }

        if(state==Browsing || state==Recent) {
            if(network::status()!=ASSOCSTATUS_ASSOCIATED || !network::ipAddress()) {
                state=Connected; redraw=true;
            } else if(serverReady) {
                http::poll();
                if(lastHttpRevision!=http::diagnostics().revision) {
                    lastHttpRevision=http::diagnostics().revision; redraw=true;
                }
            }
        }
        if(state==Connected) {
            if((keys & KEY_UP) && menuSel) { --menuSel; redraw=true; }
            if((keys & KEY_DOWN) && menuSel<2) { ++menuSel; redraw=true; }
            if(keys & KEY_B) { menuSel=0; keys|=KEY_A; }
            if(keys & KEY_A) {
                if(menuSel==0) {
                    if(serverReady) { http::stop(); serverReady=qrReady=false; }
                    else activateServer();
                } else if(menuSel==1) {
                    browsePath[0]=0; dirOffset=0; loadDirs(); state=Browsing;
                } else state=Recent;
                redraw=true;
            }
        } else if(state==Browsing) {
            if(keys & KEY_B) { state=Connected; redraw=true; }
            else if(keys & KEY_L) { dirOffset=dirOffset>=6?dirOffset-6:0; loadDirs(); }
            else if((keys & KEY_R) && moreDirs) { dirOffset+=6; loadDirs(); }
            else {
                if((keys & KEY_UP) && dirSel) { --dirSel; redraw=true; }
                if((keys & KEY_DOWN) && dirSel<(unsigned)dirCount+1) { ++dirSel; redraw=true; }
                if(keys & KEY_A) {
                    if(dirSel==0) { http::setDefaultPath(browsePath); state=Connected; redraw=true; }
                    else if(dirSel==1) {
                        char* slash=strrchr(browsePath,'/');
                        if(slash)*slash=0; else browsePath[0]=0;
                        dirOffset=0; loadDirs();
                    } else {
                        char child[files::PathMax+1];
                        int n=snprintf(child,sizeof(child),"%s%s%s",browsePath,*browsePath?"/":"",dirNames[dirSel-2]);
                        if(n>0 && (size_t)n<sizeof(child) && files::validPath(child)) {
                            snprintf(browsePath,sizeof(browsePath),"%s",child); dirOffset=0; loadDirs();
                        }
                    }
                }
            }
        } else if(state==Recent && (keys & KEY_B)) { state=Connected; redraw=true; }

        if ((keys & KEY_R) && state != Scanning && state != Preparing && state != Browsing && state != Recent) {
            http::stop();
            // QR is cleared by the next dashboard render.
            disconnectIfActive();
            reconnecting = false;
            targetLength = 0;
            lostFrames = frames = 0;
            secured = false;
            state = Preparing;
            redraw = true;
        }
        if (!redraw) continue;
        redraw = false;
        const auto& d=http::diagnostics();
        const char* stateText=(state==Connected || state==Browsing || state==Recent)?(d.verifying?tr("Verifying","Verificando"):
            d.uploading?tr("Receiving","Recebendo"):serverReady?tr("Online","Online"):tr("Stopped","Parado")):
            state==Connecting?tr("Connecting","Conectando"):state==Failed?tr("Error","Erro"):
            state==Recovering?tr("Recovering","Reconectando"):tr("Wi-Fi setup","Configurar Wi-Fi");
        ui::top(serverReady?url:"",stateText,d.uploading?d.fileName:"",
                d.uploadBytes,d.uploadTotal,d.verifying,portuguese);
        const char* lines[8]={};
        char labels[8][101]={};
        const char* title=""; const char* footer=tr("X: Language","X: Idioma");
        unsigned n=0, sel=0;
        if(state==Preparing || state==Scanning) {
            title=tr("Wi-Fi","Wi-Fi"); lines[n++]=tr("Scanning networks...","Buscando redes...");
        } else if(state==Selecting) {
            title=secured?tr("Protected networks","Redes protegidas"):tr("Open networks","Redes abertas");
            for(unsigned i=first;i<visibleCount && i<first+8;++i) {
                const auto& ap=networks[visible[i]];
                snprintf(labels[n],sizeof(labels[n]),"%.*s",ap.ssid_len,ap.ssid_len?(const char*)ap.ssid:"");
                if(!ap.ssid_len)snprintf(labels[n],sizeof(labels[n]),"%s",tr("Hidden","Oculta"));
                lines[n]=labels[n]; ++n;
            }
            if(!n)lines[n++]=tr("No networks found","Nenhuma rede encontrada");
            sel=selected>=first?selected-first:0;
            footer=tr("B: Tabs R: Scan X: Language","B: Abas R: Buscar X: Idioma");
        } else if(state==Connecting || state==Recovering || state==Failed) {
            title=state==Failed?tr("Connection failed","Falha na conexao"):stateText;
            lines[n++]=state==Failed?tr("R: Try again","R: Tentar novamente"):tr("Please wait...","Aguarde...");
        } else if(state==Connected) {
            title=tr("Transfer dashboard","Painel de transferencia");
            lines[n++]=serverReady?tr("Stop web server","Parar servidor"):tr("Start web server","Iniciar servidor");
            lines[n++]=tr("Choose default folder","Escolher pasta padrao");
            lines[n++]=tr("Recent files","Arquivos recentes");
            sel=menuSel; footer=tr("A: Select X: Language R: Wi-Fi","A: Selecionar X: Idioma R: Wi-Fi");
        } else if(state==Browsing) {
            title=*browsePath?browsePath:tr("Root folder","Pasta raiz");
            lines[n++]=tr("Use this folder","Usar esta pasta");
            lines[n++]=tr("Parent folder","Pasta anterior");
            for(int i=0;i<dirCount && n<8;++i)lines[n++]=dirNames[i];
            sel=dirSel; footer=tr("L/R: Pages B: Back X: Language","L/R: Paginas B: Voltar X: Idioma");
        } else if(state==Recent) {
            title=tr("Recent files","Arquivos recentes");
            for(unsigned i=0;i<d.recentCount && i<8;++i)lines[n++]=d.recent[i];
            if(!n)lines[n++]=tr("No files yet","Nenhum arquivo ainda");
            footer=tr("B: Back X: Language","B: Voltar X: Idioma");
        }
        ui::menu(title,lines,n,sel,footer);
    }
    http::stop();
    return 0;
}
