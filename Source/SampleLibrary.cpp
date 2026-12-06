#include "SampleLibrary.h"
#include "SustainBuilder.h"
#include <regex>
#include <map>
#include <set>
#include <algorithm>
#include <cstring>

namespace
{
juce::String tidy (juce::String s)
{
    s = s.replace ("#U00e9", juce::String::fromUTF8 ("\xC3\xA9"));
    s = s.replace ("_", " ");
    while (s.contains ("  "))
        s = s.replace ("  ", " ");
    return s.trim();
}

int semitone (char letter)
{
    switch (letter)
    {
        case 'C': return 0;  case 'D': return 2;  case 'E': return 4;
        case 'F': return 5;  case 'G': return 7;  case 'A': return 9;
        case 'B': return 11; default: return 0;
    }
}

bool parseName (const juce::String& stem, juce::String& prefix, int& midi, int& alt)
{
    static const std::regex rx (R"(^(.*?)\s+([A-G])([#b]?)(\d)(?:-(\d+))?$)");
    std::smatch m;
    const std::string s = stem.toStdString();
    if (! std::regex_match (s, m, rx))
        return false;

    prefix = juce::String (m[1].str());
    int n = semitone (m[2].str()[0]);
    if (m[3].str() == "#") ++n;
    if (m[3].str() == "b") --n;
    midi = 12 * (std::stoi (m[4].str()) + 1) + n;
    alt = m[5].matched ? std::stoi (m[5].str()) : 1;
    return true;
}

struct AiffLoop { bool valid = false; int start = 0, end = 0; };

AiffLoop readAiffLoop (const juce::File& f)
{
    AiffLoop out;
    juce::FileInputStream in (f);
    if (! in.openedOk())
        return out;

    char hdr[12];
    if (in.read (hdr, 12) != 12 || std::memcmp (hdr, "FORM", 4) != 0)
        return out;

    std::map<int, juce::uint32> marks;
    int mode = 0, beginId = 0, endId = 0;

    while (! in.isExhausted())
    {
        char id[4];
        if (in.read (id, 4) != 4) break;
        const auto size = (juce::uint32) in.readIntBigEndian();
        const juce::int64 next = in.getPosition() + (juce::int64) size + (size & 1);

        if (std::memcmp (id, "MARK", 4) == 0)
        {
            const int n = (juce::uint16) in.readShortBigEndian();
            for (int i = 0; i < n; ++i)
            {
                const int mid = in.readShortBigEndian();
                const auto pos = (juce::uint32) in.readIntBigEndian();
                const int len = (juce::uint8) in.readByte();
                in.skipNextBytes (len);
                if (((len + 1) & 1) != 0) in.skipNextBytes (1);
                marks[mid] = pos;
            }
        }
        else if (std::memcmp (id, "INST", 4) == 0)
        {
            in.skipNextBytes (8);
            mode    = (juce::uint16) in.readShortBigEndian();
            beginId = in.readShortBigEndian();
            endId   = in.readShortBigEndian();
        }
        in.setPosition (next);
    }

    if (mode != 0 && marks.count (beginId) && marks.count (endId))
    {
        out.start = (int) marks[beginId];
        out.end   = (int) marks[endId];
        out.valid = out.end > out.start;
    }
    return out;
}

juce::String classify (const juce::String& folderName)
{
    const auto n = folderName.toLowerCase();
    auto starts = [&] (std::initializer_list<const char*> keys)
    {
        for (auto* k : keys) if (n.startsWith (k)) return true;
        return false;
    };

    if (starts ({ "harpsi", "piano", "celesta", "org baroq" })) return "Keyboards";
    if (starts ({ "harp", "archlute", "class gtr" }))           return "Plucked Strings";
    if (starts ({ "violin", "viola", "viol", "cello", "dbl bass" })) return "Bowed Strings";
    if (starts ({ "flute", "piccolo", "oboe", "clarinet", "contrabass clarinet", "bassoon",
                  "contrabassoon", "english horn", "recrdr", "crumhorn", "shawm" })) return "Woodwinds";
    if (starts ({ "french horn", "trumpet", "trombone", "tuba", "cornett" })) return "Brass";
    if (starts ({ "marimba", "xylophone", "vibraphone", "glockenspiel", "crotales", "tubular bell" }))
        return "Tuned Percussion";
    if (starts ({ "percussion", "tympani", "cymbal", "gong", "waterphone" })) return "Percussion";
    return "Other";
}
} // namespace

const juce::StringArray& familyNames()
{
    static const juce::StringArray names { "Keyboards", "Bowed Strings", "Plucked Strings", "Woodwinds",
                                           "Brass", "Tuned Percussion", "Percussion", "Other" };
    return names;
}

juce::String midiNoteName (int midi)
{
    static const char* names[] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" };
    return juce::String (names[midi % 12]) + juce::String (midi / 12 - 1);
}

std::vector<PatchDef> scanLibrary (const juce::File& rootIn)
{
    auto collect = [] (const juce::File& root)
    {
        std::vector<PatchDef> result;
        auto dirs = root.findChildFiles (juce::File::findDirectories, false);
        dirs.sort();

        for (auto& dir : dirs)
        {
            auto files = dir.findChildFiles (juce::File::findFiles, false, "*.aiff;*.aif");
            files.sort();
            if (files.isEmpty()) continue;

            const auto folderName = tidy (dir.getFileName().replace (" Samples", ""));
            const auto family = classify (folderName);

            struct Tmp { juce::String name; std::vector<SampleDef> samples; };
            std::vector<Tmp> pitched;
            std::vector<SampleDef> unpitched;

            for (auto& f : files)
            {
                juce::String prefix; int midi = 0, alt = 1;
                const auto stem = f.getFileNameWithoutExtension();

                if (parseName (stem, prefix, midi, alt))
                {
                    if (alt != 1) continue;                      // skip alternate takes ("A5-2")
                    auto name = tidy (prefix);
                    int layer = 0;
                    std::smatch m;
                    const std::string nm = name.toStdString();
                    static const std::regex vr (R"(^(.*?)\s*\b(ff|mf)$)");
                    if (std::regex_match (nm, m, vr))
                    {
                        name = juce::String (m[1].str()).trim();
                        layer = (m[2].str() == "ff") ? 2 : 1;
                    }
                    SampleDef d; d.file = f; d.root = midi; d.layer = layer;
                    d.label = midiNoteName (midi);

                    auto it = std::find_if (pitched.begin(), pitched.end(),
                                            [&] (const Tmp& t) { return t.name == name; });
                    if (it == pitched.end()) { pitched.push_back ({ name, {} }); it = pitched.end() - 1; }
                    it->samples.push_back (d);
                }
                else
                {
                    SampleDef d; d.file = f; d.label = tidy (stem);
                    unpitched.push_back (d);
                }
            }

            const int numVariations = (int) pitched.size() + (unpitched.empty() ? 0 : 1);

            for (auto& t : pitched)
            {
                PatchDef pd;
                pd.folder = dir; pd.family = family;
                pd.name = (numVariations == 1 || t.name.isEmpty()) ? folderName : t.name;
                pd.variation.name = pd.name;
                pd.variation.pitched = true;
                pd.variation.samples = std::move (t.samples);
                result.push_back (std::move (pd));
            }
            if (! unpitched.empty())
            {
                PatchDef pd;
                pd.folder = dir; pd.family = family;
                pd.name = numVariations == 1 ? folderName : folderName + " sounds";
                pd.variation.name = pd.name;
                pd.variation.pitched = false;
                int key = 36;
                for (auto& d : unpitched) { d.key = juce::jmin (127, key++); pd.variation.samples.push_back (d); }
                result.push_back (std::move (pd));
            }
        }
        return result;
    };

    auto res = collect (rootIn);
    if (res.empty() && rootIn.getChildFile ("Samples").isDirectory())
        res = collect (rootIn.getChildFile ("Samples"));

    const auto& fams = familyNames();
    std::stable_sort (res.begin(), res.end(), [&] (const PatchDef& a, const PatchDef& b)
    {
        const int fa = fams.indexOf (a.family), fb = fams.indexOf (b.family);
        if (fa != fb) return fa < fb;
        return a.name.compareNatural (b.name) < 0;
    });

    // make names unique
    for (size_t i = 1; i < res.size(); ++i)
        for (size_t j = 0; j < i; ++j)
            if (res[i].name == res[j].name) { res[i].name << " (2)"; break; }

    return res;
}

std::shared_ptr<Patch> loadPatch (const PatchDef& def, const std::function<bool()>& shouldCancel)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();

    auto patch = std::make_shared<Patch>();
    patch->name = def.name;
    patch->pitched = def.variation.pitched;

    // plucked, struck and piano-like sounds fade away by themselves; bowed, blown and organ sounds do not
    const bool decays = def.family == "Plucked Strings" || def.family == "Tuned Percussion"
                        || def.family == "Percussion"
                        || (def.family == "Keyboards" && ! def.name.startsWith ("Org"));

    for (auto& sd : def.variation.samples)
    {
        if (shouldCancel && shouldCancel()) return nullptr;

        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (sd.file));
        if (r == nullptr || r->lengthInSamples <= 0) continue;

        auto s = std::make_unique<Sample>();
        const int ch = juce::jmin (2, (int) r->numChannels);
        const int len = (int) r->lengthInSamples;
        s->audio.setSize (ch, len);
        r->read (&s->audio, 0, len, 0, true, ch > 1);
        s->sampleRate = r->sampleRate;
        s->root = patch->pitched ? sd.root : sd.key;
        s->layer = sd.layer;

        auto lp = readAiffLoop (sd.file);
        if (lp.valid && lp.start >= 0 && lp.end <= len && (lp.end - lp.start) >= 64)
        {
            s->hasLoop = true; s->loopStart = lp.start; s->loopEnd = lp.end;
        }
        s->lowKey = s->highKey = s->root;

        if (s->hasLoop)
        {
            sustain::Channels x ((size_t) ch, std::vector<float> ((size_t) len));
            for (int c = 0; c < ch; ++c)
                std::copy (s->audio.getReadPointer (c), s->audio.getReadPointer (c) + len, x[(size_t) c].begin());

            const double rootHz = patch->pitched ? 440.0 * std::pow (2.0, (s->root - 69) / 12.0) : 0.0;
            auto res = sustain::build (x, s->sampleRate, s->loopStart, s->loopEnd, rootHz, decays,
                                       (juce::uint32) (s->root * 7919 + len));
            s->loopDecayDbPerSec = res.decayDbPerSec;
            if (res.ok)
            {
                const int n2 = (int) res.audio[0].size();
                s->smoothAudio.setSize (ch, n2);
                for (int c = 0; c < ch; ++c)
                    s->smoothAudio.copyFrom (c, 0, res.audio[(size_t) c].data(), n2);
                s->smoothStart = res.loopStart;
                s->smoothEnd = res.loopEnd;
                s->hasSmooth = true;
            }
        }
        patch->samples.push_back (std::move (s));
    }

    if (patch->pitched)
    {
        std::set<int> layers;
        for (auto& s : patch->samples) layers.insert (s->layer);
        const bool twoLayers = layers.count (1) && layers.count (2);

        for (int layer : layers)
        {
            std::vector<Sample*> group;
            for (auto& s : patch->samples) if (s->layer == layer) group.push_back (s.get());
            std::sort (group.begin(), group.end(), [] (Sample* a, Sample* b) { return a->root < b->root; });

            for (size_t i = 0; i < group.size(); ++i)
            {
                group[i]->lowKey  = (i == 0) ? 0 : (group[i - 1]->root + group[i]->root) / 2 + 1;
                group[i]->highKey = (i + 1 == group.size()) ? 127 : (group[i]->root + group[i + 1]->root) / 2;
            }
        }
        for (auto& s : patch->samples)
        {
            s->velLo = (twoLayers && s->layer == 2) ? 91 : 1;
            s->velHi = (twoLayers && s->layer == 1) ? 90 : 127;
        }
    }
    return patch;
}
