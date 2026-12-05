#include "PluginProcessor.h"
#include "PluginEditor.h"

juce::AudioProcessorValueTreeState::ParameterLayout MumsAudioProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "gain", 1 }, "Gain",
                 NormalisableRange<float> (-36.f, 12.f, 0.1f), 0.f));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "attack", 1 }, "Attack (ms)",
                 NormalisableRange<float> (0.f, 2000.f, 0.1f, 0.4f), 0.f));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "release", 1 }, "Release (ms)",
                 NormalisableRange<float> (5.f, 5000.f, 1.f, 0.4f), 250.f));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "channel", 1 }, "Channels",
                 StringArray { "Stereo", "Left (dry)", "Right (ambient)", "Mono" }, 0));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "loop", 1 }, "Sustain loop", true));
    return { p.begin(), p.end() };
}

MumsAudioProcessor::MumsAudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    pGain    = apvts.getRawParameterValue ("gain");
    pAttack  = apvts.getRawParameterValue ("attack");
    pRelease = apvts.getRawParameterValue ("release");
    pChannel = apvts.getRawParameterValue ("channel");
    pLoop    = apvts.getRawParameterValue ("loop");
}

MumsAudioProcessor::~MumsAudioProcessor()
{
    pool.removeAllJobs (true, 20000);
}

bool MumsAudioProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void MumsAudioProcessor::prepareToPlay (double sr, int)
{
    currentSR = sr;
    for (auto& v : voices) v.active = false;
}

// ------------------------------------------------------------------ library
void MumsAudioProcessor::setStatus (const juce::String& s)
{
    const juce::ScopedLock sl (statusLock);
    status = s;
}

juce::String MumsAudioProcessor::getStatus() const
{
    const juce::ScopedLock sl (statusLock);
    return status;
}

juce::File MumsAudioProcessor::getLibraryFolder() const
{
    return juce::File (apvts.state.getProperty ("libraryPath", "").toString());
}

void MumsAudioProcessor::setLibraryFolder (const juce::File& folder)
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

    // restore previous patch if the name matches, else first one
    const auto wanted = apvts.state.getProperty ("patchName", "").toString();
    int idx = 0;
    for (int i = 0; i < (int) catalog.size(); ++i)
        if (catalog[(size_t) i].name == wanted) { idx = i; break; }
    selectPatch (idx);
}

void MumsAudioProcessor::setVariation (int v)
{
    variation = v;
    if (selectedPatch >= 0 && selectedPatch < (int) catalog.size()
        && v >= 0 && v < (int) catalog[(size_t) selectedPatch].variations.size())
        apvts.state.setProperty ("variationName",
                                 catalog[(size_t) selectedPatch].variations[(size_t) v].name, nullptr);
}

void MumsAudioProcessor::selectPatch (int index)
{
    if (index < 0 || index >= (int) catalog.size()) return;
    selectedPatch = index;

    const auto& def = catalog[(size_t) index];
    apvts.state.setProperty ("patchName", def.name, nullptr);

    // restore variation by name if possible
    int v = 0;
    const auto vn = apvts.state.getProperty ("variationName", "").toString();
    for (int i = 0; i < (int) def.variations.size(); ++i)
        if (def.variations[(size_t) i].name == vn) { v = i; break; }
    variation = v;

    const int gen = ++loadGen;
    setStatus ("Loading " + def.name + " ...");
    sendChangeMessage();

    PatchDef copy = def;
    pool.addJob ([this, copy, gen]
    {
        auto p = loadPatch (copy, [this, gen] { return gen != loadGen.load(); });
        if (p == nullptr || gen != loadGen.load()) return;

        int n = 0;
        for (auto& v : p->variations) n += (int) v.samples.size();

        std::shared_ptr<const Patch> newPatch = p;
        auto old = std::atomic_exchange (&current, newPatch);
        {
            // Keep old patch alive off the audio thread until nobody else uses it.
            std::lock_guard<std::mutex> lock (retiredMutex);
            if (old) retired.push_back (std::move (old));
            retired.erase (std::remove_if (retired.begin(), retired.end(),
                           [] (const std::shared_ptr<const Patch>& x) { return x.use_count() == 1; }),
                           retired.end());
        }
        setStatus ("Loaded " + copy.name + " (" + juce::String (n) + " samples)");
        sendChangeMessage();
    });
}

// ------------------------------------------------------------------ audio
void MumsAudioProcessor::startVoice (int note, int velocity)
{
    if (audioPatch == nullptr || audioPatch->variations.empty()) return;

    const int vi = juce::jlimit (0, (int) audioPatch->variations.size() - 1, variation.load());
    const auto& var = audioPatch->variations[(size_t) vi];

    const Sample* best = nullptr;
    for (auto& sp : var.samples)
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

    const float atkMs = pAttack->load(), relMs = pRelease->load();
    slot->s = best;
    slot->pos = 0.0;
    slot->ratio = (var.pitched ? std::pow (2.0, (note - best->root) / 12.0) : 1.0)
                  * best->sampleRate / currentSR;
    slot->velGain = std::pow ((float) velocity / 127.f, 0.8f);
    slot->env = atkMs <= 0.5f ? 1.f : 0.f;
    slot->atkInc = 1.f / (float) juce::jmax (1.0, atkMs * 0.001 * currentSR);
    slot->relDec = 1.f / (float) juce::jmax (1.0, relMs * 0.001 * currentSR);
    slot->active = true;
    slot->releasing = false;
    slot->ignoreOff = ! var.pitched;     // one-shot percussion ignores note-off
    slot->loop = best->hasLoop && pLoop->load() > 0.5f;
    slot->note = note;
    slot->chanMode = (int) pChannel->load();
    slot->age = ++ageCounter;
}

void MumsAudioProcessor::handleMessage (const juce::MidiMessage& m)
{
    if (m.isNoteOn())
        startVoice (m.getNoteNumber(), m.getVelocity());
    else if (m.isNoteOff())
    {
        for (auto& v : voices)
            if (v.active && v.note == m.getNoteNumber() && ! v.releasing && ! v.ignoreOff)
                v.releasing = true;
    }
    else if (m.isAllNotesOff() || m.isAllSoundOff())
    {
        for (auto& v : voices) v.releasing = true;
    }
}

void MumsAudioProcessor::renderVoices (juce::AudioBuffer<float>& buf, int start, int num)
{
    if (num <= 0) return;
    float* outL = buf.getWritePointer (0, start);
    float* outR = buf.getWritePointer (1, start);
    const float masterGain = juce::Decibels::decibelsToGain (pGain->load());

    for (auto& v : voices)
    {
        if (! v.active || v.s == nullptr) continue;

        const Sample& s = *v.s;
        const int len = s.audio.getNumSamples();
        const float* c0 = s.audio.getReadPointer (0);
        const float* c1 = s.audio.getNumChannels() > 1 ? s.audio.getReadPointer (1) : c0;

        for (int i = 0; i < num; ++i)
        {
            if (v.releasing)
            {
                v.env -= v.relDec;
                if (v.env <= 0.f) { v.active = false; break; }
            }
            else if (v.env < 1.f)
                v.env = juce::jmin (1.f, v.env + v.atkInc);

            const int ip = (int) v.pos;
            if (ip >= len) { v.active = false; break; }

            int i1 = ip + 1;
            if (v.loop && i1 >= s.loopEnd) i1 = s.loopStart + (i1 - s.loopEnd);
            if (i1 >= len) i1 = len - 1;

            const float fr = (float) (v.pos - ip);
            const float a0 = c0[ip] + (c0[i1] - c0[ip]) * fr;
            const float a1 = c1[ip] + (c1[i1] - c1[ip]) * fr;

            float l, r;
            switch (v.chanMode)
            {
                case 1:  l = r = a0; break;
                case 2:  l = r = a1; break;
                case 3:  l = r = 0.5f * (a0 + a1); break;
                default: l = a0; r = a1; break;
            }

            const float g = v.env * v.velGain * masterGain;
            outL[i] += l * g;
            outR[i] += r * g;

            v.pos += v.ratio;
            if (v.loop)
            {
                const double loopLen = (double) (s.loopEnd - s.loopStart);
                while (v.pos >= (double) s.loopEnd) v.pos -= loopLen;
            }
        }
    }
}

void MumsAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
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
}

// ------------------------------------------------------------------ state / editor
void MumsAudioProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void MumsAudioProcessor::setStateInformation (const void* data, int size)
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

juce::AudioProcessorEditor* MumsAudioProcessor::createEditor()
{
    return new MumsAudioProcessorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MumsAudioProcessor();
}
