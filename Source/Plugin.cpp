#include "PbPlugin.h"
#include "FormantFilterDsp.h"
#include "PbDisplays.h"

using namespace juce;

/** FH Formant Filter: Vokal (A-U), Morph, Resonanz, Mix, Lows, Highs - ohne Latenz. */
class FormantFilterProcessor : public pb::Processor
{
public:
    FormantFilterProcessor() : pb::Processor (createLayout()) {}

    static pb::Layout createLayout()
    {
        pb::Layout layout;
        layout.add (pb::choiceParam ("vowel", "param.vowel", vowelNames(), 0));
        layout.add (pb::percentParam ("morph", "param.morph", 0.0f));
        layout.add (pb::percentParam ("resonance", "param.resonance", 0.3f));
        layout.add (pb::percentParam ("mix", "param.mix", 1.0f));
        layout.add (pb::boolParam ("lows", "param.lows", true));
        layout.add (pb::boolParam ("highs", "param.highs", true));
        return layout;
    }

    static StringArray vowelNames() { return { "A", "E", "I", "O", "U" }; }

    StringArray getEditorParameters() const override { return { "vowel", "morph", "resonance", "mix", "lows", "highs" }; }
    Point<int> getEditorSize() const override { return { 700, 380 }; }

    // 6.8: Vokal als Tastenfeld ohne Werteanzeige (der Vokal steht schon in der Anzeige)
    pb::ControlStyle getControlStyle (const String& id) const override
    {
        pb::ControlStyle s;
        if (id == "vowel")
            s.noReadout = true;
        return s;
    }

    // Werks-Presets: je Kategorie von sanft bis extrem. Nur Abweichungen vom Standard
    // (Vokal A, Morph 0 %, Resonanz 30 %, Mix 100 %, Lows an, Highs an).
    // Vokal: 0 A, 1 E, 2 I, 3 O, 4 U
    std::vector<pb::Preset> getFactoryPresets() const override
    {
        return {
            { "Dezent", "Leichte Farbe",              { { "vowel", 0 }, { "resonance", 15 }, { "mix", 40 } } },
            { "Dezent", "Nasal",                      { { "vowel", 1 }, { "morph", 50 }, { "resonance", 25 }, { "mix", 50 } } },

            { "Vokale", "Offenes A",                  { { "vowel", 0 }, { "resonance", 45 } } },
            { "Vokale", "Helles I",                   { { "vowel", 2 }, { "resonance", 45 } } },
            { "Vokale", "Rundes O",                   { { "vowel", 3 }, { "resonance", 45 } } },
            { "Vokale", "Dunkles U",                  { { "vowel", 4 }, { "resonance", 50 } } },

            { "Synth", "Sprechender Bass",            { { "vowel", 3 }, { "morph", 50 }, { "resonance", 60 }, { "highs", 0 } } },
            { "Synth", "Lead mit Stimme",             { { "vowel", 1 }, { "morph", 30 }, { "resonance", 70 }, { "lows", 0 } } },

            { "Kreativ", "Chor im Schrank",           { { "vowel", 3 }, { "morph", 70 }, { "resonance", 80 }, { "highs", 0 } } },
            { "Kreativ", "Pfeifender Vokal",      { { "vowel", 2 }, { "morph", 20 }, { "resonance", 100 } } },
        };
    }
    std::unique_ptr<Component> createDisplay() override;

    void prepareDsp (double newSampleRate, int maxBlockSize, int numChannels) override
    {
        dsp.prepare (newSampleRate, maxBlockSize, numChannels);
    }

    void resetDsp() override { dsp.reset(); }

    void processDsp (AudioBuffer<float>& buffer) override { dsp.process (buffer, settings()); }

    FormantFilterDsp::Settings settings() const
    {
        FormantFilterDsp::Settings s;
        s.vowel = jlimit (0, 4, roundToInt (param ("vowel")));
        s.morph = param ("morph");
        s.resonance = param ("resonance");
        s.mix = param ("mix");
        s.lows = param ("lows") > 0.5f;
        s.highs = param ("highs") > 0.5f;
        return s;
    }

    double displayRate() const { return jmax (44100.0, getProcessingSampleRate()); }

private:
    FormantFilterDsp dsp;
};

/** Anzeige: Frequenzgang - zugleich ein XY-Feld. Waagerecht ziehen wählt den Vokal (A .. U, dazwischen Morph),
    senkrecht die Resonanz (oben = schmal). Doppelklick setzt auf A / 30 % zurück. */
class FormantPad : public Component, private Timer, private pb::i18n::Listener
{
public:
    explicit FormantPad (FormantFilterProcessor& p)
        : processor (p),
          vowel (*p.params.getParameter ("vowel"), [this] (float) { repaint(); }, nullptr),
          morph (*p.params.getParameter ("morph"), [this] (float) { repaint(); }, nullptr),
          resonance (*p.params.getParameter ("resonance"), [this] (float) { repaint(); }, nullptr),
          response ([&p] { const auto s = p.settings(); return String (s.vowel) + "/" + String (s.morph) + "/" + String (s.resonance) + "/"
                                                          + String (s.mix) + "/" + String ((int) s.lows) + String ((int) s.highs) + "/" + String (p.displayRate()); },
                    [&p] (double hz) { return FormantFilterDsp::responseDb (p.settings(), hz, p.displayRate()); },
                    -36.0f, 24.0f, 12.0f)
    {
        response.overlay = [this] (Graphics& g, Rectangle<float>, const ds::AluTheme& t, Colour pc) { paintPad (g, t, pc); };
        addAndMakeVisible (response);
        vowel.sendInitialUpdate();
        morph.sendInitialUpdate();
        resonance.sendInitialUpdate();
        setMouseCursor (MouseCursor::CrosshairCursor);
        languageChanged();
        startTimerHz (30);
    }

    void resized() override { response.setBounds (getLocalBounds()); }

    /** Barrierefreiheit: Titel und Beschreibung in der aktuellen Sprache. */
    void languageChanged() override
    {
        setTitle (pb::tr ("pad.title"));
        setDescription (pb::tr ("pad.description"));
    }

    /** XY-Feld über der Kurve (in der Mulde, unter Innenschatten und Glas): Vokale oben, Griff. */
    void paintPad (Graphics& g, const ds::AluTheme& t, Colour pc)
    {
        const auto pad = padArea();
        const auto s = processor.settings();
        const float pos = jlimit (0.0f, 4.0f, (float) FormantFilterDsp::positionFor (s));

        // Vokale oben als Beschriftung, der nächste in pc
        const auto names = FormantFilterProcessor::vowelNames();
        for (int v = 0; v < 5; ++v)
        {
            const float x = xFor ((float) v);
            const bool near = std::abs (pos - (float) v) < 0.5f;
            g.setFont (ds::alu::font (13.0f, near ? ds::Weight::extraBold : ds::Weight::semiBold));
            g.setColour (near ? pc : t.scale);
            g.drawText (names[v], Rectangle<float> (x - 12.0f, pad.getY() - 2.0f, 24.0f, 18.0f), Justification::centred);
            if (near)   // aktiver Vokal unterstrichen (7a)
                g.fillRoundedRectangle (Rectangle<float> (x - 6.0f, pad.getY() + 16.0f, 12.0f, 2.0f), 1.0f);
        }

        ds::alu::drawHandle (g, { xFor (pos), yFor (s.resonance) }, pc, t);
    }

    void mouseDown (const MouseEvent& e) override
    {
        vowel.beginGesture();
        morph.beginGesture();
        resonance.beginGesture();
        apply (e.position);
    }

    void mouseDrag (const MouseEvent& e) override { apply (e.position); }

    void mouseUp (const MouseEvent&) override
    {
        vowel.endGesture();
        morph.endGesture();
        resonance.endGesture();
    }

    void mouseDoubleClick (const MouseEvent&) override
    {
        vowel.setValueAsCompleteGesture (0.0f);
        morph.setValueAsCompleteGesture (0.0f);
        resonance.setValueAsCompleteGesture (0.3f);
    }

private:
    Rectangle<float> padArea() const
    {
        auto plot = getLocalBounds().toFloat().reduced (12.0f, 10.0f);
        plot.removeFromBottom (14.0f);
        return plot.reduced (24.0f, 8.0f);
    }

    float xFor (float pos) const { const auto a = padArea(); return a.getX() + a.getWidth() * pos / 4.0f; }
    float yFor (float res) const { const auto a = padArea().withTrimmedTop (16.0f); return a.getBottom() - a.getHeight() * jlimit (0.0f, 1.0f, res); }

    void apply (Point<float> p)
    {
        const auto a = padArea();
        const float pos = jlimit (0.0f, 4.0f, 4.0f * (p.x - a.getX()) / a.getWidth());
        int v = jmin (4, (int) std::floor (pos));
        float m = pos - (float) v;
        if (v == 4)
            m = 0.0f;
        const auto ra = a.withTrimmedTop (16.0f);
        const float res = jlimit (0.0f, 1.0f, (ra.getBottom() - p.y) / ra.getHeight());
        vowel.setValueAsPartOfGesture ((float) v);
        morph.setValueAsPartOfGesture (m);
        resonance.setValueAsPartOfGesture (res);
    }

    void timerCallback() override
    {
        const auto s = processor.settings();
        const auto key = String (s.vowel) + "/" + String (s.morph) + "/" + String (s.resonance);
        if (key != lastKey)
        {
            lastKey = key;
            repaint();
        }
    }

    FormantFilterProcessor& processor;
    ParameterAttachment vowel, morph, resonance;
    pb::ResponseDisplay response;
    String lastKey;
};

std::unique_ptr<Component> FormantFilterProcessor::createDisplay() { return std::make_unique<FormantPad> (*this); }

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new FormantFilterProcessor(); }
