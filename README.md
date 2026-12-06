# Sample Player '87 (personal build)

VST3 sample-player instrument for a folder of AIFF instrument samples
(one sub-folder per instrument, files named like "Violin _pizz_ A4.aiff").
Samples are NOT in this repo: the plugin reads them from a folder on your disk
(click FOLDER and pick the folder that contains "Archlute Samples", "Bassoon Samples", ...).

Sample source: McGill University Master Samples (free personal use).

Build: push to GitHub -> Actions tab -> "Build Sample Player '87" -> download the artifact.
Windows: copy "Sample Player '87.vst3" to C:\Program Files\Common Files\VST3\
macOS: unzip, copy to ~/Library/Audio/Plug-Ins/VST3/ then run
       xattr -dr com.apple.quarantine "$HOME/Library/Audio/Plug-Ins/VST3/Sample Player '87.vst3"

Presets: press SAVE (type a name, Enter or OK). Presets are plain files in
Documents/Sample Player '87/Presets and store the instrument plus every knob.
Click the PRESET display for the list, or use the arrows. "Show presets folder" opens the folder.

Smooth sustain: with SMOOTH on, short stored loops are replaced at load time by a long, seamless sustain
built from the steady part of each note. Turn SMOOTH off to hear the original loop points.
NATURAL sets how much piano/plucked/struck sounds fade away by themselves while a key is held.
