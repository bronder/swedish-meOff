// The profile (NAM) engine as a DLL with a plain C interface. Two copies are built from the same sources (cmake/Nam.cmake): one for AVX2 and one for any
// 64-bit PC, and the program loads whichever the processor can run (Source/dsp/NamModelProxy.cpp). Nothing here is shared with the program except
// plain numbers and text, so code built for AVX2 can never be picked up by the rest of the program.
#include "NamModel.h"
#include "NamDllApi.h"

#include <cstring>

#define SHRED_EXPORT extern "C" __declspec (dllexport)

namespace
{
void copyText (char* dest, size_t size, const std::string& s)
{
    std::strncpy (dest, s.c_str(), size - 1);
    dest[size - 1] = 0;
}
}

SHRED_EXPORT void* shrednam_load (const char* pathUtf8, double hostRate, int maxBlock, NamInfoC* out)
{
    shrednam::Info info;
    auto model = shrednam::Model::load (pathUtf8, hostRate, maxBlock, info);
    const auto& i = model != nullptr ? model->info() : info;
    copyText (out->name, sizeof out->name, i.name);
    copyText (out->gearType, sizeof out->gearType, i.gearType);
    copyText (out->error, sizeof out->error, i.error);
    out->modelRate = i.modelRate;
    out->hostRate = i.hostRate;
    out->resampled = i.resampled ? 1 : 0;
    out->hasLoudness = i.hasLoudness ? 1 : 0;
    out->loudnessDb = i.loudnessDb;
    out->includesCab = i.includesCab ? 1 : 0;
    out->hasInputLevel = i.hasInputLevel ? 1 : 0;
    out->inputLevelDbu = i.inputLevelDbu;
    out->latency = model != nullptr ? model->latencySamples() : 0;
    out->gain = model != nullptr ? model->levelMatchGain() : 1.0f;
    return model.release();
}

SHRED_EXPORT void shrednam_process (void* m, const float* in, float* out, int n) { static_cast<shrednam::Model*> (m)->process (in, out, n); }
SHRED_EXPORT void shrednam_reset (void* m)   { static_cast<shrednam::Model*> (m)->reset(); }
SHRED_EXPORT void shrednam_restart (void* m) { static_cast<shrednam::Model*> (m)->restart(); }
SHRED_EXPORT void shrednam_destroy (void* m) { delete static_cast<shrednam::Model*> (m); }
SHRED_EXPORT int  shrednam_version() { return 1; }
