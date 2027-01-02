// shrednam::Model for the program: the same class NamModel.h shows, but the work is done by a DLL that is picked when the program starts. The AVX2 one when
// the processor (and Windows) can run AVX2 and FMA, else the one for any 64-bit PC. Set SHRED_NAM_FORCE_BASELINE=1 to force the second for testing.
#include "NamModel.h"
#include "NamDllApi.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <intrin.h>

#include <string>

namespace shrednam
{
namespace
{
struct Api
{
    void* (*load) (const char*, double, int, NamInfoC*) = nullptr;
    void (*process) (void*, const float*, float*, int) = nullptr;
    void (*reset) (void*) = nullptr;
    void (*restart) (void*) = nullptr;
    void (*destroy) (void*) = nullptr;
    std::string why;
    bool avx2 = false;
};

bool processorRunsAvx2()
{
    int r[4];
    __cpuid (r, 0);

    if (r[0] < 7)
        return false;

    __cpuid (r, 1);
    const bool fma = (r[2] & (1 << 12)) != 0, osxsave = (r[2] & (1 << 27)) != 0, avx = (r[2] & (1 << 28)) != 0;

    if (! (fma && osxsave && avx))
        return false;

    if ((_xgetbv (0) & 6) != 6)   // Windows saves the AVX registers
        return false;

    __cpuidex (r, 7, 0);
    return (r[1] & (1 << 5)) != 0;
}

std::wstring folder()
{
    HMODULE self = nullptr;
    GetModuleHandleExW (GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR) &folder, &self);
    wchar_t path[MAX_PATH * 2] = {};
    GetModuleFileNameW (self, path, (DWORD) (sizeof path / sizeof *path));
    std::wstring s (path);
    const auto slash = s.find_last_of (L"\\/");
    return slash == std::wstring::npos ? std::wstring() : s.substr (0, slash + 1);
}

bool tryLoad (Api& a, const wchar_t* file, bool avx2)
{
    HMODULE h = LoadLibraryExW ((folder() + file).c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);

    if (h == nullptr)
    {
        a.why = "The profile engine (" + std::string (avx2 ? "shrednam_avx2.dll" : "shrednam_base.dll") + ") is missing from the program's folder.";
        return false;
    }

    a.load = (decltype (a.load)) GetProcAddress (h, "shrednam_load");
    a.process = (decltype (a.process)) GetProcAddress (h, "shrednam_process");
    a.reset = (decltype (a.reset)) GetProcAddress (h, "shrednam_reset");
    a.restart = (decltype (a.restart)) GetProcAddress (h, "shrednam_restart");
    a.destroy = (decltype (a.destroy)) GetProcAddress (h, "shrednam_destroy");
    a.avx2 = avx2;

    if (a.load == nullptr || a.process == nullptr || a.reset == nullptr || a.restart == nullptr || a.destroy == nullptr)
    {
        a.why = "The profile engine file is damaged.";
        return false;
    }

    return true;
}

const Api& api()
{
    static const Api a = []
    {
        Api r;
        char forced[8] = {};
        const bool forceBase = GetEnvironmentVariableA ("SHRED_NAM_FORCE_BASELINE", forced, sizeof forced) > 0 && forced[0] == '1';

        if (! forceBase && processorRunsAvx2() && tryLoad (r, L"shrednam_avx2.dll", true))
            return r;

        Api b;
        tryLoad (b, L"shrednam_base.dll", false);
        return b;
    }();

    return a;
}
}

struct Model::Impl
{
    void* handle = nullptr;
};

Model::Model() : impl (new Impl) {}

Model::~Model()
{
    if (impl->handle != nullptr)
        api().destroy (impl->handle);
}

std::unique_ptr<Model> Model::load (const std::string& path, double hostRate, int maxBlock, Info& info)
{
    const auto& a = api();

    if (a.load == nullptr)
    {
        info.error = a.why;
        return nullptr;
    }

    NamInfoC c {};
    void* h = a.load (path.c_str(), hostRate, maxBlock, &c);
    info.name = c.name;
    info.gearType = c.gearType;
    info.error = c.error;
    info.modelRate = c.modelRate;
    info.hostRate = c.hostRate;
    info.resampled = c.resampled != 0;
    info.hasLoudness = c.hasLoudness != 0;
    info.loudnessDb = c.loudnessDb;
    info.includesCab = c.includesCab != 0;
    info.hasInputLevel = c.hasInputLevel != 0;
    info.inputLevelDbu = c.inputLevelDbu;

    if (h == nullptr)
        return nullptr;

    std::unique_ptr<Model> m (new Model());
    m->impl->handle = h;
    m->modelInfo = info;
    m->cachedLatency = c.latency;
    m->cachedGain = c.gain;
    return m;
}

void Model::process (const float* in, float* out, int n) { api().process (impl->handle, in, out, n); }
void Model::reset()   { api().reset (impl->handle); }
void Model::restart() { api().restart (impl->handle); }
int Model::latencySamples() const { return cachedLatency; }
float Model::levelMatchGain() const { return cachedGain; }
}
