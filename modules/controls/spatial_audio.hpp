#pragma once
#include "spatial_audio_model.hpp"
#include <windows.h>
#include <bcrypt.h>
#include <objbase.h>
#include <mmreg.h>
#include <wrl/client.h>
#include <vector>
#include <string>
#include <optional>
#include <algorithm>
#include <utility>

namespace spatial_audio {
// Private ABI: gated before loading the reader, and again immediately before writing.
// Evaluate capabilities per endpoint; new transports require native validation.
struct Format {
    GuidBytes id{};
    std::wstring name;
};

struct View {
    std::wstring endpoint, status;
    std::vector<Format> formats;
    GuidBytes selected{};
    bool readable = false, writable = false;
};

struct Reading {
    Settings settings{};
    std::vector<Descriptor> descriptors;
    GuidBytes selected{};
};

struct File {
    HANDLE h = INVALID_HANDLE_VALUE;

    ~File() {
        if (h != INVALID_HANDLE_VALUE)
            CloseHandle(h);
    }
};

struct Algorithm {
    BCRYPT_ALG_HANDLE h{};

    ~Algorithm() {
        if (h)
            BCryptCloseAlgorithmProvider(h, 0);
    }
};

struct Hash {
    BCRYPT_HASH_HANDLE h{};

    ~Hash() {
        if (h)
            BCryptDestroyHash(h);
    }
};

inline std::wstring system_path(const wchar_t *name) {
    wchar_t path[MAX_PATH]{};
    auto n = GetSystemDirectoryW(path, MAX_PATH);
    if (!n || n >= MAX_PATH)
        return {};
    return std::wstring(path, n) + L"\\" + name;
}

inline bool hash_matches(const wchar_t *name, const wchar_t *expected) {
    auto path = system_path(name);
    if (path.empty())
        return false;
    File f;
    f.h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                      FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (f.h == INVALID_HANDLE_VALUE)
        return false;
    Algorithm alg;
    if (BCryptOpenAlgorithmProvider(&alg.h, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0)
        return false;
    DWORD size = 0, got = 0;
    if (BCryptGetProperty(alg.h, BCRYPT_OBJECT_LENGTH, reinterpret_cast<PUCHAR>(&size), sizeof(size), &got,
                          0) < 0 ||
        !size || size > 1024 * 1024)
        return false;
    std::vector<UCHAR> object(size), buffer(65536);
    Hash hash;
    if (BCryptCreateHash(alg.h, &hash.h, object.data(), size, nullptr, 0, 0) < 0)
        return false;
    for (;;) {
        DWORD n = 0;
        if (!ReadFile(f.h, buffer.data(), static_cast<DWORD>(buffer.size()), &n, nullptr))
            return false;
        if (!n)
            break;
        if (BCryptHashData(hash.h, buffer.data(), n, 0) < 0)
            return false;
    }
    std::array<UCHAR, 32> digest{};
    if (BCryptFinishHash(hash.h, digest.data(), static_cast<ULONG>(digest.size()), 0) < 0)
        return false;
    constexpr wchar_t hex[] = L"0123456789ABCDEF";
    for (std::size_t i = 0; i < digest.size(); ++i)
        if (expected[2 * i] != hex[digest[i] >> 4] || expected[2 * i + 1] != hex[digest[i] & 15])
            return false;
    return expected[64] == 0;
}

inline bool compatible() {
    return hash_matches(L"Windows.Media.Devices.dll",
                        L"0352CA79B4D13A538FCC2E06D267590E5C219583D1DA247CE330B631D67822EA") &&
           hash_matches(L"AudioHandlers.dll",
                        L"0A5DEA95742ED0B38680D5373E2FEAB20CC0889B460691DA7C12DB882CAA9A10") &&
           hash_matches(L"MMDevAPI.dll",
                        L"BC54D73A4B18623CFC569EE9D50AA3CA988AB335C36B46E17DF2710E62470A70") &&
           hash_matches(L"audiosrv.dll", L"BEE03CAD71A35D2644393AF234ACD8C7413653E6CE3DC5044F5FD27DA5D80BFC");
}

template <class F> inline F method(IUnknown *p, unsigned slot) noexcept {
    return reinterpret_cast<F>((*reinterpret_cast<void ***>(p))[slot]);
}

using CreateReader = HRESULT(WINAPI *)(LPCWSTR, void *, IUnknown **);
using ReadCount = HRESULT(STDMETHODCALLTYPE *)(IUnknown *, std::uint32_t *);
using ReadSettings = HRESULT(STDMETHODCALLTYPE *)(IUnknown *, void *, void *, std::uint32_t);
using ReadGuid = HRESULT(STDMETHODCALLTYPE *)(IUnknown *, GUID *);
using WriteSettings = HRESULT(STDMETHODCALLTYPE *)(IUnknown *, LPCWSTR, void *, WAVEFORMATEX *);
inline constexpr GUID policy_class{
    0x870af99c, 0x171d, 0x4f9e, {0xaf, 0x0d, 0xe6, 0x3d, 0xf4, 0x0c, 0x2b, 0xc9}};
inline constexpr GUID policy_iid{
    0xe8478600, 0xa74b, 0x4b3a, {0xa9, 0x6b, 0x1f, 0xc3, 0xe7, 0x96, 0xfc, 0x46}};

class Controller {
    HMODULE library{};
    CreateReader create{};
    bool checked = false, write_fault = false;
    std::wstring endpoint, message;
    std::optional<Reading> last;
    std::optional<GuidBytes> confirmed;

    bool initialize() {
        if (checked)
            return create != nullptr;
        checked = true;
        if (!compatible())
            return false;
        library = LoadLibraryExW(L"Windows.Media.Devices.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (library)
            create = reinterpret_cast<CreateReader>(
                GetProcAddress(library, "Create_SpatialAudioDevicePropertyReader"));
        return create != nullptr;
    }

    std::optional<Reading> read(const std::wstring &id) {
        if (id.empty() || !initialize())
            return {};
        Microsoft::WRL::ComPtr<IUnknown> r;
        if (FAILED(create(id.c_str(), nullptr, r.GetAddressOf())) || !r)
            return {};
        std::uint32_t count = 0;
        if (FAILED(method<ReadCount>(r.Get(), 12)(r.Get(), &count)) || !count || count > 128)
            return {};
        Reading s;
        s.descriptors.resize(count);
        if (FAILED(method<ReadSettings>(r.Get(), 13)(r.Get(), s.settings.data(), s.descriptors.data(),
                                                     count * static_cast<std::uint32_t>(sizeof(Descriptor)))))
            return {};
        GUID g{};
        if (FAILED(method<ReadGuid>(r.Get(), 25)(r.Get(), &g)))
            return {};
        static_assert(sizeof(g) == 16);
        std::memcpy(s.selected.data(), &g, 16);
        return s;
    }

    static const Descriptor *find(const Reading &r, const GuidBytes &id) {
        for (auto &d : r.descriptors)
            if (eligible(d) && guid(d, 0x300) == id)
                return &d;
        return nullptr;
    }

    static bool can_write(const Reading &r) {
        return writable_state(r.settings, r.selected, find(r, r.selected) != nullptr,
                              std::any_of(r.descriptors.begin(), r.descriptors.end(),
                                          [](const Descriptor &d) { return eligible(d); }));
    }

    static bool verify(const Reading &r, const GuidBytes &id) {
        return id == none ? simple_off(r.settings, r.selected)
                          : simple_active(r.settings, id) && r.selected == id;
    }

    static HRESULT write(IUnknown *p, const std::wstring &endpoint, Settings s) {
        return method<WriteSettings>(p, 35)(p, endpoint.c_str(), s.data(), nullptr);
    }

public:
    Controller() = default;
    Controller(const Controller &) = delete;
    Controller &operator=(const Controller &) = delete;

    ~Controller() {
        if (library)
            FreeLibrary(library);
    }

    void bind(std::wstring id) {
        if (endpoint != id) {
            endpoint = std::move(id);
            message.clear();
            last.reset();
            confirmed.reset();
            write_fault = false;
        }
    }

    View refresh() {
        View v;
        v.endpoint = endpoint;
        if (endpoint.empty()) {
            v.status = L"Sin dispositivo de salida";
            return v;
        }
        last = read(endpoint);
        if (!last) {
            v.status = initialize() ? L"Sonido espacial no disponible" : L"ABI de Windows no verificada";
            return v;
        }
        v.readable = true;
        v.formats.push_back({none, L"Desactivado"});
        for (auto &d : last->descriptors) {
            if (!eligible(d))
                continue;
            std::wstring name;
            for (std::size_t i = 0; i < 256; ++i) {
                std::uint16_t ch{};
                std::memcpy(&ch, d.data() + 2 * i, 2);
                if (!ch)
                    break;
                name.push_back(static_cast<wchar_t>(ch));
            }
            if (!name.empty() && std::none_of(v.formats.begin(), v.formats.end(),
                                              [&](const Format &f) { return f.id == guid(d, 0x300); }))
                v.formats.push_back({guid(d, 0x300), std::move(name)});
        }
        v.selected = last->selected;
        if (confirmed && v.selected != *confirmed) {
            message.clear();
            confirmed.reset();
        }
        v.writable = !write_fault && can_write(*last) && v.formats.size() > 1 &&
                     std::any_of(v.formats.begin(), v.formats.end(),
                                 [&](const Format &f) { return f.id == v.selected; });
        v.status = !message.empty() ? message
                   : write_fault    ? L"Escritura bloqueada tras un error"
                   : v.writable     ? L""
                                    : L"Solo lectura: estado o salida no validados";
        return v;
    }

    void select(const std::wstring &captured, const GuidBytes &target) {
        message.clear();
        confirmed.reset();
        if (!same_endpoint(endpoint, captured) || write_fault) {
            message = L"Salida o escritura no validada";
            return;
        }
        if (!compatible()) {
            write_fault = true;
            message = L"Binarios de Windows cambiaron; escritura bloqueada";
            return;
        }
        auto before = read(captured);
        if (!before) {
            message = L"No se pudo leer la configuración";
            return;
        }
        if (target == before->selected)
            return;
        Settings desired{};
        if (!can_write(*before) ||
            !plan_transition(before->settings, before->selected, target, find(*before, target), desired)) {
            message = L"Estado o formato no compatible";
            return;
        }
        Microsoft::WRL::ComPtr<IUnknown> policy;
        if (FAILED(CoCreateInstance(policy_class, nullptr, 0x17, policy_iid,
                                    reinterpret_cast<void **>(policy.GetAddressOf()))) ||
            !policy) {
            message = L"No se pudo abrir la política de audio";
            return;
        }
        const auto hr = write(policy.Get(), captured, desired);
        Sleep(1500);
        auto after = read(captured);
        if (SUCCEEDED(hr) && after && verify(*after, target)) {
            confirmed = target;
            return;
        }
        // Do not write again if Windows left the original settings intact.
        write_fault = true;
        if (after && after->settings == before->settings && after->selected == before->selected) {
            message = L"Cambio no confirmado (HRESULT " + std::to_wstring(static_cast<long>(hr)) +
                      L"); estado intacto";
            return;
        }
        // Attempt to restore exactly the pre-command state, never a synthesized profile.
        const auto restore = write(policy.Get(), captured, before->settings);
        Sleep(1500);
        auto restored = read(captured);
        message = SUCCEEDED(restore) && restored && verify(*restored, before->selected) &&
                          restored->settings == before->settings
                      ? L"Error de aplicación; estado anterior restaurado"
                      : L"Error de audio; verifica el estado en Windows";
    }
};
}
