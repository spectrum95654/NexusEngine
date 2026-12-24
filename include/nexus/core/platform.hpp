#pragma once
#include <windows.h>
#if !defined(_M_X64)
#error PredatorNative requires AMD64/x64 MSVC.
#endif
namespace nexus {
SYSTEM_POWER_STATUS power_status();

class OperationLock {
    HANDLE h_ = nullptr;

public:
    OperationLock();
    ~OperationLock();
    OperationLock(const OperationLock &) = delete;
    OperationLock &operator=(const OperationLock &) = delete;
};
}
