#include "Settings.h"
#include <algorithm>
#include <juce_audio_utils/juce_audio_utils.h>
#include "DialScales.h"
#include "ModuleComponent.h"
#include "PatchCanvas.h"
#include "Look.h"
#include "Engine/ModuleFactory.h"

using namespace juce;

// ---------------------------------------------------------------------------
// Oszilloskop-Anzeige
// ---------------------------------------------------------------------------
/** Wellenform-Anzeige des Samplers mit Start-, End- und Loop-Markierung sowie den Datei-Tasten. */
class ModuleComponent::SamplerView : public Component, private Timer
{
public:
    SamplerView (mod::SamplerModule& m, PatchCanvas& c) : sampler (m), canvas (c), moduleId (m.id)
    {
        setInterceptsMouseClicks (false, true);
        for (auto* b : { &load, &save, &exportButton })
            addAndMakeVisible (*b);
        load.onClick = [this] { openFile(); };
        save.onClick = [this] { saveFile (false); };
        exportButton.onClick = [this] { saveFile (true); };
        startTimerHz (30);
    }

    void resized() override
    {
        // Positionen in Panel-Koordinaten (die Komponente deckt das ganze Modul ab)
        load.setBounds (141, 82, 37, 20);
        save.setBounds (179, 82, 37, 20);
        exportButton.setBounds (218, 82, 42, 20);
    }

    void paint (Graphics& g) override
    {
        const Rectangle<float> b (347.0f, 76.0f, 203.0f, 101.0f);
        g.setColour (Colour (0xff23261f));
        g.fillRoundedRectangle (b.expanded (3.0f), 4.0f);
        g.setColour (Colour (0xff8d9483));
        g.fillRect (b);

        std::array<float, 101> peaks {};
        float start = 0, end = 1, loop = 0, play = -1;
        bool recording = false;
        sampler.getView (peaks.data(), (int) peaks.size(), start, end, loop, play, recording);

        g.setColour (Colour (0xff1c2416));
        for (int i = 0; i < (int) peaks.size(); ++i)
        {
            const float h = jlimit (0.5f, b.getHeight() * 0.48f, peaks[(size_t) i] * b.getHeight() * 0.48f);
            g.fillRect (b.getX() + 2.0f * (float) i, b.getCentreY() - h, 1.6f, 2.0f * h);
        }

        auto marker = [&] (float x, Colour c)
        {
            if (x < 0.0f || x > 1.0f) return;
            g.setColour (c);
            g.fillRect (b.getX() + x * (b.getWidth() - 1.5f), b.getY(), 1.5f, b.getHeight());
        };
        marker (start, Colour (0xff1d6b2a));
        marker (end, Colour (0xffa02828));
        marker (loop, Colour (0xff2448a8));
        marker (play, Colours::white);

        if (recording)
        {
            g.setColour (Colour (0xffd8303c));
            g.fillEllipse (b.getRight() - 14.0f, b.getY() + 5.0f, 9.0f, 9.0f);
        }
    }

private:
    void timerCallback() override { repaint (340, 70, 218, 114); }

    static mod::SamplerModule* find (PatchCanvas* c, int id)
    {
        return c == nullptr ? nullptr : dynamic_cast<mod::SamplerModule*> (c->getProcessor().getPatch().getModule (id));
    }

    void openFile()
    {
        chooser = std::make_unique<FileChooser> ("Sample laden", File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg");
        Component::SafePointer<PatchCanvas> safe (&canvas);
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
                              [safe, id = moduleId] (const FileChooser& fc)
        {
            auto* m = find (safe.getComponent(), id);
            if (m == nullptr || fc.getResult() == File()) return;

            AudioFormatManager formats;
            formats.registerBasicFormats();
            std::unique_ptr<AudioFormatReader> reader (formats.createReaderFor (fc.getResult()));
            if (reader == nullptr || reader->lengthInSamples <= 0)
            {
                NativeMessageBox::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Sample laden",
                                                       "Die Datei konnte nicht gelesen werden.");
                return;
            }
            const int n = (int) jmin (reader->lengthInSamples, (int64) mod::SamplerModule::kMaxFrames);
            AudioBuffer<float> data (2, n);
            reader->read (&data, 0, n, 0, true, true);
            m->setSample (data, reader->sampleRate);
        });
    }

    void saveFile (bool regionOnly)
    {
        chooser = std::make_unique<FileChooser> (regionOnly ? "Ausschnitt exportieren" : "Sample speichern",
                                                 File(), "*.wav");
        Component::SafePointer<PatchCanvas> safe (&canvas);
        chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting,
                              [safe, id = moduleId, regionOnly] (const FileChooser& fc)
        {
            auto* m = find (safe.getComponent(), id);
            if (m == nullptr || fc.getResult() == File()) return;

            AudioBuffer<float> data;
            double rate = 48000.0;
            if (! m->copySample (data, rate, regionOnly)) return;

            const auto file = fc.getResult().withFileExtension ("wav");
            file.deleteFile();
            std::unique_ptr<OutputStream> stream (file.createOutputStream());
            if (stream == nullptr) return;
            WavAudioFormat wav;
            if (auto writer = wav.createWriterFor (stream, AudioFormatWriterOptions().withSampleRate (rate)
                                                               .withNumChannels (2).withBitsPerSample (24)))
                writer->writeFromAudioSampleBuffer (data, 0, data.getNumSamples());
        });
    }

    mod::SamplerModule& sampler;
    PatchCanvas& canvas;
    const int moduleId;
    TextButton load { "Load" }, save { "Save" }, exportButton { "Export" };
    std::unique_ptr<FileChooser> chooser;
};

/** Drehregler/Fader mit Rechtsklick-Menue: Wert eintippen oder zuruecksetzen. */
/** Kippschalter, die nur auf die erlaubten Maustasten reagieren. */
class ParamToggle : public ToggleButton
{
public:
    using ToggleButton::ToggleButton;
    void mouseDown (const MouseEvent& e) override { ignore = ui::blocksParameter (e); if (! ignore) ToggleButton::mouseDown (e); }
    void mouseDrag (const MouseEvent& e) override { if (! ignore) ToggleButton::mouseDrag (e); }
    void mouseUp (const MouseEvent& e) override { if (! ignore) ToggleButton::mouseUp (e); }

private:
    bool ignore = false;
};

class KnobSlider : public Slider
{
public:
    using Slider::Slider;

    String getTooltip() override { return getName() + ": " + getTextFromValue (getValue()); }

    void mouseDown (const MouseEvent& e) override
    {
        const bool leftOnly = ui::Settings::get().leftOnly;
        // nur links: Alt+Klick oeffnet die Werteingabe; sonst wie gewohnt per Rechtsklick
        const bool wantsMenu = leftOnly ? e.mods.isLeftButtonDown() && e.mods.isAltDown() : e.mods.isPopupMenu();
        menuClick = false;
        if (! wantsMenu && ui::blocksParameter (e))
        {
            menuClick = true;   // Drag und Loslassen ebenfalls ignorieren
            return;
        }
        if (! wantsMenu)
        {
            // mit Shift fuenfmal feiner
            if (normalSensitivity == 0) normalSensitivity = getMouseDragSensitivity();
            setMouseDragSensitivity (e.mods.isShiftDown() ? normalSensitivity * 5 : normalSensitivity);
            Slider::mouseDown (e);
            return;
        }
        menuClick = true;
        PopupMenu m;
        m.addItem (1, "Wert eingeben...");
        m.addItem (2, "Standardwert");
        SafePointer<KnobSlider> safe (this);
        m.showMenuAsync (PopupMenu::Options(), [safe] (int result)
        {
            if (safe == nullptr) return;
            if (result == 1) safe->askValue();
            else if (result == 2) safe->setValue (safe->getDoubleClickReturnValue(), sendNotificationSync);
        });
    }
    void mouseDoubleClick (const MouseEvent& e) override { if (! ui::blocksParameter (e)) Slider::mouseDoubleClick (e); }
    // Strg/Cmd (Zoom) und Shift (seitlich scrollen) gehoeren der Ansicht, nicht dem Regler
    void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) override
    {
        if (ui::Settings::get().leftOnly || e.mods.isCtrlDown() || e.mods.isCommandDown() || e.mods.isShiftDown())
            Component::mouseWheelMove (e, w);
        else
            Slider::mouseWheelMove (e, w);
    }
    void mouseDrag (const MouseEvent& e) override { if (! menuClick) Slider::mouseDrag (e); }
    void mouseUp (const MouseEvent& e) override { if (menuClick) menuClick = false; else Slider::mouseUp (e); }

private:
    void askValue()
    {
        auto* w = new AlertWindow ("Wert eingeben",
                                   String (getMinimum(), 3) + " bis " + String (getMaximum(), 3), MessageBoxIconType::NoIcon);
        w->addTextEditor ("v", String (getValue(), 3));
        w->addButton ("OK", 1, KeyPress (KeyPress::returnKey));
        w->addButton ("Abbrechen", 0, KeyPress (KeyPress::escapeKey));
        SafePointer<KnobSlider> safe (this);
        w->enterModalState (true, ModalCallbackFunction::create ([safe, w] (int result)
        {
            const auto text = w->getTextEditorContents ("v").trim().replaceCharacter (',', '.');
            if (result == 1 && safe != nullptr && text.containsAnyOf ("0123456789"))
                safe->setValue (text.getDoubleValue(), sendNotificationSync);
        }), true);
    }

    bool menuClick = false;
    int normalSensitivity = 0;
};

/** Bewegliche Teile der Frontplatte: Zeichenanzeige und geschaltete LEDs. */
class ModuleComponent::PanelDisplay : public Component, private Timer
{
public:
    PanelDisplay (mod::Module& m, const mod::PanelLayout& l) : module (m), layout (l)
    {
        setInterceptsMouseClicks (false, false);
        startTimerHz (15);
    }

    void paint (Graphics& g) override
    {
        for (const auto& d : layout.dots)
        {
            if (d.param.isNotEmpty() && stateOf (d.param) == d.value)
            {
                ui::drawLed (g, { d.x, d.y }, d.r, Colour (d.colour), 1.0f);
            }
        }
        for (const auto& s : layout.displays)
        {
            const Rectangle<float> r ((float) s.x, (float) s.y, (float) s.w, (float) s.h);
            g.setGradientFill (ColourGradient (Colour (0xff1b1c1f), r.getX(), r.getY(), Colour (0xffb6b8bd), r.getX(), r.getBottom(), false));
            g.fillRoundedRectangle (r.expanded (2.0f), 5.0f);
            g.setGradientFill (ColourGradient (Colour (0xff1e241e), r.getX(), r.getY(), Colour (0xff343b34), r.getX(), r.getBottom(), false));
            g.fillRoundedRectangle (r, 3.0f);
            g.setColour (Colour (0xffb8ff9a));
            const String shown = module.displayText();
            const int rows = 1 + (int) std::count (shown.toRawUTF8(), shown.toRawUTF8() + shown.getNumBytesAsUTF8(), '\n');
            g.setFont (FontOptions (Font::getDefaultMonospacedFontName(), r.getHeight() * (rows > 1 ? 0.8f : 0.62f) / (float) rows, Font::bold));
            g.drawFittedText (shown, r.reduced (4.0f, 2.0f).toNearestInt(), Justification::centred, rows, 0.5f);
            g.setColour (Colours::black.withAlpha (0.14f));               // Zeilenraster
            for (float y = r.getY() + 1.0f; y < r.getBottom(); y += 2.0f) g.fillRect (r.getX(), y, r.getWidth(), 0.6f);
            Path glare;                                                  // Spiegelung im Glas
            glare.addQuadrilateral (r.getX(), r.getY(), r.getX() + r.getWidth() * 0.6f, r.getY(),
                                    r.getX() + r.getWidth() * 0.3f, r.getBottom(), r.getX(), r.getBottom());
            g.setColour (Colours::white.withAlpha (0.06f));
            g.fillPath (glare);
        }
    }

private:
    int stateOf (const String& key) const
    {
        if (key.startsWithChar ('@')) return module.panelState (key);
        const int i = module.findParam (key);
        return i >= 0 ? roundToInt (module.getParam (i)) : -1000;
    }

    String signature() const
    {
        String s = module.displayText();
        for (const auto& d : layout.dots)
            if (d.param.isNotEmpty())
                s << stateOf (d.param) << ",";
        return s;
    }

    void timerCallback() override
    {
        if (const auto now = signature(); now != last) { last = now; repaint(); }
    }

    mod::Module& module;
    const mod::PanelLayout& layout;
    String last;
};

/** Kleine Leuchten an den Ausgangsbuchsen: gruen bei positivem, rot bei negativem Signal. */
class ModuleComponent::SignalLeds : public Component, private Timer
{
public:
    SignalLeds (mod::Module& m, std::vector<Point<float>> positions) : module (m), pos (std::move (positions))
    {
        setInterceptsMouseClicks (false, false);
        state.assign (pos.size(), 0);
        startTimerHz (20);
    }

    void paint (Graphics& g) override
    {
        for (size_t i = 0; i < pos.size(); ++i)
        {
            const auto r = ledArea (i);
            const int v = state[i];
            const auto colour = v > 0 ? Colour (0xff48e060) : Colour (0xffff5040);
            ui::drawLed (g, r.getCentre(), r.getWidth() * 0.5f, colour, v != 0 ? jmin (1.0f, 0.35f + 0.33f * (float) std::abs (v)) : 0.0f);
        }
    }

private:
    Rectangle<float> ledArea (size_t i) const { return { pos[i].x + 6.5f, pos[i].y - 11.5f, 5.0f, 5.0f }; }

    void timerCallback() override
    {
        for (size_t i = 0; i < pos.size(); ++i)
        {
            // Anzeige liest ohne Sperre mit; ein veralteter Wert ist hier unkritisch
            float peak = 0.0f;
            for (float x : module.getOutputBuffer ((int) i))
                if (std::abs (x) > std::abs (peak)) peak = x;
            int level = std::abs (peak) < 0.02f ? 0 : jlimit (1, 3, (int) std::ceil (std::abs (peak) * 3.0f));
            if (peak < 0.0f) level = -level;
            if (level != state[i]) { state[i] = level; repaint (ledArea (i).getSmallestIntegerContainer()); }
        }
    }

    mod::Module& module;
    std::vector<Point<float>> pos;
    std::vector<int> state;
};

class ModuleComponent::ScopeView : public Component, private Timer
{
public:
    explicit ScopeView (mod::ScopeModule& s) : scope (s) { startTimerHz (30); }

    void paint (Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        g.setColour (Colour (0xff0b0b0e));
        g.fillRoundedRectangle (b, 3.0f);
        g.setColour (Colour (0xff3a3d42));
        g.drawHorizontalLine ((int) b.getCentreY(), b.getX(), b.getRight());

        std::array<float, mod::ScopeModule::kPoints> data {};
        scope.copyDisplay (data.data());

        Path path;
        for (int i = 0; i < mod::ScopeModule::kPoints; ++i)
        {
            const float x = b.getX() + b.getWidth() * (float) i / (float) (mod::ScopeModule::kPoints - 1);
            const float v = jlimit (-1.2f, 1.2f, data[(size_t) i]);
            const float y = b.getCentreY() - v * b.getHeight() * 0.42f;
            if (i == 0) path.startNewSubPath (x, y); else path.lineTo (x, y);
        }
        g.setColour (Colour (0xffe03a4e));
        g.strokePath (path, PathStrokeType (1.4f));
    }

private:
    void timerCallback() override { repaint(); }

    mod::ScopeModule& scope;
};

// ---------------------------------------------------------------------------
ModuleComponent::ModuleComponent (PatchCanvas& owner, mod::Module& m)
    : canvas (owner), module (m)
{
    setBufferedToImage (true);   // die Werkstoffe nur neu zeichnen, wenn sich etwas aendert
    buildControls();

    custom = module.customPanel();
    if (custom != nullptr && custom->widthHp <= 0) custom = nullptr;

    if (custom != nullptr)
        panelW = custom->widthHp * hp;
    else
    {
        panelW = 135;
        while (panelW < 600 && contentHeight (panelW) > moduleHeight)
            panelW += hp;
    }
    layoutControls();
    setSize (panelW, localHeight());
    setRackPosition ({ (int) module.x, (int) module.y });
}

void ModuleComponent::setRackPosition (Point<int> p)
{
    rackPos = p;
    const float s = rackScale();
    if (s == 1.0f)
        setTopLeftPosition (p);
    else
    {
        setTopLeftPosition (0, 0);
        setTransform (AffineTransform::scale (s).translated ((float) p.x, (float) p.y));
    }
}


namespace
{
/** Schalter fuer Auswahllisten: bis 4 Stellungen ein Schiebeschalter, darueber ein Drehschalter. */
class SwitchControl : public juce::Component, public juce::SettableTooltipClient
{
public:
    SwitchControl (juce::ComboBox& model, juce::Colour inkColour, bool lightPanel, int styleId = 0, uint32_t capColour = 0)
        : combo (model), ink (inkColour), light (lightPanel), style (styleId), cap (capColour)
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    juce::String getTooltip() override
    {
        return juce::SettableTooltipClient::getTooltip() + ": " + combo.getText();
    }

    void paint (juce::Graphics& g) override
    {
        const int n = combo.getNumItems();
        if (n < 2) return;
        const int sel = juce::jlimit (0, n - 1, combo.getSelectedItemIndex());
        if (style == 2 || style == 3) { paintLever (g, n, sel, true); return; }
        if (style == 4) { paintLever (g, n, sel, false); return; }
        if (style == 5) { paintSelector (g, n, sel); return; }
        if (style == 6 || style == 7) { paintButton (g, sel); return; }
        if (style == 10) { paintButton (g, 0); return; }
        if (style == 11) { paintTile (g, sel > 0); return; }
        if (style == 12) { paintStepper (g); return; }
        if (n > 4) { paintRotary (g, n, sel); return; }

        const float slotW = slotWidth (n), x0 = leftEdge (n);
        g.setFont (juce::FontOptions (8.5f, juce::Font::bold));
        for (int i = 0; i < n; ++i)
        {
            g.setColour (i == sel ? ink : ink.withAlpha (0.62f));
            g.drawFittedText (combo.getItemText (i).toUpperCase(),
                              juce::Rectangle<int> ((int) (x0 + slotW * (float) i), 0, (int) slotW, 10),
                              juce::Justification::centred, 1, 0.6f);
        }

        const float ty = 13.0f, th = 8.0f;
        const juce::Rectangle<float> track (x0 + slotW * 0.5f - 11.0f, ty, slotW * (float) (n - 1) + 22.0f, th);
        g.setColour (juce::Colour (0xff050506));
        g.fillRoundedRectangle (track, 4.0f);
        g.setColour (juce::Colours::white.withAlpha (light ? 0.5f : 0.2f));
        g.drawRoundedRectangle (track.reduced (0.5f), 4.0f, 1.0f);

        // Hebel
        const float cx = x0 + slotW * ((float) sel + 0.5f);
        const juce::Rectangle<float> cap (cx - 7.0f, ty - 3.0f, 14.0f, th + 6.0f);
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillRoundedRectangle (cap.translated (1.0f, 1.5f), 2.5f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffeeeef2), cap.getX(), cap.getY(),
                                                 juce::Colour (0xff8c8c94), cap.getX(), cap.getBottom(), false));
        g.fillRoundedRectangle (cap, 2.5f);
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.drawRoundedRectangle (cap.reduced (0.5f), 2.5f, 1.0f);
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillRect (cap.getCentreX() - 0.5f, cap.getY() + 2.0f, 1.0f, cap.getHeight() - 4.0f);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const int n = combo.getNumItems();
        dragStart = combo.getSelectedItemIndex();
        dragged = false;
        ignore = ui::blocksParameter (e);
        if (ignore) return;
        if (style == 10)   // Weiterschalt-Taste (Rechtsklick: zurueck)
        {
            if (n > 0) select ((dragStart + (e.mods.isPopupMenu() ? n - 1 : 1)) % n);
        }
        else if (style == 6 || style == 11) select (dragStart > 0 ? 0 : 1);
        else if (style == 12)   // Wahlfeld: linke Haelfte zurueck, rechte weiter
        {
            if (n > 0) select ((dragStart + (e.x < getWidth() / 2 ? n - 1 : 1)) % n);
        }
        else if (style == 7) select (1);
        else if (style == 2 || style == 3 || style == 4) pickLever (e);
        else if (style == 0 && n <= 4) pick (e);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (ignore || style == 6 || style == 7 || style >= 10) return;
        if (style == 2 || style == 3 || style == 4) { pickLever (e); return; }
        if (style == 0 && combo.getNumItems() <= 4) { pick (e); return; }
        const int steps = (e.getDistanceFromDragStartX() - e.getDistanceFromDragStartY()) / 12;
        if (steps != 0) dragged = true;
        select (dragStart + steps);
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        // Klick auf den Drehschalter: eine Stellung weiter (Rechtsklick: zurueck)
        const int n = combo.getNumItems();
        if (ignore) return;
        if (style == 7) { select (0); return; }
        if ((style == 5 || (style == 0 && n > 4)) && ! dragged)
            select ((combo.getSelectedItemIndex() + (e.mods.isPopupMenu() ? n - 1 : 1)) % n);
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        if (ui::Settings::get().leftOnly || e.mods.isCtrlDown() || e.mods.isCommandDown() || e.mods.isShiftDown())
        {
            juce::Component::mouseWheelMove (e, w);
            return;
        }
        if (w.deltaY != 0.0f) select (combo.getSelectedItemIndex() + (w.deltaY > 0.0f ? 1 : -1));
    }

private:
    float slotWidth (int n) const { return juce::jmin (34.0f, (float) getWidth() / (float) n); }
    float leftEdge (int n) const { return ((float) getWidth() - slotWidth (n) * (float) n) * 0.5f; }

    void paintRotary (juce::Graphics& g, int n, int sel)
    {
        const juce::Point<float> c (13.0f, (float) getHeight() * 0.5f);
        const float r = 7.5f;
        auto angleOf = [n] (int i) { return juce::MathConstants<float>::pi * (-0.75f + 1.5f * (float) i / (float) (n - 1)); };

        g.setColour (ink.withAlpha (0.8f));
        for (int i = 0; i < n; ++i)
        {
            const float a = angleOf (i);
            g.fillEllipse (c.x + std::sin (a) * (r + 2.8f) - 0.9f, c.y - std::cos (a) * (r + 2.8f) - 0.9f, 1.8f, 1.8f);
        }
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff4a4a52), c.x - r, c.y - r, juce::Colour (0xff08080a), c.x + r, c.y + r, false));
        g.fillEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);
        const float a = angleOf (sel);
        g.setColour (juce::Colour (0xfff4f4f8));
        g.drawLine (c.x, c.y, c.x + std::sin (a) * r, c.y - std::cos (a) * r, 1.8f);

        g.setColour (ink);
        g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
        g.drawFittedText (combo.getItemText (sel).toUpperCase(), 26, 0, getWidth() - 27, getHeight(),
                          juce::Justification::centredLeft, 1, 0.6f);
    }

    /** Eckige Taste; eingerastet leuchtet sie in ihrer Farbe. */
    void paintTile (juce::Graphics& g, bool on)
    {
        const auto r = getLocalBounds().toFloat().reduced (1.0f);
        const auto lit = cap != 0 ? juce::Colour (cap) : juce::Colour (0xff4f9dff);
        const auto face = on ? lit : juce::Colour (0xff55565c);
        if (on)
        {
            g.setColour (lit.withAlpha (0.3f));
            g.fillRoundedRectangle (r.expanded (1.0f), 3.0f);
        }
        g.setColour (juce::Colour (0xff08080a));
        g.fillRoundedRectangle (r, 2.0f);
        const auto top = r.reduced (1.0f).translated (0.0f, on ? 0.4f : 0.0f);
        g.setGradientFill (juce::ColourGradient (face.brighter (on ? 0.6f : 0.25f), 0.0f, top.getY(), face.darker (0.2f), 0.0f, top.getBottom(), false));
        g.fillRoundedRectangle (top, 1.5f);
        g.setColour (juce::Colours::white.withAlpha (0.22f));
        g.fillRect (top.getX() + 1.0f, top.getY() + 0.5f, top.getWidth() - 2.0f, 0.8f);
    }

    /** Wahlfeld "< NAME >". */
    void paintStepper (juce::Graphics& g)
    {
        const auto b = getLocalBounds();
        g.setFont (juce::FontOptions (8.0f, juce::Font::bold));
        g.setColour (ink.withAlpha (0.55f));
        g.drawText ("<", b.withWidth (8), juce::Justification::centred, false);
        g.drawText (">", b.withLeft (b.getRight() - 8), juce::Justification::centred, false);
        g.setColour (cap != 0 ? juce::Colour (cap) : ink);
        g.drawFittedText (combo.getItemText (combo.getSelectedItemIndex()), b.reduced (8, 0), juce::Justification::centred, 1, 0.7f);
    }

    bool vertical() const { return style == 2 || style == 3; }

    void pickLever (const juce::MouseEvent& e)
    {
        const int n = combo.getNumItems();
        const float len = (float) (vertical() ? getHeight() : getWidth());
        const float pos = (float) (vertical() ? e.y : e.x);
        int idx = juce::roundToInt ((pos - 6.0f) / juce::jmax (1.0f, len - 12.0f) * (float) (n - 1));
        idx = juce::jlimit (0, n - 1, idx);
        select (style == 3 ? n - 1 - idx : idx);
    }

    /** Kippschalter: Sechskantmutter, Gummidichtung und Knebel, der zur gewaehlten Stellung zeigt. */
    void paintLever (juce::Graphics& g, int n, int sel, bool vert)
    {
        const auto b = getLocalBounds().toFloat();
        const auto c = b.getCentre();
        const float nutR = juce::jlimit (6.0f, 9.5f, (vert ? b.getWidth() : b.getHeight()) * 0.55f);
        const int idx = style == 3 ? n - 1 - sel : sel;
        const float t = (float) idx / (float) juce::jmax (1, n - 1) * 2.0f - 1.0f;   // -1 .. 1
        const float reach = juce::jlimit (6.0f, 11.0f, (vert ? b.getHeight() : b.getWidth()) * 0.34f);
        const juce::Point<float> tip = vert ? juce::Point<float> (c.x, c.y + t * reach) : juce::Point<float> (c.x + t * reach, c.y);

        ui::softShadow (g, c, nutR, 1.4f);
        juce::Path nut;
        nut.addPolygon (c, 6, nutR, juce::MathConstants<float>::pi / 6.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffeef0f3), c.x - nutR, c.y - nutR,
                                                 juce::Colour (0xff66686f), c.x + nutR, c.y + nutR, false));
        g.fillPath (nut);
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.strokePath (nut, juce::PathStrokeType (0.7f));
        ui::metalDisc (g, c, nutR * 0.66f, 0xff55575e, 0xffcfd1d6);
        g.setColour (juce::Colour (0xff101013));
        g.fillEllipse (c.x - nutR * 0.48f, c.y - nutR * 0.48f, nutR * 0.96f, nutR * 0.96f);

        const auto base = cap != 0 ? juce::Colour (cap) : juce::Colour (0xffc9ccd2);
        g.setColour (juce::Colours::black.withAlpha (0.4f));
        g.drawLine (c.x + 1.5f, c.y + 2.5f, tip.x + 2.0f, tip.y + 3.0f, nutR * 0.6f);
        g.setGradientFill (juce::ColourGradient (base.brighter (0.6f), tip.x - 3.0f, tip.y - 3.0f, base.darker (0.45f), tip.x + 4.0f, tip.y + 4.0f, false));
        g.drawLine (c.x, c.y, tip.x, tip.y, nutR * 0.55f);
        const float kr = nutR * 0.55f;
        g.fillEllipse (tip.x - kr, tip.y - kr, kr * 2.0f, kr * 2.0f);
        g.setColour (juce::Colours::black.withAlpha (0.4f));
        g.drawEllipse (tip.x - kr, tip.y - kr, kr * 2.0f, kr * 2.0f, 0.6f);
        g.setColour (juce::Colours::white.withAlpha (0.8f));
        g.fillEllipse (tip.x - kr * 0.5f, tip.y - kr * 0.6f, kr * 0.55f, kr * 0.45f);
    }

    void paintSelector (juce::Graphics& g, int n, int sel)
    {
        const auto c = getLocalBounds().toFloat().getCentre();
        const float r = (float) juce::jmin (getWidth(), getHeight()) * 0.5f - 2.5f;
        const float step = juce::jmin (juce::MathConstants<float>::pi * 1.5f / (float) juce::jmax (1, n - 1), juce::MathConstants<float>::pi * 0.25f);
        const float a = step * ((float) sel - (float) (n - 1) * 0.5f);
        ui::softShadow (g, c, r, 1.6f);
        ui::metalDisc (g, c, r, 0xff5a5b63, 0xff060608);
        // geriffelter Rand, dreht sich mit
        for (int i = 0; i < 28; ++i)
        {
            const float ra = a + juce::MathConstants<float>::twoPi * (float) i / 28.0f;
            const juce::Point<float> u (std::sin (ra), -std::cos (ra));
            g.setColour (juce::Colours::black.withAlpha (0.65f));
            g.drawLine (c.x + u.x * r * 0.84f, c.y + u.y * r * 0.84f, c.x + u.x * r * 0.98f, c.y + u.y * r * 0.98f, juce::jmax (0.6f, r * 0.05f));
        }
        ui::metalDisc (g, c, r * 0.82f, 0xff45464d, 0xff121215);
        const float ir = r * 0.55f;
        const auto top = cap != 0 ? juce::Colour (cap) : juce::Colour (0xffb9bcc3);
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.fillEllipse (c.x - ir - 0.8f, c.y - ir - 0.4f, (ir + 0.8f) * 2.0f, (ir + 0.8f) * 2.0f);
        g.setGradientFill (juce::ColourGradient (top.brighter (0.45f), c.x - ir, c.y - ir, top.darker (0.45f), c.x + ir, c.y + ir, false));
        g.fillEllipse (c.x - ir, c.y - ir, ir * 2.0f, ir * 2.0f);
        g.setColour (juce::Colours::white.withAlpha (0.12f));
        for (float rr = ir * 0.3f; rr < ir * 0.95f; rr += 2.0f) g.drawEllipse (c.x - rr, c.y - rr, rr * 2.0f, rr * 2.0f, 0.5f);
        // Zeiger: auf der Kappe dunkel, auf dem Rand hell
        g.setColour (juce::Colour (0xff101014));
        g.drawLine (c.x, c.y, c.x + std::sin (a) * ir, c.y - std::cos (a) * ir, 2.0f);
        g.setColour (juce::Colour (0xfff4f4f8));
        g.drawLine (c.x + std::sin (a) * ir, c.y - std::cos (a) * ir, c.x + std::sin (a) * r, c.y - std::cos (a) * r, 2.0f);
        // ein Punkt je Stellung
        for (int i = 0; i < n && n <= 12; ++i)
        {
            const float pa = step * ((float) i - (float) (n - 1) * 0.5f);
            g.setColour (i == sel ? juce::Colour (0xffffa53d) : juce::Colour (0xff9a9aa2));
            g.fillEllipse (c.x + std::sin (pa) * r * 0.78f - 1.4f, c.y - std::cos (pa) * r * 0.78f - 1.4f, 2.8f, 2.8f);
        }
    }

    void paintButton (juce::Graphics& g, int sel)
    {
        const auto c = getLocalBounds().toFloat().getCentre();
        const float r = (float) juce::jmin (getWidth(), getHeight()) * 0.5f - 2.3f;
        const bool on = sel > 0;
        const auto base = cap != 0 ? juce::Colour (cap) : juce::Colour (0xffd8303c);
        const bool square = base.getBrightness() > 0.85f && base.getSaturation() < 0.2f;
        const auto colour = on ? base.brighter (0.25f) : base.darker (square ? 0.12f : 0.35f);
        // Metallrahmen, Spalt, dann die gewoelbte Kappe; gedrueckt sitzt sie tiefer
        auto shape = [&] (float radius, juce::Point<float> at)
        {
            juce::Path path;
            if (square) path.addRoundedRectangle (at.x - radius, at.y - radius, radius * 2.0f, radius * 2.0f, radius * 0.28f);
            else        path.addEllipse (at.x - radius, at.y - radius, radius * 2.0f, radius * 2.0f);
            return path;
        };
        const float outer = r + 1.2f;
        g.setColour (juce::Colours::black.withAlpha (0.3f));
        g.fillPath (shape (outer, c.translated (0.8f, 1.6f)));
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffd9dbe0), c.x - outer, c.y - outer,
                                                 juce::Colour (0xff4b4d53), c.x + outer, c.y + outer, false));
        g.fillPath (shape (outer, c));
        g.setColour (juce::Colour (0xff0b0b0d));
        g.fillPath (shape (r - 0.6f, c));
        const float ir = r - 2.0f;
        const auto at = c.translated (0.0f, on ? 0.5f : -0.3f);
        g.setGradientFill (juce::ColourGradient (colour.brighter (0.55f), at.x - ir * 0.6f, at.y - ir * 0.7f,
                                                 colour.darker (0.3f), at.x + ir * 0.9f, at.y + ir, true));
        g.fillPath (shape (ir, at));
        g.setColour (juce::Colours::white.withAlpha (0.3f));
        g.fillEllipse (at.x - ir * 0.6f, at.y - ir * 0.75f, ir * 0.85f, ir * 0.45f);
    }

    void pick (const juce::MouseEvent& e)
    {
        const int n = combo.getNumItems();
        select ((int) std::floor (((float) e.x - leftEdge (n)) / slotWidth (n)));
    }

    void select (int idx)
    {
        idx = juce::jlimit (0, combo.getNumItems() - 1, idx);
        if (idx != combo.getSelectedItemIndex())
        {
            combo.setSelectedItemIndex (idx, juce::sendNotification);
            repaint();
        }
    }

    juce::ComboBox& combo;
    bool ignore = false;
    juce::Colour ink;
    bool light;
    int style = 0;
    uint32_t cap = 0;
    int dragStart = 0;
    bool dragged = false;
};
} // namespace

ModuleComponent::~ModuleComponent() = default;

void ModuleComponent::buildControls()
{
    for (int i = 0; i < module.numParams(); ++i)
    {
        const auto& info = module.paramInfo (i);
        ParamControl pc;
        pc.paramIndex = i;

        if (info.type == mod::ParamInfo::Type::Knob)
        {
            pc.slider = std::make_unique<KnobSlider> (Slider::RotaryHorizontalVerticalDrag, Slider::TextBoxBelow);
            auto& s = *pc.slider;
            s.setRange (info.min, info.max, info.step);
            if (info.skewMid > info.min && info.skewMid < info.max)
                s.setSkewFactorFromMidPoint (info.skewMid);
            s.setValue (module.getParam (i), dontSendNotification);
            s.setDoubleClickReturnValue (true, info.def);
            s.setName (info.name);
            s.setTextBoxStyle (Slider::TextBoxBelow, false, cellW, 12);
            s.setColour (Slider::textBoxTextColourId, ui::colours::print);
            s.setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
            s.setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
            s.setColour (Slider::textBoxHighlightColourId, Colour (0xff3d7fc4));
            s.setNumDecimalPlacesToDisplay (info.step >= 1.0f ? 0 : (info.max - info.min >= 200.0f ? 0 : (info.max - info.min >= 20.0f ? 1 : 2)));
            if (info.unit.isNotEmpty()) s.setTextValueSuffix (" " + info.unit);
            s.setRotaryParameters (MathConstants<float>::pi * 1.2f, MathConstants<float>::pi * 2.8f, true);
            s.onValueChange = [this, i, &s] { module.setParam (i, (float) s.getValue()); };
            addAndMakeVisible (s);

            pc.label = std::make_unique<Label> (String(), info.name.toUpperCase());
            pc.label->setJustificationType (Justification::centred);
            pc.label->setColour (Label::textColourId, ui::colours::print);
            pc.label->setInterceptsMouseClicks (false, false);
            addAndMakeVisible (*pc.label);
        }
        else if (info.type == mod::ParamInfo::Type::Choice)
        {
            pc.combo = std::make_unique<ComboBox>();
            pc.combo->setColour (ComboBox::backgroundColourId, Colour (0xff2a2b33));
            pc.combo->setColour (ComboBox::textColourId, ui::colours::print);
            pc.combo->setColour (ComboBox::outlineColourId, Colour (0xff4a4b55));
            pc.combo->setColour (ComboBox::arrowColourId, ui::colours::print);
            pc.combo->addItemList (info.choices, 1);
            pc.combo->setSelectedItemIndex ((int) std::round (module.getParam (i)), dontSendNotification);
            pc.combo->onChange = [this, i, c = pc.combo.get()] { module.setParam (i, (float) c->getSelectedItemIndex()); };
            addAndMakeVisible (*pc.combo);
        }
        else
        {
            pc.toggle = std::make_unique<ParamToggle> (info.name);
            pc.toggle->setToggleState (module.getParam (i) > 0.5f, dontSendNotification);
            pc.toggle->onClick = [this, i, t = pc.toggle.get()] { module.setParam (i, t->getToggleState() ? 1.0f : 0.0f); };
            addAndMakeVisible (*pc.toggle);
        }

        controls.push_back (std::move (pc));
    }

    if (module.getParamRevision() >= 0)
    {
        refresher.tick = [this]
        {
            if (module.getParamRevision() != shownRevision) { shownRevision = module.getParamRevision(); refreshValues(); }
        };
        refresher.startTimerHz (15);
    }

    if (auto* scope = dynamic_cast<mod::ScopeModule*> (&module))
    {
        scopeView = std::make_unique<ScopeView> (*scope);
        addAndMakeVisible (*scopeView);
    }
    if (auto* sampler = dynamic_cast<mod::SamplerModule*> (&module); sampler != nullptr && module.typeId == "x_sampler")
    {
        samplerView = std::make_unique<SamplerView> (*sampler, canvas);
        addAndMakeVisible (*samplerView);
    }
}

int ModuleComponent::gridCols() const { return jmax (1, (panelW - 16) / cellW); }

/** Hoehe, die der Inhalt bei gegebener Breite braucht (bestimmt die minimale Breite in HP). */
int ModuleComponent::contentHeight (int width) const
{
    const int cols = jmax (1, (width - 16) / cellW);
    auto rows = [cols] (int n) { return (n + cols - 1) / cols; };

    int nKnob = 0, nCombo = 0, nToggle = 0;
    for (int i = 0; i < module.numParams(); ++i)
    {
        switch (module.paramInfo (i).type)
        {
            case mod::ParamInfo::Type::Knob:   ++nKnob; break;
            case mod::ParamInfo::Type::Choice: ++nCombo; break;
            case mod::ParamInfo::Type::Toggle: ++nToggle; break;
        }
    }

    const int nIn = (int) module.inputs().size();
    const int nOut = (int) module.outputs().size();

    int y = headerH;
    if (nIn > 0) y += 2 + rows (nIn) * portRowH + 4;
    y += rows (nKnob) * knobH + nCombo * 28 + (nToggle > 0 ? rows (nToggle) * 42 + 2 : 0);
    if (dynamic_cast<mod::ScopeModule*> (&module) != nullptr) y += 76;
    if (nOut > 0) y += 10 + rows (nOut) * portRowH + 4;
    return y + 18;
}

void ModuleComponent::layoutCustom()
{
    customIn.assign (module.inputs().size(), {});
    customOut.assign (module.outputs().size(), {});
    for (auto& c : controls)
    {
        if (c.slider) c.slider->setVisible (false);
        if (c.label)  c.label->setVisible (false);
        if (c.combo)  c.combo->setVisible (false);
        if (c.toggle) c.toggle->setVisible (false);
        if (c.sw)     c.sw->setVisible (false);
    }

    const auto cream = Colour (custom->ink);
    for (const auto& it : custom->items)
    {
        using K = mod::PanelLayout::Item::Kind;
        if (it.kind == K::Input)
        {
            const int idx = module.findInput (it.id);
            if (idx >= 0) customIn[(size_t) idx] = { (float) it.x, (float) it.y };
        }
        else if (it.kind == K::Output)
        {
            const int idx = module.findOutput (it.id);
            if (idx >= 0) customOut[(size_t) idx] = { (float) it.x, (float) it.y };
        }
        else
        {
            const int pi = module.findParam (it.id);
            for (auto& c : controls)
            {
                if (c.paramIndex != pi) continue;
                const int w = it.w > 0 ? it.w : custom->cell;
                if (c.slider && it.style == 9)
                {
                    c.slider->setSliderStyle (Slider::LinearHorizontal);
                    c.slider->setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
                    c.slider->setPopupDisplayEnabled (true, false, nullptr);
                    c.slider->setBounds (it.x, it.y, it.w, it.h);
                    c.slider->setVisible (true);
                }
                else if (c.slider && it.style == 8)
                {
                    c.slider->setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
                    c.slider->setPopupDisplayEnabled (true, false, nullptr);
                    c.slider->getProperties().set ("cap", (int64) it.cap);
                    c.slider->getProperties().set ("pointer", (int64) it.pointer);
                    c.slider->getProperties().set ("plain", true);
                    c.slider->setBounds (it.x, it.y, it.w, it.h);
                    c.slider->setVisible (true);
                }
                else if (c.slider && it.style == 1 && ! custom->autoLabels)
                {
                    c.slider->setSliderStyle (Slider::LinearVertical);
                    c.slider->setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
                    c.slider->setPopupDisplayEnabled (true, false, nullptr);
                    c.slider->getProperties().set ("cap", (int64) it.cap);
                    c.slider->setBounds (it.x, it.y, it.w, it.h);
                    c.slider->setVisible (true);
                }
                else if (c.slider && it.style == 1)
                {
                    c.slider->setSliderStyle (Slider::LinearVertical);
                    c.slider->setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
                    c.slider->setPopupDisplayEnabled (true, false, nullptr);
                    c.label->setFont (Font (FontOptions (9.0f, Font::bold)));
                    c.label->setColour (Label::textColourId, cream);
                    c.label->setBounds (it.x, it.y, w, 11);
                    c.slider->setBounds (it.x, it.y + 11, w, it.h - 11);
                    c.label->setVisible (true);
                    c.slider->setVisible (true);
                }
                else if (c.slider)
                {
                    c.label->setFont (Font (FontOptions (custom->cell < 50 ? 9.0f : 10.0f, Font::bold)));
                    c.label->setColour (Label::textColourId, cream);
                    c.label->setBounds (it.x, it.y, w, 11);
                    if (custom->values)
                        c.slider->setBounds (it.x, it.y + 11, w, 46);
                    else
                    {
                        c.slider->setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
                        c.slider->setPopupDisplayEnabled (true, false, nullptr);
                        c.slider->setBounds (it.x, it.y + 11, w, custom->cell - 11);
                    }
                    c.slider->setColour (Slider::textBoxTextColourId, Colour (custom->inkDim));
                    c.label->setVisible (true);
                    c.slider->setVisible (true);
                }
                else if (c.combo && it.style >= 2)
                {
                    if (c.sw == nullptr)
                    {
                        c.sw = std::make_unique<SwitchControl> (*c.combo, cream, custom->light, it.style, it.cap);
                        static_cast<SwitchControl*> (c.sw.get())->setTooltip (module.paramInfo (c.paramIndex).name);
                        addAndMakeVisible (*c.sw);
                    }
                    c.combo->setVisible (false);
                    c.sw->setBounds (it.x, it.y, it.w, it.h);
                    c.sw->setVisible (true);
                }
                else if (c.combo && c.combo->getNumItems() >= 2)
                {
                    if (c.sw == nullptr)
                    {
                        c.sw = std::make_unique<SwitchControl> (*c.combo, cream, custom->light);
                        static_cast<SwitchControl*> (c.sw.get())->setTooltip (module.paramInfo (c.paramIndex).name);
                        addAndMakeVisible (*c.sw);
                    }
                    c.combo->setVisible (false);
                    c.sw->setBounds (it.x, it.y, w, 22);
                    c.sw->setVisible (true);
                    c.sw->repaint();
                }
                else if (c.combo) { c.combo->setBounds (it.x, it.y, w, 22); c.combo->setVisible (true); }
                else if (c.toggle) { c.toggle->setColour (ToggleButton::textColourId, cream); c.toggle->setBounds (it.x, it.h > 0 ? it.y + it.h / 2 - 20 : it.y, w, 40); if (! custom->autoLabels && w < 50) c.toggle->setButtonText ({}); c.toggle->setVisible (true); }
            }
        }
    }
    totalHeight = moduleHeight;

    if (samplerView != nullptr)
    {
        samplerView->setBounds (0, 0, panelW, moduleHeight);
        samplerView->toBack();   // Regler und Schalter bleiben bedienbar
    }
}

void ModuleComponent::layoutControls()
{
    if (custom != nullptr) { layoutCustom(); return; }

    const int cols = gridCols();
    const int width = panelW;
    const int cw = (width - 16) / cols;
    const int gc = cols;
    int y = headerH;

    // Eingaenge oben
    inputsTop = y + 2;
    const int nIn = (int) module.inputs().size();
    if (nIn > 0) y = inputsTop + ((nIn + gc - 1) / gc) * portRowH + 4;

    // Regler im Raster, Beschriftung darueber
    int n = 0;
    for (auto& c : controls)
    {
        if (c.slider == nullptr) continue;
        const int cx = 8 + (n % cols) * cw;
        const int cy = y + (n / cols) * knobH;
        c.label->setBounds (cx, cy, cw, 12);
        c.slider->setBounds (cx, cy + 11, cw, knobH - 11);
        ++n;
    }
    if (n > 0) y += ((n + cols - 1) / cols) * knobH;

    // Auswahllisten, eine pro Zeile
    for (auto& c : controls)
        if (c.combo != nullptr)
        {
            c.combo->setBounds (8, y, width - 16, 22);
            y += 28;
        }

    // Schalter als Tasten im Raster
    n = 0;
    for (auto& c : controls)
    {
        if (c.toggle == nullptr) continue;
        const int cx = 8 + (n % cols) * cw;
        const int cy = y + (n / cols) * 42;
        c.toggle->setBounds (cx, cy, cw, 40);
        ++n;
    }
    if (n > 0) y += ((n + cols - 1) / cols) * 42 + 2;

    if (scopeView != nullptr)
    {
        scopeView->setBounds (8, y, width - 16, 70);
        y += 76;
    }

    // Ausgaenge als Block unten
    const int nOut = (int) module.outputs().size();
    const int outRows = nOut > 0 ? (nOut + gc - 1) / gc : 0;
    outputsTop = jmax (y + 10, moduleHeight - 18 - outRows * portRowH);
    totalHeight = localHeight();
}

void ModuleComponent::resized()
{
    layoutControls();

    if (display == nullptr && custom != nullptr && (! custom->dots.empty() || ! custom->displays.empty()))
    {
        display = std::make_unique<PanelDisplay> (module, *custom);
        addAndMakeVisible (*display);
    }
    if (display != nullptr)
        display->setBounds (0, 0, panelW, localHeight());

    if (leds == nullptr && ! module.outputs().empty())
    {
        std::vector<Point<float>> spots;
        for (int i = 0; i < (int) module.outputs().size(); ++i)
            spots.push_back (getPortCentre (false, i));
        leds = std::make_unique<SignalLeds> (module, std::move (spots));
        addAndMakeVisible (*leds);
    }
    if (leds != nullptr)
        leds->setBounds (0, 0, panelW, localHeight());
}

Point<float> ModuleComponent::getPortCentre (bool isInput, int index) const
{
    if (custom != nullptr)
    {
        const auto& v = isInput ? customIn : customOut;
        return index >= 0 && index < (int) v.size() ? v[(size_t) index] : Point<float>();
    }

    const int gc = gridCols();
    const int n = isInput ? (int) module.inputs().size() : (int) module.outputs().size();
    const float pcw = (float) (panelW - 16) / (float) gc;
    const int row = index / gc, col = index % gc;
    const int inRow = jmin (gc, n - row * gc);
    const float x0 = 8.0f + (float) (gc - inRow) * pcw * 0.5f;
    return { x0 + (float) col * pcw + pcw * 0.5f,
             (float) ((isInput ? inputsTop : outputsTop) + row * portRowH + 26) };
}

ModuleComponent::PortHit ModuleComponent::hitTestPort (Point<float> p) const
{
    for (int i = 0; i < (int) module.inputs().size(); ++i)
        if (p.getDistanceFrom (getPortCentre (true, i)) < 11.0f) return { true, true, i };
    for (int i = 0; i < (int) module.outputs().size(); ++i)
        if (p.getDistanceFrom (getPortCentre (false, i)) < 11.0f) return { true, false, i };
    return {};
}

namespace
{
/** Kleine Wellenzeichen fuer Skalen. */
void drawWaveSign (Graphics& g, const String& name, float x, float y)
{
    Path p;
    auto line = [&p, x, y] (std::initializer_list<float> v)
    {
        auto it = v.begin();
        for (bool first = true; it != v.end(); first = false)
        {
            const float px = x + *it++, py = y + *it++;
            if (first) p.startNewSubPath (px, py); else p.lineTo (px, py);
        }
    };
    if (name == "tri")        line ({ -4, 2, 0, -3, 4, 2 });
    else if (name == "shark") line ({ -4, 2, 1, -3, 1, 0, 4, 2 });
    else if (name == "saw")   line ({ -4, 2, 3, -3, 3, 2 });
    else if (name == "sq")    line ({ -4, 2, -4, -3, 0, -3, 0, 2, 4, 2 });
    else if (name == "wide")  line ({ -4, 2, -4, -3, -1, -3, -1, 2, 4, 2 });
    else if (name == "narrow") line ({ -4, 2, -4, -3, -2.5f, -3, -2.5f, 2, 4, 2 });
    else if (name == "noise") line ({ -4, 0, -3, -3, -1, 2, 0, -2, 1, 3, 3, -3, 4, 0 });
    else                      line ({ -4, 0, -3, -2, -2, -3, -1, -2, 0, 0, 1, 2, 2, 3, 3, 2, 4, 0 });
    g.strokePath (p, PathStrokeType (0.9f));
}
}

void ModuleComponent::paintDials (Graphics& g)
{
    const Colour ink (custom->ink);
    const float pi = MathConstants<float>::pi;
    for (const auto& it : custom->items)
    {
        if (it.kind != mod::PanelLayout::Item::Kind::Param || (it.style != 8 && it.style != 5)) continue;
        const int index = module.findParam (it.id);
        if (index < 0) continue;
        const float cx = (float) it.x + (float) it.w * 0.5f, cy = (float) it.y + (float) it.h * 0.5f;
        const float half = (float) jmin (it.w, it.h) * 0.5f;
        String spec = ui::dialScale (module.typeId, it.id);

        juce::Slider* slider = nullptr;
        for (const auto& c : controls)
            if (c.paramIndex == index) slider = c.slider.get();

        if (spec.isEmpty() && it.style == 8 && custom->dials >= 2 && slider != nullptr)
        {
            const auto& info = module.paramInfo (index);
            const bool bipolar = info.min < 0.0f;
            const double mid = slider->proportionOfLengthToValue (0.5);
            const bool linear = std::abs (mid - 0.5 * (info.min + info.max)) < 0.01 * (info.max - info.min);
            const bool plainRange = linear && (bipolar ? info.min == -info.max
                                                       : info.min == 0.0f && (info.max == 1.0f || info.max == 10.0f));
            if (custom->dials == 3)  spec = bipolar ? "-||+" : "0||||||||||10";
            else if (! plainRange)   spec = it.w >= 30 ? "=5" : "=3";
            else if (bipolar)        spec = it.w >= 36 ? "-5|-4|-3|-2|-1|0|1|2|3|4|5" : "-||0||+";
            else if (it.w >= 36)     spec = "0|1|2|3|4|5|6|7|8|9|10";
            else if (it.w >= 24)     spec = "0||2||4||6||8||10";
            else                     spec = "0|||||10";
        }

        if (spec.isEmpty())
        {
            if (it.style == 8 && custom->dials == 0)
            {
                g.setColour (ink.withAlpha (0.6f));
                for (int k = 0; k <= 10; ++k)
                {
                    const float a = pi * (-0.8f + 1.6f * (float) k / 10.0f);
                    g.fillEllipse (cx + std::sin (a) * (half + 0.5f) - 0.7f, cy - std::cos (a) * (half + 0.5f) - 0.7f, 1.4f, 1.4f);
                }
            }
            continue;
        }

        auto parts = StringArray::fromTokens (spec, "|", "");
        if (spec.startsWithChar ('=') && slider != nullptr)
        {
            const int count = jmax (2, spec.substring (1).getIntValue());
            parts.clear();
            for (int k = 0; k < count; ++k)
            {
                const double v = slider->proportionOfLengthToValue ((double) k / (double) (count - 1));
                const double a = std::abs (v);
                if (it.id == "width")  parts.add (String (roundToInt (v * 100.0)));
                else if (a >= 1000.0)  parts.add (String (roundToInt (v / 1000.0)) + "k");
                else if (a >= 10.0 || a == 0.0) parts.add (String (roundToInt (v)));
                else if (a >= 1.0)     parts.add (String (v, 1).trimCharactersAtEnd ("0").trimCharactersAtEnd ("."));
                else if (a >= 0.095)   parts.add (String (v, 1).replace ("0.", "."));
                else                   parts.add (String (v, 3).trimCharactersAtEnd ("0").replace ("0.", "."));
            }
        }
        const int n = parts.size();
        if (n < 2) continue;
        // Drehschalter: dieselben Winkel wie die Rastungen
        const float step = it.style == 5 ? jmin (pi * 1.5f / (float) (n - 1), pi * 0.25f) : pi * 1.6f / (float) (n - 1);
        const float first = -step * (float) (n - 1) * 0.5f;
        const float tick = it.style == 5 ? half - 1.0f : half;
        g.setFont (FontOptions (6.0f, Font::bold));
        for (int k = 0; k < n; ++k)
        {
            const float a = first + step * (float) k;
            const float sn = std::sin (a), cs = std::cos (a);
            g.setColour (ink.withAlpha (0.75f));
            g.drawLine (cx + sn * (tick - 1.5f), cy - cs * (tick - 1.5f), cx + sn * (tick + 1.0f), cy - cs * (tick + 1.0f), 0.8f);
            const auto& text = parts[k];
            if (text.isEmpty()) continue;
            const float r = tick + 4.5f + (float) jmax (0, text.length() - 2) * 1.6f * std::abs (sn);
            const float tx = cx + sn * r, ty = cy - cs * r;
            g.setColour (ink);
            if (text.startsWithChar ('^')) drawWaveSign (g, text.substring (1), tx, ty);
            else g.drawText (text, Rectangle<float> (tx - 16.0f, ty - 4.0f, 32.0f, 8.0f), Justification::centred, false);
        }
    }
}

/** Gebuerstetes Aluminium mit Kornstruktur; einmal erzeugt und gekachelt. */
static const Image& brushedTexture()
{
    static const Image image = []
    {
        Image img (Image::ARGB, 512, 256, true);
        Image::BitmapData px (img, Image::BitmapData::writeOnly);
        Random rnd (4711);
        for (int y = 0; y < img.getHeight(); ++y)
        {
            float streak = 0.0f;
            const float row = rnd.nextFloat() - 0.5f;
            for (int x = 0; x < img.getWidth(); ++x)
            {
                streak = 0.93f * streak + 0.07f * (rnd.nextFloat() - 0.5f) * 4.0f;
                const float v = row * 0.6f + streak + (rnd.nextFloat() - 0.5f) * 0.5f;
                px.setPixelColour (x, y, (v > 0.0f ? Colours::white : Colours::black).withAlpha (jmin (0.075f, std::abs (v) * 0.085f)));
            }
        }
        return img;
    }();
    return image;
}

/** Oberflaeche einer Frontplatte: Buerstung, Lichteinfall, Randabschattung und gefaste Kanten. */
void ModuleComponent::paintMaterial (Graphics& g, bool light)
{
    const auto full = getLocalBounds().toFloat();
    const float w = full.getWidth(), h = full.getHeight();
    g.setTiledImageFill (brushedTexture(), 0, 0, 1.0f);
    g.fillRect (full);

    ColourGradient sheen (Colours::white.withAlpha (light ? 0.16f : 0.07f), 0.0f, 0.0f, Colours::black.withAlpha (light ? 0.07f : 0.16f), w, h, false);
    sheen.addColour (0.45, Colours::white.withAlpha (0.0f));
    g.setGradientFill (sheen);
    g.fillRect (full);

    const float edge = jmin (14.0f, w * 0.12f);
    g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.16f), 0.0f, 0.0f, Colours::transparentBlack, edge, 0.0f, false));
    g.fillRect (0.0f, 0.0f, edge, h);
    g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.2f), w, 0.0f, Colours::transparentBlack, w - edge, 0.0f, false));
    g.fillRect (w - edge, 0.0f, edge, h);

    g.setColour (Colours::black.withAlpha (0.92f));
    g.drawRect (full, 1.0f);
    g.setColour (Colours::white.withAlpha (light ? 0.75f : 0.24f));
    g.fillRect (1.0f, 1.0f, w - 2.0f, 1.2f);
    g.fillRect (1.0f, 1.0f, 1.2f, h - 2.0f);
    g.setColour (Colours::black.withAlpha (0.45f));
    g.fillRect (1.0f, h - 2.4f, w - 2.0f, 1.4f);
    g.fillRect (w - 2.4f, 1.0f, 1.4f, h - 2.0f);
}

void ModuleComponent::paintCustom (Graphics& g)
{
    const int w = getWidth(), h = getHeight();
    const auto full = getLocalBounds().toFloat();
    const Colour accent (custom->accent);
    const Colour cream (custom->ink);

    // Gebuerstetes Metall: warmes Anthrazit mit feinen Linien
    g.setGradientFill (ColourGradient (Colour (custom->top), 0.0f, 0.0f, Colour (custom->bottom), 0.0f, (float) h, false));
    g.fillRect (full);
    paintMaterial (g, custom->light);

    // Kopfzeile
    if (custom->autoLabels)
    {
    g.setColour (cream);
    g.setFont (FontOptions (15.0f, Font::bold));
    g.drawText (custom->title, 24, 5, jmax (40, w - 36), 18, Justification::centredLeft);
    g.setColour (Colour (custom->inkDim));
    g.setFont (FontOptions (9.5f));
    if (w > 500)
    g.drawText (custom->subtitle, w - 24 - 470, 5, 470, 18, Justification::centredRight);
    g.setGradientFill (ColourGradient (accent, 8.0f, 0.0f, accent.withAlpha (0.0f), (float) w - 8.0f, 0.0f, false));
    g.fillRect (8.0f, 25.0f, (float) w - 16.0f, 2.0f);
    }

    ui::drawScrew (g, { 11.0f, 11.0f }, 0);
    ui::drawScrew (g, { (float) w - 11.0f, 11.0f }, 0);
    ui::drawScrew (g, { 11.0f, (float) h - 9.0f }, 0);
    ui::drawScrew (g, { (float) w - 11.0f, (float) h - 9.0f }, 0);

    // Gruppen
    for (const auto& s : custom->sections)
    {
        const auto r = Rectangle<int> (s.x, s.y, s.w, s.h).toFloat();
        g.setColour ((custom->light ? Colours::white : Colours::black).withAlpha (custom->light ? 0.35f : 0.28f));
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (Colour (custom->line));
        g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
        g.setColour (accent);
        g.setFont (FontOptions (9.5f, Font::bold));
        g.drawText (s.title, (int) r.getX() + 9, (int) r.getY() + 3, s.w - 12, 12, Justification::centredLeft);
    }

    // Heller Block fuer die Ausgaenge
    std::vector<Rectangle<int>> plateRects;
    if (custom->plateW > 0) plateRects.push_back ({ custom->plateX, custom->plateY, custom->plateW, custom->plateH });
    for (const auto& pl : custom->plates) plateRects.push_back ({ pl.x, pl.y, pl.w, pl.h });
    for (const auto& pr : plateRects)
    {
        const auto box = pr.toFloat();
        g.setGradientFill (ColourGradient (Colour (custom->plateTop), 0.0f, box.getY(), Colour (custom->plateBottom), 0.0f, box.getBottom(), false));
        g.fillRoundedRectangle (box, 7.0f);
        g.setColour (Colours::white.withAlpha (0.4f));
        g.drawRoundedRectangle (box.reduced (0.5f), 7.0f, 1.0f);
    }

    // Trennlinien, Skalen und freie Beschriftung
    g.setColour (cream.withAlpha (0.75f));
    for (const auto& l : custom->lines) g.fillRect (l.x, l.y, l.w, l.h);
    for (const auto& line : custom->strokes)
    {
        Path path;
        for (size_t k = 0; k + 1 < line.size(); k += 2)
            if (k == 0) path.startNewSubPath (line[0], line[1]); else path.lineTo (line[k], line[k + 1]);
        g.strokePath (path, PathStrokeType (1.0f));
    }
    paintDials (g);
    for (const auto& d : custom->dots)
    {
        const Rectangle<float> r (d.x - d.r, d.y - d.r, d.r * 2.0f, d.r * 2.0f);
        if (d.param.isNotEmpty() || d.r >= 3.0f)
            ui::drawLed (g, { d.x, d.y }, d.r, Colour (d.colour), 0.0f);
        else
        {
            g.setColour (Colour (d.colour));
            g.fillEllipse (r);
        }
    }
    for (const auto& t : custom->texts)
    {
        g.setFont (FontOptions ((float) t.size, Font::bold));
        const Rectangle<float> box ((float) t.x - 120.0f, (float) t.y - 6.0f, 240.0f, 12.0f);
        if (t.pill)
        {
            const float tw = GlyphArrangement::getStringWidth (g.getCurrentFont(), t.text) + 10.0f;
            g.setColour (t.colour != 0 ? Colour (t.colour) : cream);
            g.fillRoundedRectangle ((float) t.x - tw * 0.5f, (float) t.y - 5.5f, tw, 11.0f, 5.0f);
            g.setColour (t.colour != 0 ? Colours::white : Colour (custom->top));
        }
        else
            g.setColour (t.colour != 0 ? Colour (t.colour) : cream);
        g.drawText (t.text, box, Justification::centred, false);
    }

    g.setFont (FontOptions (9.5f, Font::bold));
    for (int i = 0; i < (int) module.inputs().size(); ++i)
    {
        const auto c = customIn[(size_t) i];
        g.setColour (cream);
        if (custom->autoLabels)
            g.drawText (module.inputs()[(size_t) i].name.toUpperCase(), Rectangle<float> (c.x - 29.0f, c.y - 25.0f, 58.0f, 12.0f),
                        Justification::centred);
        ui::drawJack (g, c, false);
    }
    for (int i = 0; i < (int) module.outputs().size(); ++i)
    {
        const auto c = customOut[(size_t) i];
        const bool main = module.outputs()[(size_t) i].id == "out";
        g.setColour (main ? Colour (custom->plateMain) : Colour (custom->plateInk));
        if (custom->autoLabels)
            g.drawText (module.outputs()[(size_t) i].name.toUpperCase(), Rectangle<float> (c.x - 34.0f, c.y - 24.0f, 68.0f, 12.0f),
                        Justification::centred);
        ui::drawJack (g, c, true);
    }
}

void ModuleComponent::paint (Graphics& g)
{
    if (custom != nullptr) { paintCustom (g); return; }

    const int w = getWidth(), h = getHeight();
    const auto full = getLocalBounds().toFloat();

    // Dunkle Frontplatte mit Verlauf und leichtem Diagonalglanz
    g.setGradientFill (ColourGradient (Colour (0xff23242e), 0.0f, 0.0f, Colour (0xff09090c), 0.0f, (float) h, false));
    g.fillRect (full);

    paintMaterial (g, false);

    // Grosser Titel mit Trennlinie
    const String title = module.displayName.toUpperCase();
    float fs = 18.0f;
    {
        GlyphArrangement ga;
        ga.addLineOfText (FontOptions (fs), title, 0.0f, 0.0f);
        const float tw = ga.getBoundingBox (0, -1, true).getWidth();
        const float avail = (float) w - 46.0f;
        if (tw > avail) fs = jmax (10.0f, fs * avail / tw);
    }
    g.setColour (Colour (0xffe2e2e8));
    g.setFont (FontOptions (fs));
    g.drawText (title, 22, 4, w - 44, headerH - 12, Justification::centred);
    g.setColour (Colour (0xff4a4b58));
    g.fillRect (10.0f, (float) headerH - 6.0f, (float) w - 20.0f, 1.0f);

    ui::drawScrew (g, { 11.0f, 11.0f }, 0);
    ui::drawScrew (g, { (float) w - 11.0f, 11.0f }, 0);
    ui::drawScrew (g, { 11.0f, (float) h - 11.0f }, 0);
    ui::drawScrew (g, { (float) w - 11.0f, (float) h - 11.0f }, 0);

    g.setFont (FontOptions (11.0f));

    // Eingaenge: Beschriftung ueber der Buchse
    const float pcw = (float) (w - 16) / (float) gridCols();
    for (int i = 0; i < (int) module.inputs().size(); ++i)
    {
        const auto c = getPortCentre (true, i);
        g.setColour (ui::colours::print);
        g.drawText (module.inputs()[(size_t) i].name.toUpperCase(), Rectangle<float> (c.x - pcw * 0.5f, c.y - 25.0f, pcw, 13.0f),
                    Justification::centred);
        ui::drawJack (g, c, false);
    }

    // Trennlinie ueber dem Ausgangsblock
    if (! module.outputs().empty())
    {
        g.setColour (Colour (0xff4a4b58));
        g.fillRect (10.0f, (float) outputsTop - 6.0f, (float) w - 20.0f, 1.0f);
    }

    // Ausgaenge: hellgraue Felder, Beschriftung ueber der Buchse
    const int gc = gridCols();
    const int nOut = (int) module.outputs().size();
    for (int row = 0; row * gc < nOut; ++row)
    {
        const int inRow = jmin (gc, nOut - row * gc);
        const float x0 = 8.0f + (float) (gc - inRow) * pcw * 0.5f;
        const auto box = Rectangle<float> (x0 + 2.0f, (float) (outputsTop + row * portRowH), pcw * (float) inRow - 4.0f,
                                           (float) portRowH - 4.0f);
        g.setGradientFill (ColourGradient (Colour (0xffd2d2d6), 0.0f, box.getY(), Colour (0xffb4b4ba), 0.0f, box.getBottom(), false));
        g.fillRoundedRectangle (box, 7.0f);
        g.setColour (Colours::white.withAlpha (0.4f));
        g.drawRoundedRectangle (box.reduced (0.5f), 7.0f, 1.0f);
    }

    for (int i = 0; i < nOut; ++i)
    {
        const auto c = getPortCentre (false, i);
        g.setColour (Colour (0xff1d1d22));
        g.drawText (module.outputs()[(size_t) i].name.toUpperCase(), Rectangle<float> (c.x - pcw * 0.5f, c.y - 24.0f, pcw, 13.0f),
                    Justification::centred);
        ui::drawJack (g, c, true);
    }
}

// ---------------------------------------------------------------------------
// Audiodateien fuer Sampler
// ---------------------------------------------------------------------------
static bool isAudioFile (const String& path) { return File (path).hasFileExtension ("wav;aif;aiff;flac;ogg"); }

static bool loadIntoSampler (mod::Module& module, const File& file, int index)
{
    auto* target = dynamic_cast<mod::SampleTarget*> (&module);
    if (target == nullptr) return false;
    AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr || reader->lengthInSamples <= 0) return false;
    const int n = (int) jmin (reader->lengthInSamples, (int64) mod::SamplerModule::kMaxFrames);
    AudioBuffer<float> data (2, n);
    reader->read (&data, 0, n, 0, true, true);
    target->dropSample (data, reader->sampleRate, index);
    return true;
}

bool ModuleComponent::isInterestedInFileDrag (const StringArray& files)
{
    if (dynamic_cast<mod::SampleTarget*> (&module) == nullptr) return false;
    for (auto& f : files)
        if (isAudioFile (f)) return true;
    return false;
}

void ModuleComponent::filesDropped (const StringArray& files, int, int)
{
    dropHover = false;
    int index = 0;
    bool failed = false;
    for (auto& f : files)
        if (isAudioFile (f))
            failed = ! loadIntoSampler (module, File (f), index++) || failed;
    repaint();
    if (failed)
        NativeMessageBox::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Sample laden", "Mindestens eine Datei konnte nicht gelesen werden.");
}

void ModuleComponent::chooseSample()
{
    sampleChooser = std::make_unique<FileChooser> ("Sample laden", File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg");
    Component::SafePointer<ModuleComponent> safe (this);
    sampleChooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
                                [safe] (const FileChooser& fc)
    {
        if (safe != nullptr && fc.getResult().existsAsFile())
            safe->filesDropped ({ fc.getResult().getFullPathName() }, 0, 0);
    });
}

void ModuleComponent::paintOverChildren (Graphics& g)
{
    if (! dropHover) return;
    g.setColour (ui::colours::accent.withAlpha (0.18f));
    g.fillAll();
    g.setColour (ui::colours::accent);
    g.drawRect (getLocalBounds(), 4);
}

void ModuleComponent::refreshValues()
{
    for (auto& c : controls)
    {
        const float v = module.getParam (c.paramIndex);
        if (c.slider) c.slider->setValue (v, dontSendNotification);
        if (c.combo) c.combo->setSelectedItemIndex (roundToInt (v), dontSendNotification);
        if (c.toggle) c.toggle->setToggleState (v > 0.5f, dontSendNotification);
        if (c.sw) c.sw->repaint();
    }
}

void ModuleComponent::mouseDown (const MouseEvent& e)
{
    if (e.mods.isMiddleButtonDown())
        return;   // gedruecktes Mausrad verschiebt die Ansicht (PatchCanvas)

    if (e.mods.isPopupMenu())
    {
        Component::SafePointer<PatchCanvas> safeCanvas (&canvas);
        const int id = module.id;
        PopupMenu m;

        // Rechtsklick auf eine Buchse: ihre Kabel
        const auto port = hitTestPort (e.position);
        if (port.found)
        {
            const int n = canvas.cablesAtPort (id, port.index, port.isInput);
            const int index = port.index;
            const bool isInput = port.isInput;
            m.addItem (n == 1 ? String ("Kabel entfernen") : "Alle " + String (n) + " Kabel entfernen", n > 0, false,
                       [safeCanvas, id, index, isInput] { if (safeCanvas != nullptr) safeCanvas->disconnectPort (id, index, isInput); });
            m.showMenuAsync (PopupMenu::Options());
            return;
        }

        canvas.selectModule (id);
        m.addItem (1, "Modul loeschen (Entf)");
        m.addItem (2, "Parameter zuruecksetzen");
        m.addItem (3, "Duplizieren (Strg+D)");
        if (dynamic_cast<mod::SampleTarget*> (&module) != nullptr)
            m.addItem ("Sample laden...", [safe = Component::SafePointer<ModuleComponent> (this)] { if (safe != nullptr) safe->chooseSample(); });
        auto* mp = &module;
        m.showMenuAsync (PopupMenu::Options(), [safeCanvas, id, mp] (int result)
        {
            if (safeCanvas == nullptr) return;
            if (result == 1)
                safeCanvas->removeModule (id);
            else if (result == 3)
                safeCanvas->duplicateModule (id);
            else if (result == 2)
            {
                for (int i = 0; i < mp->numParams(); ++i)
                    mp->setParam (i, mp->paramInfo (i).def);
                safeCanvas->rebuild();
            }
        });
        return;
    }

    const auto hit = hitTestPort (e.position);
    if (hit.found)
    {
        mode = Mode::DragCable;
        beginDragAutoRepeat (40);
        canvas.beginCableDrag (module.id, hit.index, hit.isInput);
        canvas.continueCableDrag (e.getEventRelativeTo (&canvas).position);
        return;
    }

    canvas.selectModule (module.id);

    if (e.y < headerH)
    {
        mode = Mode::MoveModule;
        dragOffset = (e.position * rackScale()).roundToInt();
        toFront (false);
        beginDragAutoRepeat (40);
        return;
    }

    // ohne "nur Mausrad": Ziehen auf der freien Frontplatte verschiebt die Ansicht
    if (ui::Settings::get().wheelNav)
        return;
    mode = Mode::Pan;
    canvas.beginPan (e.getScreenPosition());
}

void ModuleComponent::mouseDoubleClick (const MouseEvent& e)
{
    if (e.y < headerH && e.mods.isLeftButtonDown() && ! e.mods.isPopupMenu() && ui::Settings::get().headerZoom)
        canvas.focusModule (module.id);
}

void ModuleComponent::mouseMove (const MouseEvent& e)
{
    const auto hit = hitTestPort (e.position);
    if (hit.found)
        canvas.setHoveredPort (module.id, hit.index, hit.isInput);
    else
        canvas.clearHoveredPort();
}

void ModuleComponent::mouseExit (const MouseEvent&)
{
    if (mode != Mode::DragCable)
        canvas.clearHoveredPort();
}

void ModuleComponent::mouseDrag (const MouseEvent& e)
{
    if (mode == Mode::Pan)
    {
        canvas.continuePan (e.getScreenPosition());
    }
    else if (mode == Mode::DragCable || mode == Mode::MoveModule)
    {
        // Bildschirmposition vor dem Scrollen merken: danach liegt das Modul woanders
        const auto screen = e.getScreenPosition();
        canvas.autoScrollForDrag (screen);
        const auto pos = canvas.getLocalPoint (nullptr, screen);

        if (mode == Mode::DragCable)
        {
            canvas.continueCableDrag (pos.toFloat());
            return;
        }
        const auto spot = canvas.findFreeSpot (this, pos - dragOffset);
        setRackPosition (spot);
        module.x = (float) spot.x;
        module.y = (float) spot.y;
        canvas.modulesMoved();
    }
}

void ModuleComponent::mouseUp (const MouseEvent& e)
{
    if (mode == Mode::DragCable)
        canvas.endCableDrag (e.getEventRelativeTo (&canvas).position);
    else if (mode == Mode::Pan)
        canvas.endPan();
    mode = Mode::None;
}
