/*
    CameraControls.h -- pan, tilt and zoom of a webcam, for the cameras that offer them (a gimbal camera such as the
    Insta360 Link 2, or any camera with digital pan/zoom).

    Windows exposes these through the camera's DirectShow filter (IAMCameraControl). JUCE's CameraDevice doesn't, so this
    finds the same camera again by its place in the list (JUCE and this walk the devices in the same order, so index N is
    the same camera, which matters because two cameras can have exactly the same name) and talks to it directly.
    Only the camera at that index is touched.
*/
#pragma once

#include <juce_core/juce_core.h>

#if JUCE_WINDOWS
 #include <dshow.h>
 #include <wrl/client.h>
 #pragma comment (lib, "strmiids.lib")
#endif

namespace shred
{
class CameraControls
{
public:
    enum Axis { pan = 0, tilt = 1, zoom = 2, numAxes = 3 };

    struct Range
    {
        bool supported = false;
        long minimum = 0, maximum = 0, step = 1, standard = 0;
        bool canAuto = false;     // the camera can also move this by itself (tracking)
    };

    CameraControls() = default;
    ~CameraControls() { close(); }

    /** Finds camera `index` (same numbering as juce::CameraDevice) and asks it which of pan, tilt and zoom it can do. */
    void open (int index)
    {
        close();
#if JUCE_WINDOWS
        control = findControl (index);

        if (control == nullptr)
            return;

        for (int a = 0; a < numAxes; ++a)
        {
            long lo = 0, hi = 0, step = 0, def = 0, caps = 0;

            if (SUCCEEDED (control->GetRange (property (a), &lo, &hi, &step, &def, &caps)) && hi > lo)
            {
                ranges[a] = { true, lo, hi, juce::jmax (1L, step), def, (caps & CameraControl_Flags_Auto) != 0 };
                long v = 0, flags = 0;

                if (SUCCEEDED (control->Get (property (a), &v, &flags)))
                    values[a] = v;
                else
                    values[a] = def;
            }
        }
#else
        juce::ignoreUnused (index);
#endif
    }

    void close()
    {
#if JUCE_WINDOWS
        control = nullptr;
#endif

        for (auto& r : ranges)
            r = {};
    }

    bool any() const { return ranges[pan].supported || ranges[tilt].supported || ranges[zoom].supported; }
    const Range& range (Axis a) const { return ranges[a]; }
    long value (Axis a) const { return values[a]; }

    /** Moves one axis to `v` (clamped to what the camera allows, rounded to its step). Returns false if the camera refused. */
    bool set (Axis a, long v)
    {
        const auto& r = ranges[a];

        if (! r.supported)
            return false;

        v = juce::jlimit (r.minimum, r.maximum, r.minimum + ((v - r.minimum + r.step / 2) / r.step) * r.step);
#if JUCE_WINDOWS
        if (control == nullptr || FAILED (control->Set (property (a), v, CameraControl_Flags_Manual)))
            return false;
#endif
        values[a] = v;
        return true;
    }

    /** Reads the camera's current position (it may have moved by itself). */
    long read (Axis a)
    {
#if JUCE_WINDOWS
        long v = 0, flags = 0;

        if (control != nullptr && ranges[a].supported && SUCCEEDED (control->Get (property (a), &v, &flags)))
            values[a] = v;
#endif
        return values[a];
    }

    /** Pan and tilt are in arc seconds, so 3600 per degree. Zoom is in the camera's own units. */
    static double toDegrees (long v) { return (double) v / 3600.0; }

private:
#if JUCE_WINDOWS
    static long property (int a)
    {
        return a == pan ? CameraControl_Pan : a == tilt ? CameraControl_Tilt : CameraControl_Zoom;
    }

    static Microsoft::WRL::ComPtr<IAMCameraControl> findControl (int wanted)
    {
        Microsoft::WRL::ComPtr<ICreateDevEnum> devEnum;

        if (FAILED (CoCreateInstance (CLSID_SystemDeviceEnum, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS (devEnum.GetAddressOf()))))
            return {};

        Microsoft::WRL::ComPtr<IEnumMoniker> enumerator;

        if (FAILED (devEnum->CreateClassEnumerator (CLSID_VideoInputDeviceCategory, enumerator.GetAddressOf(), 0)) || enumerator == nullptr)
            return {};

        int index = 0;
        Microsoft::WRL::ComPtr<IMoniker> moniker;
        ULONG fetched = 0;

        // The same walk JUCE does: a device counts only if it binds and has a name.
        while (enumerator->Next (1, moniker.ReleaseAndGetAddressOf(), &fetched) == S_OK)
        {
            Microsoft::WRL::ComPtr<IBaseFilter> filter;

            if (SUCCEEDED (moniker->BindToObject (nullptr, nullptr, __uuidof (IBaseFilter), (void**) filter.GetAddressOf())))
            {
                Microsoft::WRL::ComPtr<IPropertyBag> bag;

                if (SUCCEEDED (moniker->BindToStorage (nullptr, nullptr, IID_IPropertyBag, (void**) bag.GetAddressOf())))
                {
                    VARIANT var;
                    VariantInit (&var);
                    var.vt = VT_BSTR;
                    const bool named = SUCCEEDED (bag->Read (L"FriendlyName", &var, nullptr));
                    VariantClear (&var);

                    if (named)
                    {
                        if (index == wanted)
                        {
                            Microsoft::WRL::ComPtr<IAMCameraControl> cc;

                            if (SUCCEEDED (filter->QueryInterface (__uuidof (IAMCameraControl), (void**) cc.GetAddressOf())))
                                return cc;

                            return {};
                        }

                        ++index;
                    }
                }
            }
        }

        return {};
    }

    Microsoft::WRL::ComPtr<IAMCameraControl> control;
#endif

    Range ranges[numAxes];
    long values[numAxes] = { 0, 0, 0 };
};
}
