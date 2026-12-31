# Models and icons

The trains, platforms and stations are the game's own models. Our lights, badges and engines sit on top, built by `scripts/make-models.py`, one mesh for each part and tier. The Train Console is a model of our own. The parts, light textures, icons and `bounds/` are in `assets/`, so a build needs nothing else.

To rebuild them (Blender 4.3, headless) you need two things that are not in this repo: the parts kit in `../tools/blender-parts`, and the game's files in `vanilla/`.

```bash
blender -b --factory-startup --python scripts/make-models.py -- - [part or tier ...]
```

`scripts/make-assets.py` puts each mesh in its Blueprint as the component `HypertrainsParts`: on a vehicle under its body, so it moves with it for every player, and on a building under its root. It checks each one against its bounds, and makes the simpler models for a distance.

| Tier | Locomotive | Freight car | Platforms and station |
| --- | --- | --- | --- |
| Mk.1 | the tier's badge, a light in the dark stripe | badge, lights in the frame's bays | badge, a lit collar on each column |
| Mk.2 | the stripe's light past the door and up the slope | lights along the deck's rim | marker lights in the deck, two more per tier |
| Mk.3 | lights round the chassis and beside the cab's brow | lights up the stakes | lights in the beam, or along the station's roof |
| Mk.4 | a turbine under a cowl on the engine house | a guard at each end | a second collar |
| Mk.5 | an engine on each flank | a power pack in the frame | power packs on the beam or roof |
| Mk.6 | lights under the roof units, a taller cowl | armour on the guards | a second row in the beam, lights up the station's pillars |
| Flux | all in white, lights along the engine house roof | all in white, a rail across the guards | all in white, more power packs |

Lights are let into low steel rails that follow the game's own stripes, grooves and panels, so nothing floats. Keep the FICSIT and fluid logos clear.

The Train Console stands three bays round its user, like the game's HUB terminal. It also wears the game's printed details (hazard tape, logo), in a third material slot, `decal`. Its collision boxes in `make-assets.py` follow the bays, so change both together.

The Railcar (`scripts/railcar.py`) is a body of our own over the game's freight car, whose frame, wheels and couplers it keeps. Its windows use the game's train glass, in a fourth slot, `glass`. The chairs' places are also in `HypertrainsRailcar.cpp`, and its two collision boxes in `make-assets.py`: change them together.

The build menu icons are rendered with the same camera and light as the other Hyper mods' (`../tools/icon-lab`), with a tier badge:

```bash
blender -b --factory-startup --python scripts/render-looks.py -- assets/icons icon <part|Console|Railcar> <tier>
```

The mod's own icon is drawn from `assets/icon128.svg`:

```bash
magick -background none -density 384 assets/icon128.svg -resize 128x128 PNG32:Hypertrains/Resources/Icon128.png
```

## Pictures

`docs/media/render-*.png` are trimmed renders of every tier on a clear background:

```bash
blender -b --factory-startup --python scripts/render-looks.py -- <out dir> clear <part|Console|Railcar> <tier> [size]
```

`node scripts/make-banner.mjs` makes them into the banner, logo and line-ups, and draws the two windows. Those are drawings: change them when `HypertrainsWidget.cpp` changes.
