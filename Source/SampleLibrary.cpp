#include "SampleLibrary.h"
#include <regex>
#include <map>
#include <set>
#include <algorithm>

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

// "Violin _w_vib_ A#4" -> prefix "Violin _w_vib_", midi 70.  "A5-2" = alternate take.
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
            in.skipNextBytes (8);                       // note,detune,lo/hi note,lo/hi vel,gain
            mode    = (juce::uint16) in.readShortBigEndian();   // sustain loop play mode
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
} // namespace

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

            PatchDef patch;
            patch.folder = dir;
            patch.name = tidy (dir.getFileName().replace (" Samples", ""));

            struct Tmp { juce::String name; std::vector<SampleDef> samples; };
            std::vector<Tmp> pitched;
            std::vector<SampleDef> unpitched;
            std::map<juce::String, std::set<int>> seenRoots;

            for (auto& f : files)
            {
                juce::String prefix; int midi = 0, alt = 1;
                const auto stem = f.getFileNameWithoutExtension();

                if (parseName (stem, prefix, midi, alt))
                {
                    if (alt != 1) continue;                  // skip alternate takes ("A5-2")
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

            for (auto& t : pitched)
            {
                VariationDef v; v.name = t.name.isEmpty() ? patch.name : t.name;
                v.pitched = true; v.samples = std::move (t.samples);
                patch.variations.push_back (std::move (v));
            }
            if (! unpitched.empty())
            {
                VariationDef v; v.name = "Sounds (one per key)"; v.pitched = false;
                int key = 36;
                for (auto& d : unpitched) { d.key = juce::jmin (127, key++); v.samples.push_back (d); }
                patch.variations.push_back (std::move (v));
            }
            result.push_back (std::move (patch));
        }
        return result;
    };

    auto res = collect (rootIn);
    if (res.empty() && rootIn.getChildFile ("Samples").isDirectory())
        res = collect (rootIn.getChildFile ("Samples"));
    return res;
}

std::shared_ptr<Patch> loadPatch (const PatchDef& def, const std::function<bool()>& shouldCancel)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();

    auto patch = std::make_shared<Patch>();
    patch->name = def.name;

    for (auto& vd : def.variations)
    {
        Variation var; var.name = vd.name; var.pitched = vd.pitched;

        for (auto& sd : vd.samples)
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
            s->root = vd.pitched ? sd.root : sd.key;

            auto lp = readAiffLoop (sd.file);
            if (lp.valid && lp.start >= 0 && lp.end <= len && (lp.end - lp.start) >= 64)
            {
                s->hasLoop = true; s->loopStart = lp.start; s->loopEnd = lp.end;
            }
            s->lowKey = s->highKey = s->root;
            // temporarily stash the layer in velLo/velHi (resolved below)
            s->velLo = sd.layer;
            var.samples.push_back (std::move (s));
        }

        if (vd.pitched)
        {
            std::set<int> layers;
            for (auto& s : var.samples) layers.insert (s->velLo);

            const bool twoLayers = layers.count (1) && layers.count (2);

            for (int layer : layers)
            {
                std::vector<Sample*> group;
                for (auto& s : var.samples) if (s->velLo == layer) group.push_back (s.get());
                std::sort (group.begin(), group.end(), [] (Sample* a, Sample* b) { return a->root < b->root; });
                // remove duplicate roots
                group.erase (std::unique (group.begin(), group.end(),
                             [] (Sample* a, Sample* b) { return a->root == b->root; }), group.end());

                for (size_t i = 0; i < group.size(); ++i)
                {
                    group[i]->lowKey  = (i == 0) ? 0 : (group[i - 1]->root + group[i]->root) / 2 + 1;
                    group[i]->highKey = (i + 1 == group.size()) ? 127 : (group[i]->root + group[i + 1]->root) / 2;
                }
            }
            for (auto& s : var.samples)
            {
                const int layer = s->velLo;
                s->velLo = (twoLayers && layer == 2) ? 91 : 1;
                s->velHi = (twoLayers && layer == 1) ? 90 : 127;
            }
        }
        else
        {
            for (auto& s : var.samples) { s->velLo = 1; s->velHi = 127; }
        }
        patch->variations.push_back (std::move (var));
    }
    return patch;
}
