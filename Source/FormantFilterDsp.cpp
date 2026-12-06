#include "FormantFilterDsp.h"

namespace
{
    // Formanten einer Männerstimme (Tenor): Frequenz Hz, Pegel dB, Bandbreite Hz - übliche Lehrbuchwerte
    constexpr FormantFilterDsp::Formant table[FormantFilterDsp::numVowels][FormantFilterDsp::numFormants] = {
        { { 650, 0, 80 }, { 1080, -6, 90 }, { 2650, -7, 120 }, { 2900, -8, 130 }, { 3250, -22, 140 } },     // A
        { { 400, 0, 70 }, { 1700, -14, 80 }, { 2600, -12, 100 }, { 3200, -14, 120 }, { 3580, -20, 120 } },  // E
        { { 290, 0, 40 }, { 1870, -15, 90 }, { 2800, -18, 100 }, { 3250, -20, 120 }, { 3540, -30, 120 } },  // I
        { { 400, 0, 40 }, { 800, -10, 80 }, { 2600, -12, 100 }, { 2800, -12, 120 }, { 3000, -26, 120 } },   // O
        { { 350, 0, 40 }, { 600, -20, 60 }, { 2700, -17, 100 }, { 2900, -14, 120 }, { 3300, -26, 120 } },   // U
    };

    constexpr double edgeQ = 0.7071;
}

FormantFilterDsp::Formant FormantFilterDsp::formantAt (double pos, int i)
{
    pos = juce::jlimit (0.0, (double) numVowels, pos);
    const int a = juce::jmin ((int) pos, numVowels - 1);
    const int b = (a + 1) % numVowels;
    const double t = pos - a;
    const auto& fa = table[a][i];
    const auto& fb = table[b][i];
    return { fa.hz * std::pow (fb.hz / fa.hz, t),
             fa.gainDb + t * (fb.gainDb - fa.gainDb),
             fa.bandwidthHz + t * (fb.bandwidthHz - fa.bandwidthHz) };
}

void FormantFilterDsp::setChain (Chain& c, double pos, double res, double sr)
{
    const double scale = bandwidthScale (res);
    for (int i = 0; i < numFormants; ++i)
    {
        const auto f = formantAt (pos, i);
        // Glocke hebt vom Tal auf den Formant-Pegel; sehr leise Formanten bleiben im Tal (keine Absenkung)
        const double boostDb = juce::jmax (0.0, formantGainDb + f.gainDb - valleyDb);
        c.peaks[i].set (Svf::Mode::peak, f.hz, f.hz / (f.bandwidthHz * scale), boostDb, sr);
    }
    const double lowHz = lowsFactor * formantAt (pos, 0).hz, highHz = highsFactor * formantAt (pos, numFormants - 1).hz;
    c.lowShelf.set (Svf::Mode::lowShelf, lowHz, edgeQ, -valleyDb, sr);
    c.highpass.set (Svf::Mode::highpass, lowHz, edgeQ, 0.0, sr);
    c.highShelf.set (Svf::Mode::highShelf, highHz, edgeQ, -valleyDb, sr);
    c.lowpass.set (Svf::Mode::lowpass, highHz, edgeQ, 0.0, sr);
}

void FormantFilterDsp::prepare (double sr, int, int)
{
    sampleRate = sr;
    position.reset (sr, 0.04);
    resonance.reset (sr, 0.02);
    mix.reset (sr, 0.02);
    lowsAmount.reset (sr, 0.03);
    highsAmount.reset (sr, 0.03);
    reset();
}

void FormantFilterDsp::reset()
{
    position.setCurrentAndTargetValue (position.getTargetValue());
    resonance.setCurrentAndTargetValue (resonance.getTargetValue());
    mix.setCurrentAndTargetValue (mix.getTargetValue());
    lowsAmount.setCurrentAndTargetValue (lowsAmount.getTargetValue());
    highsAmount.setCurrentAndTargetValue (highsAmount.getTargetValue());
    for (auto& c : chains)
    {
        for (auto& p : c.peaks)
            p.reset();
        c.lowShelf.reset();
        c.highpass.reset();
        c.highShelf.reset();
        c.lowpass.reset();
    }
    configure (position.getCurrentValue(), resonance.getCurrentValue());
    fresh = true;
}

void FormantFilterDsp::configure (double pos, double res)
{
    for (auto& c : chains)
        setChain (c, pos, res, sampleRate);
}

void FormantFilterDsp::process (juce::AudioBuffer<float>& buffer, const Settings& s)
{
    position.setTargetValue ((float) positionFor (s));
    resonance.setTargetValue (juce::jlimit (0.0f, 1.0f, s.resonance));
    mix.setTargetValue (juce::jlimit (0.0f, 1.0f, s.mix));
    lowsAmount.setTargetValue (s.lows ? 1.0f : 0.0f);
    highsAmount.setTargetValue (s.highs ? 1.0f : 0.0f);

    if (fresh)   // nach prepare/reset: erste Einstellungen direkt übernehmen, nicht hingleiten
    {
        fresh = false;
        position.setCurrentAndTargetValue (position.getTargetValue());
        resonance.setCurrentAndTargetValue (resonance.getTargetValue());
        mix.setCurrentAndTargetValue (mix.getTargetValue());
        lowsAmount.setCurrentAndTargetValue (lowsAmount.getTargetValue());
        highsAmount.setCurrentAndTargetValue (highsAmount.getTargetValue());
        configure (position.getCurrentValue(), resonance.getCurrentValue());
    }

    const int n = buffer.getNumSamples();
    const int numChannels = juce::jmin (2, buffer.getNumChannels());
    const float valley = juce::Decibels::decibelsToGain ((float) valleyDb);

    for (int i = 0; i < n; ++i)
    {
        if (position.isSmoothing() || resonance.isSmoothing())
            configure (position.getNextValue(), resonance.getNextValue());

        const float wet = mix.getNextValue();
        const float lows = lowsAmount.getNextValue(), highs = highsAmount.getNextValue();

        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto& c = chains[ch];
            float* x = buffer.getWritePointer (ch);
            const float dry = x[i];
            float v = valley * dry;
            for (auto& p : c.peaks)
                v = p.process (v);
            // Rand-Filter laufen immer mit (Zustand bleibt gültig), An/Aus wird überblendet
            const float shelfLo = c.lowShelf.process (v), cutLo = c.highpass.process (v);
            v = lows * shelfLo + (1.0f - lows) * cutLo;
            const float shelfHi = c.highShelf.process (v), cutHi = c.lowpass.process (v);
            v = highs * shelfHi + (1.0f - highs) * cutHi;
            x[i] = dry + wet * (v - dry);
        }
    }
}

double FormantFilterDsp::responseDb (const Settings& s, double hz, double sr)
{
    Chain c;
    setChain (c, positionFor (s), juce::jlimit (0.0f, 1.0f, s.resonance), sr);
    std::complex<double> h (juce::Decibels::decibelsToGain (valleyDb), 0.0);
    for (auto& p : c.peaks)
        h *= p.response (hz, sr);
    h *= s.lows ? c.lowShelf.response (hz, sr) : c.highpass.response (hz, sr);
    h *= s.highs ? c.highShelf.response (hz, sr) : c.lowpass.response (hz, sr);
    const double wet = juce::jlimit (0.0, 1.0, (double) s.mix);
    h = (1.0 - wet) + wet * h;
    return 20.0 * std::log10 (std::max (1.0e-9, std::abs (h)));
}
