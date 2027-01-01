#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "Engine/Module.h"
#include "Engine/Rack.h"

class PatchCanvas;

/** Gebuersteter Aluminium-Untergrund. Lebt nur, solange Module angezeigt werden: eine statische Grafik
    wuerde erst beim Entladen der Plugin-Datei freigegeben, was den Host zum Absturz bringen kann. */
struct BrushedTexture
{
    BrushedTexture();
    juce::Image image;
};

/** Grafische Darstellung eines Moduls: Kopfzeile, Regler, Buchsen. */
class ModuleComponent : public juce::Component,
                        public juce::FileDragAndDropTarget
{
public:
    ModuleComponent (PatchCanvas& owner, mod::Module& m);
    ~ModuleComponent() override;

    struct PortHit { bool found = false; bool isInput = false; int index = -1; };

    /** Mittelpunkt einer Buchse in lokalen Koordinaten. */
    juce::Point<float> getPortCentre (bool isInput, int index) const;
    PortHit hitTestPort (juce::Point<float> local) const;

    mod::Module& getModule() { return module; }

    // Lage im Rack: 5U-Module werden vergroessert dargestellt, alle Canvas-Masse laufen ueber diese Funktionen
    float rackScale() const { return module.rackUnits >= 5 ? (float) mod::rack::moduleHeight (5) / (float) mod::rack::moduleHeight (3) : 1.0f; }
    int localHeight() const { return module.rackUnits <= 1 ? mod::rack::moduleHeight (1) : moduleHeight; }
    int rackWidth() const { return juce::roundToInt ((float) panelW * rackScale()); }
    juce::Point<int> rackPosition() const { return rackPos; }
    juce::Rectangle<int> rackBounds() const { return { rackPos.x, rackPos.y, rackWidth(), mod::rack::moduleHeight (module.rackUnits) }; }
    void setRackPosition (juce::Point<int> p);

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    // Audiodateien auf Sampler ziehen
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dropHover = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dropHover = false; repaint(); }
    void filesDropped (const juce::StringArray& files, int, int) override;
    void paintOverChildren (juce::Graphics&) override;
    void chooseSample();
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    // Eurorack-Raster: feste Hoehe (3U), Breite in HP (1 HP = 15 px), Reihen mit je 2 Schienen
    static constexpr int moduleHeight = 380;
    static constexpr int hp = 15;
    static constexpr int railH = mod::rack::railH;
    static constexpr int headerH = 32;
    static constexpr int portRowH = 40;
    static constexpr int cellW = 54;
    static constexpr int knobH = 78;

private:
    struct ParamControl
    {
        int paramIndex = 0;
        std::unique_ptr<juce::Slider> slider;
        std::unique_ptr<juce::Label> label;
        std::unique_ptr<juce::ComboBox> combo;
        std::unique_ptr<juce::ToggleButton> toggle;
        std::unique_ptr<juce::Component> sw;   // Schiebeschalter fuer Auswahllisten mit bis zu 3 Stellungen
    };

    class ScopeView;
    class SamplerView;
    class SignalLeds;
    class PanelDisplay;

    void buildControls();
    void layoutControls();
    void layoutCustom();
    void paintCustom (juce::Graphics&);
    void paintDials (juce::Graphics&);
    int moduleWidth() const { return panelW; }
    int contentHeight (int width) const;
    int gridCols() const;

    PatchCanvas& canvas;
    mod::Module& module;
    std::vector<ParamControl> controls;
    std::unique_ptr<ScopeView> scopeView;
    std::unique_ptr<SamplerView> samplerView;
    std::unique_ptr<SignalLeds> leds;
    std::unique_ptr<PanelDisplay> display;
    const mod::PanelLayout* custom = nullptr;   // freies Layout (z. B. Synth-Module), sonst automatisches Raster
    std::vector<juce::Point<float>> customIn, customOut;
    juce::Point<int> dragOffset, rackPos;
    int panelW = 150;

    enum class Mode { None, MoveModule, DragCable, Pan };
    Mode mode = Mode::None;
    bool dropHover = false;
    std::unique_ptr<juce::FileChooser> sampleChooser;
    juce::SharedResourcePointer<BrushedTexture> texture;
    /** Liest Regler neu ein, wenn das Modul sie selbst umgestellt hat. */
    struct Refresher : public juce::Timer
    {
        std::function<void()> tick;
        void timerCallback() override { if (tick) tick(); }
    } refresher;
    int shownRevision = -1;
    void refreshValues();
    void paintMaterial (juce::Graphics&, bool light);
    int inputsTop = 0, outputsTop = 0, totalHeight = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ModuleComponent)
};
