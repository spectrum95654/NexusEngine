#include "internal.hpp"
#include <algorithm>
#include <cwchar>

namespace nexus::wmi::detail {
namespace {
constexpr DWORD result_timeout_ms = 5000;
constexpr ULONGLONG enumeration_deadline_ms = 10000;

void secure(IUnknown *proxy, const char *operation) {
    check(CoSetProxyBlanket(proxy, RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, nullptr, RPC_C_AUTHN_LEVEL_CALL,
                            RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE),
          operation);
}

bool connection_lost(HRESULT hr) noexcept {
    return hr == RPC_E_DISCONNECTED || hr == CO_E_OBJNOTCONNECTED || hr == WBEM_E_TRANSPORT_FAILURE ||
           hr == WBEM_E_SHUTTING_DOWN || hr == HRESULT_FROM_WIN32(RPC_S_SERVER_UNAVAILABLE) ||
           hr == HRESULT_FROM_WIN32(RPC_S_CALL_FAILED) || hr == HRESULT_FROM_WIN32(RPC_S_CALL_FAILED_DNE);
}

// Retries a side-effect free operation once on a fresh connection.
template <class F> auto retry_read(F &&work) -> decltype(work()) {
    try {
        return work();
    } catch (const Error &e) {
        if (!connection_lost(e.code()))
            throw;
        ++counters().reconnects;
        return work();
    }
}

Type type_of(CIMTYPE t) noexcept {
    switch (t) {
    case CIM_BOOLEAN:
        return Type::Boolean;
    case CIM_UINT8:
        return Type::UInt8;
    case CIM_UINT32:
        return Type::UInt32;
    case CIM_UINT64:
        return Type::UInt64;
    case CIM_UINT8 | CIM_FLAG_ARRAY:
        return Type::UInt8Array;
    case CIM_OBJECT:
        return Type::Object;
    default:
        return Type::Other;
    }
}

Value convert(const VARIANT &v) {
    switch (v.vt) {
    case VT_EMPTY:
    case VT_NULL:
        return std::monostate{};
    case VT_BOOL:
        return v.boolVal == VARIANT_TRUE;
    case VT_UI1:
        return static_cast<uint64_t>(v.bVal);
    case VT_UI2:
        return static_cast<uint64_t>(v.uiVal);
    case VT_I4:
        return static_cast<uint64_t>(static_cast<uint32_t>(v.lVal));
    case VT_UI4:
        return static_cast<uint64_t>(v.ulVal);
    case VT_UI8:
        return static_cast<uint64_t>(v.ullVal);
    case VT_BSTR:
        return std::wstring(v.bstrVal ? v.bstrVal : L"");
    case VT_ARRAY | VT_UI1: {
        if (!v.parray || SafeArrayGetDim(v.parray) != 1)
            return Unsupported{};
        LONG lo = 0, hi = -1;
        if (FAILED(SafeArrayGetLBound(v.parray, 1, &lo)) || FAILED(SafeArrayGetUBound(v.parray, 1, &hi)) ||
            static_cast<long long>(hi) - lo >= 65536)
            return Unsupported{};
        std::vector<uint8_t> out;
        for (LONG i = lo; i <= hi; ++i) {
            BYTE b = 0;
            if (FAILED(SafeArrayGetElement(v.parray, &i, &b)))
                return Unsupported{};
            out.push_back(b);
        }
        return out;
    }
    case VT_UNKNOWN: {
        ComPtr<IWbemClassObject> embedded;
        if (!v.punkVal || FAILED(v.punkVal->QueryInterface(IID_PPV_ARGS(embedded.GetAddressOf()))))
            return Unsupported{};
        return std::make_shared<const Object>(snapshot(embedded.Get()));
    }
    default:
        return Unsupported{};
    }
}

void put(IWbemClassObject *object, const Parameter &p, const Value &value) {
    Var v;
    const auto *n = std::get_if<uint64_t>(&value);
    const auto *b = std::get_if<std::vector<uint8_t>>(&value);
    const auto *flag = std::get_if<bool>(&value);
    if (p.type == Type::UInt8 && n && *n <= 0xff) {
        v.v.vt = VT_UI1;
        v.v.bVal = static_cast<BYTE>(*n);
    } else if (p.type == Type::UInt32 && n && *n <= 0xffffffffULL) {
        v.v.vt = VT_I4;
        v.v.lVal = static_cast<LONG>(*n);
    } else if (p.type == Type::UInt64 && n) {
        v.v.bstrVal = SysAllocString(std::to_wstring(*n).c_str());
        if (!v.v.bstrVal)
            throw std::bad_alloc();
        v.v.vt = VT_BSTR;
    } else if (p.type == Type::Boolean && flag) {
        v.v.vt = VT_BOOL;
        v.v.boolVal = *flag ? VARIANT_TRUE : VARIANT_FALSE;
    } else if (p.type == Type::UInt8Array && b) {
        v.v.parray = SafeArrayCreateVector(VT_UI1, 0, static_cast<ULONG>(b->size()));
        if (!v.v.parray)
            throw std::bad_alloc();
        v.v.vt = VT_ARRAY | VT_UI1;
        for (LONG i = 0; i < static_cast<LONG>(b->size()); ++i) {
            BYTE element = (*b)[static_cast<size_t>(i)];
            check(SafeArrayPutElement(v.v.parray, &i, &element), "WMI input array");
        }
    } else
        throw std::runtime_error("WMI argument does not match the method signature");
    check(object->Put(p.name.c_str(), 0, &v.v, 0), "WMI input put");
}
}

Object snapshot(IWbemClassObject *object) {
    Object out;
    check(object->BeginEnumeration(WBEM_FLAG_NONSYSTEM_ONLY), "WMI properties");
    for (;;) {
        BSTR name = nullptr;
        Var v;
        const auto hr = object->Next(0, &name, &v.v, nullptr, nullptr);
        std::unique_ptr<OLECHAR, decltype(&SysFreeString)> owner(name, &SysFreeString);
        if (hr == WBEM_S_NO_MORE_DATA)
            break;
        check(hr, "WMI property next");
        if (name)
            out.properties.emplace(name, convert(v.v));
    }
    object->EndEnumeration();
    Var path;
    if (SUCCEEDED(object->Get(L"__PATH", 0, &path.v, nullptr, nullptr)))
        out.properties.emplace(L"__PATH", convert(path.v));
    return out;
}

IWbemClassObject *Session::class_definition(Namespace ns, const std::wstring &cls) {
    auto &definition = classes_[{ns, cls}];
    if (!definition) {
        const auto hr =
            services(ns)->GetObject(Bstr(cls.c_str()), 0, nullptr, definition.GetAddressOf(), nullptr);
        if (FAILED(hr)) {
            classes_.erase({ns, cls});
            transport_failure(ns, hr);
            check(hr, "WMI class");
        }
    }
    return definition.Get();
}

// Builds the embedded instance on this apartment; no COM pointer leaves it.
void Session::put_embedded(Namespace ns, IWbemClassObject *target, const Parameter &p, const Object &value) {
    ComPtr<IWbemClassObject> instance;
    check(class_definition(ns, value.text(L"__CLASS"))->SpawnInstance(0, instance.GetAddressOf()),
          "WMI embedded instance");
    for (const auto &field : value.properties) {
        if (field.first == L"__CLASS")
            continue;
        CIMTYPE type = 0;
        check(instance->Get(field.first.c_str(), 0, nullptr, &type, nullptr), "WMI embedded property");
        put(instance.Get(), Parameter{field.first, type_of(type)}, field.second);
    }
    Var v;
    v.v.vt = VT_UNKNOWN;
    v.v.punkVal = instance.Get();
    v.v.punkVal->AddRef(); // released by VariantClear
    check(target->Put(p.name.c_str(), 0, &v.v, 0), "WMI embedded put");
}

ComPtr<IWbemServices> connect(Namespace ns) {
    ComPtr<IWbemLocator> locator;
    check(CoCreateInstance(CLSID_WbemLocator, nullptr, CLSCTX_INPROC_SERVER,
                           IID_PPV_ARGS(locator.GetAddressOf())),
          "WbemLocator");
    ComPtr<IWbemServices> services;
    check(locator->ConnectServer(Bstr(ns == Namespace::Wmi ? L"ROOT\\WMI" : L"ROOT\\CIMV2"), nullptr,
                                 nullptr, nullptr, WBEM_FLAG_CONNECT_USE_MAX_WAIT, nullptr, nullptr,
                                 services.GetAddressOf()),
          "ConnectServer");
    secure(services.Get(), "ProxyBlanket");
    ++counters().connections;
    return services;
}

Session::~Session() {
    for (auto &e : events)
        if (e.sink)
            e.services->CancelAsyncCall(e.sink.Get());
}

IWbemServices *Session::services(Namespace ns) {
    auto &slot = services_[ns];
    if (!slot)
        slot = connect(ns);
    return slot.Get();
}

void Session::reset() noexcept {
    paths_.clear();
    methods_.clear();
    classes_.clear();
    services_.clear();
}

void Session::transport_failure(Namespace, HRESULT hr) noexcept {
    // A restarted provider invalidates every proxy and its metadata.
    if (connection_lost(hr))
        reset();
}

void Session::invalidate(Namespace ns, const wchar_t *cls) noexcept {
    try {
        const std::wstring name = cls;
        classes_.erase({ns, name});
        auto erase = [&](auto &cache) {
            for (auto it = cache.begin(); it != cache.end();)
                if (std::get<0>(it->first) == ns && std::get<1>(it->first) == name)
                    it = cache.erase(it);
                else
                    ++it;
        };
        erase(methods_);
        erase(paths_);
    } catch (...) {
        reset();
    }
}

std::vector<Object> Session::query(Namespace ns, const std::wstring &wql) {
    ++counters().queries;
    return retry_read([&] {
        ComPtr<IEnumWbemClassObject> enumerator;
        auto hr = services(ns)->ExecQuery(Bstr(L"WQL"), Bstr(wql.c_str()),
                                          WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY, nullptr,
                                          enumerator.GetAddressOf());
        transport_failure(ns, hr);
        check(hr, "ExecQuery");
        secure(enumerator.Get(), "WMI enumerator proxy");
        std::vector<Object> out;
        const auto start = GetTickCount64();
        for (;;) {
            const auto elapsed = GetTickCount64() - start;
            if (elapsed >= enumeration_deadline_ms)
                throw Error("WMI enumeration deadline", WBEM_E_TIMED_OUT);
            ComPtr<IWbemClassObject> object;
            ULONG count = 0;
            hr = enumerator->Next(static_cast<LONG>((std::min)(static_cast<ULONGLONG>(result_timeout_ms),
                                                               enumeration_deadline_ms - elapsed)),
                                  1, object.GetAddressOf(), &count);
            transport_failure(ns, hr);
            check(hr, "WMI Next");
            if (hr == WBEM_S_TIMEDOUT)
                throw Error("WMI timeout", WBEM_E_TIMED_OUT);
            if (!count)
                break;
            out.push_back(snapshot(object.Get()));
        }
        return out;
    });
}

std::wstring Session::instance_path(Namespace ns, const wchar_t *cls, const wchar_t *instance) {
    const auto key = std::make_tuple(ns, std::wstring(cls), std::wstring(instance));
    if (const auto it = paths_.find(key); it != paths_.end())
        return it->second;
    std::wstring path;
    for (const auto &o : query(ns, std::wstring(L"SELECT * FROM ") + cls + L" WHERE Active = TRUE")) {
        if (o.text(L"InstanceName") != instance)
            continue;
        if (!path.empty())
            throw std::runtime_error("Duplicate WMI instance");
        path = o.text(L"__PATH");
    }
    if (path.empty())
        throw std::runtime_error("WMI instance missing");
    paths_.emplace(key, path);
    return path;
}

const Method &Session::method(Namespace ns, const wchar_t *cls, const wchar_t *name) {
    const auto key = std::make_tuple(ns, std::wstring(cls), std::wstring(name));
    if (const auto it = methods_.find(key); it != methods_.end())
        return it->second;
    Method m = retry_read([&] {
        auto &definition = classes_[{ns, cls}];
        if (!definition) {
            const auto hr = services(ns)->GetObject(Bstr(cls), 0, nullptr, definition.GetAddressOf(), nullptr);
            if (FAILED(hr)) {
                classes_.erase({ns, cls});
                transport_failure(ns, hr);
                check(hr, "WMI class");
            }
        }
        Method result;
        check(definition->GetMethod(name, 0, result.input.GetAddressOf(), nullptr), "WMI method");
        if (!result.input)
            throw std::runtime_error("No method input");
        check(result.input->BeginEnumeration(WBEM_FLAG_NONSYSTEM_ONLY), "WMI signature");
        for (;;) {
            BSTR parameter = nullptr;
            CIMTYPE type = 0;
            const auto hr = result.input->Next(0, &parameter, nullptr, &type, nullptr);
            std::unique_ptr<OLECHAR, decltype(&SysFreeString)> owner(parameter, &SysFreeString);
            if (hr == WBEM_S_NO_MORE_DATA)
                break;
            check(hr, "WMI signature next");
            if (parameter)
                result.parameters.push_back({parameter, type_of(type)});
        }
        check(result.input->EndEnumeration(), "WMI signature end");
        return result;
    });
    return methods_.emplace(key, std::move(m)).first->second;
}

std::vector<Parameter> Session::input_parameters(Namespace ns, const wchar_t *cls, const wchar_t *name) {
    return method(ns, cls, name).parameters;
}

std::optional<Object> Session::invoke(Namespace ns, const wchar_t *cls, const std::wstring &path,
                                      const wchar_t *name, const std::vector<Argument> &arguments,
                                      Access access) {
    ++counters().invocations;
    auto once = [&]() -> std::optional<Object> {
        const auto &m = method(ns, cls, name);
        ComPtr<IWbemClassObject> input, output;
        check(m.input->SpawnInstance(0, input.GetAddressOf()), "WMI input");
        for (const auto &a : arguments) {
            const auto p = std::find_if(m.parameters.begin(), m.parameters.end(), [&](const Parameter &x) {
                return !_wcsicmp(x.name.c_str(), a.name.c_str());
            });
            if (p == m.parameters.end())
                throw std::runtime_error("Unknown WMI method parameter");
            const auto *embedded = std::get_if<std::shared_ptr<const Object>>(&a.value);
            if (p->type == Type::Object && embedded && *embedded)
                put_embedded(ns, input.Get(), *p, **embedded);
            else
                put(input.Get(), *p, a.value);
        }
        if (access == Access::Write) {
            // Synchronous and never retried: the hardware may already have changed.
            const auto hr = services(ns)->ExecMethod(Bstr(path.c_str()), Bstr(name), 0, nullptr, input.Get(),
                                                     output.GetAddressOf(), nullptr);
            transport_failure(ns, hr);
            check(hr, "WMI method write");
        } else {
            // A wait budget for the result, not cancellation of the provider.
            ComPtr<IWbemCallResult> pending;
            auto hr = services(ns)->ExecMethod(Bstr(path.c_str()), Bstr(name), WBEM_FLAG_RETURN_IMMEDIATELY,
                                               nullptr, input.Get(), nullptr, pending.GetAddressOf());
            transport_failure(ns, hr);
            check(hr, "WMI read submit");
            if (!pending)
                throw std::runtime_error("WMI read result missing");
            secure(pending.Get(), "WMI result proxy");
            hr = pending->GetResultObject(result_timeout_ms, output.GetAddressOf());
            if (hr == WBEM_S_TIMEDOUT)
                throw Error("WMI read result timeout", WBEM_E_TIMED_OUT);
            transport_failure(ns, hr);
            check(hr, "WMI read result");
        }
        if (!output)
            return std::nullopt;
        return snapshot(output.Get());
    };
    return access == Access::Read ? retry_read(once) : once();
}
}
