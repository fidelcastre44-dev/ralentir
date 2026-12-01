#include "PluginEditor.h"

namespace colours
{
    const juce::Colour bg     { 0xff121214 };
    const juce::Colour panel  { 0xff1c1c20 };
    const juce::Colour track  { 0xff2c2c33 };
    const juce::Colour accent { 0xff9fd3ff };
    const juce::Colour freeze { 0xffe8f6ff };
    const juce::Colour text   { 0xffd8d8de };
    const juce::Colour dim    { 0xff7a7a85 };
}

RalentirLook::RalentirLook()
{
    setColour (juce::ComboBox::backgroundColourId, colours::panel);
    setColour (juce::ComboBox::outlineColourId, colours::track);
    setColour (juce::ComboBox::textColourId, colours::text);
    setColour (juce::ComboBox::arrowColourId, colours::dim);
    setColour (juce::PopupMenu::backgroundColourId, colours::panel);
    setColour (juce::PopupMenu::textColourId, colours::text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, colours::track);
    setColour (juce::Slider::textBoxTextColourId, colours::text);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Label::textColourId, colours::text);
    setColour (juce::TextButton::textColourOffId, colours::dim);
    setColour (juce::TextButton::textColourOnId, colours::bg);
}

void RalentirLook::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h,
                                     float pos, float startAngle, float endAngle, juce::Slider&)
{
    const auto bounds = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (6.0f);
    const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto centre = bounds.getCentre();
    const float thickness = juce::jmax (3.0f, radius * 0.12f);
    const float arcRadius = radius - thickness * 0.5f;
    const float angle = startAngle + pos * (endAngle - startAngle);

    juce::Path bgArc;
    bgArc.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, startAngle, endAngle, true);
    g.setColour (colours::track);
    g.strokePath (bgArc, juce::PathStrokeType (thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    juce::Path valueArc;
    valueArc.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, startAngle, angle, true);
    g.setColour (colours::accent);
    g.strokePath (valueArc, juce::PathStrokeType (thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    const float dotR = thickness * 0.75f;
    const juce::Point<float> dot (centre.x + arcRadius * std::sin (angle),
                                  centre.y - arcRadius * std::cos (angle));
    g.setColour (colours::freeze);
    g.fillEllipse (dot.x - dotR, dot.y - dotR, dotR * 2.0f, dotR * 2.0f);
}

juce::Label* RalentirLook::createSliderTextBox (juce::Slider& s)
{
    auto* l = LookAndFeel_V4::createSliderTextBox (s);
    const bool big = s.getTextBoxHeight() > 20;
    l->setFont (juce::FontOptions (big ? 20.0f : 13.0f, big ? juce::Font::bold : juce::Font::plain));
    l->setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
    l->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
    return l;
}

void RalentirLook::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&,
                                         bool highlighted, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    const bool on = b.getToggleState();

    g.setColour (on ? colours::freeze : (highlighted || down ? colours::track : colours::panel));
    g.fillRoundedRectangle (r, 10.0f);

    g.setColour (on ? colours::accent : colours::track);
    g.drawRoundedRectangle (r, 10.0f, 1.5f);
}

//==============================================================================
RalentirEditor::RalentirEditor (RalentirProcessor& p)
    : AudioProcessorEditor (p), proc (p)
{
    setLookAndFeel (&look);

    stretch.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    stretch.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 120, 26);
    stretch.setDoubleClickReturnValue (true, 1.0);
    addAndMakeVisible (stretch);

    mix.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    mix.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 18);
    mix.setDoubleClickReturnValue (true, 1.0);
    addAndMakeVisible (mix);

    freeze.setClickingTogglesState (true);
    addAndMakeVisible (freeze);

    smooth.addItemList (RalentirProcessor::smoothChoices(), 1);
    addAndMakeVisible (smooth);

    auto setupLabel = [this] (juce::Label& l, const juce::String& t)
    {
        l.setText (t, juce::dontSendNotification);
        l.setJustificationType (juce::Justification::centred);
        l.setColour (juce::Label::textColourId, colours::dim);
        l.setFont (juce::FontOptions (12.0f));
        addAndMakeVisible (l);
    };
    setupLabel (stretchLabel, "STRETCH");
    setupLabel (mixLabel, "MIX");
    setupLabel (smoothLabel, "SMOOTH");

    status.setJustificationType (juce::Justification::centredRight);
    status.setFont (juce::FontOptions (12.0f));
    status.setColour (juce::Label::textColourId, colours::dim);
    addAndMakeVisible (status);

    stretchAtt = std::make_unique<SA> (proc.apvts, "stretch", stretch);
    mixAtt     = std::make_unique<SA> (proc.apvts, "mix", mix);
    freezeAtt  = std::make_unique<BA> (proc.apvts, "freeze", freeze);
    smoothAtt  = std::make_unique<CA> (proc.apvts, "smooth", smooth);

    setSize (480, 300);
    startTimerHz (15);
}

RalentirEditor::~RalentirEditor()
{
    setLookAndFeel (nullptr);
}

void RalentirEditor::paint (juce::Graphics& g)
{
    g.fillAll (colours::bg);

    g.setColour (colours::text);
    g.setFont (juce::FontOptions (18.0f, juce::Font::bold));
    g.drawText ("RALENTIR", 20, 14, 200, 24, juce::Justification::centredLeft);

    g.setColour (colours::panel);
    g.fillRoundedRectangle (getLocalBounds().toFloat().withTrimmedTop (50.0f).reduced (12.0f), 14.0f);
}

void RalentirEditor::resized()
{
    status.setBounds (getWidth() - 260, 14, 240, 24);

    auto area = getLocalBounds().withTrimmedTop (50).reduced (24);

    auto left = area.removeFromLeft (230);
    stretchLabel.setBounds (left.removeFromTop (18));
    stretch.setBounds (left);

    area.removeFromLeft (20);
    freeze.setBounds (area.removeFromTop (70));
    area.removeFromTop (16);

    auto bottom = area;
    auto smoothArea = bottom.removeFromLeft (bottom.getWidth() / 2).reduced (4, 0);
    smoothLabel.setBounds (smoothArea.removeFromTop (18));
    smooth.setBounds (smoothArea.removeFromTop (28));

    auto mixArea = bottom.reduced (4, 0);
    mixLabel.setBounds (mixArea.removeFromTop (18));
    mix.setBounds (mixArea);
}

void RalentirEditor::timerCallback()
{
    const float lag = proc.engine.lagSeconds.load();
    juce::String s;

    if (freeze.getToggleState())
        s = "freeze";
    else if (lag < 0.05f)
        s = "direct";
    else
        s = "retard " + juce::String (lag, 1) + " s";

    if (proc.engine.memoryFull.load())
        s << juce::String::fromUTF8 ("  \xc2\xb7  m\xc3\xa9moire pleine");

    status.setText (s, juce::dontSendNotification);
}
