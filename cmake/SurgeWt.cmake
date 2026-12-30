# Ein paar Wavetables aus Surge XT (GPL-3.0-or-later) fest ins Binary einbetten.
file(GLOB _wt ${SURGE_DIR}/resources/data/wavetables/Basic/*.wt)
foreach(n "PWM" "Saw Sync" "Sweepy" "Flangy" "Multi Bandpass Sweep" "Sawtooth Reso" "Primes" "Ripple" "Circle" "Emphasis")
    list(APPEND _wt "${SURGE_DIR}/resources/data/wavetables/Generated/${n}.wt")
endforeach()
list(SORT _wt)
juce_add_binary_data(SurgeWavetables NAMESPACE SurgeWt HEADER_NAME SurgeWt.h SOURCES ${_wt})
set_target_properties(SurgeWavetables PROPERTIES POSITION_INDEPENDENT_CODE TRUE)
