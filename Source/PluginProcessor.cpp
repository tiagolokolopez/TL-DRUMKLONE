#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
constexpr juce::uint32 kStateMagic = 0x544C4B31; // 'TLK1'
const char* const kBusNames[8] = { "Kick", "Snare", "Clap", "Hats", "Tom", "Perc", "Cymbal", "Other" };

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    p.push_back (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "sens", 1 }, "Sensitivity",
                                                              juce::NormalisableRange<float> (0.f, 1.f), 0.55f));
    for (int i = 0; i < tl::kNumPads; ++i)
    {
        const juce::String n (i), pre ("Pad " + juce::String (i + 1) + " ");
        p.push_back (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "level" + n, 1 }, pre + "Level",
                                                                  juce::NormalisableRange<float> (0.f, 1.5f), 1.f));
        p.push_back (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "pan" + n, 1 }, pre + "Pan",
                                                                  juce::NormalisableRange<float> (-1.f, 1.f), 0.f));
        p.push_back (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "tune" + n, 1 }, pre + "Tune",
                                                                  juce::NormalisableRange<float> (-12.f, 12.f, 0.01f), 0.f));
        p.push_back (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "decay" + n, 1 }, pre + "Decay",
                                                                  juce::NormalisableRange<float> (0.f, 1.f), 1.f));
        p.push_back (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "tone" + n, 1 }, pre + "Tone",
                                                                  juce::NormalisableRange<float> (0.f, 1.f), 1.f));
        p.push_back (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "mute" + n, 1 }, pre + "Mute", false));
        p.push_back (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "solo" + n, 1 }, pre + "Solo", false));
        p.push_back (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "choke" + n, 1 }, pre + "Choke",
                                                                   juce::StringArray { "OFF", "A", "B", "C", "D" }, 0));
    }
    return { p.begin(), p.end() };
}
} // namespace

//==============================================================================
class TLDrumKloneProcessor::AnalysisThread : public juce::Thread
{
public:
    AnalysisThread (TLDrumKloneProcessor& p, juce::File f, float s)
        : juce::Thread ("TL analysis"), proc (p), file (std::move (f)), sens (s) {}

    void run() override
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));
        if (reader == nullptr) { proc.failAnalysis ("UNSUPPORTED OR UNREADABLE FILE"); return; }

        const double sr = reader->sampleRate;
        const juce::int64 maxSamples = (juce::int64) (sr * 60.0 * 12.0);
        const int len = (int) std::min (reader->lengthInSamples, maxSamples);
        if (len < 4096) { proc.failAnalysis ("FILE TOO SHORT"); return; }

        const int ch = (int) std::min<unsigned int> (reader->numChannels, 2u);
        juce::AudioBuffer<float> buf (ch, len);
        reader->read (&buf, 0, len, 0, true, ch > 1);
        if (threadShouldExit()) return;

        tl::Control ctl;
        ctl.cancelled = [this] { return threadShouldExit(); };
        ctl.progress = [this] (float v) { proc.analysisProgress = v; };

        auto result = std::make_unique<tl::AnalysisResult>();
        if (! tl::analyse (buf, sr, sens, ctl, *result))
            return;
        if (threadShouldExit()) return;

        proc.applyResult (*result, file.getFileName());
    }

private:
    TLDrumKloneProcessor& proc;
    juce::File file;
    float sens;
};

//==============================================================================
auto TLDrumKloneProcessor::makeBuses() -> BusesProperties
{
    auto b = BusesProperties().withOutput ("Main", juce::AudioChannelSet::stereo(), true);
    for (auto* n : kBusNames)
        b = b.withOutput (n, juce::AudioChannelSet::stereo(), false);
    return b;
}

TLDrumKloneProcessor::TLDrumKloneProcessor()
    : juce::AudioProcessor (makeBuses()),
      apvts (*this, nullptr, "TLDK", createLayout())
{
    for (int i = 0; i < tl::kNumPads; ++i)
    {
        const juce::String n (i);
        pLevel[i] = apvts.getRawParameterValue ("level" + n);
        pPan[i]   = apvts.getRawParameterValue ("pan" + n);
        pTune[i]  = apvts.getRawParameterValue ("tune" + n);
        pDecay[i] = apvts.getRawParameterValue ("decay" + n);
        pTone[i]  = apvts.getRawParameterValue ("tone" + n);
        pMute[i]  = apvts.getRawParameterValue ("mute" + n);
        pSolo[i]  = apvts.getRawParameterValue ("solo" + n);
        pChoke[i] = apvts.getRawParameterValue ("choke" + n);
        padFlash[i] = 0.f;
    }
    rebuildMeta();
}

TLDrumKloneProcessor::~TLDrumKloneProcessor()
{
    if (worker != nullptr)
        worker->stopThread (5000);
}

bool TLDrumKloneProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    if (l.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;
    for (int i = 1; i < l.outputBuses.size(); ++i)
    {
        const auto& s = l.outputBuses.getReference (i);
        if (! s.isDisabled() && s != juce::AudioChannelSet::stereo())
            return false;
    }
    return l.getMainInputChannelSet().isDisabled();
}

void TLDrumKloneProcessor::prepareToPlay (double sr, int)
{
    currentSr = sr;
    for (auto& v : voices) { v.active = false; v.sample.reset(); }
}

//==============================================================================
void TLDrumKloneProcessor::trigger (int note, float velocity, const BlockParams& bp)
{
    const int idx = note - 36;
    if (idx < 0 || idx >= tl::kNumPads) return;
    if (pads[(size_t) idx].sample == nullptr || ! bp.audible (idx)) return;

    const int group = bp.choke[idx];
    if (group > 0)
        for (int j = 0; j < tl::kNumPads; ++j)
            if (j != idx && bp.choke[j] == group && voices[j].active)
                voices[j].choking = true;

    auto& v = voices[idx];
    v.sample = pads[(size_t) idx].sample;
    v.active = true;
    v.choking = false;
    v.pos = 0.0;
    v.vel = velocity;
    v.env = 1.f;
    v.chokeGain = 1.f;
    v.lpL = v.lpR = 0.f;
    padFlash[idx].store (velocity);
}

void TLDrumKloneProcessor::render (juce::AudioBuffer<float>& buffer, const BlockParams& bp, int from, int to)
{
    if (to <= from) return;

    auto mainBus = getBusBuffer (buffer, false, 0);
    float* mL = mainBus.getWritePointer (0);
    float* mR = mainBus.getWritePointer (1);

    for (int i = 0; i < tl::kNumPads; ++i)
    {
        auto& v = voices[i];
        if (! v.active) continue;
        if (! bp.audible (i)) { v.active = false; v.sample.reset(); continue; }

        const tl::Sample* smp = v.sample.get();
        const int sn = smp->data.getNumSamples();
        const float* l = smp->data.getReadPointer (0);
        const float* r = smp->data.getNumChannels() > 1 ? smp->data.getReadPointer (1) : l;

        const double rate = smp->sampleRate / currentSr * std::pow (2.0, (double) bp.tune[i] / 12.0);
        const float lvl = bp.level[i];

        const bool useEnv = bp.decay[i] < 0.999f;
        const double tau = 0.01 * std::pow (300.0, (double) bp.decay[i]);
        const float envCoef = (float) std::exp (-1.0 / (tau * currentSr));

        const bool useLp = bp.tone[i] < 0.999f;
        const double fc = 200.0 * std::pow (100.0, (double) bp.tone[i]);
        const float lpA = (float) (1.0 - std::exp (-juce::MathConstants<double>::twoPi * fc / currentSr));

        const float angle = (bp.pan[i] + 1.f) * juce::MathConstants<float>::pi * 0.25f;
        const float gl = std::cos (angle) * 1.41421356f, gr = std::sin (angle) * 1.41421356f;

        const int busIdx = 1 + tl::typeOutput (pads[(size_t) i].type);
        bool auxOn = false;
        float* aL = nullptr;
        float* aR = nullptr;
        if (busIdx < getBusCount (false) && getBus (false, busIdx)->isEnabled())
        {
            auto aux = getBusBuffer (buffer, false, busIdx);
            if (aux.getNumChannels() >= 2)
            {
                auxOn = true;
                aL = aux.getWritePointer (0);
                aR = aux.getWritePointer (1);
            }
        }

        for (int s = from; s < to; ++s)
        {
            const int i0 = (int) v.pos;
            if (i0 >= sn - 1) { v.active = false; v.sample.reset(); break; }

            const float fr = (float) (v.pos - (double) i0);
            float sl = l[i0] + fr * (l[i0 + 1] - l[i0]);
            float sr = r[i0] + fr * (r[i0 + 1] - r[i0]);

            if (useLp)
            {
                v.lpL += lpA * (sl - v.lpL);
                v.lpR += lpA * (sr - v.lpR);
                sl = v.lpL;
                sr = v.lpR;
            }

            const float g = lvl * v.vel * v.env * v.chokeGain;
            if (v.choking)
            {
                v.chokeGain *= 0.99f;
                if (v.chokeGain < 0.001f) { v.active = false; v.sample.reset(); break; }
            }
            if (useEnv) v.env *= envCoef;

            const float oL = sl * g * gl, oR = sr * g * gr;
            mL[s] += oL;
            mR[s] += oR;
            if (auxOn) { aL[s] += oL; aR[s] += oR; }
            v.pos += rate;
        }
    }
}

void TLDrumKloneProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    const int numSamples = buffer.getNumSamples();
    keyboardState.processNextMidiBuffer (midi, 0, numSamples, true);

    const juce::SpinLock::ScopedTryLockType lock (padLock);
    if (! lock.isLocked())
        return;

    BlockParams bp;
    for (int i = 0; i < tl::kNumPads; ++i)
    {
        bp.level[i] = pLevel[i]->load();
        bp.pan[i]   = pPan[i]->load();
        bp.tune[i]  = pTune[i]->load();
        bp.decay[i] = pDecay[i]->load();
        bp.tone[i]  = pTone[i]->load();
        bp.mute[i]  = pMute[i]->load() > 0.5f;
        bp.solo[i]  = pSolo[i]->load() > 0.5f;
        bp.choke[i] = (int) std::lround (pChoke[i]->load());
        if (bp.solo[i]) bp.anySolo = true;
    }

    int pos = 0;
    for (const auto ev : midi)
    {
        const auto msg = ev.getMessage();
        const int t = juce::jlimit (0, numSamples, ev.samplePosition);
        if (t > pos) { render (buffer, bp, pos, t); pos = t; }

        if (msg.isNoteOn())
            trigger (msg.getNoteNumber(), msg.getFloatVelocity(), bp);
        else if (msg.isAllNotesOff() || msg.isAllSoundOff())
            for (auto& v : voices) { v.active = false; v.sample.reset(); }
    }
    render (buffer, bp, pos, numSamples);
}

//==============================================================================
void TLDrumKloneProcessor::loadSource (const juce::File& f)
{
    lastFile = f;
    startAnalysis();
}

void TLDrumKloneProcessor::reanalyse()
{
    if (lastFile.existsAsFile())
        startAnalysis();
}

void TLDrumKloneProcessor::startAnalysis()
{
    if (worker != nullptr)
        worker->stopThread (4000);

    const float sens = apvts.getRawParameterValue ("sens")->load();
    analysisProgress = 0.f;
    analysisState = 1;
    worker = std::make_unique<AnalysisThread> (*this, lastFile, sens);
    worker->startThread();
}

void TLDrumKloneProcessor::failAnalysis (const juce::String& message)
{
    {
        const juce::ScopedLock sl (viewLock);
        lastError = message;
    }
    analysisState = 2;
    viewVersion++;
}

void TLDrumKloneProcessor::applyResult (const tl::AnalysisResult& r, const juce::String& fileName)
{
    auto v = std::make_shared<SourceView>();
    v->peaks = r.peaks;
    v->marks = r.marks;
    v->fileName = fileName;
    v->hitCount = r.hitCount;
    v->soundCount = r.soundCount;
    v->seconds = r.seconds;

    if (r.hitCount > 0)
    {
        {
            const juce::SpinLock::ScopedLockType sl (padLock);
            for (int i = 0; i < tl::kNumPads; ++i)
            {
                pads[(size_t) i] = PadInfo();
                if (r.pads[(size_t) i].sample != nullptr)
                {
                    pads[(size_t) i].name = r.pads[(size_t) i].name;
                    pads[(size_t) i].type = r.pads[(size_t) i].type;
                    pads[(size_t) i].sample = r.pads[(size_t) i].sample;
                }
            }
        }
        rebuildMeta();
        padsVersion++;
    }
    {
        const juce::ScopedLock sl (viewLock);
        view = v;
        lastError.clear();
    }
    analysisState = 0;
    viewVersion++;
}

std::shared_ptr<const SourceView> TLDrumKloneProcessor::getView() const
{
    const juce::ScopedLock sl (viewLock);
    return view;
}

juce::String TLDrumKloneProcessor::getError() const
{
    const juce::ScopedLock sl (viewLock);
    return lastError;
}

//==============================================================================
void TLDrumKloneProcessor::rebuildMeta()
{
    std::array<PadSnapshot, tl::kNumPads> m;
    {
        const juce::SpinLock::ScopedLockType sl (padLock);
        for (size_t i = 0; i < pads.size(); ++i)
        {
            m[i].name = pads[i].name;
            m[i].type = pads[i].type;
            m[i].has = pads[i].sample != nullptr;
        }
    }
    const juce::ScopedLock sl (metaLock);
    meta = m;
}

TLDrumKloneProcessor::PadSnapshot TLDrumKloneProcessor::getPad (int i) const
{
    const juce::ScopedLock sl (metaLock);
    return meta[(size_t) juce::jlimit (0, tl::kNumPads - 1, i)];
}

void TLDrumKloneProcessor::setPadType (int i, int type)
{
    {
        const juce::SpinLock::ScopedLockType sl (padLock);
        pads[(size_t) i].type = type;
        if (pads[(size_t) i].sample != nullptr)
            pads[(size_t) i].name = tl::typeName (type);
    }
    rebuildMeta();
    padsVersion++;
}

void TLDrumKloneProcessor::clearPad (int i)
{
    {
        const juce::SpinLock::ScopedLockType sl (padLock);
        pads[(size_t) i] = PadInfo();
    }
    rebuildMeta();
    padsVersion++;
}

juce::File TLDrumKloneProcessor::exportPadWav (int i)
{
    std::shared_ptr<const tl::Sample> s;
    juce::String name;
    {
        const juce::SpinLock::ScopedLockType sl (padLock);
        s = pads[(size_t) i].sample;
        name = pads[(size_t) i].name;
    }
    if (s == nullptr) return {};

    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("TL DRUMKLONE");
    dir.createDirectory();
    auto file = dir.getChildFile (name.replaceCharacter (' ', '_') + ".wav");
    file.deleteFile();

    juce::WavAudioFormat wav;
    std::unique_ptr<juce::FileOutputStream> os (file.createOutputStream());
    if (os == nullptr) return {};

    std::unique_ptr<juce::AudioFormatWriter> writer (
        wav.createWriterFor (os.get(), s->sampleRate, (unsigned int) s->data.getNumChannels(), 24, {}, 0));
    if (writer == nullptr) return {};
    os.release(); // el writer es dueño del stream

    writer->writeFromAudioSampleBuffer (s->data, 0, s->data.getNumSamples());
    writer.reset();
    return file;
}

//==============================================================================
void TLDrumKloneProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    juce::MemoryBlock xmlBlock;
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, xmlBlock);

    std::array<PadInfo, tl::kNumPads> copy;
    {
        const juce::SpinLock::ScopedLockType sl (padLock);
        copy = pads;
    }

    int count = 0;
    for (auto& p : copy)
        if (p.sample != nullptr) ++count;

    juce::MemoryOutputStream out (dest, false);
    out.writeInt ((int) kStateMagic);
    out.writeInt ((int) xmlBlock.getSize());
    out.write (xmlBlock.getData(), xmlBlock.getSize());
    out.writeInt (count);

    for (int i = 0; i < tl::kNumPads; ++i)
    {
        const auto& p = copy[(size_t) i];
        if (p.sample == nullptr) continue;

        const int ch = p.sample->data.getNumChannels();
        const int n = p.sample->data.getNumSamples();
        std::vector<juce::int16> tmp ((size_t) ch * (size_t) n);
        for (int c2 = 0; c2 < ch; ++c2)
        {
            const float* src = p.sample->data.getReadPointer (c2);
            for (int s = 0; s < n; ++s)
                tmp[(size_t) c2 * (size_t) n + (size_t) s] =
                    (juce::int16) juce::roundToInt (juce::jlimit (-1.f, 1.f, src[s]) * 32767.f);
        }

        out.writeInt (i);
        out.writeString (p.name);
        out.writeInt (p.type);
        out.writeDouble (p.sample->sampleRate);
        out.writeInt (ch);
        out.writeInt (n);
        out.write (tmp.data(), tmp.size() * sizeof (juce::int16));
    }
}

void TLDrumKloneProcessor::setStateInformation (const void* data, int size)
{
    if (data == nullptr || size < 12)
        return;

    try
    {
        juce::MemoryInputStream in (data, (size_t) size, false);
        if ((juce::uint32) in.readInt() != kStateMagic)
            return;

        const int xmlSize = in.readInt();
        if (xmlSize < 0 || (juce::int64) xmlSize > in.getNumBytesRemaining())
            return;

        juce::MemoryBlock xmlBlock;
        in.readIntoMemoryBlock (xmlBlock, (juce::ssize_t) xmlSize);

        std::array<PadInfo, tl::kNumPads> np;
        const int count = juce::jlimit (0, tl::kNumPads, in.readInt());

        for (int k = 0; k < count; ++k)
        {
            if (in.isExhausted()) break;

            const int i = in.readInt();
            const juce::String name = in.readString();
            const int type = in.readInt();
            const double sr = in.readDouble();
            const int ch = in.readInt();
            const int n = in.readInt();

            if (i < 0 || i >= tl::kNumPads || ch < 1 || ch > 2 || n < 2 || n > 20000000
                || sr < 8000.0 || sr > 400000.0)
                break;

            const juce::int64 bytes = (juce::int64) ch * n * (juce::int64) sizeof (juce::int16);
            if (bytes > in.getNumBytesRemaining())
                break;

            std::vector<juce::int16> tmp ((size_t) ch * (size_t) n);
            if (in.read (tmp.data(), (int) bytes) != (int) bytes)
                break;

            auto smp = std::make_shared<tl::Sample>();
            smp->sampleRate = sr;
            smp->data.setSize (ch, n);
            for (int c2 = 0; c2 < ch; ++c2)
            {
                float* dst = smp->data.getWritePointer (c2);
                for (int s = 0; s < n; ++s)
                    dst[s] = (float) tmp[(size_t) c2 * (size_t) n + (size_t) s] / 32767.f;
            }

            np[(size_t) i].name = name;
            np[(size_t) i].type = juce::jlimit (0, (int) tl::NumTypes - 1, type);
            np[(size_t) i].sample = smp;
        }

        if (auto xml = getXmlFromBinary (xmlBlock.getData(), (int) xmlBlock.getSize()))
            if (xml->hasTagName (apvts.state.getType().toString()))
                apvts.replaceState (juce::ValueTree::fromXml (*xml));

        {
            const juce::SpinLock::ScopedLockType sl (padLock);
            pads = np;
        }
        rebuildMeta();
        padsVersion++;
    }
    catch (...)
    {
    }
}

juce::AudioProcessorEditor* TLDrumKloneProcessor::createEditor()
{
    return new TLDrumKloneEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new TLDrumKloneProcessor();
}
