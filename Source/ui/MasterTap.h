#pragma once

#include <JuceHeader.h>
#include "../engine/AudioEngine.h"

namespace riff
{
/**
    The master output, for every meter that shows it at once (the MultiMeter window, the console's meter, the mixer's
    master section): the engine hands out its samples once, so each reader takes them from here instead - each gets
    every sample that arrived since it last asked (up to `maxSamples`, the newest). Message thread.
*/
namespace mastertap
{
    struct Hub
    {
        static constexpr int size = 1 << 17;
        std::vector<float> l = std::vector<float> (size), r = std::vector<float> (size);
        std::vector<float> scratchL = std::vector<float> (65536), scratchR = std::vector<float> (65536);
        juce::int64 written = 0;
        std::map<const void*, juce::int64> positions;
    };

    inline int read (AudioEngine& engine, const void* reader, float* left, float* right, int maxSamples)
    {
        static std::map<AudioEngine*, Hub> hubs;
        auto& hub = hubs[&engine];

        // (everything new from the engine first)
        for (;;)
        {
            const auto n = engine.readMaster (hub.scratchL.data(), hub.scratchR.data(), (int) hub.scratchL.size());
            for (int i = 0; i < n; ++i)
            {
                const auto at = (size_t) ((hub.written + i) & (Hub::size - 1));
                hub.l[at] = hub.scratchL[(size_t) i];
                hub.r[at] = hub.scratchR[(size_t) i];
            }
            hub.written += n;
            if (n < (int) hub.scratchL.size())
                break;
        }

        auto& position = hub.positions[reader];
        if (position == 0 || position > hub.written)
            position = hub.written;   // (a new reader: from now on)
        const auto from = juce::jmax (position, hub.written - (juce::int64) juce::jmin (maxSamples, Hub::size));
        const auto count = (int) (hub.written - from);
        for (int i = 0; i < count; ++i)
        {
            const auto at = (size_t) ((from + i) & (Hub::size - 1));
            left[i] = hub.l[at];
            right[i] = hub.r[at];
        }
        position = hub.written;
        return count;
    }

}
}
