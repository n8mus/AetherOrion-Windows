#include "core/backends/orion/SdrPlayApi.h"

#ifdef _WIN32
#  define WIN32_LEAN_AND_MEAN
#  include <windows.h>
#else
#  include <dlfcn.h>
#endif

#include <mutex>

namespace AetherSDR::orion {

namespace {

template <typename Fn>
bool resolve(void* handle, const char* name, Fn& out)
{
#ifdef _WIN32
    out = reinterpret_cast<Fn>(reinterpret_cast<void*>(
        ::GetProcAddress(static_cast<HMODULE>(handle), name)));
#else
    out = reinterpret_cast<Fn>(::dlsym(handle, name));
#endif
    return out != nullptr;
}

}  // namespace

const SdrPlayApi* SdrPlayApi::load(QString* error)
{
    static std::once_flag once;
    static SdrPlayApi api;
    static bool ok = false;
    static QString reason;

    std::call_once(once, [] {
        // The versioned name first: the plain .so link is a development
        // package convenience that not every install provides.
        void* handle = nullptr;
#ifdef _WIN32
        // Windows: the SDRplay installer puts the DLL under Program Files
        // (not on PATH), so try the plain name, then the installed location.
        for (const wchar_t* name : {L"sdrplay_api.dll",
                                    L"C:\\Program Files\\SDRplay\\API\\x64\\sdrplay_api.dll"}) {
            handle = reinterpret_cast<void*>(::LoadLibraryW(name));
            if (handle) {
                break;
            }
        }
#else
        for (const char* name : {"libsdrplay_api.so.3", "libsdrplay_api.so"}) {
            handle = ::dlopen(name, RTLD_NOW | RTLD_LOCAL);
            if (handle) {
                break;
            }
        }
#endif
        if (!handle) {
            reason = QStringLiteral("the SDRplay API is not installed (libsdrplay_api not found)");
            return;
        }
        const bool all =
            resolve(handle, "sdrplay_api_Open", api.open)
            && resolve(handle, "sdrplay_api_Close", api.close)
            && resolve(handle, "sdrplay_api_ApiVersion", api.apiVersion)
            && resolve(handle, "sdrplay_api_LockDeviceApi", api.lockDeviceApi)
            && resolve(handle, "sdrplay_api_UnlockDeviceApi", api.unlockDeviceApi)
            && resolve(handle, "sdrplay_api_GetDevices", api.getDevices)
            && resolve(handle, "sdrplay_api_SelectDevice", api.selectDevice)
            && resolve(handle, "sdrplay_api_ReleaseDevice", api.releaseDevice)
            && resolve(handle, "sdrplay_api_GetErrorString", api.getErrorString)
            && resolve(handle, "sdrplay_api_GetDeviceParams", api.getDeviceParams)
            && resolve(handle, "sdrplay_api_Init", api.init)
            && resolve(handle, "sdrplay_api_Uninit", api.uninit)
            && resolve(handle, "sdrplay_api_Update", api.update);
        if (!all) {
            reason = QStringLiteral("the installed SDRplay API is missing an entry point (need v3)");
#ifdef _WIN32
            ::FreeLibrary(static_cast<HMODULE>(handle));
#else
            ::dlclose(handle);
#endif
            return;
        }
        // The handle stays open for the life of the process: the API's own
        // threads may still be winding down when a backend is destroyed.
        ok = true;
    });

    if (!ok) {
        if (error) {
            *error = reason;
        }
        return nullptr;
    }
    return &api;
}

QString SdrPlayApi::errorText(sdrplay_api_ErrT e) const
{
    const char* text = getErrorString ? getErrorString(e) : nullptr;
    return text ? QString::fromLatin1(text) : QStringLiteral("error %1").arg(static_cast<int>(e));
}

}  // namespace AetherSDR::orion
