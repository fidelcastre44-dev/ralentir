# Ralentir

Effet AU / VST3 pour Mac : étirement extrême en temps réel (algorithme PaulStretch)
de l'audio qui entre dans l'effet. Pensé pour être piloté par automation dans Live.

## Réglages

| Paramètre | Rôle |
|---|---|
| **Stretch** | x1 → x10 000, courbe logarithmique (milieu de course ≈ x100). À x1 on entend le son normal ; le passage au son étiré se fait en fondu entre x1 et x2. |
| **Freeze** | Fige l'instant courant et le tient à l'infini. |
| **Smooth** | Taille de la fenêtre FFT (0.05 s → 3.2 s). Petit = plus net, grand = nappe plus lisse. Défaut 0.4 s. |
| **Mix** | Quantité maximale de son étiré (100 % par défaut). |

## Utilisation

1. Mets *Ralentir* sur la piste audio qui contient ton sample.
2. Automatise **Stretch** : l'instant où tu quittes x1 est l'instant qui sera ralenti.
3. Active **Freeze** quand tu veux tenir le son.
4. Remets Stretch à x1 (et Freeze off) : fondu court et retour au direct.

L'effet garde jusqu'à 5 minutes de retard en mémoire. Au-delà (sans freeze), il arrête
d'enregistrer l'entrée et l'indique (« mémoire pleine ») jusqu'au prochain retour à x1.
Le freeze, lui, peut durer indéfiniment.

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
