/* RoomConvolver -- the reverb's convolution, built so that every block costs about the same.

   It does what the reverb's convolution always did: each channel is run through its own side of a stereo impulse response, and what comes out is delayed
   by exactly `latency` (256) samples, a delay the impulse's leading silence pays back (see AmpProcessor::makeRoomBuffer). Only the way the sum is worked
   out is different. The long impulse is cut into 256-sample pieces, each piece is turned into a spectrum once (when the room is built, not on the audio
   thread), and every 256 input samples the newest block is turned into a spectrum and multiplied with all the pieces against the blocks heard that many
   blocks ago ("uniform partitioned convolution", ordinary technique, written for this program).

   The point is WHEN the multiplying is done. The output block that starts after a boundary needs the newest input block only for its first piece; the
   other pieces only need older blocks, which are known a whole block ago. So those are added up in slices while the 256 samples go by (each slice a share
   of the pieces in proportion to the samples just processed), and at the boundary only one piece, two FFTs and the overlap are left to do. Every block of
   the host therefore costs about the same, whatever the host's block size is (at most one boundary's worth of extra work lands in any one 256 samples).

   Rules: process() is for the audio thread and allocates nothing. makeEngine() allocates and works out the spectra: build it on another thread, then hand it to
   RoomConvolver::swapIn(), which crossfades to it over 10 ms. Plain C++17. */
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#if defined (_WIN32)
 #include <malloc.h>
#endif
#include <cstdint>
#include <cstring>
#include <atomic>
#include <memory>
#include <vector>
#include <emmintrin.h>

namespace amp::fx
{
namespace roomconv
{
/** A float vector whose storage starts on a 16-byte boundary (the SSE loads need it). */
template <typename T>
struct AlignedAllocator
{
    using value_type = T;
    AlignedAllocator() = default;
    template <typename U> AlignedAllocator (const AlignedAllocator<U>&) {}
    T* allocate (size_t n)
    {
       #if defined (_WIN32)
        return static_cast<T*> (_aligned_malloc (n * sizeof (T), 32));
       #else
        return static_cast<T*> (std::aligned_alloc (32, ((n * sizeof (T) + 31) / 32) * 32));
       #endif
    }
    void deallocate (T* p, size_t)
    {
       #if defined (_WIN32)
        _aligned_free (p);
       #else
        std::free (p);
       #endif
    }
    template <typename U> bool operator== (const AlignedAllocator<U>&) const { return true; }
    template <typename U> bool operator!= (const AlignedAllocator<U>&) const { return false; }
};
using FloatVector = std::vector<float, AlignedAllocator<float>>;

constexpr int latency = 256;          // the delay of the output, in samples
constexpr int firstLength = 1792;     // the first part of the response is cut into pieces of 256; the rest into pieces of 2048 (they start 256 + 1792 = 2048 samples late)

/** In-place radix-2 FFT of N complex points (split real and imaginary arrays). */
template <int N>
struct Fft
{
    std::array<float, N / 2> cosT {}, sinT {};
    std::array<uint16_t, N> reverse {};
    std::array<float, N> stageCos {}, stageSin {};   // for the stage whose butterflies span `len`, the twiddles for k = 0 .. len/2 - 1 start at index len/2

    Fft()
    {
        int bits = 0;
        while ((1 << bits) < N) ++bits;

        for (int i = 0; i < N / 2; ++i)
        {
            cosT[(size_t) i] = (float) std::cos (-2.0 * 3.14159265358979323846 * i / N);
            sinT[(size_t) i] = (float) std::sin (-2.0 * 3.14159265358979323846 * i / N);
        }

        for (int half = 1; half < N; half <<= 1)
            for (int k = 0; k < half; ++k)
            {
                stageCos[(size_t) (half + k)] = cosT[(size_t) (k * (N / (2 * half)))];
                stageSin[(size_t) (half + k)] = sinT[(size_t) (k * (N / (2 * half)))];
            }

        for (int i = 0; i < N; ++i)
        {
            int r = 0;
            for (int b = 0; b < bits; ++b)
                if (i & (1 << b))
                    r |= 1 << (bits - 1 - b);
            reverse[(size_t) i] = (uint16_t) r;
        }
    }

    static const Fft& get() { static const Fft t; return t; }

    void forward (float* re, float* im) const
    {
        for (int i = 0; i < N; ++i)
        {
            const int j = reverse[(size_t) i];

            if (j > i)
            {
                std::swap (re[i], re[j]);
                std::swap (im[i], im[j]);
            }
        }

        for (int len = 2; len <= N; len <<= 1)
        {
            const int half = len >> 1, step = N / len;

            if (half < 4)
            {
                for (int i = 0; i < N; i += len)
                    for (int k = 0; k < half; ++k)
                    {
                        const float wr = cosT[(size_t) (k * step)], wi = sinT[(size_t) (k * step)];
                        const float br = re[i + k + half] * wr - im[i + k + half] * wi;
                        const float bi = re[i + k + half] * wi + im[i + k + half] * wr;
                        re[i + k + half] = re[i + k] - br;
                        im[i + k + half] = im[i + k] - bi;
                        re[i + k] += br;
                        im[i + k] += bi;
                    }

                continue;
            }

            // Four butterflies at a time (the same operations in the same order as the plain loop above, so the same numbers); this stage's twiddles in a row.
            const float* wrT = stageCos.data() + half;   // stage `len` starts at index half (half = 1, 2, 4, ...)
            const float* wiT = stageSin.data() + half;

            for (int i = 0; i < N; i += len)
                for (int k = 0; k < half; k += 4)
                {
                    const __m128 wr = _mm_loadu_ps (wrT + k), wi = _mm_loadu_ps (wiT + k);
                    const __m128 xr = _mm_loadu_ps (re + i + k + half), xi = _mm_loadu_ps (im + i + k + half);
                    const __m128 br = _mm_sub_ps (_mm_mul_ps (xr, wr), _mm_mul_ps (xi, wi));
                    const __m128 bi = _mm_add_ps (_mm_mul_ps (xr, wi), _mm_mul_ps (xi, wr));
                    const __m128 ar = _mm_loadu_ps (re + i + k), ai = _mm_loadu_ps (im + i + k);
                    _mm_storeu_ps (re + i + k + half, _mm_sub_ps (ar, br));
                    _mm_storeu_ps (im + i + k + half, _mm_sub_ps (ai, bi));
                    _mm_storeu_ps (re + i + k, _mm_add_ps (ar, br));
                    _mm_storeu_ps (im + i + k, _mm_add_ps (ai, bi));
                }
        }
    }

    /** The inverse transform, scaled by 1/N. */
    void inverse (float* re, float* im) const
    {
        for (int i = 0; i < N; ++i)
            im[i] = -im[i];

        forward (re, im);
        const float s = 1.0f / (float) N;

        for (int i = 0; i < N; ++i)
        {
            re[i] *= s;
            im[i] = -im[i] * s;
        }
    }
};

/** One part of the response, cut into pieces of B samples. The output is delayed by B samples, and `offset` is where in the response the part starts
    (offset + 256 = B, so the delay of the whole is 256 as before). */
template <int B>
class Stage
{
public:
    static constexpr int fftN = 2 * B, bins = B + 1, stride = (B + 1 + 3) & ~3;

    Stage (const float* left, const float* right, size_t length, size_t offset)
    {
        np = (int) std::max<size_t> (1, (length + B - 1) / B);
        kernel.assign ((size_t) np * 4 * stride, 0.0f);
        hist.assign ((size_t) np * 4 * stride, 0.0f);
        acc.assign ((size_t) 4 * stride, 0.0f);
        scratch.assign ((size_t) 4 * stride, 0.0f);
        work2.assign ((size_t) 2 * fftN, 0.0f);
        for (auto* v : { &inBlock[0], &inBlock[1], &outBlock[0], &outBlock[1], &overlap[0], &overlap[1] }) v->assign ((size_t) B, 0.0f);

        const auto& fft = Fft<fftN>::get();
        float* re = work2.data();
        float* im = re + fftN;

        for (int p = 0; p < np; ++p)
        {
            std::fill (work2.begin(), work2.end(), 0.0f);

            for (int i = 0; i < B; ++i)
            {
                const size_t at = (size_t) p * B + (size_t) i;
                re[i] = at < length && left != nullptr ? left[offset + at] : 0.0f;
                im[i] = at < length && right != nullptr ? right[offset + at] : 0.0f;
            }

            fft.forward (re, im);
            float* h = kernel.data() + (size_t) p * 4 * stride;

            for (int k = 0; k < bins; ++k)
            {
                const int m = (fftN - k) & (fftN - 1);
                h[k] = 0.5f * (re[k] + re[m]);                    h[stride + k] = 0.5f * (im[k] - im[m]);
                h[2 * stride + k] = 0.5f * (im[k] + im[m]);       h[3 * stride + k] = -0.5f * (re[k] - re[m]);
            }
        }

        reset();
    }

    void reset()
    {
        std::fill (hist.begin(), hist.end(), 0.0f);
        std::fill (acc.begin(), acc.end(), 0.0f);
        for (auto* v : { &inBlock[0], &inBlock[1], &outBlock[0], &outBlock[1], &overlap[0], &overlap[1] }) std::fill (v->begin(), v->end(), 0.0f);
        pos = 0; head = 0; next = nextRight = 1; stereoPeriod = false;
    }

    /** Replaces the first numChannels channels (1 or 2) in place. With one channel only the left side of the response is worked out. */
    void process (float* const* io, int numChannels, int numSamples)
    {
        const int chans = std::min (2, numChannels);
        int done = 0;

        while (done < numSamples)
        {
            const int take = std::min (numSamples - done, B - pos);

            for (int c = 0; c < 2; ++c)
            {
                float* in = inBlock[(size_t) c].data() + pos;
                const float* out = outBlock[(size_t) c].data() + pos;

                if (c < chans)
                {
                    float* p = io[c] + done;

                    for (int i = 0; i < take; ++i)
                    {
                        in[i] = p[i];
                        p[i] = out[i];
                    }
                }
                else
                    std::fill (in, in + take, 0.0f);
            }

            stereoPeriod = stereoPeriod || chans == 2;
            pos += take;
            done += take;
            work ((np - 1) * pos / B, chans == 2);

            if (pos == B)
                boundary();
        }
    }

private:
    float* slot (int s) { return hist.data() + (size_t) s * 4 * stride; }
    const float* piece (int p) const { return kernel.data() + (size_t) p * 4 * stride; }   // left re, left im, right re, right im

    void accumulate (int first, int count, int ch)
    {
        const float* x[4];
        const float* h[4];

        for (int j = 0; j < count; ++j)
        {
            x[j] = slot ((head - ((first + j - 1) % np) + np) % np);
            h[j] = piece (first + j);
        }

        float* ar = acc.data() + (size_t) ch * 2 * stride;
        float* ai = ar + stride;

        for (int k = 0; k < stride; k += 4)
        {
            __m128 sr = _mm_load_ps (ar + k), si = _mm_load_ps (ai + k);

            for (int j = 0; j < count; ++j)
            {
                const float* xr = x[j] + (size_t) ch * 2 * stride;
                const float* hr = h[j] + (size_t) ch * 2 * stride;
                const __m128 a = _mm_load_ps (xr + k), b = _mm_load_ps (xr + stride + k);
                const __m128 c = _mm_load_ps (hr + k), d = _mm_load_ps (hr + stride + k);
                sr = _mm_add_ps (sr, _mm_sub_ps (_mm_mul_ps (a, c), _mm_mul_ps (b, d)));
                si = _mm_add_ps (si, _mm_add_ps (_mm_mul_ps (a, d), _mm_mul_ps (b, c)));
            }

            _mm_store_ps (ar + k, sr);
            _mm_store_ps (ai + k, si);
        }
    }

    /** Adds pieces (not the first) up to `upTo` to the running sum for the next block, four at a time. The right side is only worked out while there is stereo. */
    void work (int upTo, bool stereoNow)
    {
        while (next <= upTo && next < np)
        {
            const int count = std::min (std::min (4, upTo - next + 1), np - next);
            accumulate (next, count, 0);
            next += count;
        }

        if (stereoNow || stereoPeriod)
            while (nextRight < next)
            {
                const int count = std::min (4, next - nextRight);
                accumulate (nextRight, count, 1);
                nextRight += count;
            }
    }

    /** B more input samples are in: finish the sum, turn it into the next B output samples, and start the sum after that. */
    void boundary()
    {
        work (np - 1, stereoPeriod);

        const auto& fft = Fft<fftN>::get();
        float* re = work2.data();
        float* im = re + fftN;
        std::fill (work2.begin(), work2.end(), 0.0f);

        // The newest input block: left in the real part, right in the imaginary part, so one transform does both.
        std::memcpy (re, inBlock[0].data(), sizeof (float) * (size_t) B);
        std::memcpy (im, inBlock[1].data(), sizeof (float) * (size_t) B);
        fft.forward (re, im);
        head = (head + 1) % np;
        float* x = slot (head);

        for (int k = 0; k < bins; ++k)
        {
            const int m = (fftN - k) & (fftN - 1);
            x[k] = 0.5f * (re[k] + re[m]);                  x[stride + k] = 0.5f * (im[k] - im[m]);
            x[2 * stride + k] = 0.5f * (im[k] + im[m]);     x[3 * stride + k] = -0.5f * (re[k] - re[m]);
        }

        // The first piece against the newest block, added to what the others made, for each side.
        const float* h0 = piece (0);
        float* sum = scratch.data();

        for (int ch = 0; ch < 2; ++ch)
            for (int k = 0; k < bins; ++k)
            {
                const size_t o = (size_t) ch * 2 * stride + (size_t) k;
                const float xr = x[o], xi = x[o + stride], hr = h0[o], hi = h0[o + stride];
                sum[o] = acc[o] + xr * hr - xi * hi;
                sum[o + stride] = acc[o + stride] + xr * hi + xi * hr;
            }

        // Left plus i times right, then one inverse transform gives both sides.
        const float* sl = sum;                     // left re, left im
        const float* sr = sum + 2 * stride;        // right re, right im
        std::fill (work2.begin(), work2.end(), 0.0f);

        for (int k = 0; k < bins; ++k)
        {
            re[k] = sl[k] - sr[stride + k];
            im[k] = sl[stride + k] + sr[k];
        }

        for (int k = 1; k < fftN / 2; ++k)
        {
            const int m = fftN - k;
            re[m] = sl[k] + sr[stride + k];
            im[m] = -sl[stride + k] + sr[k];
        }

        fft.inverse (re, im);

        for (int i = 0; i < B; ++i)
        {
            outBlock[0][(size_t) i] = re[i] + overlap[0][(size_t) i];
            outBlock[1][(size_t) i] = im[i] + overlap[1][(size_t) i];
            overlap[0][(size_t) i] = re[i + B];
            overlap[1][(size_t) i] = im[i + B];
        }

        std::fill (acc.begin(), acc.end(), 0.0f);
        pos = 0;
        next = nextRight = 1;
        stereoPeriod = false;
    }

    int np = 1, pos = 0, head = 0, next = 1, nextRight = 1;
    bool stereoPeriod = false;
    FloatVector kernel, hist, acc, scratch, work2;
    std::array<FloatVector, 2> inBlock, outBlock, overlap;
};

/** Everything for one response: a stage for the first 1792 samples (pieces of 256) and one for the rest (pieces of 2048, far cheaper for the long tail).
    Build with makeEngine() (output 256 samples late) or makeZeroLatencyEngine() (no delay: the first 256 taps run directly) on another thread. */
class Engine
{
public:
    Engine()
    {
        for (auto* v : { &tmp[0], &tmp[1], &headOut[0], &headOut[1] }) v->assign (4096, 0.0f);
    }

    bool isEmpty() const { return empty; }

    void reset()
    {
        if (first) first->reset();
        if (rest) rest->reset();
        if (twin) twin->reset();
        for (auto& h : headHist) std::fill (h.begin(), h.end(), 0.0f);
    }

    /** Replaces the first numChannels channels in place (1 or 2; with one channel only the left side of the response is used). */
    void process (float* const* io, int numChannels, int numSamples)
    {
        const int chans = std::min (2, numChannels);

        if (twin != nullptr && chans == 2)
        {
            // Both sides have the same response: each side runs alone through its own copy, so two equal inputs give two bit-for-bit equal outputs.
            float* left[2] = { io[0], nullptr };
            float* right[2] = { io[1], nullptr };
            process (left, 1, numSamples);
            twin->process (right, 1, numSamples);
            return;
        }

        int done = 0;

        while (done < numSamples)
        {
            const int take = std::min (numSamples - done, (int) tmp[0].size());
            float* a[2] = { io[0] + done, chans > 1 ? io[1] + done : nullptr };

            if (empty)
            {
                for (int c = 0; c < chans; ++c)
                    std::fill (a[c], a[c] + take, 0.0f);

                done += take;
                continue;
            }

            if (headLength > 0)
                for (int c = 0; c < chans; ++c)
                    head (c, a[c], take);

            if (rest)
            {
                for (int c = 0; c < chans; ++c)
                    std::copy (a[c], a[c] + take, tmp[(size_t) c].begin());

                float* b[2] = { tmp[0].data(), tmp[1].data() };
                rest->process (b, chans, take);
                first->process (a, chans, take);

                for (int c = 0; c < chans; ++c)
                    for (int i = 0; i < take; ++i)
                        a[c][i] += tmp[(size_t) c][(size_t) i];
            }
            else if (first)
                first->process (a, chans, take);
            else
                for (int c = 0; c < chans; ++c)
                    std::fill (a[c], a[c] + take, 0.0f);

            if (headLength > 0)
                for (int c = 0; c < chans; ++c)
                    for (int i = 0; i < take; ++i)
                        a[c][i] += headOut[(size_t) c][(size_t) i];

            done += take;
        }
    }

    /** Runs what came before through it with the sound thrown away, so a response that starts now already has its past input. Audio thread safe (no allocation). */
    void prime (const float* const* history, int numChannels, int numSamples)
    {
        const int chans = std::min (2, numChannels);
        std::array<std::vector<float>, 2>& scratch = primeBuf;

        for (int c = 0; c < 2; ++c)
            if (scratch[(size_t) c].size() < 4096)
                return;   // (not prepared for it: skip)

        int done = 0;

        while (done < numSamples)
        {
            const int take = std::min (numSamples - done, 4096);
            float* b[2] = { scratch[0].data(), scratch[1].data() };

            for (int c = 0; c < chans; ++c)
                std::copy (history[c] + done, history[c] + done + take, scratch[(size_t) c].begin());

            process (b, chans, take);
            done += take;
        }
    }

private:
    friend std::unique_ptr<Engine> makeEngine (const float*, const float*, size_t);
    friend std::unique_ptr<Engine> makeZeroLatencyEngine (const float*, const float*, size_t, bool);
    friend std::unique_ptr<Engine> makeEmptyEngine();

    /** The direct part: headLength taps (newest input against the oldest tap last), 4 at a time. */
    void head (int c, const float* in, int n)
    {
        auto& h = headHist[(size_t) c];
        float* hist = h.data();
        std::copy (in, in + n, hist + (headLength - 1));
        const float* taps = headTaps[(size_t) c].data();
        float* out = headOut[(size_t) c].data();

        for (int i = 0; i < n; ++i)
        {
            const float* x = hist + i;
            __m128 s0 = _mm_setzero_ps(), s1 = _mm_setzero_ps(), s2 = _mm_setzero_ps(), s3 = _mm_setzero_ps();

            for (int j = 0; j < headLength; j += 16)
            {
                s0 = _mm_add_ps (s0, _mm_mul_ps (_mm_load_ps (taps + j),      _mm_loadu_ps (x + j)));
                s1 = _mm_add_ps (s1, _mm_mul_ps (_mm_load_ps (taps + j + 4),  _mm_loadu_ps (x + j + 4)));
                s2 = _mm_add_ps (s2, _mm_mul_ps (_mm_load_ps (taps + j + 8),  _mm_loadu_ps (x + j + 8)));
                s3 = _mm_add_ps (s3, _mm_mul_ps (_mm_load_ps (taps + j + 12), _mm_loadu_ps (x + j + 12)));
            }

            s0 = _mm_add_ps (_mm_add_ps (s0, s1), _mm_add_ps (s2, s3));
            alignas (16) float lanes[4];
            _mm_store_ps (lanes, s0);
            out[i] = (lanes[0] + lanes[1]) + (lanes[2] + lanes[3]);
        }

        std::copy (hist + n, hist + n + (headLength - 1), hist);   // what the next call needs of the past
    }

    void setHead (const float* left, const float* right, size_t length)
    {
        headLength = latency;

        for (int c = 0; c < 2; ++c)
        {
            const float* src = c == 0 ? left : (right != nullptr ? right : left);
            headTaps[(size_t) c].assign ((size_t) headLength, 0.0f);

            for (int j = 0; j < headLength; ++j)
                if ((size_t) j < length && src != nullptr)
                    headTaps[(size_t) c][(size_t) (headLength - 1 - j)] = src[j];

            headHist[(size_t) c].assign ((size_t) headLength - 1 + 4096, 0.0f);
        }
    }

    std::unique_ptr<Stage<256>> first;
    std::unique_ptr<Stage<2048>> rest;
    bool empty = false;
    std::unique_ptr<Engine> twin;   // a second copy, when both sides of the response are the same (see process)
    int headLength = 0;
    std::array<FloatVector, 2> headTaps;
    std::array<std::vector<float>, 2> headHist, tmp, headOut, primeBuf { std::vector<float> (4096, 0.0f), std::vector<float> (4096, 0.0f) };
};

/** Works out the spectra of a stereo response (the two sides may differ in length; the shorter is padded with silence). The sound comes out 256 samples late. */
inline std::unique_ptr<Engine> makeEngine (const float* left, const float* right, size_t length)
{
    auto e = std::make_unique<Engine>();
    e->first = std::make_unique<Stage<256>> (left, right, std::min<size_t> (length, (size_t) firstLength), 0);

    if (length > (size_t) firstLength)
        e->rest = std::make_unique<Stage<2048>> (left, right, length - (size_t) firstLength, (size_t) firstLength);

    return e;
}

/** The same response with no delay at all: its first 256 taps run directly and the rest through the stages (for a cabinet). right may be null (left is used for both). */
inline std::unique_ptr<Engine> makeZeroLatencyEngine (const float* left, const float* right, size_t length, bool allowTwin = true)
{
    auto e = std::make_unique<Engine>();

    if (allowTwin && (right == nullptr || right == left || std::memcmp (left, right, length * sizeof (float)) == 0))
    {
        right = nullptr;
        e->twin = makeZeroLatencyEngine (left, nullptr, length, false);
    }

    e->setHead (left, right, length);

    if (length > (size_t) latency)
    {
        const float* l = left + latency;
        const float* r = right != nullptr ? right + latency : l;
        const size_t rest = length - (size_t) latency;
        e->first = std::make_unique<Stage<256>> (l, r, std::min<size_t> (rest, (size_t) firstLength), 0);

        if (rest > (size_t) firstLength)
            e->rest = std::make_unique<Stage<2048>> (l, r, rest - (size_t) firstLength, (size_t) firstLength);
    }

    return e;
}

/** A response of nothing: its output is silence. */
inline std::unique_ptr<Engine> makeEmptyEngine()
{
    auto e = std::make_unique<Engine>();
    e->empty = true;
    return e;
}
}   // namespace roomconv

/** The engine in use, plus a crossfade to a newer one. */
class RoomConvolver
{
public:
    static constexpr int latency = roomconv::latency;

    void prepare (int maxBlock, int fadeSamples = 480)
    {
        scratch[0].assign ((size_t) std::max (1, maxBlock), 0.0f);
        scratch[1].assign ((size_t) std::max (1, maxBlock), 0.0f);
        fadeLength = std::max (1, fadeSamples);
        fade = 0;
    }

    /** Message thread or prepareToPlay only (not while the audio thread runs): the room to use from now on. */
    void setNow (std::unique_ptr<roomconv::Engine> e)
    {
        current = std::move (e);
        incoming.reset();
    }

    /** Audio thread: a finished engine to fade to. The one it replaces goes to `takeRetired()` to be freed elsewhere. */
    void swapIn (std::unique_ptr<roomconv::Engine> e)
    {
        if (current == nullptr)
        {
            current = std::move (e);
            return;
        }

        if (incoming != nullptr)   // still fading: the older one is done with
        {
            retire (std::move (current));
            current = std::move (incoming);
        }

        incoming = std::move (e);
        fade = 0;
    }

    /** Message or builder thread: whatever has been replaced and can be freed now. */
    std::unique_ptr<roomconv::Engine> takeRetired()
    {
        if (auto* a = retiredA.exchange (nullptr))
            return std::unique_ptr<roomconv::Engine> (a);

        return std::unique_ptr<roomconv::Engine> (retiredB.exchange (nullptr));
    }

    ~RoomConvolver()
    {
        delete retiredA.exchange (nullptr);
        delete retiredB.exchange (nullptr);
    }

    bool hasEngine() const { return current != nullptr; }

    /** True when nothing is coming out: no response, an empty one, and none fading in. */
    bool silent() const { return (current == nullptr || current->isEmpty()) && incoming == nullptr; }

    void reset()
    {
        if (current != nullptr) current->reset();
        if (incoming != nullptr) incoming->reset();
    }

    void process (float* const* io, int numChannels, int numSamples)
    {
        if (current == nullptr)
            return;

        if (incoming == nullptr)
        {
            current->process (io, numChannels, numSamples);
            return;
        }

        const int chans = std::min (2, numChannels);
        int done = 0;

        while (done < numSamples && incoming != nullptr)
        {
            const int take = std::min (numSamples - done, fadeLength - fade);
            float* a[2] = { io[0] + done, chans > 1 ? io[1] + done : nullptr };

            for (int c = 0; c < chans; ++c)
                std::copy (a[c], a[c] + take, scratch[(size_t) c].begin());

            float* b[2] = { scratch[0].data(), scratch[1].data() };
            current->process (a, chans, take);
            incoming->process (b, chans, take);

            for (int c = 0; c < chans; ++c)
                for (int i = 0; i < take; ++i)
                {
                    const float t = (float) (fade + i + 1) / (float) fadeLength;
                    a[c][i] += (scratch[(size_t) c][(size_t) i] - a[c][i]) * t;
                }

            fade += take;
            done += take;

            if (fade >= fadeLength)
            {
                retire (std::move (current));
                current = std::move (incoming);
                incoming.reset();
            }
        }

        if (done < numSamples)
        {
            float* rest[2] = { io[0] + done, chans > 1 ? io[1] + done : nullptr };
            current->process (rest, chans, numSamples - done);
        }
    }

private:
    /** Hands an engine to whoever frees it (takeRetired), so nothing is freed on the audio thread unless two are waiting already. */
    void retire (std::unique_ptr<roomconv::Engine> e)
    {
        if (auto* old = retiredA.exchange (e.release()))
            delete retiredB.exchange (old);
    }

    std::unique_ptr<roomconv::Engine> current, incoming;
    std::atomic<roomconv::Engine*> retiredA { nullptr }, retiredB { nullptr };
    std::array<std::vector<float>, 2> scratch;
    int fade = 0, fadeLength = 480;
};
}
