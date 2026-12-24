# littlekievv — VST3 Build Guide

This archive contains a complete JUCE 8 CMake C++ plugin project pre-configured
with your current mastering settings from the littlekievv web studio.

## Signal Chain
1. Input Gain
2. Clipper Stage (Hard / Soft Tanh / Cubic / Tape)
3. 3-Band M/S Stereo Imager (Low / Mid / High width)
4. Lookahead Peak Limiter + Output Gain + WARNING dB Clip Detector

## Compile to .VST3 (Windows / macOS / Linux)
Requirements: CMake 3.22+, Git, and Visual Studio 2022 (Windows) or Xcode (macOS).

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

The compiled binary will be placed at:
- Windows: `build/littlekievv_artefacts/Release/VST3/littlekievv.vst3`
- macOS:   `build/littlekievv_artefacts/Release/VST3/littlekievv.vst3`

Copy the `.vst3` bundle to:
- Windows: `C:\Program Files\Common Files\VST3\`
- macOS:   `~/Library/Audio/Plug-Ins/VST3/`
