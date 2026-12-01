# Ralentir

Effet AU / VST3 pour Mac : générateur de ralenti + drone, piloté par automation dans Live.
Il travaille sur l'audio qui entre dans l'effet (le sample de ta piste).

## Réglages

| Paramètre | Rôle |
|---|---|
| **Ralenti** | x1 → x10 000 (courbe log). Ralentissement granulaire façon warp extrême d'Ableton : déformé, dissonant. À x1 = son direct intact. |
| **Drone** | 0 → 100 %. Dès qu'il quitte 0, l'instant joué est figé sur l'audio d'origine (vitesse réelle) et re-synthétisé en drone PaulStretch. Le potard fait le fondu Ralenti → drone. |
| **Grain** | Taille des grains du ralenti (10 → 250 ms). Petit = plus métallique / buzz, grand = plus « bégaiement ». |
| **Smooth** | Taille de la fenêtre du drone (0.05 → 3.2 s). Petit = drone plus précis sur l'instant, grand = plus lisse. |

## Utilisation

1. Mets *Ralentir* sur la piste audio de ton sample.
2. Automatise **Ralenti** de x1 vers le haut : le son ralentit et se déforme.
3. Quand c'est assez ralenti, monte **Drone** : l'instant entendu se fige et le vrai drone s'installe.
4. Pour revenir : Drone à 0 et Ralenti à x1 → retour au direct.

## Installation (Mac)

1. Onglet **Releases** de ce dépôt → `latest` → télécharge `Ralentir-mac.zip`, dézippe.
2. Copie les plugins :
   - `Ralentir.component` → `~/Library/Audio/Plug-Ins/Components/`
   - `Ralentir.vst3` → `~/Library/Audio/Plug-Ins/VST3/`
3. Dans le Terminal, une seule fois (plugin non signé par Apple) :

   ```
   xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/Components/Ralentir.component ~/Library/Audio/Plug-Ins/VST3/Ralentir.vst3
   ```

4. Relance Live (Préférences → Plug-ins → activer Audio Units / VST3 « Use … Plug-In System Folders »).

## Compilation

Automatique à chaque push sur `main` (GitHub Actions, macOS, binaire universel
Apple Silicon + Intel). En local : `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build`.

## Crédits / licence

Algorithme d'après PaulStretch, © Nasca Octavian Paul (GPL). Code publié sous GPL v3 ; JUCE est sous AGPL v3.
Construit avec JUCE.
