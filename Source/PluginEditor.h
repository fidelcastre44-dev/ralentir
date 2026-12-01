#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"

class RalentirLook : public juce::LookAndFeel_V4
{
public:
    RalentirLook();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h,
                           float pos, float startAngle, float endAngle, juce::Slider&) override;
    juce::Label* createSliderTextBox (juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&,
                               bool highlighted, bool down) override;
};

class RalentirEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit RalentirEditor (RalentirProcessor&);
    ~RalentirEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    RalentirProcessor& proc;
    RalentirLook look;

    juce::Slider stretch, mix;
    juce::TextButton freeze { "FREEZE" };
    juce::ComboBox smooth;
    juce::Label stretchLabel, mixLabel, smoothLabel, status;

    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using CA = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    std::unique_ptr<SA> stretchAtt, mixAtt;
    std::unique_ptr<BA> freezeAtt;
    std::unique_ptr<CA> smoothAtt;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RalentirEditor)
};
