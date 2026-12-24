#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include <BinaryData.h>
#include <array>
#include <atomic>

static constexpr int N = 4096;

struct Processor : juce::AudioProcessor
{
    std::array<std::atomic<float>, N> ringL {}, ringR {};
    std::atomic<int> pos { 0 }, solo { 0 };
    std::atomic<float> gain { 1.0f };
    std::atomic<bool> bandpass { false }, transpose { false }, monitor { true };
    juce::IIRFilter filters[2];
    int lastMode = 0;

    Processor() : AudioProcessor (BusesProperties()
        .withInput  ("In",  juce::AudioChannelSet::stereo(), true)
        .withOutput ("Out", juce::AudioChannelSet::stereo(), true)) {}

    void resetControls() { gain = 1.0f; solo = 0; bandpass = false; transpose = false; monitor = true; }
    bool isBusesLayoutSupported (const BusesLayout& l) const override
    {
        return l.getMainInputChannelSet() == juce::AudioChannelSet::stereo()
            && l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
    }
    void prepareToPlay (double, int) override { filters[0].reset(); filters[1].reset(); lastMode = 0; }
    void releaseResources() override {}

    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals noDenormals;
        auto* l = b.getWritePointer (0);
        auto* r = b.getWritePointer (1);
        const bool live = ! isNonRealtime();   // exports are never altered
        const int mode = live ? (bandpass ? (transpose ? 2 : 1) : (transpose ? 3 : 0)) : 0;
        if (mode != lastMode)
        {
            lastMode = mode;
            const auto sr = getSampleRate();
            for (auto& f : filters)
            {
                if (mode == 3) f.setCoefficients (juce::IIRCoefficients::makeHighPass (sr, 4000.0, 0.7));
                else if (mode > 0) f.setCoefficients (juce::IIRCoefficients::makeBandPass (sr, mode == 2 ? 3200.0 : 1200.0, 1.4));
                f.reset();
            }
        }
        const float g = live ? gain.load() : 1.0f;
        const int s = live ? solo.load() : 0;
        const bool on = ! live || monitor.load();
        int p = pos.load();
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            float a = l[i] * g, c = r[i] * g;
            if (mode != 0) { a = filters[0].processSingleSampleRaw (a); c = filters[1].processSingleSampleRaw (c); }
            ringL[(size_t) p] = a; ringR[(size_t) p] = c;
            p = (p + 1) % N;
            if (s == 1) c = a;
            else if (s == 2) a = c;
            else if (s == 3) a = c = 0.5f * (a + c);
            else if (s == 4) { const float d = 0.5f * (a - c); a = d; c = -d; }
            l[i] = on ? a : 0.0f;
            r[i] = on ? c : 0.0f;
        }
        pos = p;
    }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "HawkEye"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}
};

struct Editor : juce::AudioProcessorEditor, private juce::Timer
{
    using Web = juce::WebBrowserComponent;
    Processor& proc;
    Web web;

    static Web::Options options (Processor& p)
    {
        return Web::Options()
            .withBackend (Web::Options::Backend::webview2)
            .withWinWebView2Options (Web::Options::WinWebView2()
                .withUserDataFolder (juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("HawkEye")))
            .withNativeIntegrationEnabled()
            .withEventListener ("controls", [&p] (const juce::var& v)
            {
                p.gain = (float) v["gain"];          p.solo = (int) v["solo"];
                p.bandpass = (bool) v["bandpass"];   p.transpose = (bool) v["transpose"];
                p.monitor = (bool) v["monitor"];
            })
            .withResourceProvider ([] (const juce::String& url) -> std::optional<Web::Resource>
            {
                if (url != "/") return std::nullopt;
                auto* d = reinterpret_cast<const std::byte*> (BinaryData::ui_html);
                return Web::Resource { { d, d + BinaryData::ui_htmlSize }, "text/html" };
            });
    }

    explicit Editor (Processor& p) : AudioProcessorEditor (p), proc (p), web (options (p))
    {
        addAndMakeVisible (web);
        setResizable (true, true);
        setSize (1200, 760);
        web.goToURL (Web::getResourceProviderRoot());
        startTimerHz (30);
    }
    ~Editor() override { proc.resetControls(); }
    void resized() override { web.setBounds (getLocalBounds()); }

    void timerCallback() override
    {
        float l[N], r[N];
        const int p = proc.pos.load();
        for (int i = 0; i < N; ++i)
        {
            l[i] = proc.ringL[(size_t) ((p + i) % N)];
            r[i] = proc.ringR[(size_t) ((p + i) % N)];
        }
        auto* o = new juce::DynamicObject();
        o->setProperty ("l", juce::Base64::toBase64 (l, sizeof (l)));
        o->setProperty ("r", juce::Base64::toBase64 (r, sizeof (r)));
        o->setProperty ("sr", proc.getSampleRate());
        web.emitEventIfBrowserIsVisible ("audio", juce::var (o));
    }
};

juce::AudioProcessorEditor* Processor::createEditor() { return new Editor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Processor(); }
