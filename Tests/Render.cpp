// Zeichnet jedes Modul in eine PNG-Datei, zum Vergleich mit den Vorbildern.
//   ModularRender <zielordner> [id...]
#include "Engine/ModuleFactory.h"
#include "Plugin/PluginProcessor.h"
#include "UI/Look.h"
#include "UI/PatchCanvas.h"

#include <cstdio>

int main (int argc, char** argv)
{
    if (argc < 2) { std::printf ("ModularRender <ordner> [id...]\n"); return 1; }
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File dir (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));
    dir.createDirectory();

    ModularProcessor processor;
    PatchCanvas canvas (processor);
    ui::ModularLookAndFeel look;

    for (const auto& t : mod::moduleTypes())
    {
        bool wanted = argc == 2;
        for (int i = 2; i < argc; ++i) wanted = wanted || t.id == argv[i];
        if (! wanted) continue;
        auto m = mod::createModule (t.id);
        ModuleComponent mc (canvas, *m);
        mc.setLookAndFeel (&look);
        const auto img = mc.createComponentSnapshot (mc.getLocalBounds(), true, 2.0f);
        mc.setLookAndFeel (nullptr);
        auto file = dir.getChildFile (t.id + ".png");
        file.deleteFile();
        juce::FileOutputStream out (file);
        juce::PNGImageFormat().writeImageToStream (img, out);
        std::printf ("%s\t%s\t%s\t%d\n", t.id.toRawUTF8(), t.name.toRawUTF8(), t.category.toRawUTF8(), mc.getWidth() / ModuleComponent::hp);
    }
    return 0;
}
