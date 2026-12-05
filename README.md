# MUMS Sampler (personal build)

VST3 instrument that plays the McGill University Master Samples AIFFs.
Samples are NOT in this repo: the plugin reads them from a folder on your disk
(pick it with "Choose sample folder..."; the folder that contains the
"Archlute Samples", "Bassoon Samples", ... directories).

Build: push to GitHub -> Actions tab -> "Build VST3" -> download the artifact.
Windows: copy "MUMS Sampler.vst3" to C:\Program Files\Common Files\VST3\
macOS: unzip, copy to ~/Library/Audio/Plug-Ins/VST3/ then run
       xattr -dr com.apple.quarantine "~/Library/Audio/Plug-Ins/VST3/MUMS Sampler.vst3"
