#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
inline float hermite (float xm1, float x0, float x1, float x2, float t)
{
    const float c1 = 0.5f * (x1 - xm1);
    const float c2 = xm1 - 2.5f * x0 + 2.f * x1 - 0.5f * x2;
    const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
    return ((c3 * t + c2) * t + c1) * t + x0;
}
}

juce::AudioProcessorValueTreeState::ParameterLayout SamplePlayerProcessor::createLayout()
{
    using namespace juce;
    using Attr = AudioParameterFloatAttributes;

    auto msText = [] (float v, int) { return v >= 1000.f ? String (v / 1000.f, 2) + " s"
                                                          : String (roundToInt (v)) + " ms"; };
    auto msParse = [] (const String& t)
    {
        const float v = t.getFloatValue();
        if (t.containsIgnoreCase ("ms")) return v;
        if (t.containsIgnoreCase ("s"))  return v * 1000.f;
        return v;
    };
    auto dbText  = [] (float v, int) { return String (v, 1) + " dB"; };
    auto dbParse = [] (const String& t) { return t.getFloatValue(); };
    auto pctText = [] (float v, int) { return String (roundToInt (v)) + " %"; };
    auto pctParse = [] (const String& t) { return t.getFloatValue(); };
    auto kneeText = [] (float v, int)
    {
        const int pct = roundToInt (std::abs (v - 0.5f) * 200.f);
        if (pct == 0) return String ("Natural");
        return String (v < 0.5f ? "Early " : "Late ") + String (pct) + "%";
    };
    auto kneeParse = [] (const String& t)
    {
        const float n = t.getFloatValue() / 200.f;
        if (t.containsIgnoreCase ("early")) return 0.5f - n;
        if (t.containsIgnoreCase ("late"))  return 0.5f + n;
        return 0.5f;
    };

    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "gain", 1 }, "Gain",
                 NormalisableRange<float> (-36.f, 12.f, 0.1f), -6.f,
                 Attr().withStringFromValueFunction (dbText).withValueFromStringFunction (dbParse)));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "attack", 1 }, "Attack",
                 NormalisableRange<float> (0.f, 2000.f, 0.1f, 0.4f), 0.f,
                 Attr().withStringFromValueFunction (msText).withValueFromStringFunction (msParse)));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "decay", 1 }, "Decay",
                 NormalisableRange<float> (10.f, 10000.f, 1.f, 0.35f), 1500.f,
                 Attr().withStringFromValueFunction (msText).withValueFromStringFunction (msParse)));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "sustain", 1 }, "Sustain",
                 NormalisableRange<float> (-60.f, 0.f, 0.1f), 0.f,
                 Attr().withStringFromValueFunction (dbText).withValueFromStringFunction (dbParse)));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "release", 1 }, "Release",
                 NormalisableRange<float> (5.f, 10000.f, 1.f, 0.4f), 300.f,
                 Attr().withStringFromValueFunction (msText).withValueFromStringFunction (msParse)));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "knee", 1 }, "Knee",
                 NormalisableRange<float> (0.f, 1.f, 0.001f), 0.5f,
                 Attr().withStringFromValueFunction (kneeText).withValueFromStringFunction (kneeParse)));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "xfade", 1 }, "Loop Crossfade",
                 NormalisableRange<float> (0.f, 500.f, 1.f, 0.5f), 30.f,
                 Attr().withStringFromValueFunction (msText).withValueFromStringFunction (msParse)));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "velocity", 1 }, "Velocity Sensitivity",
                 NormalisableRange<float> (0.f, 100.f, 1.f), 70.f,
                 Attr().withStringFromValueFunction (pctText).withValueFromStringFunction (pctParse)));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "channel", 1 }, "Channels",
                 StringArray { "Stereo", "Left (dry)", "Right (ambient)", "Mono" }, 0));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "loop", 1 }, "Sustain loop", true));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "smooth", 1 }, "Smooth sustain", true));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "natural", 1 }, "Natural fade",
                 NormalisableRange<float> (0.f, 100.f, 1.f), 100.f,
                 Attr().withStringFromValueFunction (pctText).withValueFromStringFunction (pctParse)));
    return { p.begin(), p.end() };
}

SamplePlayerProcessor::SamplePlayerProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    pGain     = apvts.getRawParameterValue ("gain");
    pAttack   = apvts.getRawParameterValue ("attack");
    pDecay    = apvts.getRawParameterValue ("decay");
    pSustain  = apvts.getRawParameterValue ("sustain");
    pRelease  = apvts.getRawParameterValue ("release");
    pKnee     = apvts.getRawParameterValue ("knee");
    pXfade    = apvts.getRawParameterValue ("xfade");
    pVelocity = apvts.getRawParameterValue ("velocity");
    pChannel  = apvts.getRawParameterValue ("channel");
    pLoop     = apvts.getRawParameterValue ("loop");
    pSmooth   = apvts.getRawParameterValue ("smooth");
    pNatural  = apvts.getRawParameterValue ("natural");
}

SamplePlayerProcessor::~SamplePlayerProcessor()
{
    pool.removeAllJobs (true, 20000);
}

bool SamplePlayerProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void SamplePlayerProcessor::prepareToPlay (double sr, int)
{
    currentSR = sr;
    for (auto& v : voices) v.active = false;
    pedalDown = false;
    bendSemis = 0.0;
}

// ------------------------------------------------------------------ library
void SamplePlayerProcessor::setStatus (const juce::String& s)
{
    const juce::ScopedLock sl (statusLock);
    status = s;
}

juce::String SamplePlayerProcessor::getStatus() const
{
    const juce::ScopedLock sl (statusLock);
    return status;
}

juce::File SamplePlayerProcessor::getLibraryFolder() const
{
    return juce::File (apvts.state.getProperty ("libraryPath", "").toString());
}

void SamplePlayerProcessor::setLibraryFolder (const juce::File& folder)
{
    catalog = scanLibrary (folder);
    selectedPatch = -1;
    apvts.state.setProperty ("libraryPath", folder.getFullPathName(), nullptr);

    if (catalog.empty())
    {
        setStatus ("No .aiff folders found in " + folder.getFullPathName());
        sendChangeMessage();
        return;
    }
    setStatus ("Found " + juce::String ((int) catalog.size()) + " instruments");

    const auto wanted = apvts.state.getProperty ("patchName", "").toString();
    int idx = 0;
    for (int i = 0; i < (int) catalog.size(); ++i)
        if (catalog[(size_t) i].name == wanted) { idx = i; break; }
    selectPatch (idx);
}

void SamplePlayerProcessor::selectPatch (int index)
{
    if (index < 0 || index >= (int) catalog.size()) return;
    selectedPatch = index;

    const auto& def = catalog[(size_t) index];
    apvts.state.setProperty ("patchName", def.name, nullptr);

    const int gen = ++loadGen;
    loading = true;
    setStatus ("Loading " + def.name + " ...");
    sendChangeMessage();

    PatchDef copy = def;
    pool.addJob ([this, copy, gen]
    {
        auto p = loadPatch (copy, [this, gen] { return gen != loadGen.load(); });
        if (p == nullptr || gen != loadGen.load()) return;

        const int n = (int) p->samples.size();

        std::shared_ptr<const Patch> newPatch = p;
        auto old = std::atomic_exchange (&current, newPatch);
        {
            // Keep the old patch alive off the audio thread until nobody uses it.
            std::lock_guard<std::mutex> lock (retiredMutex);
            if (old) retired.push_back (std::move (old));
            retired.erase (std::remove_if (retired.begin(), retired.end(),
                           [] (const std::shared_ptr<const Patch>& x) { return x.use_count() == 1; }),
                           retired.end());
        }
        loading = false;
        setStatus ("Loaded " + copy.name + "  (" + juce::String (n) + " samples)");
        sendChangeMessage();
    });
}

// ------------------------------------------------------------------ voices
void SamplePlayerProcessor::startVoice (int note, int velocity)
{
    if (audioPatch == nullptr || audioPatch->samples.empty()) return;

    const Sample* best = nullptr;
    for (auto& sp : audioPatch->samples)
        if (note >= sp->lowKey && note <= sp->highKey && velocity >= sp->velLo && velocity <= sp->velHi)
        { best = sp.get(); break; }
    if (best == nullptr) return;

    Voice* slot = nullptr;
    for (auto& v : voices) if (! v.active) { slot = &v; break; }
    if (slot == nullptr)
    {
        slot = &voices[0];
        for (auto& v : voices) if (v.age < slot->age) slot = &v;
    }

    const float sens = pVelocity->load() * 0.01f;
    const float vg = std::pow ((float) velocity / 127.f, 0.8f);

    const bool smooth = best->hasSmooth && pSmooth->load() > 0.5f;
    slot->s = best;
    slot->smooth = smooth;
    slot->buf = smooth ? &best->smoothAudio : &best->audio;
    slot->ls = smooth ? best->smoothStart : best->loopStart;
    slot->le = smooth ? best->smoothEnd : best->loopEnd;
    slot->hasLoop = smooth || best->hasLoop;
    slot->loopGain = 1.f;
    slot->decayMul = (float) std::pow (10.0, -(pNatural->load() * 0.01 * best->loopDecayDbPerSec) / (20.0 * currentSR));
    slot->pos = 0.0;
    slot->ratio = (audioPatch->pitched ? std::pow (2.0, (note - best->root) / 12.0) : 1.0)
                  * best->sampleRate / currentSR;
    slot->velGain = (1.f - sens) + sens * vg;
    slot->stage = Stage::Attack;
    slot->phase = 0.f;
    slot->env = 0.f;
    slot->envStep = 0.f;
    slot->ctr = 0;
    slot->active = true;
    slot->finished = false;
    slot->ignoreOff = ! audioPatch->pitched;     // one-shot percussion ignores note-off
    slot->keyDown = true;
    slot->pedalHeld = false;
    slot->note = note;
    slot->age = ++ageCounter;
}

void SamplePlayerProcessor::releaseVoice (Voice& v)
{
    if (! v.active || v.stage == Stage::Release) return;
    v.stage = Stage::Release;
    v.phase = 0.f;
    v.relStart = v.env;
    v.relSamples = (float) juce::jmax (1.0, pRelease->load() * 0.001 * currentSR);
    v.q = envelope::kneeToExponent (pKnee->load());
    v.ctr = 0;
}

float SamplePlayerProcessor::tickEnvelope (Voice& v, const EnvParams& ep)
{
    constexpr float dt = (float) kEnvTick;
    switch (v.stage)
    {
        case Stage::Attack:
            if (ep.atkSamples <= dt) { v.stage = Stage::Decay; v.phase = 0.f; return 1.f; }
            v.phase += dt / ep.atkSamples;
            if (v.phase >= 1.f) { v.stage = Stage::Decay; v.phase = 0.f; return 1.f; }
            return v.phase;

        case Stage::Decay:
            if (ep.susDb > -0.05f) return 1.f;
            v.phase += dt / juce::jmax (1.f, ep.decSamples);
            if (v.phase >= 1.f) { v.phase = 1.f; return ep.susGain; }
            return envelope::decayGain (v.phase, ep.susDb);

        case Stage::Release:
            v.phase += dt / v.relSamples;
            if (v.phase >= 1.f) { v.finished = true; return 0.f; }
            return v.relStart * envelope::releaseGain (v.phase, v.q);
    }
    return 0.f;
}

void SamplePlayerProcessor::handleMessage (const juce::MidiMessage& m)
{
    if (m.isNoteOn())
    {
        startVoice (m.getNoteNumber(), m.getVelocity());
    }
    else if (m.isNoteOff())
    {
        for (auto& v : voices)
            if (v.active && v.keyDown && v.note == m.getNoteNumber())
            {
                v.keyDown = false;
                if (v.ignoreOff) continue;
                if (pedalDown) v.pedalHeld = true; else releaseVoice (v);
            }
    }
    else if (m.isController() && m.getControllerNumber() == 64)
    {
        const bool down = m.getControllerValue() >= 64;
        if (pedalDown && ! down)
            for (auto& v : voices)
                if (v.pedalHeld) { v.pedalHeld = false; releaseVoice (v); }
        pedalDown = down;
    }
    else if (m.isPitchWheel())
    {
        bendSemis = (m.getPitchWheelValue() - 8192) / 8192.0 * 2.0;
    }
    else if (m.isAllNotesOff() || m.isAllSoundOff())
    {
        pedalDown = false;
        for (auto& v : voices) { v.pedalHeld = false; releaseVoice (v); }
    }
}

void SamplePlayerProcessor::renderVoices (juce::AudioBuffer<float>& buf, int start, int num)
{
    if (num <= 0) return;
    float* outL = buf.getWritePointer (0, start);
    float* outR = buf.getWritePointer (1, start);

    EnvParams ep;
    ep.atkSamples = (float) (pAttack->load() * 0.001 * currentSR);
    ep.decSamples = (float) (pDecay->load() * 0.001 * currentSR);
    ep.susDb      = pSustain->load();
    ep.susGain    = envelope::dbToGain (ep.susDb);
    ep.xfSamples  = (int) (pXfade->load() * 0.001 * currentSR);

    const float master = juce::Decibels::decibelsToGain (pGain->load());
    const double bend = std::pow (2.0, bendSemis / 12.0);
    const int chanMode = (int) pChannel->load();
    const bool loopOn = pLoop->load() > 0.5f;
    constexpr float halfPi = juce::MathConstants<float>::halfPi;

    for (auto& v : voices)
    {
        if (! v.active || v.s == nullptr) continue;

        const auto& audio = *v.buf;
        const int len = audio.getNumSamples();
        const float* c0 = audio.getReadPointer (0);
        const float* c1 = audio.getNumChannels() > 1 ? audio.getReadPointer (1) : c0;

        const bool loop = loopOn && v.hasLoop;
        const int ls = v.ls, le = v.le, ll = le - ls;
        // a rebuilt sustain is already seamless; only the stored loops need a crossfade
        const int xf = (loop && ! v.smooth) ? juce::jmin (ep.xfSamples, ls, ll / 2) : 0;
        const double ratio = v.ratio * bend;

        auto idx = [&] (int k)
        {
            if (loop && k >= le) k = ls + (k - le) % ll;
            return juce::jlimit (0, len - 1, k);
        };
        auto readCh = [&] (const float* c, double p)
        {
            const int ip = (int) p;
            const float fr = (float) (p - ip);
            return hermite (c[idx (ip - 1)], c[idx (ip)], c[idx (ip + 1)], c[idx (ip + 2)], fr);
        };

        for (int i = 0; i < num; ++i)
        {
            if (v.ctr <= 0)
            {
                const float target = tickEnvelope (v, ep);
                if (v.finished) { v.active = false; break; }
                v.envStep = (target - v.env) / (float) kEnvTick;
                v.ctr = kEnvTick;
            }
            v.env += v.envStep;
            --v.ctr;

            if (v.pos >= (double) len) { v.active = false; break; }

            float a0 = readCh (c0, v.pos);
            float a1 = readCh (c1, v.pos);

            // equal-power crossfade across the loop seam
            if (xf > 0 && v.pos >= (double) (le - xf) && v.pos < (double) le)
            {
                const float t = (float) ((v.pos - (double) (le - xf)) / (double) xf);
                const float wm = std::cos (t * halfPi), wp = std::sin (t * halfPi);
                const double pp = v.pos - (double) ll;
                a0 = a0 * wm + readCh (c0, pp) * wp;
                a1 = a1 * wm + readCh (c1, pp) * wp;
            }

            float l, r;
            switch (chanMode)
            {
                case 1:  l = r = a0; break;
                case 2:  l = r = a1; break;
                case 3:  l = r = 0.5f * (a0 + a1); break;
                default: l = a0; r = a1; break;
            }

            float g = v.env * v.velGain * master;
            if (loop && v.pos >= (double) ls)
            {
                v.loopGain *= v.decayMul;                       // natural fade of held, decaying sounds
                if (v.loopGain < 1.0e-4f) { v.active = false; break; }
                g *= v.loopGain;
            }
            if (! loop)
            {
                const int remaining = len - (int) v.pos;
                if (remaining < 64) g *= (float) remaining / 64.f;   // avoid a click at the end of the file
            }
            outL[i] += l * g;
            outR[i] += r * g;

            v.pos += ratio;
            if (loop)
                while (v.pos >= (double) le) v.pos -= (double) ll;
        }
    }
}

void SamplePlayerProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();

    auto latest = std::atomic_load (&current);
    if (latest != audioPatch)
    {
        for (auto& v : voices) { v.active = false; v.s = nullptr; }   // samples are about to change
        audioPatch = latest;
    }

    int pos = 0;
    for (const auto meta : midi)
    {
        const int t = juce::jlimit (0, buffer.getNumSamples(), meta.samplePosition);
        renderVoices (buffer, pos, t - pos);
        pos = t;
        handleMessage (meta.getMessage());
    }
    renderVoices (buffer, pos, buffer.getNumSamples() - pos);

    const int n = buffer.getNumSamples();
    peakL.store (juce::jmax (peakL.load(), buffer.getMagnitude (0, 0, n)));
    peakR.store (juce::jmax (peakR.load(), buffer.getMagnitude (1, 0, n)));
}

// ------------------------------------------------------------------ presets
juce::File SamplePlayerProcessor::getPresetFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
               .getChildFile ("Sample Player '87").getChildFile ("Presets");
}

juce::File SamplePlayerProcessor::presetFileFor (const juce::String& name)
{
    return getPresetFolder().getChildFile (juce::File::createLegalFileName (name) + ".s87preset");
}

juce::Array<juce::File> SamplePlayerProcessor::listPresets() const
{
    auto files = getPresetFolder().findChildFiles (juce::File::findFiles, false, "*.s87preset");
    files.sort();
    return files;
}

bool SamplePlayerProcessor::savePreset (const juce::String& nameIn)
{
    const auto name = nameIn.trim();
    if (name.isEmpty()) return false;

    auto folder = getPresetFolder();
    if (! folder.createDirectory().wasOk()) return false;

    juce::XmlElement xml ("S87Preset");
    xml.setAttribute ("name", name);
    if (selectedPatch >= 0 && selectedPatch < (int) catalog.size())
        xml.setAttribute ("instrument", catalog[(size_t) selectedPatch].name);

    for (auto* prm : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm))
        {
            auto* e = xml.createNewChildElement ("PARAM");
            e->setAttribute ("id", rp->paramID);
            e->setAttribute ("value", (double) rp->convertFrom0to1 (rp->getValue()));
        }

    if (! xml.writeTo (presetFileFor (name))) return false;

    apvts.state.setProperty ("presetName", name, nullptr);
    sendChangeMessage();
    return true;
}

bool SamplePlayerProcessor::loadPreset (const juce::File& file)
{
    auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr || ! xml->hasTagName ("S87Preset")) return false;

    for (auto* e : xml->getChildWithTagNameIterator ("PARAM"))
        if (auto* rp = apvts.getParameter (e->getStringAttribute ("id")))
            rp->setValueNotifyingHost (rp->convertTo0to1 ((float) e->getDoubleAttribute ("value")));

    const auto instrument = xml->getStringAttribute ("instrument");
    if (instrument.isNotEmpty())
        for (int i = 0; i < (int) catalog.size(); ++i)
            if (catalog[(size_t) i].name == instrument)
            {
                if (i != selectedPatch) selectPatch (i);
                break;
            }

    apvts.state.setProperty ("presetName", xml->getStringAttribute ("name", file.getFileNameWithoutExtension()), nullptr);
    sendChangeMessage();
    return true;
}

void SamplePlayerProcessor::resetToDefaults()
{
    for (auto* prm : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm))
            rp->setValueNotifyingHost (rp->getDefaultValue());
    apvts.state.setProperty ("presetName", "", nullptr);
    sendChangeMessage();
}

void SamplePlayerProcessor::clearPresetName()
{
    apvts.state.setProperty ("presetName", "", nullptr);
    sendChangeMessage();
}

// ------------------------------------------------------------------ state / editor
void SamplePlayerProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void SamplePlayerProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            const auto path = getLibraryFolder();
            if (path.isDirectory())
                setLibraryFolder (path);
        }
}

juce::AudioProcessorEditor* SamplePlayerProcessor::createEditor()
{
    return new SamplePlayerEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SamplePlayerProcessor();
}
