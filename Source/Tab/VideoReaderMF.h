// Reads the frames of a video file one by one as 8-bit RGB, through Windows Media Foundation (already part of Windows).
// Windows only. Also the FrameSource the tab engine is given on Windows (see TabEngine.h); the checks use it too.
#pragma once
#define NOMINMAX
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <wrl/client.h>
#include <vector>
#include <string>
#include <cstdint>
#include <cstring>
#pragma comment (lib, "mfplat.lib")
#pragma comment (lib, "mfreadwrite.lib")
#pragma comment (lib, "mfuuid.lib")

class VideoReader
{
public:
    explicit VideoReader (const std::wstring& path)
    {
        CoInitializeEx (nullptr, COINIT_MULTITHREADED); MFStartup (MF_VERSION);
        Microsoft::WRL::ComPtr<IMFAttributes> at; MFCreateAttributes (&at, 1); at->SetUINT32 (MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE);
        if (FAILED (MFCreateSourceReaderFromURL (path.c_str(), at.Get(), &reader))) return;
        Microsoft::WRL::ComPtr<IMFMediaType> mt; MFCreateMediaType (&mt); mt->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Video); mt->SetGUID (MF_MT_SUBTYPE, MFVideoFormat_RGB32);
        if (FAILED (reader->SetCurrentMediaType (MF_SOURCE_READER_FIRST_VIDEO_STREAM, nullptr, mt.Get()))) { reader.Reset(); return; }
        Microsoft::WRL::ComPtr<IMFMediaType> cur; reader->GetCurrentMediaType (MF_SOURCE_READER_FIRST_VIDEO_STREAM, &cur);
        UINT32 w = 0, h = 0; MFGetAttributeSize (cur.Get(), MF_MT_FRAME_SIZE, &w, &h); width = (int) w; height = (int) h;
        UINT32 num = 0, den = 1; MFGetAttributeRatio (cur.Get(), MF_MT_FRAME_RATE, &num, &den); fps = den ? (double) num / den : 0;
        LONG st = 0; UINT32 s = 0; if (SUCCEEDED (cur->GetUINT32 (MF_MT_DEFAULT_STRIDE, &s))) st = (LONG) s; else st = (LONG) width * 4; stride = st;
        rgb.resize ((size_t) width * height * 3);
    }
    bool ok() const { return reader != nullptr; }
    // Next frame into rgb (width*3 per row). False at the end.
    bool read()
    {
        for (;;)
        {
            DWORD flags = 0; LONGLONG ts = 0; Microsoft::WRL::ComPtr<IMFSample> sample;
            if (FAILED (reader->ReadSample (MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, nullptr, &flags, &ts, &sample))) return false;
            if (flags & MF_SOURCE_READERF_ENDOFSTREAM) return false;
            if (! sample) continue;
            Microsoft::WRL::ComPtr<IMFMediaBuffer> buf; sample->ConvertToContiguousBuffer (&buf);
            BYTE* p = nullptr; DWORD len = 0; buf->Lock (&p, nullptr, &len);
            const int rowBytes = (int) (stride < 0 ? -stride : stride);
            for (int y = 0; y < height; ++y)
            {
                const BYTE* src = stride < 0 ? p + (size_t) (height - 1 - y) * rowBytes : p + (size_t) y * rowBytes; uint8_t* d = &rgb[(size_t) y * width * 3];
                for (int x = 0; x < width; ++x) { d[3 * x] = src[4 * x + 2]; d[3 * x + 1] = src[4 * x + 1]; d[3 * x + 2] = src[4 * x]; }
            }
            buf->Unlock(); time = (double) ts / 1e7; return true;
        }
    }
    int width = 0, height = 0; double fps = 0, time = 0; std::vector<uint8_t> rgb;
private:
    Microsoft::WRL::ComPtr<IMFSourceReader> reader; LONG stride = 0;
};

