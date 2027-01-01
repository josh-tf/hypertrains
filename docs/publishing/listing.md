<!-- ficsit.app listing for Hypertrains. Short description (max 128 characters):
Faster trains that carry more, in Mk.1 to Flux, and routes with stock targets that several trains can share.
GitHub repo description:
Unofficial Satisfactory mod: locomotives, freight cars, platforms and stations in six tiers plus the Flux, and routes with stock targets that several trains can share.
-->
<img alt="Hypertrains" src="https://raw.githubusercontent.com/josh-tf/hypertrains/main/docs/media/banner.png" width="860">

**Faster trains that carry more, and routes that send them where they are needed.**

Locomotives, freight cars, platforms and stations come in six tiers plus the Flux.

## Get started

1. Research **Hypertrains Mk.1** in the MAM's **Hypertrains** tree.
2. Build Hyper parts as you would the game's, or build them over parts you already have.
3. Use a **Hyper Train Station** (the interact key) to make a route: add stops, add trains, **Save**.

<img alt="Hyper Locomotives Mk.1 to Mk.6 and the Flux: 160 to 600 km/h" src="https://raw.githubusercontent.com/josh-tf/hypertrains/main/docs/media/lineup-locomotives.png" width="860">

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

<img alt="Hyper Freight Cars Mk.1 to Mk.6 and the Flux: 40 to 128 stacks" src="https://raw.githubusercontent.com/josh-tf/hypertrains/main/docs/media/lineup-freight-cars.png" width="860">

**Upgrading.** Aim a Hyper part at a vanilla one, or another tier, and build it right there. Contents, name, connections, couplings and timetable stay. Stop the train first, away from its platforms.

Every part wears lights in its tier's colour, more of them on each tier. Mk.4 locomotives and up also have a turbine on the roof, and from Mk.5 an engine on each side.

<img alt="Hyper Freight Platforms Mk.1 to Mk.6 and the Flux, and a Hyper Fluid Freight Platform" src="https://raw.githubusercontent.com/josh-tf/hypertrains/main/docs/media/lineup-platforms.png" width="860">

<img alt="Hyper Train Stations Mk.1 to Mk.6 and the Flux, and the Train Console" src="https://raw.githubusercontent.com/josh-tf/hypertrains/main/docs/media/lineup-stations.png" width="860">

## Routes

<img alt="The route window of a Hyper Train Station, with four stops and two trains" src="https://raw.githubusercontent.com/josh-tf/hypertrains/main/docs/media/route.png" width="860">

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

<img alt="The Trains window: six trains with their status, stop, load and route" src="https://raw.githubusercontent.com/josh-tf/hypertrains/main/docs/media/trains.png" width="860">

The **Trains** tab lists every train with its status, next stop, load, route and problems: no power, no path, derailed, or waiting long at a signal. Any Hyper station has it, and so does the **Train Console**, a desk you can put anywhere, such as a command room. It comes with Mk.1, and [Hypermonitors](https://github.com/josh-tf/hypermonitors)' screens fit above and behind it.

## Railcar

<img alt="The Hyper Railcar, a low orange car with a sloped nose" src="https://raw.githubusercontent.com/josh-tf/hypertrains/main/docs/media/render-HyperRailcar.png" width="860">

The **Hyper Railcar** is a fast car for four people, on the same track as your trains. It comes with Mk.1.

- **Get in** with the interact key. The first one in drives, the next three ride along.
- **Drive** it as you would a locomotive: up to 1,000 km/h on long straights, for at most 200 MW. The Flux locomotive reaches 600.
- **Or give it a timetable** in a station's menu, and it drives itself. At a dead end it turns round where it stands, so it needs no loop.
- It obeys signals, so a slow freight train ahead holds it up. Its own track avoids that.
- A station at a dead end has to face outwards, as trains enter one from one side only.

## Costs

| Tier | Station or locomotive | Research |
| --- | --- | --- |
| Mk.1 | 10 Heavy Modular Frame, 10 Computer, 50 Alclad Aluminum Sheet, 50 Aluminum Casing | 50 Heavy Modular Frame, 100 Computer, 200 Alclad Aluminum Sheet, 200 Aluminum Casing |
| Mk.2 | 5 Fused Modular Frame, 5 Supercomputer, 5 Turbo Motor, 100 Steel Pipe | 50 Fused Modular Frame, 50 Supercomputer, 50 Turbo Motor, 500 Steel Pipe |
| Mk.3 | 10 Fused Modular Frame, 25 Ficsite Trigon, 13 Time Crystal, 3 Superposition Oscillator | 200 Ficsite Trigon, 100 Time Crystal, 50 Superposition Oscillator |
| Mk.4 | 10 Fused Modular Frame, 5 Cooling System, 5 Radio Control Unit, 25 SAM Fluctuator | 50 Fused Modular Frame, 100 Cooling System, 50 Radio Control Unit, 250 SAM Fluctuator |
| Mk.5 | 13 Fused Modular Frame, 25 Dark Matter Crystal, 5 Pressure Conversion Cube, 3 Neural-Quantum Processor | 200 Dark Matter Crystal, 50 Pressure Conversion Cube, 50 Neural-Quantum Processor |
| Mk.6 | 25 Fused Modular Frame, 50 Dark Matter Crystal, 5 Singularity Cell, 5 Neural-Quantum Processor, 5 Superposition Oscillator | 100 Singularity Cell, 100 Neural-Quantum Processor, 100 Superposition Oscillator, 250 Fused Modular Frame |
| Flux | 25 Fused Modular Frame, 100 Dark Matter Crystal, 10 Singularity Cell, 10 Neural-Quantum Processor, 10 Superposition Oscillator | 200 Singularity Cell, 200 Neural-Quantum Processor, 500 Dark Matter Crystal, 200 Superposition Oscillator |

A freight car or platform costs half of that, rounded up. Each research unlocks that tier's five parts, and leads to the next. The Train Console costs 2 Computer, 20 Steel Beam and 50 Cable. The Railcar costs 10 Heavy Modular Frame, 10 Computer, 20 Motor and 50 Aluminum Casing.

**Costs too high for where you are?** Each save can switch to **Early game** or **Free** costs with **Research and build costs**, in pause menu > Mod Savegame Settings.

**Too much power, or too little?** **Power use (%)**, in the same place, sets what the trains, stations and platforms draw from 0 to 200%.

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

## Works with

None of these are needed:

- **[Hypermonitors](https://github.com/josh-tf/hypermonitors)**: a monitor on a Hyper Train Station shows its name, its routes, the train that is in, and what trains load and unload there. One on a platform shows what it holds and moves.
- **Smart Trains:** it can manage trains made of Hyper parts, with Hyper stations and platforms. A train is either managed by Smart Trains or on a Hyper route, not both.
- **Auto Trains:** it drives Hyper trains too, on Hyper routes as well.

## Good to have

Use the same mod version on the server and every client. Beta: keep a backup of your saves.

The mod follows your game's language: English and 12 more, AI-translated. [Fixes are welcome](https://github.com/josh-tf/hypertrains#help-translate).

## See also

- **[Hyperbelt](https://ficsit.app/mod/Hyperbelt)**: six tiers of belt and lift plus the Flux, up to 240,000 items a minute.
- **[Hyperpipes](https://ficsit.app/mod/Hyperpipes)**: six tiers of pipe plus the Flux, up to 60,000 m³ of fluid a minute.
- **[Hypermachines](https://ficsit.app/mod/Hypermachines)**: every production machine, extractor and generator in six tiers plus the Flux, up to 240,000 items a minute.
- **[Hyperdrones](https://github.com/josh-tf/hyperdrones)**: drone ports and drones in six tiers plus the Flux, and routes that let one drone serve many ports.
- **[Hyperdepot](https://ficsit.app/mod/Hyperdepot)**: more out of the Dimensional Depot, with belts in and out of it, one-key upload and restock.
- **[Hypermonitors](https://github.com/josh-tf/hypermonitors)**: monitors for belts, pipes, machines, power and drone ports, and screens that list them all.
- **[Teleport Logistics](https://ficsit.app/mod/TeleportLogistics)**: send items and fluids between distant factories, and travel between your outposts.
- **[Hypertweaks](https://ficsit.app/mod/Hypertweaks)**: 27 quality of life settings, all off until you change one.
- **[Hyperspawner](https://ficsit.app/mod/Hyperspawner)**: item and fluid spawners and sinks, for testing.

[Source](https://github.com/josh-tf/hypertrains) · [Report a problem](https://github.com/josh-tf/hypertrains/issues)
