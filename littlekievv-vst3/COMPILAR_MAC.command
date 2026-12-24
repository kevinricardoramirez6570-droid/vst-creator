#!/bin/bash
cd "$(dirname "$0")"
echo "Compilando littlekievv.vst3 para macOS..."
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target littlekievv_VST3
echo ""
echo "LISTO! Tu plugin esta en:"
echo "  build/littlekievv_artefacts/Release/VST3/littlekievv.vst3"
echo "Copialo a: ~/Library/Audio/Plug-Ins/VST3/"
read -p "Presiona Enter para cerrar..."
