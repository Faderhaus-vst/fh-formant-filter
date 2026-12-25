// Messprogramm für FH Formant Filter - läuft im Release-CI, Release nur wenn alles grün ist.
#include "FormantFilterDsp.h"
#include "PbTest.h"

using namespace pbtest;

namespace
{
    constexpr double sr = 48000.0;
    const char* vowels[] = { "A", "E", "I", "O", "U" };

    FormantFilterDsp::Settings make (int vowel, float morph = 0.0f, float res = 0.5f, float mix = 1.0f)
    {
        FormantFilterDsp::Settings s;
        s.vowel = vowel;
        s.morph = morph;
        s.resonance = res;
        s.mix = mix;
        return s;
    }

    FormantFilterDsp preparedWith (const FormantFilterDsp::Settings& s)
    {
        FormantFilterDsp dsp;
        dsp.prepare (sr, 512, 2);
        auto prime = silence (0.1, sr);
        dsp.process (prime, s);
        dsp.reset();
        return dsp;
    }

    float measureDb (const FormantFilterDsp::Settings& s, double hz)
    {
        auto dsp = preparedWith (s);
        auto x = sine (hz, 1.5, sr, 0.25f);
        dsp.process (x, s);
        return toDb (magnitudeAt (x, hz, sr, 0, 24000, 48000) / 0.25f);
    }

    /** Lage des größten Maximums des Frequenzgangs zwischen lo und hi. */
    double peakBetween (const FormantFilterDsp::Settings& s, double lo, double hi)
    {
        double best = -1.0e9, bestHz = lo;
        for (double hz = lo; hz <= hi; hz *= 1.002)
        {
            const double db = FormantFilterDsp::responseDb (s, hz, sr);
            if (db > best) { best = db; bestHz = hz; }
        }
        return bestHz;
    }
}

int main()
{
    Report r ("FH Formant Filter");

    // Jeder Vokal: erster und zweiter Formant liegen dort, wo die Tabelle sie hinlegt (auf 3 %)
    for (int v = 0; v < FormantFilterDsp::numVowels; ++v)
    {
        const auto s = make (v, 0.0f, 0.8f);
        const auto f1 = FormantFilterDsp::formantAt (v, 0).hz, f2 = FormantFilterDsp::formantAt (v, 1).hz;
        const auto p1 = peakBetween (s, f1 * 0.8, f1 * 1.2), p2 = peakBetween (s, f2 * 0.85, f2 * 1.15);
        r.check (std::abs (p1 / f1 - 1.0) < 0.03 && std::abs (p2 / f2 - 1.0) < 0.03,
                 juce::String ("Vokal ") + vowels[v] + ": F1 " + fmt ((float) p1, 0) + " Hz (soll " + fmt ((float) f1, 0) + "), F2 " + fmt ((float) p2, 0)
                     + " Hz (soll " + fmt ((float) f2, 0) + ")");
    }

    // F1 ist lauter als die hohen Formanten (Vokal A: F1 deutlich über F5)
    {
        const auto s = make (0, 0.0f, 0.8f);
        const auto a1 = measureDb (s, 650.0), a5 = measureDb (s, 3250.0);
        r.check (a1 > a5 + 10.0f, "Vokal A: F1 " + fmt (a1, 1) + " dB, F5 " + fmt (a5, 1) + " dB");
    }

    // Morph 50 % zwischen A und E: F1 liegt in der (logarithmischen) Mitte von 650 und 400 Hz
    {
        const auto s = make (0, 0.5f, 0.8f);
        const auto expect = std::sqrt (650.0 * 400.0);
        const auto p = peakBetween (s, 400.0, 650.0);
        r.check (std::abs (p / expect - 1.0) < 0.03, "Morph A -> E 50 %: F1 bei " + fmt ((float) p, 0) + " Hz (soll " + fmt ((float) expect, 0) + ")");
        const auto u = make (4, 1.0f, 0.8f);   // U + 100 % = wieder A
        const auto pa = peakBetween (u, 500.0, 800.0);
        r.check (std::abs (pa / 650.0 - 1.0) < 0.03, "Morph U -> A 100 %: F1 bei " + fmt ((float) pa, 0) + " Hz (wie A)");
    }

    // Resonanz macht die Formanten schmaler: Abstand Spitze -> 150 Hz daneben wächst
    {
        const auto wide = make (0, 0.0f, 0.0f), narrow = make (0, 0.0f, 1.0f);
        const auto dw = measureDb (wide, 650.0) - measureDb (wide, 500.0);
        const auto dn = measureDb (narrow, 650.0) - measureDb (narrow, 500.0);
        r.check (dn > dw + 8.0f, "Resonanz 0 / 100 %: F1 ragt " + fmt (dw, 1) + " / " + fmt (dn, 1) + " dB über 500 Hz heraus");
    }

    // Anzeige = Messung
    {
        float worst = 0.0f;
        for (auto s : { make (0), make (2, 0.3f, 0.9f), make (3, 0.7f, 0.1f, 0.5f) })
            for (double hz : { 150.0, 300.0, 650.0, 1100.0, 1800.0, 2700.0, 5000.0 })
            {
                const auto m = measureDb (s, hz);
                if (m > -50.0f)
                    worst = juce::jmax (worst, std::abs (m - (float) FormantFilterDsp::responseDb (s, hz, sr)));
            }
        r.check (worst < 0.1f, "Anzeige zeigt den echten Frequenzgang (größte Abweichung " + fmt (worst, 3) + " dB)");
    }

    // Breitbandig etwa gleich laut über die Resonanz (Energie-Ausgleich): Rauschen 0 vs 100 % innerhalb 6 dB
    {
        float levels[2];
        for (int i = 0; i < 2; ++i)
        {
            const auto s = make (0, 0.0f, (float) i);
            auto dsp = preparedWith (s);
            auto x = noise (2.0, sr, 0.5f);
            dsp.process (x, s);
            levels[i] = rmsDb (x, (int) sr);
        }
        r.check (std::abs (levels[0] - levels[1]) < 6.0f, "Rauschen bei Resonanz 0 / 100 %: " + fmt (levels[0], 1) + " / " + fmt (levels[1], 1) + " dBFS (ähnlich laut)");
    }

    // Pegel mit Standardwerten (A, Resonanz 30 %, Lows/Highs an): 1 kHz bei -18 dBFS und Rauschen etwa gleich laut
    {
        const FormantFilterDsp::Settings s;
        const auto tone = measureDb (s, 1000.0);
        auto dsp = preparedWith (s);
        auto x = noise (2.0, sr, 0.125f);
        const float before = rmsDb (x, (int) sr);
        dsp.process (x, s);
        const float change = rmsDb (x, (int) sr) - before;
        r.check (std::abs (tone) < 4.0f && std::abs (change) < 3.0f,
                 "Standardwerte: 1 kHz " + fmt (tone, 1) + " dB (Referenz +1,8), Rauschen " + fmt (change, 1) + " dB (vorher -16 dB)");
    }

    // Lows / Highs: Bass und Luft unverändert durch, abgeschaltet deutlich weg
    {
        auto on = make (0), off = make (0);
        off.lows = off.highs = false;
        const auto lowOn = measureDb (on, 40.0), lowOff = measureDb (off, 40.0);
        const auto highOn = measureDb (on, 14000.0), highOff = measureDb (off, 14000.0);
        r.check (std::abs (lowOn) < 1.0f && lowOff < -20.0f && std::abs (highOn) < 1.0f && highOff < -20.0f,
                 "Lows 40 Hz an/aus: " + fmt (lowOn, 1) + " / " + fmt (lowOff, 1) + " dB; Highs 14 kHz an/aus: " + fmt (highOn, 1) + " / " + fmt (highOff, 1) + " dB");
    }

    // Keine Kerben: mit Lows/Highs fällt der Frequenzgang über alle Vokale, Morphs und Resonanzen nirgends
    // unter das Grund-Tal (früher, mit parallelen Bandpässen, löschten sich Nachbarn bis -30 dB aus)
    {
        double worst = 0.0;
        for (int v = 0; v < FormantFilterDsp::numVowels; ++v)
            for (float morph : { 0.0f, 0.5f })
                for (float res : { 0.0f, 0.3f, 1.0f })
                {
                    const auto s = make (v, morph, res);
                    for (double hz = 30.0; hz <= 18000.0; hz *= 1.005)
                        worst = juce::jmin (worst, FormantFilterDsp::responseDb (s, hz, sr));
                }
        r.check (worst > FormantFilterDsp::valleyDb - 1.0,
                 "Keine Kerben: tiefster Punkt 30 Hz - 18 kHz " + fmt ((float) worst, 1) + " dB (Tal " + fmt ((float) FormantFilterDsp::valleyDb, 0) + " dB)");
    }

    // Stabil: Resonanz 100 %, lautes Rauschen, alle Vokale durchfahren
    {
        FormantFilterDsp dsp;
        dsp.prepare (sr, 512, 2);
        auto x = noise (5.0, sr, 1.0f);
        for (int start = 0, block = 0; start < x.getNumSamples(); start += 256, ++block)
        {
            juce::AudioBuffer<float> view (x.getArrayOfWritePointers(), 2, start, juce::jmin (256, x.getNumSamples() - start));
            dsp.process (view, make ((block / 30) % 5, (float) (block % 30) / 30.0f, 1.0f));
        }
        r.check (allFinite (x) && peak (x) < 4.0f, "Resonanz 100 %, Rauschen 0 dBFS, Vokale durchfahren: Spitze " + fmt (peak (x), 2) + ", keine ungültigen Werte");
    }

    // Latenz 0, Mix 0
    {
        const auto s = make (0);
        auto dsp = preparedWith (s);
        auto x = impulse (4096, 200);
        dsp.process (x, s);
        r.check (peak (x, 0, 200) == 0.0f && std::abs (x.getSample (0, 200)) > 0.001f, "Latenz 0: Antwort beginnt im Impuls-Sample");

        const auto s0 = make (2, 0.4f, 0.9f, 0.0f);
        auto dsp0 = preparedWith (s0);
        auto n = noise (0.5, sr, 0.5f);
        auto ref = n;
        dsp0.process (n, s0);
        float diff = 0.0f;
        for (int i = 0; i < n.getNumSamples(); ++i)
            diff = juce::jmax (diff, std::abs (n.getSample (0, i) - ref.getSample (0, i)));
        r.check (diff < 1.0e-6f, "Mix 0 %: Signal unverändert");
    }

    // Vokal, Morph, Resonanz, Mix umschalten: kein Sprung
    {
        FormantFilterDsp dsp;
        dsp.prepare (sr, 512, 2);
        auto x = sine (110.0, 4.0, sr, 0.5f);
        for (int start = 0, block = 0; start < x.getNumSamples(); start += 256, ++block)
        {
            FormantFilterDsp::Settings s;
            s.vowel = (block / 10) % 5;
            s.morph = (block / 7) % 2 == 0 ? 0.0f : 0.8f;
            s.resonance = (block / 13) % 2 == 0 ? 0.2f : 0.9f;
            s.mix = (block / 9) % 2 == 0 ? 1.0f : 0.5f;
            s.lows = (block / 11) % 2 == 0;
            s.highs = (block / 6) % 2 == 0;
            juce::AudioBuffer<float> view (x.getArrayOfWritePointers(), 2, start, juce::jmin (256, x.getNumSamples() - start));
            dsp.process (view, s);
        }
        r.check (maxStep (x) < 0.08f && allFinite (x), "Vokal/Morph/Resonanz/Mix umschalten ohne Sprung (größter Schritt " + fmt (maxStep (x), 4) + ")");
    }

    // Mono, 96 kHz, Stille
    {
        FormantFilterDsp mono;
        mono.prepare (96000.0, 512, 1);
        auto m = sine (650.0, 1.0, 96000.0, 0.25f, 1);
        const auto s = make (0);
        mono.process (m, s);
        const auto db = toDb (magnitudeAt (m, 650.0, 96000.0, 0, 48000, 48000) / 0.25f);
        const auto expect = (float) FormantFilterDsp::responseDb (s, 650.0, 96000.0);
        r.check (near (db, expect, 0.1f), "Mono, 96 kHz: F1 " + fmt (db) + " dB (Anzeige " + fmt (expect) + ")");

        auto dsp = preparedWith (s);
        auto quiet = silence (0.5, sr);
        dsp.process (quiet, s);
        r.check (peak (quiet) == 0.0f, "Stille bleibt still");
    }

    return r.finish();
}
