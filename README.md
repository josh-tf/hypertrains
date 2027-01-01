# Hypertrains

![Hypertrains](docs/media/banner.png)

An unofficial [Satisfactory](https://www.satisfactorygame.com/) mod: faster trains that carry more, and routes that send them where they are needed. Locomotives, freight cars, platforms and stations come in six tiers plus the Flux.

Built for Satisfactory 1.2.6 (CL520140) with SML 3.12.1. Windows client, plus Windows and Linux dedicated servers. In beta.

**[Full documentation on the wiki](https://github.com/josh-tf/hypertrains/wiki)** · [Report a problem](https://github.com/josh-tf/hypertrains/issues)

## Get started

1. Research **Hypertrains Mk.1** in the MAM's **Hypertrains** tree.
2. Build Hyper parts as you would the game's, or build them over parts you already have.
3. Use a **Hyper Train Station** (the interact key) to make a route: add stops, add trains, **Save**.

![Hyper Locomotives Mk.1 to Mk.6 and the Flux: 160 to 600 km/h](docs/media/lineup-locomotives.png)

| Tier | Top speed | Freight car | Fluid | Loading or unloading | Locomotive, at most | Station or platform |
| --- | --- | --- | --- | --- | --- | --- |
| Vanilla | 120 km/h | 32 stacks | 2,400 m³ | 27 s | 110 MW | 50 MW |
| Mk.1 | 160 km/h | 40 | 3,000 m³ | 22 s | 165 MW | 75 MW |
| Mk.2 | 200 km/h | 48 | 3,600 m³ | 18 s | 220 MW | 100 MW |
| Mk.3 | 250 km/h | 56 | 4,200 m³ | 13.5 s | 330 MW | 150 MW |
| Mk.4 | 300 km/h | 64 | 4,800 m³ | 11 s | 495 MW | 225 MW |
| Mk.5 | 375 km/h | 80 | 6,000 m³ | 9 s | 715 MW | 325 MW |
| Mk.6 | 450 km/h | 96 | 7,200 m³ | 8 s | 990 MW | 450 MW |
| Flux | 600 km/h | 128 | 9,600 m³ | 7 s | 1,980 MW | 900 MW |

The slowest vehicle sets a train's top speed, freight cars included. Any mix of tiers and vanilla parts works, on the game's own track.

![Hyper Freight Cars Mk.1 to Mk.6 and the Flux: 40 to 128 stacks](docs/media/lineup-freight-cars.png)

**Upgrading.** Aim a Hyper part at a vanilla one, or another tier, and build it right there. Contents, name, connections, couplings and timetable stay. Stop the train first, away from its platforms.

Every part wears lights in its tier's colour, more of them on each tier. Mk.4 locomotives and up also have a turbine on the roof, and from Mk.5 an engine on each side.

![Hyper Freight Platforms Mk.1 to Mk.6 and the Flux, and a Hyper Fluid Freight Platform](docs/media/lineup-platforms.png)

![Hyper Train Stations Mk.1 to Mk.6 and the Flux, and the Train Console](docs/media/lineup-stations.png)

## Routes

![The route window of a Hyper Train Station, with four stops and two trains](docs/media/route.png)

A route is a list of stops that one or more trains share. Trains without a route keep the game's timetable.

| Setting | What it does |
| --- | --- |
| Items to keep | the stop is skipped once its platforms hold that many, counting what trains are already bringing |
| Next stop | **In turn** goes down the list. **Lowest stock** goes where it is most needed |
| Leave a loading stop | **After loading once** takes what is there. **When full** waits as long as it takes. **When full, or after a time** leaves at whichever comes first |
| Full means (%) | how full the train has to be |

- **A waiting train blocks the track behind it,** as any docked train does. Give a busy station a siding.
- **Copy** gives a train its own copy of a route to change.
- **Station menu** opens the game's own window. Docking rules and filters set there, in a train's timetable, count for every train on its route.

## Train overview

![The Trains window: six trains with their status, stop, load and route](docs/media/trains.png)

The **Trains** tab lists every train with its status, next stop, load, route and problems: no power, no path, derailed, or waiting long at a signal. Any Hyper station has it, and so does the **Train Console**, a desk you can put anywhere, such as a command room. It comes with Mk.1, and [Hypermonitors](https://github.com/josh-tf/hypermonitors)' screens fit above and behind it.

## Railcar

![The Hyper Railcar, a low orange car with a sloped nose](docs/media/render-HyperRailcar.png)

The **Hyper Railcar** is a fast car for four people, on the same track as your trains. It comes with Mk.1.

- **Get in** with the interact key. The first one in drives, the next three ride along.
- **Drive** it as you would a locomotive: up to 1,000 km/h on long straights, for at most 200 MW. The Flux locomotive reaches 600.
- **Or give it a timetable** in a station's menu, and it drives itself. At a dead end it turns round where it stands, so it needs no loop.
- It obeys signals, so a slow freight train ahead holds it up. Its own track avoids that.
- A station at a dead end has to face outwards, as trains enter one from one side only.

## Costs

A Mk.1 locomotive or station costs 10 Heavy Modular Frame, 10 Computer, 50 Alclad Aluminum Sheet and 50 Aluminum Casing. A freight car or platform costs half of what a locomotive or station does, rounded up. Each research unlocks that tier's five parts, and leads to the next. **[All costs](https://github.com/josh-tf/hypertrains/wiki/Tiers-and-Costs#costs)** are on the wiki.

Each save has a **Research and build costs** setting, under pause menu > **Mod Savegame Settings**. It applies straight away, to every player:

- **Standard:** the normal costs. Changes other mods make to them, such as ContentLib patches, are kept.
- **Early game:** parts you can make much sooner.
- **Free:** no parts needed. Research is still done in order.

Dismantling gives back what a part costs at the time, not what you paid.

**Power use.** In the same place, **Power use (%)** sets how much power this mod's trains, stations and platforms draw, from 0 to 200% of the figures above. It is 100% unless you change it, and also applies straight away, to every player. At 0% they draw next to nothing, but still need a power line.

## Settings

Pause menu > **Mod Savegame Settings**, for the whole save:

- **No train collisions** (off by default): trains pass through each other instead of derailing.
- **Research and build costs** and **Power use (%)**, as in the other Hyper mods.

Pause menu > **Mods** > **Hypertrains**, for your own game only:

- **Show in the Hyper build menu tab** (off by default): moves the parts from beside the game's own to a **Hyper** tab, shared with the other Hyper mods when installed.

## Good to know

- After a long, steep descent a train can stop hard at a station, as the game's own trains do.
- A train that Smart Trains manages can't be on a Hyper route: both would write its timetable.

## Before you uninstall

Remove your routes, empty the Hyper parts and dismantle them. They and their contents go with the mod. Vanilla parts are not changed.

Use the same mod version on host and clients, and keep a backup of saves you test with.

## Works with

None of these are needed:

- **[Hypermonitors](https://github.com/josh-tf/hypermonitors)**: a monitor on a Hyper Train Station shows its name, its routes, the train that is in, and what trains load and unload there. One on a platform shows what it holds and moves.
- **Smart Trains:** it can manage trains made of Hyper parts, with Hyper stations and platforms. A train is either managed by Smart Trains or on a Hyper route, not both.
- **Auto Trains:** it drives Hyper trains too, on Hyper routes as well.

## Help translate

Hypertrains follows your game's language: English and 12 more. They are machine translations, so corrections are welcome. See [translations](translations/README.md).

## See also

Hypertrains is part of **[the Hyper series](https://github.com/josh-tf/hyper-series)**. That page shows all the mods and how they work together.

- **[Hyperbelt](https://ficsit.app/mod/Hyperbelt)** ([GitHub](https://github.com/josh-tf/hyperbelt)): six tiers of belt and lift plus the Flux, up to 240,000 items a minute.
- **[Hyperpipes](https://ficsit.app/mod/Hyperpipes)** ([GitHub](https://github.com/josh-tf/hyperpipes)): six tiers of pipe plus the Flux, up to 60,000 m³ of fluid a minute.
- **[Hypermachines](https://ficsit.app/mod/Hypermachines)** ([GitHub](https://github.com/josh-tf/hypermachines)): every production machine, extractor and generator in six tiers plus the Flux, up to 240,000 items a minute.
- **[Hyperdrones](https://github.com/josh-tf/hyperdrones)**: drone ports and drones in six tiers plus the Flux, and routes that let one drone serve many ports.
- **[Hyperdepot](https://ficsit.app/mod/Hyperdepot)** ([GitHub](https://github.com/josh-tf/hyperdepot)): more out of the Dimensional Depot, with belts in and out of it, one-key upload and restock.
- **[Hypermonitors](https://github.com/josh-tf/hypermonitors)**: monitors for belts, pipes, machines, power and drone ports, and screens that list them all.
- **[Teleport Logistics](https://ficsit.app/mod/TeleportLogistics)** ([GitHub](https://github.com/josh-tf/teleport-logistics)): send items and fluids between distant factories, and travel between your outposts.
- **[Hypertweaks](https://ficsit.app/mod/Hypertweaks)** ([GitHub](https://github.com/josh-tf/hypertweaks)): 27 quality of life settings, all off until you change one.
- **[Hyperspawner](https://ficsit.app/mod/Hyperspawner)** ([GitHub](https://github.com/josh-tf/hyperspawner)): item and fluid spawners and sinks, for testing.

## Development

```sh
bash scripts/build.sh
```

It needs the Satisfactory modding toolchain and makes the release zips in `dist/`.

`scripts/self-test.sh` builds a version for the Linux dedicated server, into `out/Hypertrains`, that checks the mod in the game. It takes its content from the last full build, so run `scripts/build.sh` first. Never ship that build.

1. Copy `out/Hypertrains` into the server's `FactoryGame/Mods`, turn off the server's auto-pause and start a new game. Never use a save you care about.
2. After about six minutes the server's log has `SELFTEST pass` and `FAIL` lines, then `SELFTEST done`. Save, load that save, and it checks everything that has to come back, up to `SELFTEST loaded`.

[How it works](docs/design.md) · [Models and icons](docs/models.md) · [Translations](translations/README.md)

## Credits

The lights, engines, the console and the Railcar's body are made for this mod; the rest is the game's own trains and stations. Satisfactory and FICSIT belong to Coffee Stain.

[MIT](LICENSE)
