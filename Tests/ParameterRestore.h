#pragma once

// Parameter checks shared by the processor tests and the built-VST3 tests. Include after JUCE.

#include <cmath>
#include <fstream>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace parameter_restore
{
inline void require (bool condition, const std::string& message)
{
    if (! condition)
        throw std::runtime_error (message);
}

// The set pluginval checks. It leaves out the bypass and MIDI CC parameters that JUCE's VST3
// wrapper adds, which are not in the plug-in's state.
inline std::vector<juce::AudioProcessorParameter*> automatableParameters (const juce::AudioProcessor& processor)
{
    std::vector<juce::AudioProcessorParameter*> parameters;
    for (auto* parameter : processor.getParameters())
        if (parameter->isAutomatable() && parameter != processor.getBypassParameter())
            parameters.push_back (parameter);
    return parameters;
}

// Any normalised value, so nearly always between the steps of a switch, choice, integer or
// stepped range, the way a host sends automation.
inline void setInBetweenValues (juce::AudioProcessor& processor, unsigned int seed)
{
    std::mt19937 generator (seed);
    std::uniform_real_distribution<float> between (0.02f, 0.98f);
    for (auto* parameter : automatableParameters (processor))
        parameter->setValueNotifyingHost (between (generator));
}

inline std::vector<float> hostReadings (const juce::AudioProcessor& processor)
{
    std::vector<float> readings;
    for (auto* parameter : automatableParameters (processor))
        readings.push_back (parameter->getValue());
    return readings;
}

// Names every parameter that reads differently, not only the first.
inline void requireReadings (const juce::AudioProcessor& processor, const std::vector<float>& expected, const std::string& context)
{
    const auto parameters = automatableParameters (processor);
    require (! parameters.empty() && parameters.size() == expected.size(), context + ": parameter count changed");
    std::ostringstream wrong;
    for (size_t i = 0; i < parameters.size(); ++i)
        if (! (std::abs (parameters[i]->getValue() - expected[i]) < 1.0e-4f))
            wrong << " [" << parameters[i]->getName (128).toStdString() << ": expected " << expected[i]
                  << ", reads " << parameters[i]->getValue() << ']';
    require (wrong.str().empty(), context + ':' + wrong.str());
}

inline juce::MemoryBlock save (juce::AudioProcessor& processor)
{
    juce::MemoryBlock state;
    processor.getStateInformation (state);
    return state;
}

inline void restore (juce::AudioProcessor& processor, const juce::MemoryBlock& state)
{
    processor.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
}

// One saved state must always read back the same, whatever the parameters were before the
// restore, and must save again byte for byte. A hosted VST3 reports the last number the host
// sent until a state is restored, so the first restore gives the readings to compare with.
inline void verifyStateRoundTrip (juce::AudioProcessor& processor, const std::string& context)
{
    for (unsigned int trial = 1; trial <= 6; ++trial)
    {
        setInBetweenValues (processor, 2 * trial);
        const auto saved = save (processor);
        restore (processor, saved);
        const auto readings = hostReadings (processor);

        setInBetweenValues (processor, 2 * trial + 1);
        restore (processor, saved);
        requireReadings (processor, readings, context + " did not read back after a restore");
        require (save (processor) == saved, context + " saved a different state after a restore");
    }
}

// Tests/Fixtures/released-preset.xml was saved by the 0.1.0 code. released-preset.txt holds what
// that code read back from it: "param", name, normalised value, and "mseg", property, points.
using Expected = std::vector<std::pair<std::string, std::string>>;

inline Expected readExpected (const std::string& path, const std::string& kind)
{
    std::ifstream file (path);
    Expected entries;
    std::string line, lineKind, name, value;
    while (std::getline (file, line))
    {
        std::istringstream fields (line);
        if (std::getline (fields, lineKind, '\t') && std::getline (fields, name, '\t') && std::getline (fields, value) && lineKind == kind)
            entries.push_back ({ name, value });
    }
    require (! entries.empty(), "no " + kind + " entries in " + path);
    return entries;
}

// Checks the names and order too.
inline void requireReleasedParameters (const juce::AudioProcessor& processor, const std::string& path, const std::string& context)
{
    const auto parameters = automatableParameters (processor);
    const auto expected = readExpected (path, "param");
    require (parameters.size() == expected.size(), context + ": parameter count changed");
    std::vector<float> values;
    for (size_t i = 0; i < parameters.size(); ++i)
    {
        require (parameters[i]->getName (128).toStdString() == expected[i].first, context + ": parameter order or name changed at " + expected[i].first);
        values.push_back (std::stof (expected[i].second));
    }
    requireReadings (processor, values, context + " loads differently");
}
} // namespace parameter_restore
