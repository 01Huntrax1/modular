#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace ui
{
/** Bedien-Optionen (Menue "Optionen"); gelten fuer alle Instanzen und werden gespeichert. */
struct Settings
{
    bool wheelNav   = true;   // Ansicht nur mit dem Mausrad bewegen (kein Ziehen mit links)
    bool leftOnly   = true;   // Parameter nur mit der linken Maustaste (auch nicht per Rad)
    bool wheelZooms = false;  // Mausrad zoomt ohne Strg
    bool edgeScroll = true;   // am Rand mitscrollen
    bool headerZoom = true;   // Doppelklick auf Kopfzeile zoomt
    bool tooltips   = true;
    bool portInfo   = true;   // Buchsen-Anzeige
    bool flash      = true;   // neue / angesprungene Module hervorheben

    static Settings& get()
    {
        static Settings s = load();
        return s;
    }

    static juce::File file()
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("ModularSynth").getChildFile ("settings.txt");
    }

    void save() const
    {
        juce::StringPairArray v;
        const_cast<Settings*> (this)->visit ([&v] (const char* key, bool& value) { v.set (key, value ? "1" : "0"); });
        juce::String text;
        for (auto& k : v.getAllKeys()) text << k << "=" << v[k] << "\n";
        file().getParentDirectory().createDirectory();
        file().replaceWithText (text);
    }

private:
    template <typename Fn> void visit (Fn&& fn)
    {
        fn ("wheelNav", wheelNav);     fn ("leftOnly", leftOnly);     fn ("wheelZooms", wheelZooms);
        fn ("edgeScroll", edgeScroll); fn ("headerZoom", headerZoom); fn ("tooltips", tooltips);
        fn ("portInfo", portInfo);     fn ("flash", flash);
    }

    static Settings load()
    {
        Settings s;
        juce::StringArray lines;
        if (file().existsAsFile()) file().readLines (lines);
        s.visit ([&lines] (const char* key, bool& value)
        {
            for (auto& l : lines)
                if (l.upToFirstOccurrenceOf ("=", false, false) == key)
                    value = l.fromFirstOccurrenceOf ("=", false, false).getIntValue() != 0;
        });
        return s;
    }
};

/** true: dieses Maus-Ereignis darf keinen Parameter aendern. */
inline bool blocksParameter (const juce::MouseEvent& e)
{
    return e.mods.isMiddleButtonDown() || (Settings::get().leftOnly && ! e.mods.isLeftButtonDown())
        || (Settings::get().leftOnly && e.mods.isPopupMenu());
}
}
