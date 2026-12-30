# Models and icons

The trains, platforms and stations are the game's own models. Our lights, plates and thrusters sit on top, built by `scripts/make-models.py`, one mesh for each part and tier. The Train Console is a model of our own. The parts, light textures, icons and `bounds/` are in `assets/`, so a build needs nothing else.

To rebuild them (Blender 4.3, headless) you need two things that are not in this repo: the parts kit in `../tools/blender-parts`, and the game's files in `vanilla/`.

```bash
blender -b --factory-startup --python scripts/make-models.py -- - [part or tier ...]
```

`scripts/make-assets.py` puts each mesh in its Blueprint as the component `HypertrainsParts`: on a vehicle under its body, so it moves with it for every player, and on a building under its root. It checks each one against its bounds, and makes the simpler models for a distance.

| Tier | What it adds |
| --- | --- |
| Mk.1 | the tier's plate and light strips |
| Mk.2 | a beacon on the locomotive, corner posts on the freight car |
| Mk.3 | nose and roof lights, taller posts, lights along the platform's edge |
| Mk.4 | two thrusters on the locomotive's roof, a light frame around the freight car, second bands on the legs |
| Mk.5 | side thrusters, tanks under the freight car |
| Mk.6 | fins, lights on the freight car's side posts |
| Flux | all of it, in white, and a second bar on the freight car's ends |

The build menu icons are rendered with the same camera and light as the other Hyper mods' (`../tools/icon-lab`), with a tier badge:

```bash
blender -b --factory-startup --python scripts/render-looks.py -- assets/icons icon <part|Console> <tier>
```

The mod's own icon is drawn from `assets/icon128.svg`:

```bash
magick -background none -density 384 assets/icon128.svg -resize 128x128 PNG32:Hypertrains/Resources/Icon128.png
```

## Pictures

`docs/media/render-*.png` are trimmed renders of every tier on a clear background:

```bash
blender -b --factory-startup --python scripts/render-looks.py -- <out dir> clear <part|Console> <tier> [size]
```

`node scripts/make-banner.mjs` makes them into the banner, logo and line-ups, and draws the two windows. Those are drawings: change them when `HypertrainsWidget.cpp` changes.
