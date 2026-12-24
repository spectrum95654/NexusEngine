#pragma once
#include "Platform.h"
#include <memory>

namespace Radios {
struct State;

class Session {
    std::shared_ptr<State> p;

public:
    Session() = default;
    ~Session();
    Session(const Session &) = delete;
    Session &operator=(const Session &) = delete;
    void Open(HWND, UINT, WPARAM);
    void Close();
    int Read(bool bluetooth) const;
    bool Busy() const;
    HRESULT Error() const;
    void Toggle(bool bluetooth);
};

void Shutdown();
}
