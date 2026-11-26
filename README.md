# Kuzko Pane — Vocal Doubler / Haas Spreader (VST3)

Piste stéréo avec une voix centrée -> la voix d'origine reste au centre, deux doubles sont projetées à 100 % à gauche et à 100 % à droite.

## Architecture
```
KuzkoPane/
├─ CMakeLists.txt                  JUCE (téléchargé auto) + cible VST3 + test DSP optionnel
├─ .github/workflows/build.yml     compilation Windows (GitHub Actions)
├─ Source/
│  ├─ DSP/                         moteur audio, sans JUCE (testable seul)
│  │  ├─ DelayLine.h               ring buffer + lecture fractionnaire (Hermite cubique)
│  │  ├─ Biquad.h                  passe-haut 2e ordre + plateau haute fréquence
│  │  ├─ Smoother.h                lissage des paramètres (un pôle)
│  │  └─ DoublerEngine.h           assemblage : retards L/R, dérive de hauteur, filtres, gains
│  └─ Plugin/                      wrapper VST3 (JUCE)
│     ├─ PluginProcessor.h/.cpp    paramètres, état, appel du moteur, vumètres
│     └─ PluginEditor.h/.cpp       interface dessinée en code
└─ tests/engine_test.cpp           test du moteur : retards, dérive, filtres, clics, sample rates
```

## Paramètres
| Potard | Rôle | Plage | Défaut |
|---|---|---|---|
| Delay L | Spread / Delay Time, double gauche | 10 – 25 ms | 17 ms |
| Delay R | Spread / Delay Time, double droite | 20 – 40 ms | 29 ms |
| Pitch L | Detune / Modulation, dérive gauche | ±0 – 10 cents | ±6 |
| Pitch R | Detune / Modulation, dérive droite | ±0 – 10 cents | ±7 |
| Dry | Center / Dry Gain | -inf – +6 dB | 0 dB |
| Wet | Side / Width Gain | -inf – +6 dB | -3,5 dB |

## Règles DSP respectées
1. Deux retards asymétriques (gauche 10–25 ms, droite 20–40 ms), ring buffer + interpolation cubique.
2. Dérive de hauteur lente (deux oscillateurs lents par côté, fréquences différentes) = deux prises distinctes.
3. Doubles filtrées : passe-haut 120 Hz (12 dB/oct) + plateau -4 dB à partir de 8,5 kHz.
4. Aucune allocation dans `process` : tout est alloué dans `prepare()` (appelé à chaque changement de sample rate).
   Tous les paramètres sont lissés (30 à 80 ms).

## Limites
- Les filtres des doubles (120 Hz, 8,5 kHz, -4 dB) sont fixes, pas réglables.
- En écoute mono, les doubles s'additionnent à la voix : un léger filtre en peigne est inévitable (c'est la physique du Haas).
- Piste stéréo uniquement.

## Compiler
Visual Studio 2022 / CMake :
    cmake -B build -A x64
    cmake --build build --config Release
Le VST3 est dans build/KuzkoPane_artefacts/Release/VST3/.
Test du moteur seul :
    g++ -std=c++17 -O2 -I Source/DSP tests/engine_test.cpp -o engine_test && ./engine_test
Ou push sur GitHub : l'onglet Actions produit l'artefact Kuzko-Pane-VST3.
Installation : copier "Kuzko Pane.vst3" dans C:\Program Files\Common Files\VST3.
