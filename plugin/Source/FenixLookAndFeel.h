#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace fenixui {

inline const juce::Colour bg{0xff0d0e12};
inline const juce::Colour panel{0xff161920};
inline const juce::Colour panelHi{0xff1f232c};
inline const juce::Colour accent{0xffff5a1f};   // FEN!X orange
inline const juce::Colour accent2{0xffffb020};  // amber for locks / highlights
inline const juce::Colour text{0xffe8e8ea};
inline const juce::Colour textDim{0xff8a8f9c};

class LookAndFeel final : public juce::LookAndFeel_V4 {
public:
    LookAndFeel() {
        setColour(juce::ResizableWindow::backgroundColourId, bg);
        setColour(juce::ComboBox::backgroundColourId, panelHi);
        setColour(juce::ComboBox::outlineColourId, juce::Colour(0xff2a2f3a));
        setColour(juce::ComboBox::textColourId, text);
        setColour(juce::ComboBox::arrowColourId, accent);
        setColour(juce::PopupMenu::backgroundColourId, panel);
        setColour(juce::PopupMenu::highlightedBackgroundColourId, accent.withAlpha(0.8f));
        setColour(juce::PopupMenu::textColourId, text);
        setColour(juce::PopupMenu::headerTextColourId, accent);
        setColour(juce::TextButton::buttonColourId, panelHi);
        setColour(juce::TextButton::buttonOnColourId, accent);
        setColour(juce::TextButton::textColourOffId, text);
        setColour(juce::TextButton::textColourOnId, juce::Colours::black);
        setColour(juce::Label::textColourId, text);
        setColour(juce::Slider::textBoxTextColourId, text);
        setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour(juce::Slider::trackColourId, accent);
        setColour(juce::Slider::backgroundColourId, panelHi);
        setColour(juce::Slider::thumbColourId, accent);
        setColour(juce::ToggleButton::textColourId, text);
        setColour(juce::ToggleButton::tickColourId, accent);
        setColour(juce::ToggleButton::tickDisabledColourId, textDim);
    }

    void drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1,
                          juce::Slider&) override {
        const auto bounds = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y), static_cast<float>(w), static_cast<float>(h)).reduced(4.0f);
        const float r = juce::jmin(bounds.getWidth(), bounds.getHeight()) * 0.5f;
        const auto c = bounds.getCentre();
        const float angle = a0 + pos * (a1 - a0);
        const float stroke = 4.0f;

        juce::Path track;
        track.addCentredArc(c.x, c.y, r - stroke, r - stroke, 0.0f, a0, a1, true);
        g.setColour(panelHi.brighter(0.15f));
        g.strokePath(track, juce::PathStrokeType(stroke, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        juce::Path value;
        value.addCentredArc(c.x, c.y, r - stroke, r - stroke, 0.0f, a0, angle, true);
        g.setColour(accent);
        g.strokePath(value, juce::PathStrokeType(stroke, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        g.setColour(panel.brighter(0.05f));
        g.fillEllipse(juce::Rectangle<float>(r * 1.25f, r * 1.25f).withCentre(c));
        const auto tip = c.getPointOnCircumference(r * 0.55f, angle);
        g.setColour(text);
        g.drawLine(c.x, c.y, tip.x, tip.y, 2.0f);
    }

    juce::Font getComboBoxFont(juce::ComboBox&) override { return juce::Font(juce::FontOptions(13.0f)); }
    juce::Font getTextButtonFont(juce::TextButton&, int) override { return juce::Font(juce::FontOptions(13.0f, juce::Font::bold)); }
};

}  // namespace fenixui
