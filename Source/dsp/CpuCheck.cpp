// Start-up check for a build whose profile (NAM) maths is compiled for AVX2 (cmake/Nam.cmake): on a PC without AVX2 say so and stop, instead of
// crashing with an illegal instruction the first time a profile loads. This file is built WITHOUT AVX2 and runs before every other static initialiser
// (init_seg (compiler)), so nothing AVX2 has run yet.
#if defined (_WIN32)
 #define WIN32_LEAN_AND_MEAN
 #define NOMINMAX
 #include <windows.h>

 #pragma warning (disable : 4073)
 #pragma init_seg (compiler)

namespace
{
struct CpuCheck
{
    CpuCheck()
    {
        if (! IsProcessorFeaturePresent (PF_AVX2_INSTRUCTIONS_AVAILABLE))
        {
            MessageBoxA (nullptr, "This build of shred-meOff needs a processor with AVX2 (made since about 2013-2015), which this PC does not have.\n\n"
                                  "A build for older processors can be made (SHRED_NAM_AVX2=OFF).", "shred-meOff", MB_OK | MB_ICONERROR);
            ExitProcess (1);
        }
    }
} cpuCheck;
}
#endif
