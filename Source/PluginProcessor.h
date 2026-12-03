#pragma once
#include <JuceHeader.h>
#include "Analyzer.h"

struct SourceView
{
    std::vector<float> peaks;
    std::vector<tl::HitMark> marks;
    juce::String fileName;
    int hitCount = 0, soundCount = 0;
    double seconds = 0.0;
};

class TLDrumKloneProcessor : public juce::AudioProcessor
{
public:
    TLDrumKloneProcessor();
    ~TLDrumKloneProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "TL DRUMKLONE"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    //==========================================================================
    struct PadSnapshot { juce::String name; int type = tl::Other; bool has = false; };

    void loadSource (const juce::File&);
    void reanalyse();
    int getAnalysisState() const { return analysisState.load(); } // 0 libre, 1 analizando, 2 error
    float getProgress() const { return analysisProgress.load(); }
    int getPadsVersion() const { return padsVersion.load(); }
    int getViewVersion() const { return viewVersion.load(); }
    std::shared_ptr<const SourceView> getView() const;
    juce::String getError() const;
    bool hasSourceFile() const { return lastFile.existsAsFile(); }

    PadSnapshot getPad (int i) const;
    void setPadType (int i, int type);
    void clearPad (int i);
    juce::File exportPadWav (int i);

    juce::AudioProcessorValueTreeState apvts;
    juce::MidiKeyboardState keyboardState;
    std::atomic<float> padFlash[tl::kNumPads];

private:
    static BusesProperties makeBuses();
    class AnalysisThread;

    struct PadInfo
    {
        juce::String name;
        int type = tl::Other;
        std::shared_ptr<const tl::Sample> sample;
    };

    struct Voice
    {
        bool active = false, choking = false;
        std::shared_ptr<const tl::Sample> sample;
        double pos = 0.0;
        float vel = 1.f, env = 1.f, chokeGain = 1.f, lpL = 0.f, lpR = 0.f;
    };

    struct BlockParams
    {
        float level[tl::kNumPads], pan[tl::kNumPads], tune[tl::kNumPads], decay[tl::kNumPads], tone[tl::kNumPads];
        bool mute[tl::kNumPads], solo[tl::kNumPads];
        int choke[tl::kNumPads];
        bool anySolo = false;
        bool audible (int i) const { return ! mute[i] && (! anySolo || solo[i]); }
    };

    void trigger (int note, float velocity, const BlockParams&);
    void render (juce::AudioBuffer<float>&, const BlockParams&, int from, int to);
    void startAnalysis();
    void applyResult (const tl::AnalysisResult&, const juce::String& fileName);
    void failAnalysis (const juce::String& message);
    void rebuildMeta();

    juce::SpinLock padLock;
    std::array<PadInfo, tl::kNumPads> pads;
    Voice voices[tl::kNumPads];
    double currentSr = 44100.0;

    mutable juce::CriticalSection metaLock;
    std::array<PadSnapshot, tl::kNumPads> meta;

    std::atomic<float>* pLevel[tl::kNumPads];
    std::atomic<float>* pPan[tl::kNumPads];
    std::atomic<float>* pTune[tl::kNumPads];
    std::atomic<float>* pDecay[tl::kNumPads];
    std::atomic<float>* pTone[tl::kNumPads];
    std::atomic<float>* pMute[tl::kNumPads];
    std::atomic<float>* pSolo[tl::kNumPads];
    std::atomic<float>* pChoke[tl::kNumPads];

    std::atomic<int> analysisState { 0 }, padsVersion { 0 }, viewVersion { 0 };
    std::atomic<float> analysisProgress { 0.f };
    mutable juce::CriticalSection viewLock;
    std::shared_ptr<const SourceView> view;
    juce::String lastError;
    juce::File lastFile;
    std::unique_ptr<AnalysisThread> worker;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TLDrumKloneProcessor)
};
