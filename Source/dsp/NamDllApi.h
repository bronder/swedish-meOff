// The plain-C interface between the program and the profile (NAM) DLLs (NamExports.cpp <-> NamModelProxy.cpp).
#pragma once

struct NamInfoC
{
    char name[1024];
    char gearType[128];
    char error[1024];
    double modelRate, hostRate;
    int resampled, hasLoudness;
    float loudnessDb;
    int includesCab, hasInputLevel;
    float inputLevelDbu;
    int latency;
    float gain;
};
