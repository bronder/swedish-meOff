#include "AmpDSP.h"

namespace amp
{
Amp::Amp() { prepare (44100.0, 512); }

void Amp::prepare (double newSampleRate, int maxBlockSize)
{
    sampleRate = newSampleRate;
    maxBlock = std::max (1, maxBlockSize);
    extIn.assign ((size_t) maxBlock, 0.0f);
    extOut1.assign ((size_t) maxBlock, 0.0f);
    extOut2.assign ((size_t) maxBlock, 0.0f);

    for (auto& d : extDelay)
        d.assign (512, 0.0f);

    for (auto& t : toneExternal)  t.prepare (newSampleRate);

    // 4x below 96 kHz pushes the point where harmonics fold back out to four
    // times the host Nyquist; 2x is plenty beyond that.
    oversampler.prepare (newSampleRate < 96000.0 ? 8 : 4);

    const double internalRate = getInternalSampleRate();
    for (auto& c : clean)  c.prepare (internalRate);
    for (auto& c : drive)  c.prepare (internalRate);
    for (auto& t : tone)   t.prepare (internalRate);

    gain1Ramp.setup     (newSampleRate, 0.02);
    gain2Ramp.setup     (newSampleRate, 0.02);
    volume1Ramp.setup   (newSampleRate, 0.02);
    volume2Ramp.setup   (newSampleRate, 0.02);
    channelRamp.setup   (newSampleRate, 0.03);
    bassRamp.setup      (newSampleRate, 0.03);
    midRamp.setup       (newSampleRate, 0.03);
    trebleRamp.setup    (newSampleRate, 0.03);
    presenceRamp.setup  (newSampleRate, 0.03);

    reset();
}

void Amp::reset()
{
    oversampler.reset();
    for (auto& c : clean)  c.reset();
    for (auto& c : drive)  c.reset();
    for (auto& t : tone)   t.reset();
    for (auto& t : toneExternal)  t.reset();
    for (auto& d : extDelay)  std::fill (d.begin(), d.end(), 0.0f);
    cleanRunning = driveRunning = true;
    pathTail = 0;
    osRingPos = {};
    osRingFill = {};
    needsSnap = true;
}

void Amp::process (float* const* channels, int numChannelsIn, int numSamples, const Params& params, ExternalStage* stage1, ExternalStage* stage2)
{
    const int numChannels = std::min (numChannelsIn, maxChannels);
    if (numChannels <= 0 || numSamples <= 0)
        return;

    // Longer than the blocks prepared for (a host that misbehaves): work through it in pieces.
    if (numSamples > maxBlock)
    {
        float* piece[maxChannels] = {};

        for (int done = 0; done < numSamples; done += maxBlock)
        {
            for (int c = 0; c < numChannels; ++c)
                piece[c] = channels[c] + done;

            process (piece, numChannels, std::min (maxBlock, numSamples - done), params, stage1, stage2);
        }

        return;
    }

    const bool use1 = stage1 != nullptr && params.nam1, use2 = stage2 != nullptr && params.nam2;

    gain1Ramp.setTarget    (params.gain1);
    gain2Ramp.setTarget    (params.gain2);
    volume1Ramp.setTarget  (params.volume1);
    volume2Ramp.setTarget  (params.volume2);
    channelRamp.setTarget  (params.channel);
    bassRamp.setTarget     (params.bass);
    midRamp.setTarget      (params.mid);
    trebleRamp.setTarget   (params.treble);
    presenceRamp.setTarget (params.presence);

    if (needsSnap)   // first block, or the host just called reset(): start settled
    {
        gain1Ramp.snap();    gain2Ramp.snap();
        volume1Ramp.snap();  volume2Ramp.snap();
        channelRamp.snap();
        bassRamp.snap();     midRamp.snap();  trebleRamp.snap();  presenceRamp.snap();
        needsSnap = false;
    }

    const int factor = oversampler.getFactor();
    float up[detail::Oversampler::maxFactor];

    // A channel that runs a profile: the guitar (the mean of the channels) goes through its trim and the profile at the host rate, then is delayed
    // so it lines up with the built-in path (whose oversampling filters add a few samples), before the tone stack and the power stage.
    const float* ext[2] = { nullptr, nullptr };

    if (use1 || use2)
    {
        for (int n = 0; n < numSamples; ++n)
        {
            float s = channels[0][n];
            if (numChannels > 1) s = 0.5f * (s + channels[1][n]);
            extIn[(size_t) n] = s;
        }

        const int builtInLatency = getLatencySamples();

        for (int k = 0; k < 2; ++k)
        {
            auto* stage = k == 0 ? stage1 : stage2;

            if (! (k == 0 ? use1 : use2))
                continue;

            auto& out = k == 0 ? extOut1 : extOut2;
            const float target = k == 0 ? params.namIn1 : params.namIn2;
            std::vector<float>& scratch = out;

            for (int n = 0; n < numSamples; ++n)   // the trim moves to a new value over the block, so turning the knob does not click
                scratch[(size_t) n] = extIn[(size_t) n] * (lastExtGain[(size_t) k] + (target - lastExtGain[(size_t) k]) * (float) (n + 1) / (float) numSamples);

            lastExtGain[(size_t) k] = target;
            stage->process (scratch.data(), scratch.data(), numSamples);

            const float outTarget = k == 0 ? params.namOut1 : params.namOut2;

            for (int n = 0; n < numSamples; ++n)
                scratch[(size_t) n] *= lastExtOut[(size_t) k] + (outTarget - lastExtOut[(size_t) k]) * (float) (n + 1) / (float) numSamples;

            lastExtOut[(size_t) k] = outTarget;

            auto& delay = extDelay[(size_t) k];
            const int length = std::min ((int) delay.size() - 1, std::max (0, builtInLatency - stage->latencySamples()));
            int& pos = extDelayPos[(size_t) k];

            if (length != extDelayLength[(size_t) k])
            {
                std::fill (delay.begin(), delay.end(), 0.0f);
                extDelayLength[(size_t) k] = length;
                pos = 0;
            }

            if (length > 0)
                for (int n = 0; n < numSamples; ++n)
                {
                    const float x = scratch[(size_t) n];
                    scratch[(size_t) n] = delay[(size_t) pos];
                    delay[(size_t) pos] = x;
                    pos = (pos + 1) % length;
                }

            ext[k] = scratch.data();
        }
    }

    // Which preamps can be heard in this block: a profile stands in for a channel, and a channel that is fully faded out adds nothing.
    const float mixLow = std::min (channelRamp.value(), channelRamp.targetValue()), mixHigh = std::max (channelRamp.value(), channelRamp.targetValue());
    const bool cleanHeard = keepAllRunning || (! use1 && mixLow < 1.0f);
    const bool driveHeard = keepAllRunning || (! use2 && mixHigh > 0.0f);

    const bool newClean = cleanHeard && ! cleanRunning, newDrive = driveHeard && ! driveRunning;
    const bool newPath = (cleanHeard || driveHeard) && pathTail == 0;

    if (! cleanHeard && cleanRunning)  { for (auto& c : clean) c.reset();  cleanRunning = false; }
    if (! driveHeard && driveRunning)  { for (auto& c : drive) c.reset();  driveRunning = false; }

    if (newClean || newDrive || newPath)   // coming in from rest: play it the last few milliseconds first
        warmUp (cleanHeard && (newClean || newPath), driveHeard && (newDrive || newPath), newPath, use1, use2, 1.0f - channelRamp.value(), channelRamp.value(), numChannels);

    cleanRunning = cleanRunning || cleanHeard;
    driveRunning = driveRunning || driveHeard;

    for (int n = 0; n < numSamples; ++n)
    {
        advanceControls();

        const float mix         = channelRamp.next();
        const float outputGain  = mix * volume2Ramp.next() + (1.0f - mix) * volume1Ramp.next();
        const float cleanGain   = 1.0f - mix;
        const float driveGain   = mix;
        const float volumeTrim  = outputGain * outputGain;   // audio taper: -inf .. 0 dB

        if (cleanHeard || driveHeard)
            pathTail = pathTailLength;
        else if (pathTail > 0 && --pathTail == 0)
        {
            for (auto& t : tone) t.reset();
            oversampler.resetDown();
        }

        for (int c = 0; c < numChannels; ++c)
        {
            oversampler.upsample (c, channels[c][n], up);

            auto& ring = osRing[(size_t) c];
            int& pos = osRingPos[(size_t) c];

            for (int k = 0; k < factor; ++k)
            {
                ring[(size_t) pos] = up[k];
                pos = (pos + 1) & (osRingSize - 1);
            }

            osRingFill[(size_t) c] = std::min (osRingSize, osRingFill[(size_t) c] + factor);

            if (pathTail == 0)   // only a profile is heard, and what the built-in path was playing has died away
            {
                channels[c][n] = toneExternal[c].process ((use1 ? cleanGain * ext[0][n] : 0.0f) + (use2 ? driveGain * ext[1][n] : 0.0f)) * volumeTrim;
                continue;
            }

            for (int k = 0; k < factor; ++k)
            {
                // A preamp that can be heard runs; one that cannot is left out (its state is at rest, see the header).
                float y = 0.0f;

                if (cleanHeard) y += (use1 ? 0.0f : cleanGain) * clean[c].process (up[k]);
                if (driveHeard) y += (use2 ? 0.0f : driveGain) * drive[c].process (up[k]);

                float out = 0.0f;

                if (oversampler.push (c, k, tone[c].process (y), out))
                {
                    if (use1 || use2)
                        out += toneExternal[c].process ((use1 ? cleanGain * ext[0][n] : 0.0f) + (use2 ? driveGain * ext[1][n] : 0.0f));

                    channels[c][n] = out * volumeTrim;
                }
            }
        }
    }
}

void Amp::warmUp (bool warmClean, bool warmDrive, bool warmPath, bool use1, bool use2, float cleanGain, float driveGain, int numChannels)
{
    const int factor = oversampler.getFactor();

    for (int c = 0; c < numChannels; ++c)
    {
        const int count = std::min (osRingFill[(size_t) c], warmHostSamples * factor);
        const auto& ring = osRing[(size_t) c];
        int pos = (osRingPos[(size_t) c] - count) & (osRingSize - 1);

        for (int i = 0; i < count; ++i)
        {
            const float in = ring[(size_t) pos];
            pos = (pos + 1) & (osRingSize - 1);
            float y = 0.0f;

            if (warmClean) y += (use1 ? 0.0f : cleanGain) * clean[c].process (in);
            if (warmDrive) y += (use2 ? 0.0f : driveGain) * drive[c].process (in);

            if (warmPath)
            {
                float out = 0.0f;
                oversampler.push (c, i % factor, tone[c].process (y), out);
            }
        }
    }
}

void Amp::advanceControls()
{
    const float g1 = gain1Ramp.next();
    const float g2 = gain2Ramp.next();

    if (g1 != lastGain1)
    {
        for (auto& c : clean)  c.setGain (g1);
        lastGain1 = g1;
    }

    if (g2 != lastGain2)
    {
        for (auto& c : drive)  c.setGain (g2);
        lastGain2 = g2;
    }

    const float low = bassRamp.next(), middle = midRamp.next(),
                high = trebleRamp.next(), pres = presenceRamp.next();

    if (low != lastTone[0] || middle != lastTone[1] || high != lastTone[2] || pres != lastTone[3])
    {
        for (auto& t : tone)  t.setTone (low, middle, high, pres);
        for (auto& t : toneExternal)  t.setTone (low, middle, high, pres);
        lastTone = { { low, middle, high, pres } };
    }
}

} // namespace amp
