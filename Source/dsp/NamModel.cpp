#include "NamModel.h"

#include "NAM/get_dsp.h"
#include "NAM/dsp.h"
#include "json.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <vector>

namespace shrednam
{
namespace
{
constexpr double kPi = 3.14159265358979323846;

double besselI0 (double x)
{
    double sum = 1.0, term = 1.0;

    for (int k = 1; k < 40; ++k)
    {
        term *= (x / (2.0 * k)) * (x / (2.0 * k));
        sum += term;
    }

    return sum;
}

/** Streaming band-limited resampler (Kaiser-windowed sinc, tabulated, linear between table phases). Latency is `halfWidth` input samples. */
class StreamResampler
{
public:
    static constexpr int halfWidth = 12, phases = 512;

    void prepare (double rateIn, double rateOut, int maxInput)
    {
        ratio = rateOut / rateIn;
        step = 1.0 / ratio;
        const double cutoff = std::min (1.0, ratio) * 0.97;
        table.assign ((size_t) (phases + 1) * (size_t) (2 * halfWidth), 0.0f);
        const double beta = 8.0, norm = besselI0 (beta);

        for (int p = 0; p <= phases; ++p)
        {
            const double frac = (double) p / phases;

            for (int t = 0; t < 2 * halfWidth; ++t)
            {
                const double arg = (double) (t - halfWidth + 1) - frac;   // distance from the output instant, in input samples
                const double x = arg / halfWidth;
                const double window = std::abs (x) < 1.0 ? besselI0 (beta * std::sqrt (1.0 - x * x)) / norm : 0.0;
                const double s = std::abs (arg) < 1.0e-9 ? 1.0 : std::sin (kPi * cutoff * arg) / (kPi * cutoff * arg);
                table[(size_t) p * (size_t) (2 * halfWidth) + (size_t) t] = (float) (cutoff * s * window);
            }
        }

        buffer.assign ((size_t) halfWidth * 2, 0.0f);
        buffer.reserve ((size_t) maxInput + (size_t) halfWidth * 4 + 16);
        position = (double) halfWidth - 1.0;
    }

    void reset()
    {
        std::fill (buffer.begin(), buffer.end(), 0.0f);
        buffer.resize ((size_t) halfWidth * 2, 0.0f);
        position = (double) halfWidth - 1.0;
    }

    /** Appends n input samples and writes whatever output is now complete; returns how many (at most maxOut). */
    int process (const float* in, int n, float* out, int maxOut)
    {
        buffer.insert (buffer.end(), in, in + n);
        int produced = 0;

        while (produced < maxOut)
        {
            const int base = (int) std::floor (position);

            if (base + halfWidth >= (int) buffer.size())
                break;

            const double frac = position - base;
            const double fp = frac * phases;
            const int p = std::min ((int) fp, phases - 1);
            const float w = (float) (fp - p);
            const float* a = &table[(size_t) p * (size_t) (2 * halfWidth)];
            const float* b = a + 2 * halfWidth;
            const float* x = &buffer[(size_t) (base - halfWidth + 1)];
            float sum = 0.0f;

            for (int t = 0; t < 2 * halfWidth; ++t)
                sum += x[t] * (a[t] + w * (b[t] - a[t]));

            out[produced++] = sum;
            position += step;
        }

        const int drop = std::max (0, (int) std::floor (position) - halfWidth);

        if (drop > 0)
        {
            buffer.erase (buffer.begin(), buffer.begin() + drop);
            position -= drop;
        }

        return produced;
    }

private:
    double ratio = 1.0, step = 1.0, position = 0.0;
    std::vector<float> table, buffer;
};
}

struct Model::Impl
{
    std::unique_ptr<nam::DSP> dsp;
    StreamResampler down, up;           // host -> model, model -> host
    std::vector<float> modelIn, modelOut, hostFifo;
    int fifoCount = 0;
    bool resampling = false;
    float gain = 1.0f;
    int latency = 0, modelBlock = 0;
    double modelRate = 48000.0;
};

Model::Model() : impl (std::make_unique<Impl>()) {}
Model::~Model() = default;

std::unique_ptr<Model> Model::load (const std::string& path, double hostRate, int maxBlock, Info& info)
{
    info = {};
    info.hostRate = hostRate;
    // `path` is UTF-8 (the app passes juce::String::toStdString()): build the path from it as UTF-8, or a name with non-English letters (a, a, o with rings or dots, say) cannot be opened or even converted back.
    const std::filesystem::path file (std::u8string (path.begin(), path.end()));
    {
        const auto stem = file.stem().u8string();
        info.name.assign (stem.begin(), stem.end());
    }

    try
    {
        nlohmann::json json;
        {
            std::ifstream stream (file, std::ios::binary);

            if (! stream)
            {
                info.error = "The file could not be opened.";
                return nullptr;
            }

            stream >> json;
        }

        if (json.contains ("sample_rate") && json["sample_rate"].is_number() && json["sample_rate"].get<double>() > 0.0)
            info.modelRate = json["sample_rate"].get<double>();

        if (json.contains ("metadata") && json["metadata"].is_object())
        {
            const auto& meta = json["metadata"];

            if (meta.contains ("gear_type") && meta["gear_type"].is_string())
                info.gearType = meta["gear_type"].get<std::string>();

            if (meta.contains ("input_level_dbu") && meta["input_level_dbu"].is_number())
            {
                const double level = meta["input_level_dbu"].get<double>();

                if (std::isfinite (level) && level >= -60.0 && level <= 60.0)   // anything else is treated as not stated
                {
                    info.hasInputLevel = true;
                    info.inputLevelDbu = (float) level;
                }
            }

            if (meta.contains ("loudness") && meta["loudness"].is_number())
            {
                info.hasLoudness = true;
                info.loudnessDb = (float) meta["loudness"].get<double>();
            }
        }

        info.includesCab = info.gearType == "amp_cab" || info.gearType == "amp_pedal_cab" || info.gearType == "full_rig";

        std::unique_ptr<Model> model (new Model());
        auto& m = *model->impl;
        m.dsp = nam::get_dsp (file);

        if (m.dsp == nullptr)
        {
            info.error = "This is not a model the engine can run.";
            return nullptr;
        }

        info.resampled = std::abs (info.modelRate - hostRate) > 0.5;
        m.resampling = info.resampled;
        const double a = info.modelRate / hostRate;
        const int modelBlock = (int) std::ceil (maxBlock * std::max (1.0, a)) + StreamResampler::halfWidth * 4 + 16;
        m.dsp->Reset (info.modelRate, modelBlock);
        m.modelBlock = modelBlock;
        m.modelRate = info.modelRate;
        m.modelIn.assign ((size_t) modelBlock, 0.0f);
        m.modelOut.assign ((size_t) modelBlock, 0.0f);

        if (m.resampling)
        {
            m.down.prepare (hostRate, info.modelRate, maxBlock);
            m.up.prepare (info.modelRate, hostRate, modelBlock);
            m.hostFifo.assign ((size_t) maxBlock * 2 + 64, 0.0f);
            m.latency = (int) std::lround (StreamResampler::halfWidth + StreamResampler::halfWidth * hostRate / info.modelRate);
        }

        if (info.hasLoudness)
            m.gain = std::pow (10.0f, (-18.0f - info.loudnessDb) * 0.05f);

        model->modelInfo = info;
        model->reset();
        return model;
    }
    catch (const std::exception& e)
    {
        info.error = std::string ("This file could not be read as a Neural Amp Modeler profile (") + e.what() + ").";
    }
    catch (...)
    {
        info.error = "This file could not be read as a Neural Amp Modeler profile.";
    }

    return nullptr;
}

void Model::reset()
{
    auto& m = *impl;
    m.down.reset();
    m.up.reset();
    std::fill (m.hostFifo.begin(), m.hostFifo.end(), 0.0f);
    m.fifoCount = m.resampling ? 3 : 0;   // a few zeros in hand, so the rate conversion can never run short
}

void Model::restart()
{
    impl->dsp->Reset (impl->modelRate, impl->modelBlock);
    reset();
}

int Model::latencySamples() const { return impl->latency; }
float Model::levelMatchGain() const { return impl->gain; }

void Model::process (const float* in, float* out, int n)
{
    auto& m = *impl;

    if (! m.resampling)
    {
        float* i = const_cast<float*> (in);
        float* o = out;
        m.dsp->process (&i, &o, n);
        return;
    }

    const int produced = m.down.process (in, n, m.modelIn.data(), (int) m.modelIn.size());
    float* i = m.modelIn.data();
    float* o = m.modelOut.data();

    if (produced > 0)
        m.dsp->process (&i, &o, produced);

    int room = (int) m.hostFifo.size() - m.fifoCount;
    const int back = m.up.process (m.modelOut.data(), produced, m.hostFifo.data() + m.fifoCount, std::max (0, room));
    m.fifoCount += back;

    const int take = std::min (n, m.fifoCount);

    for (int k = 0; k < take; ++k)
        out[k] = m.hostFifo[(size_t) k];

    for (int k = take; k < n; ++k)
        out[k] = 0.0f;

    std::copy (m.hostFifo.begin() + take, m.hostFifo.begin() + m.fifoCount, m.hostFifo.begin());
    m.fifoCount -= take;
}
}
