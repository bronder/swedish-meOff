#include "AmpDSP.h"

namespace amp
{
Amp::Amp() { prepare (44100.0, 512); }

void Amp::prepare (double newSampleRate, int /*maxBlockSize*/)
{
    sampleRate = newSampleRate;

    // 4x below 96 kHz pushes the point where harmonics fold back out to four
    // times the host Nyquist; 2x is plenty beyond that.
    oversampler.prepare (newSampleRate < 96000.0 ? 4 : 2);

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
    needsSnap = true;
}

void Amp::process (float* const* channels, int numChannelsIn, int numSamples, const Params& params)
{
    const int numChannels = std::min (numChannelsIn, maxChannels);
    if (numChannels <= 0 || numSamples <= 0)
        return;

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

    for (int n = 0; n < numSamples; ++n)
    {
        advanceControls();

        const float mix         = channelRamp.next();
        const float outputGain  = mix * volume2Ramp.next() + (1.0f - mix) * volume1Ramp.next();
        const float cleanGain   = 1.0f - mix;
        const float driveGain   = mix;
        const float volumeTrim  = outputGain * outputGain;   // audio taper: -inf .. 0 dB

        for (int c = 0; c < numChannels; ++c)
        {
            oversampler.upsample (c, channels[c][n], up);

            for (int k = 0; k < factor; ++k)
            {
                const float y = cleanGain * clean[c].process (up[k])
                              + driveGain * drive[c].process (up[k]);

                float out = 0.0f;

                if (oversampler.push (c, k, tone[c].process (y), out))
                    channels[c][n] = out * volumeTrim;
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
        lastTone = { { low, middle, high, pres } };
    }
}

} // namespace amp
