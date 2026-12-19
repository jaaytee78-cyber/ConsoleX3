#pragma once

#include "AirwindowsUI.h"
#include "PluginProcessor.h"
#include "BinaryData.h"




class CustomStereoMeter : public juce::Component, private juce::Timer
{
public:
    CustomStereoMeter() { startTimerHz(30); }
    void setRmsLevels(float left, float right)
    {
        // IEC-style VU reference: 0 VU corresponds to -18 dBFS RMS.
        constexpr float referenceDb = -18.0f;
        constexpr float displayFloorVu = -20.0f;
        constexpr float displayRangeVu = 23.0f;
        // Treat very low-level residual noise as silence. Without this gate,
        // a host can keep refreshing the RMS target with tiny values after
        // playback stops, preventing the stale-update fallback from engaging.
        constexpr float silenceThreshold = 0.001f; // -60 dBFS RMS
        const auto toPosition = [=](float rms)
        {
            if (!std::isfinite(rms) || rms <= silenceThreshold)
                return 0.0f;

            const float dbfs = 20.0f * std::log10(rms);
            const float vu = dbfs - referenceDb;
            return juce::jlimit(0.0f, 1.0f, (vu - displayFloorVu) / displayRangeVu);
        };
        target[0] = toPosition(left);
        target[1] = toPosition(right);

        // Only genuine signal activity refreshes the hold timer. Some hosts
        // continue delivering RMS messages after transport stops; those
        // silent messages must not keep the needle parked above its rest.
        if (left > silenceThreshold || right > silenceThreshold)
            lastSignalMs = juce::Time::getMillisecondCounter();
    }
    void paint(juce::Graphics& g) override
    {
        // The photorealistic faceplate supplies the VU bay, recessed wells,
        // metal trim and chassis. Keep this component transparent outside the
        // two live ivory meter faces so the meters sit inside those openings.
        // Coordinates are mapped directly to the two inset ivory apertures
        // in consolex3_faceplate_refined.png. The component spans the complete
        // editor, so these proportions stay registered when the host resizes it.
        const auto area = getLocalBounds().toFloat();
        // Aperture coordinates measured against the 1536 x 1024 faceplate
        // artwork. Keep the live faces just inside the machined inner lips.
        const float faceY = area.getHeight() * 0.080f;
        const float faceH = area.getHeight() * 0.250f;
        const float faceW = area.getWidth() * 0.4545f;
        const float faceX[2] = { area.getWidth() * 0.0378f, area.getWidth() * 0.5072f };
        for (int channel=0; channel<2; ++channel)
        {
            auto aperture = juce::Rectangle<float>(area.getX()+faceX[channel],
                                                   area.getY()+faceY, faceW, faceH);
            // Recessed inner gasket and fine warm edge: the metal lip remains
            // visible around the illuminated dial face, rather than reading
            // as a separate floating cream card.
            auto gasket = aperture.expanded(1.2f, 1.2f);
            g.setColour(juce::Colour(0xff080909).withAlpha(0.92f));
            g.fillRoundedRectangle(gasket, 3.5f);
            g.setColour(juce::Colour(0xffb99559).withAlpha(0.55f));
            g.drawRoundedRectangle(gasket, 3.5f, 0.8f);

            auto panel = aperture.reduced(1.0f, 1.0f);
            // Warm ivory illumination, subtly darker at the lower edge.
            juce::ColourGradient faceGlow(
                juce::Colour(0xffffe8c0).withAlpha(0.99f),
                panel.getCentreX(), panel.getY() + panel.getHeight() * 0.18f,
                juce::Colour(0xffd2c19b).withAlpha(1.0f),
                panel.getCentreX(), panel.getBottom(), false);
            faceGlow.addColour(0.56, juce::Colour(0xffeee0bf));
            g.setGradientFill(faceGlow);
            g.fillRoundedRectangle(panel, 2.2f);
            g.setColour(juce::Colours::white.withAlpha(0.24f));
            g.drawRoundedRectangle(panel.reduced(0.7f), 2.0f, 0.65f);
            auto face = panel.reduced(panel.getWidth()*0.025f, panel.getHeight()*0.025f);
            g.setColour(juce::Colour(0xff262522));
            g.setFont(juce::FontOptions(juce::jmax(9.0f, panel.getHeight()*0.085f), juce::Font::bold));
            g.drawText(channel==0 ? "LEFT" : "RIGHT", face.removeFromTop(panel.getHeight()*0.12f), juce::Justification::centred);
            auto scale = face.reduced(face.getWidth()*0.08f, face.getHeight()*0.12f);
            const auto centre = juce::Point<float>(scale.getCentreX(), scale.getBottom()-scale.getHeight()*0.12f);
            const float radius = juce::jmin(scale.getWidth()*0.47f, scale.getHeight()*0.88f);
            const float start = juce::MathConstants<float>::pi*1.15f;
            const float finish = juce::MathConstants<float>::pi*1.85f;
            for (int tick=0; tick<=10; ++tick)
            {
                const float a=start+(finish-start)*(float)tick/10.0f;
                const float r1=radius*0.78f, r2=radius*0.91f;
                juce::Point<float> p1(centre.x+std::cos(a)*r1,centre.y+std::sin(a)*r1);
                juce::Point<float> p2(centre.x+std::cos(a)*r2,centre.y+std::sin(a)*r2);
                g.setColour(juce::Colour(0xff292824));
                g.drawLine(p1.x,p1.y,p2.x,p2.y,tick%5==0?1.7f:1.0f);
                if(tick%2==0)
                {
                    juce::String label = juce::String(-20+tick*2);
                    auto lp=juce::Point<float>(centre.x+std::cos(a)*radius*0.68f,centre.y+std::sin(a)*radius*0.68f);
                    g.setFont(juce::FontOptions(juce::jmax(7.0f,panel.getHeight()*0.055f)));
                    g.drawText(label,juce::Rectangle<float>(lp.x-10.0f,lp.y-6.0f,20.0f,12.0f).toNearestInt(),juce::Justification::centred);
                }
            }
            const float needleAngle=start+(finish-start)*needle[channel];
            juce::Point<float> tip(centre.x+std::cos(needleAngle)*radius*0.78f,centre.y+std::sin(needleAngle)*radius*0.78f);
            g.setColour(juce::Colour(0x55c47b32));
            g.drawLine(centre.x,centre.y,tip.x,tip.y,4.0f);
            g.setColour(juce::Colour(0xffb45b32));
            g.drawLine(centre.x,centre.y,tip.x,tip.y,1.8f);
            g.setColour(juce::Colour(0xff80633e));
            g.fillEllipse(centre.x-4.0f,centre.y-4.0f,8.0f,8.0f);
            g.setColour(juce::Colour(0xff292824));
            g.setFont(juce::FontOptions(juce::jmax(7.0f,panel.getHeight()*0.055f),juce::Font::bold));
            g.drawText("VU  |  RMS  |  0 VU = -18 dBFS",panel.withTrimmedTop(panel.getHeight()*0.88f).toNearestInt(),juce::Justification::centred);
        }
    }
private:
    void timerCallback() override
    {
        // Hosts differ in how they behave when transport stops: some send
        // silent blocks, while others suspend processBlock completely.
        // Start the normal analogue return when RMS updates go stale.
        const auto now = juce::Time::getMillisecondCounter();
        const auto silenceAgeMs = now - lastSignalMs;
        const bool signalHasStopped = silenceAgeMs > 180u;
        if (signalHasStopped)
        {
            target[0] = 0.0f;
            target[1] = 0.0f;
        }

        // Time-based analogue ballistics: behaviour remains consistent if
        // the editor timer runs at a slightly different refresh rate.
        const float dt = 1.0f / 30.0f;
        for (int i = 0; i < 2; ++i)
        {
            constexpr float attackSeconds = 0.30f;
            constexpr float releaseSeconds = 0.30f;
            const float timeConstant = target[i] > needle[i] ? attackSeconds : releaseSeconds;
            const float coefficient = 1.0f - std::exp(-dt / timeConstant);
            needle[i] += (target[i] - needle[i]) * coefficient;

            // Guarantee a true resting position if the host suspends audio.
            if (signalHasStopped && silenceAgeMs > 1800u)
                needle[i] = 0.0f;
            else if (target[i] == 0.0f && needle[i] < 0.0005f)
                needle[i] = 0.0f;
        }
        repaint();
    }
    float target[2]{0.0f,0.0f};
    float needle[2]{0.0f,0.0f};
    juce::uint32 lastSignalMs = juce::Time::getMillisecondCounter();
};

//==============================================================================
class PluginEditor : public juce::AudioProcessorEditor, juce::Slider::Listener
{
public:
    explicit PluginEditor (PluginProcessor&);
    ~PluginEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void sliderValueChanged(juce::Slider *) override;
    void sliderDragStarted(juce::Slider *) override;
    void sliderDragEnded(juce::Slider *) override;
    void sliderDragInternal(juce::Slider *, bool started);
    void updateTrackProperties();
    void updatePluginSize();
    void idle();
    
    struct IdleTimer : juce::Timer
        {
            IdleTimer(PluginEditor *ed) : ed(ed) {}
            ~IdleTimer() override = default;
            void timerCallback() override { ed->idle(); }
            PluginEditor *ed;
        };


private:
    // This reference is provided as a quick way for your editor to
    // access the processor object that created it.
    PluginProcessor& processorRef; //quick ref
    
    std::unique_ptr<IdleTimer> idleTimer;
    AirwindowsLookAndFeel airwindowsLookAndFeel;
    AirwindowsMeter meter;
    CustomStereoMeter customStereoMeter;
    juce::Image customFaceplate;
    float lastPeakLeft = 0.0f;
    float lastPeakRight = 0.0f;
    float lastRmsLeft = 0.0f;
    float lastRmsRight = 0.0f;
    float aspectRatio = 1.0;
 
    juce::Slider HIGKnob { "High" };
    juce::Slider HMGKnob { "HMid" };
    juce::Slider LMGKnob { "LMid" };
    juce::Slider BSGKnob { "Bass" };
    juce::Slider HIFKnob { "Freq" };
    juce::Slider HMFKnob { "Freq" };
    juce::Slider LMFKnob { "Freq" };
    juce::Slider BSFKnob { "Freq" };
    
    juce::Slider THRKnob { "Threshold" };
    juce::Slider ATKKnob { "Attack" };
    juce::Slider RLSKnob { "Release" };
    juce::Slider RATKnob { "Inv/Wet" };
    
    juce::Slider TRMKnob { "Input" };
    juce::Slider MDEKnob { "Channel / Buss" };
    juce::Slider DISKnob { "Meter Mode" };
    juce::Slider SMOKnob { "Smoothing" };
    juce::Slider MORKnob { "More" };
    
    juce::Slider LOPKnob { "Low-pass" };
    juce::Slider LPQKnob { "Resonance" };
    juce::Slider HIPKnob { "High-pass" };
    juce::Slider HPQKnob { "Resonance" };
    
    juce::Slider PANKnob { "Pan" };
    juce::Slider FADKnob { "Fader" };

    juce::Colour hostTrackColour = juce::Colours::lightgrey;
    juce::String hostTrackName = juce::String();
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginEditor)
};
