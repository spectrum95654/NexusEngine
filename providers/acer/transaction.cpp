#include "nexus/core/platform.hpp"
#include <stdexcept>
// Mantener el identificador para sincronizar también con la aplicación anterior.
namespace nexus {
OperationLock::OperationLock() {
    h_ = CreateMutexW(nullptr, FALSE, L"Global\\PredatorNative_PHN16_73_Transaction");
    if (!h_)
        throw std::runtime_error("Mutex creation failed");
    auto r = WaitForSingleObject(h_, 5000);
    if (r != WAIT_OBJECT_0 && r != WAIT_ABANDONED) {
        CloseHandle(h_);
        h_ = nullptr;
        throw std::runtime_error("Another transaction active");
    }
}

OperationLock::~OperationLock() {
    if (h_) {
        ReleaseMutex(h_);
        CloseHandle(h_);
    }
}
}
