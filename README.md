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
