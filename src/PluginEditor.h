// The Monas panel (the plug-in was called Unofficial Clouds until version 0.6.0). Laid out at 680 x 664 units in the "gold
// sections" look of the Anamnesis plugin; there is no zoom menu. Only the look changed in 0.6.0: the controls are the same
// parameters as before, in the same order.
//
// Drawing is split in two so the panel stays light to draw:
//   - the fixed artwork (frames, titles, labels, knob arcs, the fixed parts of the flow lines) is a child component drawn
//     once into a stored picture (redrawn only when the window opens or the display scale changes);
//   - 30 times a second only the live areas are redrawn: the recording-buffer picture with its marker and band, the moving
//     ends of the two flow lines from Position and Size, and the value texts under the knobs (only when one changed).

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <vector>
#include "PluginProcessor.h"
#include "Controls.h"

// A text on the panel and the room it has (panel units, x only), for the check program.
struct MonasFitItem
{
    juce::String what, text;
    juce::Font font;
    float x0, x1;
};

// Where a knob sits (panel units) and what it is, for the panel and the check program.
struct MonasKnobSpec { const char* id; const char* label; float x, y; };

class MonasPanel : public juce::Component, private juce::Timer
{
public:
    explicit MonasPanel (CloudsAudioProcessor&);
    ~MonasPanel() override;

    void paintOverChildren (juce::Graphics&) override;

    // ---- for the check program ----
    juce::Component& getBackdrop() { return backdrop; }
    static juce::Array<juce::Rectangle<int>> liveAreas();      // the areas redrawn 30 times a second (panel units)
    static std::vector<MonasFitItem> fitItems();                // every text and the room it has
    static constexpr int kNumKnobs = 10;
    static const MonasKnobSpec& knobSpec (int i);
    const juce::String& getValueText (int i) const { return values[(size_t) i]; }
    void refreshTexts() { readPicture(); updateTexts(); }       // what the 30-times-a-second timer does, without repainting
    static const char* hiddenReason (int hiddenCode);           // the text shown in place of the picture (codes 2, 3, 1)
    // The two flow lines from Position and Size: where each one ends on the recording buffer (panel x), and whether it
    // reaches it at all (it stops short when the mode has no marker / band).
    struct FlowEnds { bool position = false, size = false; float positionX = 0.0f, sizeX = 0.0f; };
    FlowEnds getFlowEnds() const;
    void setFlowOverride (bool on, float positionX, float sizeX) { override_ = on; overridePos = positionX; overrideSize = sizeX; }
    // How many times the two lines would cross, and how many were drawn with a hop (the lane order is chosen to avoid any).
    static int planFlowCrossings (const FlowEnds&, bool* hopDrawn = nullptr);
    // Shows a made-up picture instead of the processor's (the check feeds a test picture; it cannot rely on audio here).
    void injectPicture (const WaveformPicture::Snapshot& s) { injected = s; useInjected = true; readPicture(); }
    AnmButton& getTriggerButton() { return *trigger; }
    static constexpr float kWaveX = 24.0f, kWaveY = 62.0f, kWaveW = 632.0f, kWaveH = 62.0f;   // the picture's box

private:
    struct Backdrop : public juce::Component
    {
        explicit Backdrop (MonasPanel& p) : owner (p) {}
        void paint (juce::Graphics& g) override { owner.paintBackdrop (g); }
        MonasPanel& owner;
    };

    void timerCallback() override;
    void readPicture();
    juce::String valueTextFor (int i, double v) const;
    void updateTexts();
    void paintBackdrop (juce::Graphics&);
    void paintBuffer (juce::Graphics&);
    void paintFlowLines (juce::Graphics&);

    CloudsAudioProcessor& proc;
    AnmLookAndFeel lnf;
    Backdrop backdrop { *this };
    std::vector<std::unique_ptr<AnmKnob>> knobs;
    std::vector<std::unique_ptr<AnmSegments>> segments;
    std::unique_ptr<AnmButton> trigger;
    WaveformPicture::Snapshot snap;
    bool haveSnap = false;
    bool useInjected = false;
    WaveformPicture::Snapshot injected;
    bool override_ = false;
    float overridePos = 0.0f, overrideSize = 0.0f;
    std::array<juce::String, (size_t) kNumKnobs> values;
};

class CloudsEditor : public juce::AudioProcessorEditor
{
public:
    explicit CloudsEditor (CloudsAudioProcessor&);
    void paint (juce::Graphics&) override;
    MonasPanel& getPanel() { return panel; }

private:
    MonasPanel panel;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CloudsEditor)
};
