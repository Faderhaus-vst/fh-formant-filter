// FH Formant Filter: Wörterbuch Englisch/Deutsch (Schlüssel, Englisch, Deutsch). Anleitung: FH Kit\I18N.md.
// Preset-Namen: Schlüssel = bisheriger deutscher Name (steht so in gespeicherten Projekten), nie ändern.
#include "PbI18n.h"

const pb::i18n::Table& pb::i18n::pluginStrings()
{
    static const Table table {
        // Parameter (Vokale A E I O U in beiden Sprachen gleich)
        { "param.vowel",     "Vowel",     "Vokal" },
        { "param.morph",     "Morph",     "Morph" },
        { "param.resonance", "Resonance", "Resonanz" },
        { "param.mix",       "Mix",       "Mix" },
        { "param.lows",      "Lows",      "Lows" },
        { "param.highs",     "Highs",     "Highs" },

        // Anzeige (Barrierefreiheit des XY-Felds)
        { "pad.title",       "Vowel and resonance",  "Vokal und Resonanz" },
        { "pad.description", "Horizontal: vowel A to U, vertical: resonance",
                             "Waagerecht: Vokal A bis U, senkrecht: Resonanz" },

        // Preset-Kategorien (Dezent, Kreativ aus dem Kit)
        { "Vokale",           "Vowels",           "Vokale" },

        // Werks-Presets
        { "Leichte Farbe",    "Light Color",      "Leichte Farbe" },
        { "Nasal",            "Nasal",            "Nasal" },
        { "Offenes A",        "Open A",           "Offenes A" },
        { "Helles I",         "Bright I",         "Helles I" },
        { "Rundes O",         "Round O",          "Rundes O" },
        { "Dunkles U",        "Dark U",           "Dunkles U" },
        { "Sprechender Bass", "Talking Bass",     "Sprechender Bass" },
        { "Lead mit Stimme",  "Lead with Voice",  "Lead mit Stimme" },
        { "Chor im Schrank",  "Choir in a Closet", "Chor im Schrank" },
        { "Pfeifender Vokal", "Whistling Vowel",  "Pfeifender Vokal" },
    };
    return table;
}
