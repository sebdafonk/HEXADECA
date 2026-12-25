# DecaTrack — pack d'assets « façade bois / matériel » (version relief 3D)

Aperçu complet : `mockup.png` (2163 × 1340). Vue d'ensemble des éléments : `assets_overview.png`.
Tous les PNG sont **transparents**, en **1x** et **2x** (`2x/` = même image en double résolution).
Éclairage : une seule source en haut à gauche, donc ombres portées vers le bas et la droite.
Les valeurs de ce document sont en pixels **1x** ; multipliez par 2 pour lire les fichiers `2x/`.
Les coordonnées de placement exactes du mockup sont dans `design_tokens.json`.

## Contenu

| Fichier | Rôle | Étirable (9-slice) |
|---|---|---|
| `button_cap.png`, `button_cap_down.png` | capuchon de bouton (repos / enfoncé), **sans texte ni LED** | oui |
| `led_off / led_teal / led_orange / led_amber.png` | LED à poser sur un bouton ou un pad | non |
| `pad_off.png`, `pad_on.png` | pad caoutchouc, éteint / allumé (halo ambre) | non (80 × 40) |
| `lcd_bezel.png` + `lcd_glass.png` + `lcd_scanlines_tile.png` | écran : cadre, reflet vitre, lignes de balayage | oui / oui / tuile |
| `field_off.png`, `field_on.png` | champ du nom de piste (éteint / sélectionné) | oui |
| `well_panel.png` | cuvette noire encastrée (autour des pads) | oui |
| `frame_outline.png`, `frame_header_bar.png` | cadre de section et barre grise du titre | oui |
| `fader_track.png`, `fader_cap.png` | glissière et capuchon du fader | non |
| `screw.png` | vis (à tourner d'un angle aléatoire) | non |
| `logo.png` | logo DecaTrack | non |
| `wood_cheek_left.png` (150 × 1340), `wood_cheek_right.png` (114 × 1340) | joues en bois 90 px de large, biseau inclus, **plus l'ombre portée sur la façade** (60 px à droite de la joue gauche, 24 px à gauche de la joue droite) | étirer en hauteur |
| `wood_texture_tile.png` | texture de bois **tuilable** (si vous voulez recomposer les joues) | tuile |
| `panel_grain_tile.png` | grain de la façade, **tuilable**, à dessiner par-dessus `#1b1c1e` | tuile |
| `panel_lighting_overlay.png` | dégradés de lumière et vignettage (992 × 670) | étirer à la taille de la fenêtre |
| `filmstrips/*/knob_body_filmstrip.png` | encodeur en cylindre : 61 images de 128 px, empilées verticalement, -135° à +135°. **Contient l'ombre portée et le collier encastré.** | — |
| `filmstrips/*/knob_ticks_filmstrip.png` | graduations qui s'allument en ambre jusqu'à la valeur (même grille) | — |
| `icons/*.svg` | cercle, lecture, stop | vectoriel |
| `brand/dafonk_icon.svg` | logo officiel DAFONK (copie de `DAFONK-icone.svg`, ne pas retoucher) | vectoriel |
| `source/` | `gen3.py` (design), `build_assets.py` (régénère le pack) | |

Les textes (étiquettes, valeurs des écrans, numéros de pas), la forme d'onde et les halos de sélection
(anneau teal du slot 11, halo orange de Part 1) se dessinent **en code** : couleurs et polices dans `design_tokens.json`.

## Marges et 9-slice (en px 1x)

Les sprites contiennent une marge pour les ombres. Le « corps » est la zone qui correspond à la taille réelle du widget.

| Sprite | Taille image | Corps (x, y, l, h) | Insets 9-slice G / H / D / B |
|---|---|---|---|
| `button_cap` | 170 × 114 | 16, 10, 120 × 60 | 28 / 22 / 46 / 56 |
| `lcd_bezel` | 258 × 170 | 16, 12, 200 × 110 | 30 / 26 / 56 / 62 |
| `field_*` | 268 × 66 | 14, 14, 240 × 38 | 22 / 22 / 22 / 22 |
| `well_panel` | 216 × 136 | 8, 8, 200 × 120 | 20 / 20 / 20 / 20 |
| `frame_outline` | 136 × 98 | 4, 4, 120 × 80 | 12 / 12 / 20 / 22 |
| `frame_header_bar` | 52 × 23 | 2, 2, 40 × 9 | 6 / 0 / 14 / 0 (étirer en largeur seulement) |
| `pad_*` | 168 × 134 | 44, 44, 80 × 40 | pas de 9-slice |
| `fader_cap` | 61 × 80 | 12, 10, 25 × 46 | pas de 9-slice |
| `screw` | 44 × 44 | 8, 8, 22 × 22 | pas de 9-slice |

Les marges de droite et du bas sont plus grandes : c'est là que tombe l'ombre portée.

Pour dessiner un widget de rectangle `b` : on place l'image à `b` agrandi des marges (`corps.x`, `corps.y`, et le reste à droite/en bas).
**LED** : centrer le sprite (32 × 32) en `bouton.x + 8, bouton.y + 8`.

## Intégration JUCE

```cmake
juce_add_binary_data(DecaTrackAssets SOURCES
    assets/2x/button_cap.png assets/2x/button_cap_down.png
    assets/2x/pad_off.png assets/2x/pad_on.png
    assets/2x/led_off.png assets/2x/led_teal.png assets/2x/led_orange.png assets/2x/led_amber.png
    assets/2x/lcd_bezel.png assets/2x/lcd_glass.png assets/2x/field_off.png assets/2x/field_on.png
    assets/2x/well_panel.png assets/2x/frame_outline.png assets/2x/frame_header_bar.png
    assets/2x/wood_cheek_left.png assets/2x/wood_cheek_right.png
    assets/2x/panel_grain_tile.png assets/2x/panel_lighting_overlay.png assets/2x/screw.png
    assets/filmstrips/2x/knob_body_filmstrip.png assets/filmstrips/2x/knob_ticks_filmstrip.png)
target_link_libraries(DecaTrack PRIVATE DecaTrackAssets)
```

`button_cap.png` devient `BinaryData::button_cap_png` (taille : `button_cap_pngSize`).
Le plus simple : charger les fichiers **2x** et laisser JUCE les réduire (`g.setImageResamplingQuality(juce::Graphics::highResamplingQuality)`).

**9-slice** (les valeurs ci-dessous sont en 1x, l'image est en 2x) :

```cpp
struct Slice { int padL, padT, padR, padB;   // marges d'ombre (1x)
               int insL, insT, insR, insB; };// insets 9-slice mesurés depuis le bord de l'IMAGE (1x)

inline void draw9(juce::Graphics& g, const juce::Image& img, juce::Rectangle<int> widget, Slice s)
{
    const int k = 2;                                            // image @2x
    const int dx0 = widget.getX() - s.padL,  dy0 = widget.getY() - s.padT;
    const int dx3 = widget.getRight() + s.padR, dy3 = widget.getBottom() + s.padB;
    const int dx1 = dx0 + s.insL, dx2 = dx3 - s.insR, dy1 = dy0 + s.insT, dy2 = dy3 - s.insB;
    const int sx1 = s.insL * k, sx2 = img.getWidth()  - s.insR * k;
    const int sy1 = s.insT * k, sy2 = img.getHeight() - s.insB * k;
    const int X[4] = { dx0, dx1, dx2, dx3 }, Y[4] = { dy0, dy1, dy2, dy3 };
    const int SX[4] = { 0, sx1, sx2, img.getWidth() }, SY[4] = { 0, sy1, sy2, img.getHeight() };
    for (int j = 0; j < 3; ++j)
        for (int i = 0; i < 3; ++i)
            g.drawImage(img, X[i], Y[j], X[i+1]-X[i], Y[j+1]-Y[j],
                             SX[i], SY[j], SX[i+1]-SX[i], SY[j+1]-SY[j]);
}
// bouton : draw9(g, btnCap, bounds, { 16,10,34,44,  28,22,46,56 });
// puis la LED : g.drawImage(ledTeal, juce::Rectangle<float>(bounds.getX()+8-16.f, bounds.getY()+8-16.f, 32.f, 32.f));
// pad : dessiner pad_on / pad_off en (x-44, y-44) pour un pad de 80 x 40 situé en (x, y).
```

**Encodeurs (filmstrip)** :

```cpp
void drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float pos,
                      float, float, juce::Slider&) override
{
    constexpr int n = 61;
    const int fw = bodyStrip.getWidth();                         // 256 en 2x
    const int idx = juce::jlimit(0, n - 1, (int) std::round(pos * (n - 1)));
    const int diameter = juce::jmin(w, h);                       // diamètre du bouton voulu
    const int size = juce::roundToInt(diameter * 128.f / 60.f);  // le corps fait 60 px dans une image de 128
    const int dx = x + (w - size) / 2, dy = y + (h - size) / 2;
    g.drawImage(tickStrip, dx, dy, size, size, 0, idx * fw, fw, fw);
    g.drawImage(bodyStrip, dx, dy, size, size, 0, idx * fw, fw, fw);
}
// slider.setRotaryParameters(juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
```

Les graduations et l'ombre portée déborderont du `bounds` du slider (l'image dessinée fait environ 2,1 fois le diamètre du bouton) : prévoyez cette marge dans le layout et ne découpez pas (`clip`) le composant. Le corps du bouton est décalé d'environ 3 px vers le haut dans l'image pour tenir compte de sa hauteur.

**Façade et bois** : fond `#1b1c1e`, puis `panel_lighting_overlay` étiré sur toute la fenêtre,
puis `panel_grain_tile` en tuile (`g.setFillType(juce::FillType(img, juce::AffineTransform::scale(0.5f)))`),
puis les joues bois, dessinées **par-dessus** la façade pour que leur ombre tombe dessus : la gauche en `x = 0` (image de 150 px, dont 90 de bois), la droite en `x = largeur - 114` (image de 114 px, dont 90 de bois). Étirez-les en hauteur.

**Pads / boutons à états** : dans `paint()`, choisir `pad_on` / `pad_off` selon `getToggleState()`,
`button_cap_down` si `isButtonDown`, et la LED selon l'état (off / teal / orange).

Mémoire : un filmstrip 2x décodé pèse environ 16 Mo (256 × 15616 en RGBA) ; si cela pose problème, chargez la version 1x (4 Mo).

## Prompt prêt à coller dans Claude Code

> Le dossier `assets/` contient le pack graphique de DecaTrack (voir `assets/README.md`, `assets/design_tokens.json`
> et `assets/mockup.png`). Intègre-le à l'interface : ajoute les images via `juce_add_binary_data`, crée un `LookAndFeel`
> qui dessine les boutons (9-slice + LED), les pads, les encodeurs (filmstrips), les écrans LCD et les cadres de section,
> puis habille la fenêtre principale avec la façade noire et les joues en bois. Garde la logique et la disposition actuelles ;
> compare le rendu au mockup et ajuste.

## Régénérer

`source/gen3.py` produit le mockup et `source/build_assets.py` le pack (nécessite Chrome, Python, Pillow, NumPy).
Les couleurs et les ombres se modifient dans le CSS de `gen3.py`.
