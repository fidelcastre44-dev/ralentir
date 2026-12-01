#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    constexpr float maxStretch = 10000.0f;

    juce::String stretchToText (float v, int)
    {
        if (v < 10.0f)   return juce::String::charToString (0x00D7) + juce::String (v, 2);
        if (v < 100.0f)  return juce::String::charToString (0x00D7) + juce::String (v, 1);
        return juce::String::charToString (0x00D7) + juce::String (juce::roundToInt (v));
    }

    float textToStretch (const juce::String& t)
    {
        return juce::jlimit (1.0f, maxStretch,
                             t.retainCharacters ("0123456789.,").replaceCharacter (',', '.').getFloatValue());
    }
}

const juce::StringArray& RalentirProcessor::smoothChoices()
{
    static const juce::StringArray c { "0.05 s", "0.1 s", "0.2 s", "0.4 s", "0.8 s", "1.6 s", "3.2 s" };
    return c;
}

float RalentirProcessor::smoothSeconds (int index)
{
    static const float s[] { 0.05f, 0.1f, 0.2f, 0.4f, 0.8f, 1.6f, 3.2f };
    return s[juce::jlimit (0, 6, index)];
}

juce::AudioProcessorValueTreeState::ParameterLayout RalentirProcessor::createLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;

    // Courbe logarithmique : la moitié de la course = x100.
    const float logMax = std::log (maxStretch);
    juce::NormalisableRange<float> stretchRange (
        1.0f, maxStretch,
        [logMax] (float, float, float v) { return std::exp (v * logMax); },
        [logMax] (float, float, float s) { return std::log (juce::jmax (1.0f, s)) / logMax; });

    p.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "slow", 1 }, "Ralenti", stretchRange, 1.0f,
        juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction (stretchToText)
            .withValueFromStringFunction (textToStretch)));

    p.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "drone", 1 }, "Drone", juce::NormalisableRange<float> (0.0f, 1.0f), 0.0f,
        juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + " %"; })));

    p.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "grain", 1 }, "Grain", juce::NormalisableRange<float> (10.0f, 250.0f, 0.0f, 0.5f), 80.0f,
        juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + " ms"; })));

    p.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "smooth", 1 }, "Smooth", smoothChoices(), 3));

    return { p.begin(), p.end() };
}

RalentirProcessor::RalentirProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "RalentirState", createLayout())
{
    slowParam   = apvts.getRawParameterValue ("slow");
    droneParam  = apvts.getRawParameterValue ("drone");
    grainParam  = apvts.getRawParameterValue ("grain");
    smoothParam = apvts.getRawParameterValue ("smooth");
}

bool RalentirProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

void RalentirProcessor::prepareToPlay (double sampleRate, int)
{
    engine.prepare (sampleRate, juce::jmax (1, getTotalNumOutputChannels()));
}

void RalentirProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, buffer.getNumSamples());

    engine.process (buffer,
                    slowParam->load(),
                    grainParam->load() * 0.001f,
                    droneParam->load(),
                    smoothSeconds ((int) smoothParam->load()));
}

juce::AudioProcessorEditor* RalentirProcessor::createEditor()
{
    return new RalentirEditor (*this);
}

void RalentirProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void RalentirProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new RalentirProcessor();
}
