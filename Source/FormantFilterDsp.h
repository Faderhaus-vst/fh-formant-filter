#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include "Svf.h"

/** DSP von FH Formant Filter: Formanten eines Vokals als Filterkette, ohne Latenz.
    Vokal A, E, I, O, U; Morph gleitet stufenlos zum nächsten Vokal (U -> A). Frequenzen werden logarithmisch,
    Pegel in dB, Bandbreiten linear überblendet - jede Zwischenstellung ist ein gültiger Vokal-Übergang.

    Aufbau (alles in Reihe, darum keine Auslöschung zwischen den Formanten):
      Grund-Tal 'valleyDb' -> fünf Glocken auf den Formanten (Spitze = formantGainDb + Tabellenpegel)
      -> Lows: Low-Shelf hebt den Bereich unter F1 wieder auf 0 dB (aus: Hochpass 12 dB/Okt dort)
      -> Highs: High-Shelf hebt den Bereich über F5 wieder auf 0 dB (aus: Tiefpass 12 dB/Okt dort).
    Resonanz macht die Formanten schmaler (Bandbreite x4 .. x1/4). */
class FormantFilterDsp
{
public:
    static constexpr int numVowels = 5, numFormants = 5;
    static constexpr double valleyDb = -18.0;      // Pegel zwischen den Formanten
    static constexpr double formantGainDb = 9.0;   // Spitze des lautesten Formanten
    static constexpr double lowsFactor = 0.6, highsFactor = 1.4;   // Grenze relativ zu F1 bzw. F5

    struct Settings
    {
        int vowel = 0;            // 0..4 = A, E, I, O, U
        float morph = 0.0f;       // 0..1 Richtung nächster Vokal
        float resonance = 0.3f;   // 0..1
        float mix = 1.0f;         // 0..1
        bool lows = true;         // Bereich unter F1 durchlassen
        bool highs = true;        // Bereich über F5 durchlassen
    };

    struct Formant { double hz, gainDb, bandwidthHz; };

    void prepare (double sampleRate, int maxBlockSize, int numChannels);
    void reset();

    void process (juce::AudioBuffer<float>&, const Settings&);

    /** Formant i an der Stelle 'position' (0..5, 5 = wieder A). */
    static Formant formantAt (double position, int i);

    /** Exakter Frequenzgang in dB (inkl. Lows/Highs und Mix) - für Anzeige und Test. */
    static double responseDb (const Settings&, double hz, double sampleRate);

    /** Bandbreiten-Faktor für eine Resonanz-Stellung. */
    static double bandwidthScale (double resonance) { return 4.0 * std::pow (1.0 / 16.0, juce::jlimit (0.0, 1.0, resonance)); }

    static double positionFor (const Settings& s) { return juce::jlimit (0, numVowels - 1, s.vowel) + juce::jlimit (0.0f, 1.0f, s.morph); }

private:
    /** Die neun Filter einer Stellung: 5 Glocken, Low-Shelf, Hochpass, High-Shelf, Tiefpass. */
    struct Chain { Svf peaks[numFormants], lowShelf, highpass, highShelf, lowpass; };
    static void setChain (Chain&, double position, double resonance, double sampleRate);

    void configure (double position, double resonance);

    double sampleRate = 44100.0;
    Chain chains[2];
    bool fresh = true;
    juce::SmoothedValue<float> position { 0.0f }, resonance { 0.3f }, mix { 1.0f }, lowsAmount { 1.0f }, highsAmount { 1.0f };
};
