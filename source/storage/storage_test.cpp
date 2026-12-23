#include "storage/storage_test.h"
#include <fat.h>
#include <nds.h>
#include "storage/files.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

namespace storage {
static char ownedPath[32] = {};
static const char* errorMessage = "";
static const char payload[] = "DS File Transfer microSD test\n";

const char* lastError() { return errorMessage; }
const char* testPath() { return ownedPath; }

bool initialize()
{
    files::selectDevice(files::Device::Flashcart);
    if (!fatInitDefault()) {
        errorMessage = "FAT mount failed";
        return false;
    }
    // Prefer the console SD only in DSi mode and only if it is mounted.
    // Never redirect a working DS Lite flashcart to another device.
    if (isDSiMode()) {
        DIR* sd = opendir("sd:/");
        if (sd) {
            closedir(sd);
            files::selectDevice(files::Device::DsiSd);
            return true;
        }
    }
    DIR* root = opendir(files::root());
    if (!root) {
        errorMessage = "Storage root unavailable";
        return false;
    }
    closedir(root);
    return true;
}
int listRoot(int page, char names[][27], bool directories[], int capacity)
{
    DIR* root = opendir(files::root());
    if (!root) {
        errorMessage = "Falha ao listar a raiz";
        return -1;
    }
    int index = 0, count = 0;
    struct dirent* entry;
    while ((entry = readdir(root)) != nullptr) {
        if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, "..")) continue;
        if (index++ < page * capacity) continue;
        if (count == capacity) break;
        snprintf(names[count], 27, "%.26s", entry->d_name);
        directories[count] = entry->d_type == DT_DIR;
        ++count;
    }
    closedir(root);
    return count;
}

bool testWrite()
{
    if (ownedPath[0]) {
        errorMessage = "Apague o teste anterior";
        return false;
    }
    int fd = -1;
    char candidate[32];
    for (int i = 0; i < 10000; ++i) {
        snprintf(candidate, sizeof(candidate), "%sdsft%04d.tmp", files::root(), i);
        fd = open(candidate, O_WRONLY | O_CREAT | O_EXCL, 0666);
        if (fd >= 0) break;
        if (errno != EEXIST) {
            errorMessage = "Falha ao criar arquivo";
            return false;
        }
    }
    if (fd < 0) {
        errorMessage = "Sem nome livre para teste";
        return false;
    }
    snprintf(ownedPath, sizeof(ownedPath), "%s", candidate);
    ssize_t written = write(fd, payload, sizeof(payload) - 1);
    int closed = close(fd);
    if (written != (ssize_t)(sizeof(payload) - 1) || closed != 0) {
        errorMessage = "Falha na gravacao";
        return false;
    }
    FILE* file = fopen(ownedPath, "rb");
    if (!file) {
        errorMessage = "Falha ao reler arquivo";
        return false;
    }
    char buffer[sizeof(payload)] = {};
    size_t count = fread(buffer, 1, sizeof(buffer), file);
    bool readOk = !ferror(file);
    fclose(file);
    if (!readOk || count != sizeof(payload) - 1 || memcmp(buffer, payload, count)) {
        errorMessage = "Conteudo diferente";
        return false;
    }
    return true;
}

bool removeTest()
{
    if (!ownedPath[0]) return false;
    if (remove(ownedPath) != 0) {
        errorMessage = "Falha ao apagar teste";
        return false;
    }
    ownedPath[0] = '\0';
    return true;
}
}
