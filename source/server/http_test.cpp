#include "server/http_test.h"
#include "storage/upload.h"
#include "storage/packed.h"
#include "web/packed_script.h"
#include "web/assets.h"
#include "server/routes.h"
#include "storage/files.h"
#include "utils/measure.h"
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <netinet/in.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <stdint.h>

namespace http {
static int listener = -1, client = -1;
static Diagnostics stats = {};
static char header[6144], input[8192], responseHeader[256];
static size_t headerSize, responseHeaderSize, responseOffset, bodyOffset;
static const char* responseBody;
static size_t responseBodySize;
static unsigned idleFrames;
enum class Phase { Header, Upload, Verify, Benchmark, Response };
static Phase phase = Phase::Header;
enum class Transfer { File, Network };
static Transfer transfer = Transfer::File;
static bool packedMode, verifiedUpload;
static char apiBody[12000];
static char defaultPath[files::PathMax+1]="";
bool setDefaultPath(const char* path) {
    if(!files::validPath(path))return false;
    snprintf(defaultPath,sizeof(defaultPath),"%s",path); return true;
}
static uint32_t lastPackedOriginal, lastPackedBlocks;
static uint64_t lastPackedDecode;
struct Measurement {
    uint64_t bytes, elapsed, disk, maxGap, calls, wouldBlocks;
    const char* result;
};
static Measurement current = {}, lastFile = {}, lastNetwork = {}, lastStorage = {};
static uint64_t started, lastRead;
static unsigned wifiDrops, wifiSignal;
static char diagnosticJson[1800];
static unsigned benchRemaining;
static uint64_t benchStart, benchDisk;
alignas(32) static unsigned char benchData[8192];

void setWifiInfo(unsigned drops, unsigned signal)
{
    wifiDrops = drops;
    wifiSignal = signal;
}

static void saveMeasurement(const char* result)
{
    current.elapsed = measureElapsed(started);
    current.result = result;
    if (transfer == Transfer::Network) lastNetwork = current;
    else {
        lastFile = current;
        if (packedMode) {
            lastPackedOriginal = packed::outputBytes();
            lastPackedBlocks = packed::blocks();
            lastPackedDecode = packed::decodeMicros();
        }
    }
}

static void beginMeasurement(Transfer kind)
{
    transfer = kind;
    packedMode = false;
    current = {};
    started = lastRead = measureMicros();
}
const Diagnostics& diagnostics() { return stats; }
static void changed() { ++stats.revision; }
static void rememberFile() {
    for(unsigned i=7;i>0;--i) memcpy(stats.recent[i],stats.recent[i-1],101);
    memcpy(stats.recent[0],stats.fileName,101);
    if(stats.recentCount<8)++stats.recentCount;
}
static void error(const char* stage)
{
    ++stats.errors;
    stats.errorNumber = errno;
    stats.errorStage = stage;
    changed();
}
static bool wouldBlock() { return errno == EWOULDBLOCK || errno == EAGAIN; }
static bool nonblocking(int fd)
{
    unsigned long enabled = 1;
    return ioctl(fd, FIONBIO, &enabled) == 0;
}

static void resetClient()
{
    if (client >= 0) forceclosesocket(client);
    client = -1;
    if (phase == Phase::Benchmark) storage::abortUpload();
    if (stats.uploading) {
        if (transfer == Transfer::File) storage::abortUpload();
        stats.uploading = false;
        stats.verifying = false;
        saveMeasurement("interrompido");
        stats.uploadResult = "Envio interrompido";
        changed();
    }
    headerSize = responseHeaderSize = responseOffset = bodyOffset = responseBodySize = 0;
    responseBody = nullptr;
    idleFrames = 0;
    phase = Phase::Header;
}

static void respond(const char* status, const char* body, const char* type = "text/plain; charset=utf-8")
{
    responseBody = body;
    responseBodySize = strlen(body);
    int n = snprintf(responseHeader, sizeof(responseHeader),
        "HTTP/1.0 %s\r\nContent-Type: %s\r\nContent-Length: %u\r\n"
        "Connection: close\r\nCache-Control: no-store\r\n\r\n",
        status, type, (unsigned)responseBodySize);
    if (n <= 0 || (size_t)n >= sizeof(responseHeader)) { resetClient(); return; }
    responseHeaderSize = n;
    responseOffset = bodyOffset = 0;
    phase = Phase::Response;
}

static int hex(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// Accept a single filename. Reject path separators and FAT special characters.
static bool decodeName(const char* encoded, char* out)
{
    unsigned n = 0;
    while (*encoded) {
        unsigned char c = *encoded++;
        if (c == '%') {
            if (!encoded[0] || !encoded[1]) return false;
            int a = hex(encoded[0]), b = hex(encoded[1]);
            if (a < 0 || b < 0) return false;
            c = (a << 4) | b;
            encoded += 2;
        } else if (c == '+') c = ' ';
        if (c < 32 || c == 127 || strchr("/\\:*?\"<>|", c) || n >= 100) return false;
        out[n++] = c;
    }
    out[n] = 0;
    return n && strcmp(out, ".") && strcmp(out, "..") && out[n-1] != '.' && out[n-1] != ' ';
}

static void formatMeasurement(char* out, size_t size, const Measurement& m)
{
    snprintf(out, size,
        "{\"bytes\":%llu,\"elapsed_ms\":%llu,\"disk_ms\":%llu,"
        "\"max_read_gap_ms\":%llu,\"read_calls\":%llu,\"would_block\":%llu,\"result\":\"%s\"}",
        (unsigned long long)m.bytes, (unsigned long long)(m.elapsed / 1000),
        (unsigned long long)(m.disk / 1000), (unsigned long long)(m.maxGap / 1000),
        (unsigned long long)m.calls, (unsigned long long)m.wouldBlocks,
        m.result ? m.result : "sem teste");
}

static void report()
{
    char file[460], network[460], disk[460];
    formatMeasurement(file, sizeof(file), lastFile);
    formatMeasurement(network, sizeof(network), lastNetwork);
    formatMeasurement(disk, sizeof(disk), lastStorage);
    snprintf(diagnosticJson, sizeof(diagnosticJson),
        "{\"file\":%s,\"network\":%s,\"storage\":%s,"
        "\"wifi_drops\":%u,\"wifi_signal_0_3\":%u,\"http_errors\":%u,"
        "\"last_errno\":%d,\"last_error_stage\":\"%s\","
        "\"packed_original_bytes\":%lu,\"packed_blocks\":%lu,\"packed_decode_crc_ms\":%llu}",
        file, network, disk, wifiDrops, wifiSignal, stats.errors,
        stats.errorNumber, stats.errorStage ? stats.errorStage : "none",
        (unsigned long)lastPackedOriginal, (unsigned long)lastPackedBlocks,
        (unsigned long long)(lastPackedDecode / 1000));
    respond("200 OK", diagnosticJson, "application/json");
}

static void startStorageBenchmark()
{
    bool opened = false;
    for (unsigned i = 0; i < 100; ++i) {
        char name[24];
        snprintf(name, sizeof(name), "dsbench%03u.tmp", i);
        storage::UploadOpen r = storage::beginUpload(name);
        if (r == storage::UploadOpen::Ok) { opened = true; break; }
        if (r != storage::UploadOpen::Exists) break;
    }
    if (!opened) { respond("500 Internal Server Error", "Falha ao criar teste."); return; }
    memset(benchData, 0x5a, sizeof(benchData));
    benchRemaining = 1024 * 1024;
    benchStart = measureMicros();
    benchDisk = 0;
    phase = Phase::Benchmark;
}

static void storageBenchmarkStep()
{
    for (unsigned i = 0; i < 4 && benchRemaining; ++i) {
        uint64_t t = measureMicros();
        bool ok = storage::writeUpload(benchData, sizeof(benchData));
        benchDisk += measureElapsed(t);
        if (!ok) {
            storage::abortUpload();
            lastStorage = {1024 * 1024 - benchRemaining, measureElapsed(benchStart), benchDisk, 0, 0, 0, "falha"};
            respond("500 Internal Server Error", "Falha ao gravar teste.");
            return;
        }
        benchRemaining -= sizeof(benchData);
    }
    if (!benchRemaining) {
        uint64_t t = measureMicros();
        bool ok = storage::finishTemporary();
        benchDisk += measureElapsed(t);
        lastStorage = {1024 * 1024, measureElapsed(benchStart), benchDisk, 0, 0, 0,
                       ok ? "ok" : "falha_limpeza_ou_gravacao"};
        if (ok) respond("201 Created", "Teste concluido.");
        else respond("500 Internal Server Error", "Falha ao finalizar teste.");
    }
}

static void parseHeader()
{
    header[headerSize] = 0;
    char* save = nullptr;
    char* line = strtok_r(header, "\r\n", &save);
    if (!line) { respond("400 Bad Request", "Pedido invalido."); return; }
    char* target = strchr(line, ' ');
    if (!target) { respond("400 Bad Request", "Pedido invalido."); return; }
    *target++ = 0;
    char* end = strchr(target, ' ');
    if (!end) { respond("400 Bad Request", "Pedido invalido."); return; }
    *end = 0;
    if (!strcmp(line,"POST")) {
        bool token=false;
        for(const char* h=save; h && *h;) {
            if(!strncasecmp(h,"X-DSFT:",7)) {
                const char* v=h+7; while(*v==' ' || *v=='\t')++v;
                if(*v=='1' && (v[1]=='\r' || v[1]=='\n' || !v[1]))token=true;
            }
            const char* e=strchr(h,'\n'); if(!e)break; h=e+1;
        }
        if(!token) { respond("403 Forbidden","forbidden"); return; }
    }
    const char checkPrefix[] = "/api/check?name=";
    if (!strcmp(line, "GET") && !strncmp(target, checkPrefix, sizeof(checkPrefix)-1)) {
        char name[101];
        if (!decodeName(target + sizeof(checkPrefix)-1, name)) {
            respond("400 Bad Request", "Nome de arquivo invalido."); return;
        }
        storage::FileCheck result = storage::checkFile(name);
        if (result == storage::FileCheck::Available) respond("200 OK", "Disponivel.");
        else if (result == storage::FileCheck::Exists) respond("409 Conflict", "Arquivo ja existe.");
        else respond("500 Internal Server Error", "Falha ao consultar o microSD.");
        return;
    }
    const char* routeStatus=nullptr;
    if (api::route(line,target,apiBody,sizeof(apiBody),routeStatus)) {
        respond(routeStatus,apiBody,"application/json; charset=utf-8"); return;
    }
    if (!strcmp(line,"GET") && !strcmp(target,"/api/status")) {
        snprintf(apiBody,sizeof(apiBody),
            "{\"version\":\"0.1.0\",\"defaultPath\":\"%s\",\"uploading\":%s,\"verifying\":%s,\"received\":%lu,\"total\":%lu}",
            defaultPath,
            stats.uploading?"true":"false",phase==Phase::Verify?"true":"false",
            (unsigned long)stats.uploadBytes,(unsigned long)stats.uploadTotal);
        respond("200 OK",apiBody,"application/json"); return;
    }
    if (!strcmp(line,"GET") && !strcmp(target,"/style.css")) {
        respond("200 OK",web::css,"text/css; charset=utf-8"); return;
    }
    if (!strcmp(line,"GET") && !strcmp(target,"/app.js")) {
        respond("200 OK",web::js,"application/javascript; charset=utf-8"); return;
    }
    if (!strcmp(line, "GET") && !strcmp(target, "/packed.js")) {
        respond("200 OK", packedScript, "application/javascript; charset=utf-8"); return;
    }
    if (!strcmp(line, "GET") && !strcmp(target, "/api/diag")) {
        report();
        return;
    }
    if (!strcmp(line, "POST") && !strcmp(target, "/api/bench/storage")) {
        startStorageBenchmark();
        return;
    }
    if (!strcmp(line, "GET") && !strcmp(target, "/")) {
        respond("200 OK", web::html, "text/html; charset=utf-8");
        return;
    }
    const char prefix[] = "/api/upload?name=";
    const char packedPrefix[] = "/api/packed?name=";
    const char modernPrefix[] = "/api/upload?path=";
    bool modern = !strcmp(line,"POST") && !strncmp(target,modernPrefix,sizeof(modernPrefix)-1);
    bool packedRequest = !strcmp(line, "POST") && !strncmp(target, packedPrefix, sizeof(packedPrefix)-1);
    bool networkTest = !strcmp(line, "POST") && !strcmp(target, "/api/bench/network");
    if (!networkTest && !modern) {
        respond("404 Not Found","not_found"); return;
    }
    if (!networkTest && !packedRequest && !modern && (strcmp(line, "POST") || strncmp(target, prefix, sizeof(prefix)-1))) {
        respond("404 Not Found", "Pagina nao encontrada.");
        return;
    }
    uint32_t originalSize = 0;
    const char* encodedName = target + sizeof(prefix)-1;
    if (packedRequest) {
        encodedName = target + sizeof(packedPrefix)-1;
        char* sizeParam = strstr((char*)encodedName, "&size=");
        if (!sizeParam || !sizeParam[6]) { respond("400 Bad Request", "Tamanho original ausente."); return; }
        uint64_t value = 0;
        for (const char* p = sizeParam+6; *p; ++p) {
            if (*p < '0' || *p > '9') { respond("400 Bad Request", "Tamanho invalido."); return; }
            value = value * 10 + (*p-'0');
            if (value > UINT32_MAX) { respond("413 Payload Too Large", "Arquivo muito grande."); return; }
        }
        originalSize = (uint32_t)value;
        *sizeParam = 0;
    }
    char name[101];
    if (!networkTest && !modern && !decodeName(encodedName, name)) {
        respond("400 Bad Request", "Nome de arquivo invalido.");
        return;
    }
    bool haveLength = false;
    uint32_t total = 0;
    while ((line = strtok_r(nullptr, "\r\n", &save))) {
        if (!strncasecmp(line, "Transfer-Encoding:", 18)) {
            respond("400 Bad Request", "Transferencia em blocos HTTP nao suportada.");
            return;
        }
        if (!strncasecmp(line, "Content-Length:", 15)) {
            if (haveLength) { respond("400 Bad Request", "Tamanho invalido."); return; }
            char* p = line + 15;
            while (*p == ' ' || *p == '\t') ++p;
            if (*p < '0' || *p > '9') { respond("400 Bad Request", "Tamanho invalido."); return; }
            uint64_t value = 0;
            while (*p >= '0' && *p <= '9') {
                value = value * 10 + (*p++ - '0');
                if (value > UINT32_MAX) { respond("413 Payload Too Large", "Arquivo muito grande."); return; }
            }
            while (*p == ' ' || *p == '\t') ++p;
            if (*p) { respond("400 Bad Request", "Tamanho invalido."); return; }
            total = (uint32_t)value;
            haveLength = true;
        }
    }
    if (!haveLength) { respond("411 Length Required", "Tamanho ausente."); return; }
    beginMeasurement(networkTest ? Transfer::Network : Transfer::File);
    packedMode = packedRequest;
    if (packedMode) packed::begin(originalSize);
    verifiedUpload = modern;
    storage::UploadOpen result;
    if (modern) {
        char path[files::PathMax+1], crcText[9], replace[2];
        if (!api::param(target,"path",path,sizeof(path)) ||
            !api::param(target,"name",name,sizeof(name)) ||
            !api::param(target,"crc",crcText,sizeof(crcText)) || strlen(crcText)!=8 ||
            !api::param(target,"replace",replace,sizeof(replace)) ||
            (strcmp(replace,"0") && strcmp(replace,"1")) ||
            !files::validPath(path) || !files::validName(name) || strlen(name)>95) {
            respond("400 Bad Request","invalid_request"); return;
        }
        uint32_t sum=0;
        for (unsigned i=0;i<8;++i) {
            int digit=hex(crcText[i]); if (digit<0) { respond("400 Bad Request","invalid_crc"); return; }
            sum=(sum<<4)|(unsigned)digit;
        }
        result=storage::beginVerified(path,name,!strcmp(replace,"1"),sum,total);
    } else result=networkTest?storage::UploadOpen::Ok:storage::beginUpload(name);
    if (result == storage::UploadOpen::Exists) {
        respond("409 Conflict", "Ja existe um arquivo com esse nome.");
        return;
    }
    if (result == storage::UploadOpen::NoSpace) { respond("507 Insufficient Storage","insufficient_space"); return; }
    if (result == storage::UploadOpen::Stale) { respond("409 Conflict","temporary_file_exists"); return; }
    if (result != storage::UploadOpen::Ok) {
        respond("500 Internal Server Error", "Falha ao criar arquivo no microSD.");
        return;
    }
    snprintf(stats.fileName,sizeof(stats.fileName),"%s",networkTest?"Network test":name);
    stats.verifying=false;
    stats.uploading = true;
    stats.uploadBytes = 0;
    stats.uploadTotal = total;
    stats.uploadFrames = 0;
    stats.uploadResult = "Recebendo";
    changed();
    phase = Phase::Upload;
}

static void consumeUpload(const char* data, size_t size)
{
    if (phase != Phase::Upload) return;
    uint32_t remaining = stats.uploadTotal - stats.uploadBytes;
    if (size > remaining) size = remaining;
    uint64_t now = measureMicros();
    if (size) {
        uint64_t gap = now >= lastRead ? now - lastRead : 0;
        if (gap > current.maxGap) current.maxGap = gap;
        lastRead = now;
        current.bytes += size;
    }
    uint64_t diskStart = measureMicros();
    uint64_t decodeBefore = packedMode ? packed::decodeMicros() : 0;
    bool writeOk = !size || transfer == Transfer::Network || (packedMode ? packed::feed(data, size) : storage::writeUpload(data, size));
    if (transfer == Transfer::File) {
        uint64_t elapsed = measureElapsed(diskStart);
        uint64_t decode = packedMode ? packed::decodeMicros() - decodeBefore : 0;
        current.disk += elapsed > decode ? elapsed - decode : 0;
    }
    if (!writeOk) {
        if (transfer == Transfer::File) storage::abortUpload();
        stats.uploading = false;
        saveMeasurement("falha_gravacao");
        stats.uploadResult = "Falha na gravacao";
        changed();
        if (packedMode) respond("400 Bad Request", "Bloco invalido ou falha na gravacao.");
        else respond("500 Internal Server Error", "Falha ao gravar no microSD.");
        return;
    }
    unsigned oldPercent = stats.uploadTotal ? (uint64_t)stats.uploadBytes * 100 / stats.uploadTotal : 0;
    stats.uploadBytes += size;
    unsigned percent = stats.uploadTotal ? (uint64_t)stats.uploadBytes * 100 / stats.uploadTotal : 100;
    if (percent != oldPercent) changed();
    if (stats.uploadBytes == stats.uploadTotal) {
        if (verifiedUpload) {
            if (!storage::sealUpload()) {
                stats.uploading=false; saveMeasurement("close_failed"); changed();
                respond("500 Internal Server Error","close_failed"); return;
            }
            stats.verifying=true; phase=Phase::Verify; changed(); return;
        }
        uint64_t t = measureMicros();
        bool ok;
        if (packedMode && !packed::complete()) {
            storage::abortUpload();
            ok = false;
        } else ok = transfer == Transfer::Network || storage::finishUpload();
        if (transfer == Transfer::File) current.disk += measureElapsed(t);
        saveMeasurement(ok ? "ok" : "falha_finalizacao");
        stats.uploading = false;
        stats.uploadResult = ok ? "Arquivo salvo" : "Falha ao fechar";
        changed();
        if (ok) respond("201 Created", "Arquivo salvo.");
        else respond("500 Internal Server Error", "Falha ao finalizar arquivo.");
    }
}

static void consume(const char* data, size_t size)
{
    size_t i = 0;
    if (phase == Phase::Header) {
        while (i < size) {
            if (headerSize >= sizeof(header)-1) {
                respond("431 Request Header Fields Too Large", "Cabecalho muito grande.");
                return;
            }
            header[headerSize++] = data[i++];
            if (headerSize >= 4 && !memcmp(header + headerSize - 4, "\r\n\r\n", 4)) {
                ++stats.requests;
                changed();
                parseHeader();
                break;
            }
        }
    }
    if (phase == Phase::Upload) consumeUpload(data + i, size - i);
}

static void sendResponse()
{
    const char* data;
    size_t remaining;
    if (responseOffset < responseHeaderSize) {
        data = responseHeader + responseOffset;
        remaining = responseHeaderSize - responseOffset;
    } else {
        data = responseBody + bodyOffset;
        remaining = responseBodySize - bodyOffset;
    }
    if (!remaining) return;
    if (remaining > 1024) remaining = 1024;
    int n = send(client, data, remaining, 0);
    if (n < 0) {
        if (!wouldBlock()) { error("send"); resetClient(); }
        return;
    }
    if (!n) return;
    idleFrames = 0;
    if (responseOffset < responseHeaderSize) responseOffset += n;
    else bodyOffset += n;
    if (responseOffset == responseHeaderSize && bodyOffset == responseBodySize) {
        closesocket(client);
        client = -1;
        ++stats.responses;
        changed();
        resetClient();
    }
}

bool start()
{
    if (listener >= 0) return true;
    stats = {};
    listener = socket(AF_INET, SOCK_STREAM, 0);
    if (listener < 0) { error("socket"); return false; }
    struct sockaddr_in addr = {};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(8080);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    const char* stage = "ioctl";
    if (!nonblocking(listener) ||
        (stage = "bind", bind(listener, (struct sockaddr*)&addr, sizeof(addr)) < 0) ||
        (stage = "listen", listen(listener, 2) < 0)) {
        error(stage);
        forceclosesocket(listener);
        listener = -1;
        return false;
    }
    return true;
}

void poll()
{
    if (listener < 0) return;
    if (phase==Phase::Verify) {
        storage::Verify v=storage::verifyStep();
        if (v==storage::Verify::Pending) return;
        stats.uploading=false; stats.verifying=false;
        if(v==storage::Verify::Done)rememberFile();
        saveMeasurement(v==storage::Verify::Done?"ok":"verification_failed");
        stats.uploadResult=v==storage::Verify::Done?"File saved":"Verification failed";
        changed();
        if(v==storage::Verify::Done)respond("201 Created","saved");
        else respond("500 Internal Server Error","verification_failed");
        return;
    }
    if (client < 0) {
        struct sockaddr_in peer = {};
        socklen_t peerLength = sizeof(peer);
        client = accept(listener, (struct sockaddr*)&peer, &peerLength);
        if (client < 0) {
            if (!wouldBlock() && stats.errorNumber != errno) error("accept");
            return;
        }
        ++stats.connections;
        changed();
        if (!nonblocking(client)) { error("ioctl"); resetClient(); return; }
    }
    if (++idleFrames > 1800) {
        errno = ETIMEDOUT;
        error("timeout");
        resetClient();
        return;
    }
    if (stats.uploading) {
        ++stats.uploadFrames;
        if (stats.uploadFrames % 60 == 0) changed();
    }
    if (phase == Phase::Benchmark) {
        idleFrames = 0;
        storageBenchmarkStep();
        return;
    }
    // Limit work per frame so the UI remains responsive.
    for (int i = 0; i < 8 && client >= 0; ++i) {
        if (phase == Phase::Response) { sendResponse(); continue; }
        if (phase == Phase::Upload) ++current.calls;
        int n = recv(client, input, sizeof(input), 0);
        if (n < 0) {
            if (wouldBlock() && phase == Phase::Upload) ++current.wouldBlocks;
            if (!wouldBlock()) { error("recv"); resetClient(); }
            break;
        }
        if (!n) { resetClient(); break; }
        idleFrames = 0;
        consume(input, n);
        if (phase == Phase::Benchmark) break;
    }
}

void stop()
{
    resetClient();
    if (listener >= 0) forceclosesocket(listener);
    listener = -1;
}
}
