#pragma once

namespace storage {
bool initialize();
int listRoot(int page, char names[][27], bool directories[], int capacity);
bool testWrite();
bool removeTest();
const char* testPath();
const char* lastError();
}
