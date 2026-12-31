#pragma once

#include <juce_core/juce_core.h>

namespace ui
{
/** Aufgedruckte Skalen einzelner Regler (Eintraege mit '|' getrennt, "^saw" usw. = Wellenzeichen).
    Leer: die Standardskala der Frontplatte gilt. */
inline juce::String dialScale (const juce::String& type, const juce::String& param)
{
    struct Entry { const char* type; const char* param; const char* spec; };
    static const Entry table[] = {
        { "x_259e", "mpitch", "27|55|110|220|440|880|1.7k|3.5k|7k" },
        { "x_259e", "ppitch", "27|55|110|220|440|880|1.7k|3.5k|7k" },
        { "x_259e", "idxamt", "-||+" },
        { "x_259e", "morphamt", "-||+" },
        { "x_259e", "warpamt", "-||+" },
        { "x_259e", "mcvamt", "-||+" },
        { "x_259e", "pcvamt", "-||+" },
        { "x_mini_vco", "range", "LO|32'|16'|8'|4'|2'" },
        { "x_mini_vco", "wave", "^tri|^shark|^saw|^sq|^wide|^narrow" },
        { "x_mini_vco", "freq", "-7|-5|-3|-1|1|3|5|7" },
        { "x_mini_vco", "amt1", "-10||0||10" }, { "x_mini_vco", "amt2", "-10||0||10" },
        { "x_mini_vca", "volt", "-5||-3||-1|0|1||3||5" },
        { "x_mini_vca", "amt", "-10||0||10" },
        { "x_mini_vcf", "cutoff", "-4||-2||0||2||4" },
        { "x_mini_vcf", "amt1", "-10||0||10" }, { "x_mini_vcf", "amt2", "-10||0||10" },
        { "x_vco20", "wave1", "^tri|^saw|^sq|^noise" },
        { "x_vco20", "wave2", "^tri|^saw|^sq|^narrow|RING" },
        { "x_vco20", "scale1", "32'|16'|8'|4'|2'" }, { "x_vco20", "scale2", "32'|16'|8'|4'|2'" },
        { "x_vco1023", "coarsea", "=5" }, { "x_vco1023", "coarseb", "=5" },
        { "x_vco1023", "finea", "-||0||+" }, { "x_vco1023", "fineb", "-||0||+" },
        { "x_vco1023", "wavea", "OFF|^sin|^tri|^sq|^narrow|^saw" },
        { "x_vco1023", "waveb", "OFF|^sin|^tri|^sq|^narrow|^saw" },
        { "x_fshift", "amount", "-50|-40|-30|-20|-10|0|10|20|30|40|50" },
        { "x_fshift", "scale", "ZERO|EXP|5|50|500|5K" },
        { "x_fshift", "mixture", "A||||B" },
        { "x_fshift", "squelch", "-60||-40||-20||0" },
        { "x_phaser12", "stages", "2|4|6|8|10|12" }, { "x_phaser12", "rstages", "2|4|6|8|10|12" },
        { "x_phaser12", "shape", "^sin|^tri|^saw|^shark|^sq" },
        { "x_phaser12", "routing", "A|B|AB" },
        { "x_phaser12", "rate", "=5" },
        { "x_phaser12", "gain", "-10|-8|-6|-4|-2|0|2|4|6|8|10" },
        { "x_peakfilter", "trkpk", "0|.5|1|1.5|2" }, { "x_peakfilter", "trklp", "0|.5|1|1.5|2" },
        { "x_kbd958", "prio", "HIGH|LOW|LAST|TRIO" },
        { "x_starve", "cutoff", "MIN|1|2|3|4|5|MAX" }, { "x_starve", "res", "MIN|1|2|3|4|5|MAX" },
        { "x_starve", "starve", "MIN|1|2|3|4|5|MAX" }, { "x_starve", "adrive", "MIN|1|2|3|4|5|MAX" },
        { "x_starve", "fdrive", "0|1|2|3|4|5|6" }, { "x_starve", "level", "0|1|2|3|4|5|6" },
        { "x_starve", "resp", "LP|BP|HP|NOTCH|PEAK" },
        { "s55_osc", "freq", "-6|-4|-2|0|2|4|6" },
        { "s55_osc", "width", "=5" },
        { "s55_oscdriver", "freq", "-12|-8|-4|0|4|8|12" }, { "s55_oscslave", "freq", "-12|-8|-4|0|4|8|12" },
        { "s55_oscdriver", "width", "=5" },
        { "s55_env", "t1", "=5" }, { "s55_env", "t2", "=5" },
        { "s55_env", "t3", "=5" },
        { "s55_interface", "time1", "=5" }, { "s55_interface", "time2", "=5" },
        { "s2500_env", "a", "MIN||||||MAX" }, { "s2500_env", "a2", "MIN||||||MAX" },
        { "s2500_env", "id", "MIN||||||MAX" }, { "s2500_env", "id2", "MIN||||||MAX" },
        { "s2500_env", "s", "MIN||||||MAX" }, { "s2500_env", "s2", "MIN||||||MAX" },
        { "s2500_env", "fd", "MIN||||||MAX" }, { "s2500_env", "fd2", "MIN||||||MAX" },
        { "s2500_envdly", "dly", "MIN||||||MAX" }, { "s2500_envdly", "dly2", "MIN||||||MAX" },
        { "s2500_envdly", "a", "MIN||||||MAX" }, { "s2500_envdly", "a2", "MIN||||||MAX" },
        { "s2500_envdly", "id", "MIN||||||MAX" }, { "s2500_envdly", "id2", "MIN||||||MAX" },
        { "s2500_envdly", "s", "MIN||||||MAX" }, { "s2500_envdly", "s2", "MIN||||||MAX" },
        { "s2500_envdly", "fd", "MIN||||||MAX" }, { "s2500_envdly", "fd2", "MIN||||||MAX" },
        
        
        { "s2500_resonator", "coarse", "=5" },
        
        { "s2500_resonator", "q", "=5" },
        { "s2500_resonator", "notchf", "-2|-1|0|1|2" },
    };
    // Sweep-Pult: die Skalen wiederholen sich je Kanal
    if (type.startsWith ("x_sweep"))
    {
        const auto tail = param.startsWithChar ('c') && param != "cutf" ? param.substring (2) : param;
        if (tail == "sat") return "CLAS|NEUR|CIRC";
        if (tail == "quality") return "ECO|NORM|HIGH";
        if (tail == "hmg" || tail == "lmg" || tail == "lo" || tail == "hi") return "-15|U|+15";
        if (tail == "hmf") return "500|1k|3k|5k|18k";
        if (tail == "lmf") return "45|220|250|350|3k";
        if (tail == "hmw" || tail == "lmw") return "3|2|1/12";
        if (tail == "blend" || tail == "mix") return "0|25|50|75|100";
    }
    for (const auto& e : table)
        if (type == e.type && param == e.param) return e.spec;
    return {};
}
}
