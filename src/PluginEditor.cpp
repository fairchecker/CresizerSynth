#include "PluginEditor.hpp"

#include "params/ParameterIDs.hpp"

CresizerAudioProcessorEditor::CresizerAudioProcessorEditor (CresizerAudioProcessor& p)
    : AudioProcessorEditor (&p),
      processor_ (p),
      keyboardComponent_ (p.getKeyboardState(), juce::MidiKeyboardComponent::horizontalKeyboard)
{
    buildControls (getAPVTSRef (processor_));

    keyboardComponent_.setAvailableRange (48, 84);   // C3..C6
    keyboardComponent_.setLowestVisibleKey (48);
    keyboardComponent_.setKeyPressBaseOctave (4);    // QWERTY starts at C4
    keyboardComponent_.setKeyWidth (34.0f);
    addAndMakeVisible (keyboardComponent_);

    setSize (780, 544);
}

CresizerAudioProcessorEditor::~CresizerAudioProcessorEditor()
{
    // Editor can close while keys are held; release them for the audio thread.
    processor_.releaseGuiNotes();
}

void CresizerAudioProcessorEditor::parentHierarchyChanged()
{
    requestKeyboardFocus();
}

void CresizerAudioProcessorEditor::visibilityChanged()
{
    if (isShowing())
        requestKeyboardFocus();
}

void CresizerAudioProcessorEditor::requestKeyboardFocus()
{
    // Keep polling: combo popups and host windows can take focus away later.
    startTimer (100);
}

void CresizerAudioProcessorEditor::timerCallback()
{
    if (! isShowing())
    {
        stopTimer();
        return;
    }

    // A combo popup owns focus while it is open; stealing it back would close it.
    if (waveformCombo_.isPopupActive() || filterTypeCombo_.isPopupActive() || filterModeCombo_.isPopupActive())
        return;

    if (auto* peer = getPeer())
        if (! peer->isFocused())
            return;

    auto* focused = juce::Component::getCurrentlyFocusedComponent();

    // Do not steal focus from an editable slider value.
    if (dynamic_cast<juce::TextEditor*> (focused) != nullptr)
        return;

    if (focused != nullptr && focused != this && ! isParentOf (focused))
        return;

    if (! keyboardComponent_.hasKeyboardFocus (false))
        keyboardComponent_.grabKeyboardFocus();
}

void CresizerAudioProcessorEditor::buildControls (juce::AudioProcessorValueTreeState& apvts)
{
    attackSlider_.setSliderStyle (juce::Slider::LinearHorizontal);
    attackSlider_.setTextBoxStyle (juce::Slider::TextBoxRight, false, 60, 20);
    addAndMakeVisible (attackSlider_);

    decaySlider_.setSliderStyle (juce::Slider::LinearHorizontal);
    decaySlider_.setTextBoxStyle (juce::Slider::TextBoxRight, false, 60, 20);
    addAndMakeVisible (decaySlider_);

    sustainSlider_.setSliderStyle (juce::Slider::LinearHorizontal);
    sustainSlider_.setTextBoxStyle (juce::Slider::TextBoxRight, false, 60, 20);
    addAndMakeVisible (sustainSlider_);

    releaseSlider_.setSliderStyle (juce::Slider::LinearHorizontal);
    releaseSlider_.setTextBoxStyle (juce::Slider::TextBoxRight, false, 60, 20);
    addAndMakeVisible (releaseSlider_);

    gainSlider_.setSliderStyle (juce::Slider::LinearHorizontal);
    gainSlider_.setTextBoxStyle (juce::Slider::TextBoxRight, false, 60, 20);
    addAndMakeVisible (gainSlider_);

    waveformCombo_.addItem ("Sine", 1);
    waveformCombo_.addItem ("Saw", 2);
    waveformCombo_.addItem ("Square", 3);
    waveformCombo_.addItem ("Triangle", 4);
    addAndMakeVisible (waveformCombo_);

    filterCutoffSlider_.setSliderStyle (juce::Slider::LinearHorizontal);
    filterCutoffSlider_.setTextBoxStyle (juce::Slider::TextBoxRight, false, 80, 20);
    addAndMakeVisible (filterCutoffSlider_);

    filterResonanceSlider_.setSliderStyle (juce::Slider::LinearHorizontal);
    filterResonanceSlider_.setTextBoxStyle (juce::Slider::TextBoxRight, false, 60, 20);
    addAndMakeVisible (filterResonanceSlider_);

    filterTypeCombo_.addItem ("Lowpass", 1);
    filterTypeCombo_.addItem ("Highpass", 2);
    addAndMakeVisible (filterTypeCombo_);

    filterModeCombo_.addItemList ({ "Low / High", "Bandpass", "Notch" }, 1);
    addAndMakeVisible (filterModeCombo_);
    filterModeCombo_.onChange = [this] { filterTypeCombo_.setEnabled (filterModeCombo_.getSelectedId() == 1); };
    filterModeAttachment_ = std::make_unique<juce::ComboBoxParameterAttachment> (
        *apvts.getParameter (ParamID::filterMode), filterModeCombo_);
    filterModeCombo_.onChange();

    const char* ids[] = { ParamID::lfoRate, ParamID::lfoDepth, ParamID::distDrive, ParamID::distMix,
                          ParamID::delayTime, ParamID::delayFeedback, ParamID::delayMix };
    for (size_t i = 0; i < effectSliders_.size(); ++i)
    {
        auto& slider = effectSliders_[i];
        auto& param = *apvts.getParameter (ids[i]);
        slider.setName (param.getName (64));
        slider.setSliderStyle (juce::Slider::LinearHorizontal);
        slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 72, 20);
        slider.setMouseClickGrabsKeyboardFocus (false);
        addAndMakeVisible (slider);
        effectAttachments_[i] = std::make_unique<juce::SliderParameterAttachment> (param, slider);
    }

    filterEnabledButton_.setButtonText ("Enabled");
    addAndMakeVisible (filterEnabledButton_);

    if (auto* attackParam = apvts.getParameter (juce::String (ParamID::attack)))
    {
        attackAttachment_.reset (new juce::SliderParameterAttachment (*attackParam, attackSlider_));
        attackAttachment_->sendInitialUpdate ();
    }

    if (auto* decayParam = apvts.getParameter (juce::String (ParamID::decay)))
    {
        decayAttachment_.reset (new juce::SliderParameterAttachment (*decayParam, decaySlider_));
        decayAttachment_->sendInitialUpdate ();
    }

    if (auto* sustainParam = apvts.getParameter (juce::String (ParamID::sustain)))
    {
        sustainAttachment_.reset (new juce::SliderParameterAttachment (*sustainParam, sustainSlider_));
        sustainAttachment_->sendInitialUpdate ();
    }

    if (auto* releaseParam = apvts.getParameter (juce::String (ParamID::release)))
    {
        releaseAttachment_.reset (new juce::SliderParameterAttachment (*releaseParam, releaseSlider_));
        releaseAttachment_->sendInitialUpdate ();
    }

    if (auto* gainParam = apvts.getParameter (juce::String (ParamID::gain)))
    {
        gainAttachment_.reset (new juce::SliderParameterAttachment (*gainParam, gainSlider_));
        gainAttachment_->sendInitialUpdate ();
    }

    if (auto* waveformParam = apvts.getParameter (juce::String (ParamID::waveform)))
    {
        waveformAttachment_.reset (new juce::ComboBoxParameterAttachment (*waveformParam, waveformCombo_));
        waveformAttachment_->sendInitialUpdate ();
    }

    if (auto* cutoffParam = apvts.getParameter (juce::String (ParamID::filterCutoff)))
    {
        filterCutoffAttachment_.reset (new juce::SliderParameterAttachment (*cutoffParam, filterCutoffSlider_));
        filterCutoffAttachment_->sendInitialUpdate ();
    }

    if (auto* resonanceParam = apvts.getParameter (juce::String (ParamID::filterResonance)))
    {
        filterResonanceAttachment_.reset (new juce::SliderParameterAttachment (*resonanceParam, filterResonanceSlider_));
        filterResonanceAttachment_->sendInitialUpdate ();
    }

    if (auto* typeParam = apvts.getParameter (juce::String (ParamID::filterType)))
    {
        filterTypeAttachment_.reset (new juce::ComboBoxParameterAttachment (*typeParam, filterTypeCombo_));
        filterTypeAttachment_->sendInitialUpdate ();
    }

    if (auto* enabledParam = apvts.getParameter (juce::String (ParamID::filterEnabled)))
    {
        filterEnabledAttachment_.reset (new juce::ButtonParameterAttachment (*enabledParam, filterEnabledButton_));
        filterEnabledAttachment_->sendInitialUpdate ();
    }

    // Keep QWERTY focus on the keyboard while the user drags sliders or opens
    // combo boxes; otherwise the first mouse click silently stops note input.
    juce::Component* const controls[] =
    {
        &attackSlider_, &decaySlider_, &sustainSlider_, &releaseSlider_, &gainSlider_,
        &waveformCombo_, &filterCutoffSlider_, &filterResonanceSlider_, &filterTypeCombo_,
        &filterEnabledButton_, &filterModeCombo_
    };

    for (auto* control : controls)
        control->setMouseClickGrabsKeyboardFocus (false);
}

namespace
{
    constexpr int rowHeight = 36;
    constexpr int effectRows[] = { 1, 2, 5, 6, 9, 10, 11 };
}

void CresizerAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff192027));
    g.setColour (juce::Colour (0xff242e37));
    for (int x : { 12, 396 })
        g.fillRoundedRectangle (static_cast<float> (x), 12.0f, 372.0f, 444.0f, 8.0f);

    auto title = [&g] (const char* text, int x, int row)
    {
        g.setColour (juce::Colour (0xff87ded0));
        g.drawText (text, x, 18 + row * rowHeight, 340, 30, juce::Justification::centredLeft);
    };
    title ("OSCILLATOR  /  ADSR", 24, 0);
    title ("TREMOLO", 408, 0);
    title ("DISTORTION", 408, 4);
    title ("DELAY", 408, 8);

    g.setColour (juce::Colours::white);
    const char* labels[] = { "Waveform", "Attack", "Decay", "Sustain", "Release", "Master (dB)",
                             "Filter", "Mode", "Low / High", "Cutoff", "Resonance" };
    for (int i = 0; i < 11; ++i)
        g.drawText (labels[i], 24, 18 + (i + 1) * rowHeight, 96, 30, juce::Justification::centredLeft);

    const char* effects[] = { "Rate (Hz)", "Depth", "Drive (dB)", "Mix", "Time (ms)", "Feedback", "Mix" };
    for (size_t i = 0; i < effectSliders_.size(); ++i)
        g.drawText (effects[i], 408, 18 + effectRows[i] * rowHeight, 96, 30, juce::Justification::centredLeft);
}

void CresizerAudioProcessorEditor::resized()
{
    juce::Component* controls[] = { &waveformCombo_, &attackSlider_, &decaySlider_, &sustainSlider_,
                                    &releaseSlider_, &gainSlider_, &filterEnabledButton_, &filterModeCombo_,
                                    &filterTypeCombo_, &filterCutoffSlider_, &filterResonanceSlider_ };
    for (int i = 0; i < 11; ++i)
        controls[i]->setBounds (124, 18 + (i + 1) * rowHeight, 248, 30);

    for (size_t i = 0; i < effectSliders_.size(); ++i)
        effectSliders_[i].setBounds (508, 18 + effectRows[i] * rowHeight, 248, 30);
    keyboardComponent_.setBounds (12, 468, getWidth() - 24, 64);
}
