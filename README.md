# GloriaKey v0.1.0

Plugin MIDI de **Planet Gloria** (VST3, Mac), écrit avec JUCE : **les touches noires choisissent l'accord, les blanches jouent ses notes**, envoyées à un synthé matériel. C'est un instrument **muet** : il ne sort que du MIDI. Dans Pro Tools, il se charge dans Blue Cat **PatchWork Synth**.

- **Touches noires** : 10 accords sur deux octaves (les mêmes toutes les deux octaves). Un appui bref choisit l'accord, sans son ; les notes tenues passent aussitôt au nouvel accord, les notes communes continuent.
- **Touches blanches** : chaque Do = la fondamentale (ou la basse, pour un C/G), puis les notes de l'accord en montant.
- **Split** : à gauche du curseur, une seule note, la tonique ; option quinte (Fa Sol La Si).
- **Accords de la chanson** : tonalité devinée, toutes les versions de l'accord de la plus simple à la plus riche, point rouge = va bien dans la chanson, « suggest a chord ».
- **my chord** : un accord à soi, à la souris ou en le jouant (rec). Notes gardées comme jouées. Fichiers dans `Documents/Planet Gloria/GloriaKey/Chords`.
- Boucles MIDI (synthé qui renvoie ses notes) : reconnues et ignorées, sans gêner les arpèges rapides (voir `heard()` dans `Engine.h`).

## Code

- `Theory.h` : tables et ce que joue chaque touche (sans allocation mémoire). `SongBrain.h` : tonalité, idées, suggestions, nom des accords. `OwnChords.h` : accords perso. `Engine.h` : moteur MIDI.
- `PresetManager.h`, `ui/PresetBar.h`, `ui/Patina.h`, `ui/Sketch.h` : communs à Planet Gloria ; `ui/Canvas.h` vient de GloriaChords.

`-DGLORIAKEY_TESTS=ON` compile `tests` (musique, moteur, presets, clics au hasard, images de la fenêtre avec `tests <dossier>`) et `host_test` (charge le VST3 comme un hôte).
