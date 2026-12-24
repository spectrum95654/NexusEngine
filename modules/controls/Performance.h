#pragma once
#include "Platform.h"
#include <string>

namespace Performance {
struct Sample {
    int cpu = -1, ram = -1;
    unsigned long long total = 0, used = 0;
};

class Meter {
    ULONGLONG idle = 0, kernel = 0, user = 0;
    bool ready = false;

public:
    std::wstring Processor() const;
    Sample Read();

    void Reset() {
        ready = false;
    }
};
}
