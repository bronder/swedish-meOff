/* Space -- a real room added after the cabinet.

   The guitar (after the amp and the cabinet) is run through a stereo impulse response of a room, and what comes out of the room (a left side and a right
   side that are different from each other) is added to the untouched sound. One control, 0 to 10. At 0 the block is not in the sound at all: the samples
   pass through untouched (bit for bit), so a rig that never heard of Space sounds exactly as it did.

   The room:
     - the response is a 0.6 second stereo recording of a room. It is found in this order: your own file (AmpSim/Space/room.wav in the user's folder, see
       AmpProcessor::spaceRoomFile; a 16, 24 or 32 bit WAV, one or two channels, up to 3 seconds), then the one ToneGrid installed on this computer (read from where it is
       installed, never copied), then a room that is made inside this program (made from noise with a ringing time of about 0.6 s; it is our own, so it
       can ship with the program). The response is resampled to the sound card's rate and scaled so that its two sides together have an energy of 1.
     - the loudness is a curve of the knob: the square of the knob's position would be quiet until nearly the end, so the curve is the knob to the power
       of 1.5, measured against real guitar so that 10 is a wet side about as loud as the dry sound (see tests/space_check.cpp) and 5 is clearly there.

   How it is built (ordinary techniques, written for this program): the first 256 samples of the response are run directly, sample by sample, so the room
   adds NO latency; the rest are cut into 256-sample pieces, each piece is turned into a spectrum with a 512-point FFT once, and every 256 input samples the
   newest block's spectrum is multiplied with all the pieces (each against the block that was heard that many blocks ago), added up, and turned back into
   sound with overlap-add (the "uniform partitioned convolution"). Input is the two channels averaged (a mono guitar is one copy); the left and right outputs
   of the room are added to the left and right channels. A change of the amount is a 30 ms ramp; going to 0 ramps out, then the block stops and clears itself.

   Rules: process() on the audio thread, no allocation, no locks. prepare() (allocates, and turns the response into spectra) is not. */
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

namespace amp::fx
{
/** A stereo room response at one sample rate, scaled to an energy of 1 (left and right together). */
struct SpaceRoom
{
    enum Source { none = 0, yourFile = 1, toneGrid = 2, builtIn = 3 };

    std::vector<float> left, right;
    Source source = none;
    double sampleRate = 48000.0;

    size_t size() const { return left.size(); }
};

namespace spacedetail
{
constexpr double kPi = 3.14159265358979323846;
constexpr size_t maxRoomSeconds = 3;

/** Reads a WAV (PCM 16, 24 or 32 bit, or 32 bit float; one or two channels) into two channels. False for anything else. */
inline bool readWav (const std::filesystem::path& path, std::vector<float>& l, std::vector<float>& r, double& sampleRate)
{
    std::error_code ec;

    if (! std::filesystem::is_regular_file (path, ec) || std::filesystem::file_size (path, ec) > 64u * 1024u * 1024u)
        return false;

    std::ifstream f (path, std::ios::binary);
    const std::vector<unsigned char> b ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char>());

    if (b.size() < 44 || std::memcmp (b.data(), "RIFF", 4) != 0 || std::memcmp (b.data() + 8, "WAVE", 4) != 0)
        return false;

    const auto u32 = [&] (size_t o) { return (uint32_t) b[o] | (uint32_t) b[o + 1] << 8 | (uint32_t) b[o + 2] << 16 | (uint32_t) b[o + 3] << 24; };
    const auto u16 = [&] (size_t o) { return (uint32_t) b[o] | (uint32_t) b[o + 1] << 8; };
    int channels = 0, bits = 0, format = 0;
    size_t pos = 12;

    while (pos + 8 <= b.size())
    {
        const size_t size = u32 (pos + 4);

        if (std::memcmp (b.data() + pos, "fmt ", 4) == 0 && pos + 8 + 16 <= b.size())
        {
            format = (int) u16 (pos + 8);
            channels = (int) u16 (pos + 10);
            sampleRate = (double) u32 (pos + 12);
            bits = (int) u16 (pos + 22);

            if (format == 0xFFFE && size >= 26 && pos + 8 + 26 <= b.size())
                format = (int) u16 (pos + 8 + 24);
        }
        else if (std::memcmp (b.data() + pos, "data", 4) == 0)
        {
            const bool known = (format == 1 && (bits == 16 || bits == 24 || bits == 32)) || (format == 3 && bits == 32);

            if (channels < 1 || channels > 2 || ! known || sampleRate < 8000.0 || sampleRate > 384000.0)
                return false;

            const size_t bytes = (size_t) bits / 8;
            const size_t frames = std::min (size, b.size() - pos - 8) / (bytes * (size_t) channels);

            if (frames == 0)
                return false;

            const auto sample = [&] (size_t i, int c) -> float
            {
                const size_t o = pos + 8 + (i * (size_t) channels + (size_t) c) * bytes;

                if (format == 3)
                {
                    float v;
                    std::memcpy (&v, &b[o], 4);
                    return std::isfinite (v) ? v : 0.0f;
                }

                if (bits == 16)
                    return (float) (int16_t) u16 (o) / 32768.0f;

                if (bits == 24)
                    return (float) ((int32_t) ((uint32_t) b[o] << 8 | (uint32_t) b[o + 1] << 16 | (uint32_t) b[o + 2] << 24) >> 8) / 8388608.0f;

                return (float) ((double) (int32_t) u32 (o) / 2147483648.0);
            };

            l.resize (frames);
            r.resize (frames);

            for (size_t i = 0; i < frames; ++i)
            {
                l[i] = sample (i, 0);
                r[i] = channels == 2 ? sample (i, 1) : l[i];
            }

            return true;
        }

        pos += 8 + size + (size & 1);
    }

    return false;
}

/** Windowed-sinc resampling (Hann window, 24 lobes), with the cutoff lowered when going down so nothing folds back. */
inline std::vector<float> resample (const std::vector<float>& x, double from, double to)
{
    if (x.empty() || std::abs (from - to) < 0.5)
        return x;

    const double ratio = to / from, cutoff = std::min (1.0, ratio), lobes = 24.0, reach = lobes / cutoff;
    const size_t outSize = (size_t) std::llround ((double) x.size() * ratio);
    std::vector<float> y (outSize);

    for (size_t i = 0; i < outSize; ++i)
    {
        const double t = (double) i / ratio;
        const long lo = (long) std::ceil (t - reach), hi = (long) std::floor (t + reach);
        double sum = 0.0;

        for (long k = std::max (0L, lo); k <= std::min ((long) x.size() - 1, hi); ++k)
        {
            const double d = (double) k - t, a = d * cutoff;
            const double sinc = std::abs (a) < 1.0e-9 ? 1.0 : std::sin (kPi * a) / (kPi * a);
            sum += (double) x[(size_t) k] * cutoff * sinc * (0.5 + 0.5 * std::cos (kPi * d / reach));
        }

        y[i] = (float) sum;
    }

    return y;
}

/** Scales the two sides together to an energy of 1, cuts to maxRoomSeconds (with a short fade so it ends quietly) and removes a constant offset. */
inline bool finishRoom (SpaceRoom& room)
{
    const size_t limit = (size_t) (room.sampleRate * (double) maxRoomSeconds);

    for (auto* side : { &room.left, &room.right })
    {
        if (side->size() > limit)
        {
            side->resize (limit);
            const size_t fade = (size_t) (room.sampleRate * 0.05);

            for (size_t i = 0; i < fade && i < limit; ++i)
                (*side)[limit - 1 - i] *= (float) i / (float) fade;
        }

        double mean = 0.0;

        for (float v : *side)
            mean += v;

        mean /= (double) std::max<size_t> (1, side->size());

        for (float& v : *side)
            v -= (float) mean;
    }

    double energy = 0.0;

    for (float v : room.left)  energy += (double) v * v;
    for (float v : room.right) energy += (double) v * v;

    if (! (energy > 1.0e-12) || room.left.size() < 64)
        return false;

    const float gain = (float) (1.0 / std::sqrt (energy));

    for (float& v : room.left)  v *= gain;
    for (float& v : room.right) v *= gain;

    return true;
}

/** Reads a room from a WAV file at the wanted rate. Null when the file is missing or unusable. */
inline std::shared_ptr<SpaceRoom> roomFromFile (const std::filesystem::path& path, double rate, SpaceRoom::Source source)
{
    std::vector<float> l, r;
    double fileRate = 0.0;

    if (! readWav (path, l, r, fileRate))
        return nullptr;

    auto room = std::make_shared<SpaceRoom>();
    room->source = source;
    room->sampleRate = rate;
    room->left = resample (l, fileRate, rate);
    room->right = resample (r, fileRate, rate);
    return finishRoom (*room) ? room : nullptr;
}

/** A small, fast random-number generator, so the built-in room is the same every time. */
struct Noise
{
    uint64_t s = 0x9E3779B97F4A7C15ull;
    float next()   // -1 to 1
    {
        s ^= s << 13;
        s ^= s >> 7;
        s ^= s << 17;
        return (float) ((double) (s >> 11) * (2.0 / 9007199254740992.0) - 1.0);
    }
};
}

/** The room that is made inside this program: a few early reflections (different on each side), then a tail of noise that rings for about 0.6 s and gets
    darker as it goes (the highs die away faster, as they do in a room), with the two sides made from different noise so they are not the same sound. */
inline std::shared_ptr<SpaceRoom> makeBuiltInRoom (double rate)
{
    auto room = std::make_shared<SpaceRoom>();
    room->source = SpaceRoom::builtIn;
    room->sampleRate = rate;
    const size_t n = (size_t) (rate * 0.7);
    spacedetail::Noise noise;

    for (int side = 0; side < 2; ++side)
    {
        noise.s = side == 0 ? 0x1234567887654321ull : 0x0F1E2D3C4B5A6978ull;
        auto& ir = side == 0 ? room->left : room->right;
        ir.assign (n, 0.0f);

        // The late tail: noise with a falling amplitude (about 60 dB in 0.6 s) through a low-pass that closes with time, and a 70 Hz high-pass (no rumble).
        const double decay = std::log (1000.0) / 0.6;
        const size_t start = (size_t) (rate * 0.012);
        float lp = 0.0f, hpState = 0.0f;

        for (size_t i = start; i < n; ++i)
        {
            const double t = (double) (i - start) / rate;
            const double amplitude = std::exp (-decay * t) * std::min (1.0, t / 0.008);   // a soft start over 8 ms
            const double cutoff = 9000.0 * std::exp (-2.2 * t / 0.6) + 600.0;               // Hz, 9 kHz at the start, 1.5 kHz at the end of the ring
            const float a = (float) (1.0 - std::exp (-2.0 * spacedetail::kPi * cutoff / rate));
            lp += a * (noise.next() - lp);
            const float hp = lp - hpState;
            hpState += (float) (1.0 - std::exp (-2.0 * spacedetail::kPi * 70.0 / rate)) * hp;
            ir[i] += (float) (amplitude * hp);
        }

        // The early reflections: eleven taps between 3 and 38 ms with their own gains and signs (different on the two sides).
        for (int k = 0; k < 11; ++k)
        {
            const double ms = 3.0 + 35.0 * ((double) k + 0.5 * (noise.next() + 1.0)) / 11.0;
            const size_t at = (size_t) (rate * ms * 0.001);
            const float gain = (0.55f - 0.035f * (float) k) * (noise.next() > 0.0f ? 1.0f : -1.0f) * (0.7f + 0.3f * std::abs (noise.next()));

            if (at < n)
                ir[at] += gain * 0.25f;
        }
    }

    spacedetail::finishRoom (*room);
    return room;
}

/** Finds the room to use: `yourFile` if it can be read, else the one ToneGrid installed (read in place, never copied), else the built-in room. */
inline std::shared_ptr<const SpaceRoom> findSpaceRoom (double rate, const std::filesystem::path& yourFile, const std::filesystem::path& toneGridFile)
{
    if (! yourFile.empty())
        if (auto room = spacedetail::roomFromFile (yourFile, rate, SpaceRoom::yourFile))
            return room;

    if (! toneGridFile.empty())
        if (auto room = spacedetail::roomFromFile (toneGridFile, rate, SpaceRoom::toneGrid))
            return room;

    return makeBuiltInRoom (rate);
}

/** Where ToneGrid keeps its room response on this computer (it may not be there). */
inline std::filesystem::path toneGridRoomPath()
{
    const char* programFiles = std::getenv ("ProgramFiles");
    return std::filesystem::path (programFiles != nullptr ? programFiles : "C:/Program Files") / "ToneGrid" / "Resources" / "PLAY" / "FXRack" / "true-space" / "Assets" / "true-space.wav";
}

class Space
{
public:
    static constexpr int block = 256;        // the direct part, and the size of each piece of the rest
    static constexpr int fftSize = block * 2;
    static constexpr int bins = block + 1;

    /** The loudness of the room for a knob position of 0 to 1. */
    static float gainFor (float amount)
    {
        const float a = std::min (1.0f, std::max (0.0f, amount));
        return a <= 0.0f ? 0.0f : wetAtFull * std::pow (a, 1.5f);
    }

    static constexpr float wetAtFull = 1.0f;   // set by measurement, see tests/space_check.cpp (10 = the wet side about as loud as the dry sound)

    void prepare (double sampleRate, int /*maxBlock*/, std::shared_ptr<const SpaceRoom> newRoom)
    {
        rate = sampleRate > 2000.0 ? sampleRate : 48000.0;
        ramp = std::max (1, (int) (rate * 0.030));
        buildTables();
        room = std::move (newRoom);
        headReversed[0].assign ((size_t) block, 0.0f);
        headReversed[1].assign ((size_t) block, 0.0f);
        pieces = 0;

        if (room != nullptr && room->size() > 0)
        {
            for (int ch = 0; ch < 2; ++ch)
            {
                const auto& ir = ch == 0 ? room->left : room->right;

                for (int i = 0; i < block && i < (int) ir.size(); ++i)
                    headReversed[(size_t) ch][(size_t) (block - 1 - i)] = ir[(size_t) i];
            }

            pieces = (int) ((room->size() > (size_t) block ? room->size() - (size_t) block + (size_t) block - 1 : 0) / (size_t) block);
            kernel.assign ((size_t) pieces * 2 * 2 * (size_t) bins, 0.0f);

            for (int p = 0; p < pieces; ++p)
                for (int ch = 0; ch < 2; ++ch)
                {
                    const auto& ir = ch == 0 ? room->left : room->right;
                    std::array<float, fftSize> re {}, im {};

                    for (int i = 0; i < block; ++i)
                    {
                        const size_t at = (size_t) (p + 1) * block + (size_t) i;

                        if (at < ir.size())
                            re[(size_t) i] = ir[at];
                    }

                    forward (re.data(), im.data());
                    float* out = kernelAt (p, ch);
                    std::copy (re.begin(), re.begin() + bins, out);
                    std::copy (im.begin(), im.begin() + bins, out + bins);
                }
        }

        history.assign ((size_t) pieces * 2 * (size_t) bins, 0.0f);
        reset();
    }

    void reset()
    {
        std::fill (history.begin(), history.end(), 0.0f);
        std::fill (inputRing.begin(), inputRing.end(), 0.0f);
        std::fill (wet[0].begin(), wet[0].end(), 0.0f);
        std::fill (wet[1].begin(), wet[1].end(), 0.0f);
        std::fill (overlap[0].begin(), overlap[0].end(), 0.0f);
        std::fill (overlap[1].begin(), overlap[1].end(), 0.0f);
        cursor = 0;
        piece = 0;
        gain = target = step = 0.0f;
        remaining = 0;
        running = false;
    }

    /** 0 to 1 (the knob's position). The change is a 30 ms ramp. */
    void setAmount (float amount)
    {
        const float newTarget = gainFor (amount);

        if (newTarget != target)
        {
            target = newTarget;
            remaining = ramp;
            step = (target - gain) / (float) ramp;
        }
    }

    /** True while the room is (or is becoming) part of the sound. When false, process() does nothing at all. */
    bool engaged() const { return room != nullptr && (gain != 0.0f || target != 0.0f); }

    bool hasRoom() const { return room != nullptr; }
    SpaceRoom::Source source() const { return room != nullptr ? room->source : SpaceRoom::none; }
    size_t roomSize() const { return room != nullptr ? room->size() : 0; }

    /** Adds the room to the channels (the first two; with one channel, the two sides of the room are averaged). */
    void process (float* const* channels, int numChannels, int numSamples)
    {
        if (! engaged() || numChannels < 1)
        {
            if (running && room != nullptr && gain == 0.0f && target == 0.0f)
                stop();

            return;
        }

        running = true;

        for (int n = 0; n < numSamples; ++n)
        {
            if (remaining > 0)
            {
                --remaining;
                gain = remaining == 0 ? target : gain + step;
            }

            float in = channels[0][n];

            if (numChannels >= 2)
                in = 0.5f * (in + channels[1][n]);

            const size_t w = (size_t) cursor;
            inputRing[w] = in;
            inputRing[w + (size_t) block] = in;

            // The direct part: the newest 256 input samples against the first 256 taps of each side.
            const float* x = inputRing.data() + w + 1;
            float left = wet[0][w], right = wet[1][w];
            const float* hl = headReversed[0].data();
            const float* hr = headReversed[1].data();

            for (int k = 0; k < block; ++k)
            {
                left += hl[k] * x[k];
                right += hr[k] * x[k];
            }

            if (numChannels >= 2)
            {
                channels[0][n] += left * gain;
                channels[1][n] += right * gain;
            }
            else
                channels[0][n] += 0.5f * (left + right) * gain;

            if (++cursor == block)
            {
                cursor = 0;
                finishBlock();
            }

            if (gain == 0.0f && target == 0.0f && remaining == 0)
            {
                // Faded out: the rest of this call is the untouched sound again.
                stop();
                return;
            }
        }
    }

private:
    void stop()
    {
        std::fill (history.begin(), history.end(), 0.0f);
        std::fill (inputRing.begin(), inputRing.end(), 0.0f);
        std::fill (wet[0].begin(), wet[0].end(), 0.0f);
        std::fill (wet[1].begin(), wet[1].end(), 0.0f);
        std::fill (overlap[0].begin(), overlap[0].end(), 0.0f);
        std::fill (overlap[1].begin(), overlap[1].end(), 0.0f);
        cursor = 0;
        piece = 0;
        running = false;
    }

    float* kernelAt (int p, int ch) { return kernel.data() + ((size_t) p * 2 + (size_t) ch) * 2 * (size_t) bins; }
    const float* kernelAt (int p, int ch) const { return kernel.data() + ((size_t) p * 2 + (size_t) ch) * 2 * (size_t) bins; }

    void buildTables()
    {
        for (int i = 0; i < fftSize / 2; ++i)
        {
            cosTable[(size_t) i] = (float) std::cos (-2.0 * spacedetail::kPi * i / fftSize);
            sinTable[(size_t) i] = (float) std::sin (-2.0 * spacedetail::kPi * i / fftSize);
        }

        int bitsCount = 0;

        while ((1 << bitsCount) < fftSize)
            ++bitsCount;

        for (int i = 0; i < fftSize; ++i)
        {
            int r = 0;

            for (int b = 0; b < bitsCount; ++b)
                if (i & (1 << b))
                    r |= 1 << (bitsCount - 1 - b);

            reverse[(size_t) i] = (uint16_t) r;
        }

        inputRing.assign ((size_t) block * 2, 0.0f);

        for (int c = 0; c < 2; ++c)
        {
            wet[c].assign ((size_t) block, 0.0f);
            overlap[c].assign ((size_t) block, 0.0f);
        }
    }

    void forward (float* re, float* im) const
    {
        for (int i = 0; i < fftSize; ++i)
        {
            const int j = reverse[(size_t) i];

            if (j > i)
            {
                std::swap (re[i], re[j]);
                std::swap (im[i], im[j]);
            }
        }

        for (int len = 2; len <= fftSize; len <<= 1)
        {
            const int half = len >> 1, stride = fftSize / len;

            for (int i = 0; i < fftSize; i += len)
                for (int k = 0; k < half; ++k)
                {
                    const float wr = cosTable[(size_t) (k * stride)], wi = sinTable[(size_t) (k * stride)];
                    const float br = re[i + k + half] * wr - im[i + k + half] * wi;
                    const float bi = re[i + k + half] * wi + im[i + k + half] * wr;
                    re[i + k + half] = re[i + k] - br;
                    im[i + k + half] = im[i + k] - bi;
                    re[i + k] += br;
                    im[i + k] += bi;
                }
        }
    }

    /** The inverse, through the forward transform with real and imaginary parts swapped; the result is real, scaled by 1/fftSize. */
    void inverse (float* re, float* im) const
    {
        forward (im, re);
        const float scale = 1.0f / (float) fftSize;

        for (int i = 0; i < fftSize; ++i)
            re[i] *= scale;
    }

    /** A block of input is complete: add up what every piece of the response makes of the blocks heard so far, and keep the next two blocks of it. */
    void finishBlock()
    {
        if (pieces == 0)
        {
            std::fill (wet[0].begin(), wet[0].end(), 0.0f);
            std::fill (wet[1].begin(), wet[1].end(), 0.0f);
            return;
        }

        // The spectrum of this block: the 256 samples just heard (block position j is at ring index j), padded with zeros.
        std::array<float, fftSize> re {}, im {};
        std::copy (inputRing.begin(), inputRing.begin() + block, re.begin());

        forward (re.data(), im.data());
        float* slot = history.data() + (size_t) piece * 2 * (size_t) bins;
        std::copy (re.begin(), re.begin() + bins, slot);
        std::copy (im.begin(), im.begin() + bins, slot + bins);

        for (int ch = 0; ch < 2; ++ch)
        {
            std::array<float, bins> sumRe {}, sumIm {};

            for (int p = 0; p < pieces; ++p)
            {
                const float* x = history.data() + (size_t) ((piece + pieces - p) % pieces) * 2 * (size_t) bins;
                const float* h = kernelAt (p, ch);

                for (int k = 0; k < bins; ++k)
                {
                    sumRe[(size_t) k] += x[k] * h[k] - x[bins + k] * h[bins + k];
                    sumIm[(size_t) k] += x[k] * h[bins + k] + x[bins + k] * h[k];
                }
            }

            std::array<float, fftSize> outRe {}, outIm {};
            std::copy (sumRe.begin(), sumRe.end(), outRe.begin());
            std::copy (sumIm.begin(), sumIm.end(), outIm.begin());

            for (int k = 1; k < block; ++k)   // the mirrored half of the spectrum (real input)
            {
                outRe[(size_t) (fftSize - k)] = sumRe[(size_t) k];
                outIm[(size_t) (fftSize - k)] = -sumIm[(size_t) k];
            }

            inverse (outRe.data(), outIm.data());

            for (int i = 0; i < block; ++i)
            {
                wet[ch][(size_t) i] = outRe[(size_t) i] + overlap[ch][(size_t) i];
                overlap[ch][(size_t) i] = outRe[(size_t) (i + block)];
            }
        }

        piece = (piece + 1) % pieces;
    }

    double rate = 48000.0;
    int ramp = 1440;
    std::shared_ptr<const SpaceRoom> room;
    std::vector<float> kernel, history, inputRing;
    std::array<std::vector<float>, 2> headReversed, wet, overlap;
    std::array<float, fftSize / 2> cosTable {}, sinTable {};
    std::array<uint16_t, fftSize> reverse {};
    int pieces = 0, piece = 0, cursor = 0;
    float gain = 0.0f, target = 0.0f, step = 0.0f;
    int remaining = 0;
    bool running = false;
};
}
