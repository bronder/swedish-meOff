#include "NamHost.h"
#include "NamLibrary.h"

void NamHost::Stage::process (const float* in, float* out, int n)
{
    if (auto* m = model.load (std::memory_order_acquire))
        m->process (in, out, n);
    else if (in != out)
        std::copy (in, in + n, out);
}

int NamHost::Stage::latencySamples() const
{
    auto* m = model.load (std::memory_order_acquire);
    return m != nullptr ? m->latencySamples() : 0;
}

NamHost::NamHost() : juce::Thread ("NAM loader")
{
    startThread();
}

NamHost::~NamHost()
{
    stopThread (10000);
    collect (true);

    for (auto& s : stages)
        delete s.model.exchange (nullptr);
}

void NamHost::prepare (double sampleRate, int maxBlock)
{
    {
        const juce::ScopedLock sl (lock);
        rate = sampleRate;
        block = maxBlock;

        for (size_t i = 0; i < 2; ++i)
            if (wanted[i].isNotEmpty())
            {
                pending[i] = true;
                statuses[i].loading = true;
            }
    }

    notify();
}

void NamHost::load (int slot, const juce::File& chosen)
{
    // A saved rig may name a profile that has moved: use the library copy of the same name if there is one.
    const auto found = namlib::resolve (chosen);
    const auto file = found != juce::File {} ? found : chosen;

    {
        const juce::ScopedLock sl (lock);
        wanted[(size_t) slot] = file.getFullPathName();
        pending[(size_t) slot] = true;
        statuses[(size_t) slot].loading = true;
        statuses[(size_t) slot].error = {};
    }

    changed.sendChangeMessage();
    notify();
}

void NamHost::clear (int slot)
{
    {
        const juce::ScopedLock sl (lock);
        wanted[(size_t) slot] = {};
        pending[(size_t) slot] = false;
        const bool wasLoaded = statuses[(size_t) slot].loaded;
        statuses[(size_t) slot] = {};
        juce::ignoreUnused (wasLoaded);
    }

    cabFlag[(size_t) slot].store (false);
    captureLevel[(size_t) slot].store (std::numeric_limits<float>::quiet_NaN());
    retire (stages[(size_t) slot].model.exchange (nullptr, std::memory_order_acq_rel));
    changed.sendChangeMessage();
}

NamHost::Status NamHost::status (int slot) const
{
    const juce::ScopedLock sl (lock);
    return statuses[(size_t) slot];
}

float NamHost::levelMatchGain (int slot) const
{
    auto* m = stages[(size_t) slot].model.load (std::memory_order_acquire);
    return m != nullptr ? m->levelMatchGain() : 1.0f;
}

void NamHost::retire (shrednam::Model* m)
{
    if (m == nullptr)
        return;

    const juce::ScopedLock sl (lock);
    retired.push_back ({ m, counter.load(), busy.load() });
}

// The old model is safe to delete when no block that began before the swap can still be running: either none was running at the swap, or a block has ended since.
void NamHost::collect (bool everything)
{
    std::vector<shrednam::Model*> dead;
    {
        const juce::ScopedLock sl (lock);

        for (auto it = retired.begin(); it != retired.end();)
        {
            if (everything || ! it->wasBusy || counter.load() > it->counter)
            {
                dead.push_back (it->model);
                it = retired.erase (it);
            }
            else
                ++it;
        }
    }

    for (auto* m : dead)
        delete m;
}

void NamHost::run()
{
    while (! threadShouldExit())
    {
        collect (false);

        int slot = -1;
        juce::String path;
        double hostRate = 48000.0;
        int maxBlock = 512;
        {
            const juce::ScopedLock sl (lock);

            for (int i = 0; i < 2; ++i)
                if (pending[(size_t) i])
                {
                    slot = i;
                    path = wanted[(size_t) i];
                    pending[(size_t) i] = false;
                    hostRate = rate;
                    maxBlock = block;
                    break;
                }
        }

        if (slot < 0)
        {
            wait (1000);
            continue;
        }

        shrednam::Info info;
        std::unique_ptr<shrednam::Model> model;

        try
        {
            model = shrednam::Model::load (path.toStdString(), hostRate, maxBlock, info);
        }
        catch (...)
        {
            info.error = "The profile could not be loaded.";
        }

        {
            const juce::ScopedLock sl (lock);
            auto& s = statuses[(size_t) slot];

            if (wanted[(size_t) slot] != path)   // the choice changed while this one was loading: drop it
                continue;

            s.loading = pending[(size_t) slot];
            s.path = path;

            if (model != nullptr)
            {
                s.loaded = true;
                s.error = {};
                s.name = juce::String::fromUTF8 (info.name.c_str());
                s.gearType = juce::String::fromUTF8 (info.gearType.c_str());
                s.modelRate = info.modelRate;
                s.resampled = info.resampled;
                s.includesCab = info.includesCab;
                s.hasLoudness = info.hasLoudness;
                s.loudnessDb = info.loudnessDb;
                s.hasInputLevel = info.hasInputLevel;
                s.inputLevelDbu = info.inputLevelDbu;
            }
            else
                s.error = juce::String::fromUTF8 (info.error.c_str());   // the model that was loaded before stays in use
        }

        if (model != nullptr)
        {
            cabFlag[(size_t) slot].store (info.includesCab, std::memory_order_release);
            captureLevel[(size_t) slot].store (info.hasInputLevel ? info.inputLevelDbu : std::numeric_limits<float>::quiet_NaN(), std::memory_order_release);
        }

        if (model != nullptr)
            retire (stages[(size_t) slot].model.exchange (model.release(), std::memory_order_acq_rel));

        changed.sendChangeMessage();
    }
}
