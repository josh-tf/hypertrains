# Hypertrains design

Tiers, routes and both extras approved by Josh on 2026-12-31.

Locomotives, freight wagons, freight platforms and train stations in Mk.1 to Mk.6 and a Flux, and routes for trains.

## Tiers

Every tier has a locomotive, a wagon, a freight platform, a fluid freight platform and a station: Blueprint children of the game's, the same size, on
the game's track and couplings. The table is `TierRows` in `Hypertrains.cpp`. The numbers were measured first (`research/train-test.md`).

| Tier | Top speed | Pull | Brakes | Wagon slots | Platform slots | Docking | Power |
| --- | --- | --- | --- | --- | --- | --- | --- |
| The game's | 120 km/h | x1 | x1 | 32 | 48 | 27 s | x1 |
| Mk.1 | 160 | x1.25 | x1.25 | 40 | 60 | 22 s | x1.5 |
| Mk.2 | 200 | x1.5 | x1.5 | 48 | 72 | 18 s | x2 |
| Mk.3 | 250 | x2 | x2 | 56 | 84 | 13.5 s | x3 |
| Mk.4 | 300 | x3 | x2.5 | 64 | 96 | 11 s | x4.5 |
| Mk.5 | 375 | x4 | x3 | 80 | 120 | 9 s | x6.5 |
| Mk.6 | 450 | x5 | x4 | 96 | 144 | 8 s | x9 |
| Flux | 600 | x8 | x5 | 128 | 192 | 7 s | x18 |

- Power counts for the locomotive, both platforms and the station. The game's locomotive draws up to 110 MW, the others 50 MW each.
- Fluid wagons and platforms grow by the same factor as the slots.
- Platforms take and give all that Flux belts and pipes carry: 240,000 items or 60,000 m³ a minute at each port. The game stops a pipe port at 600 m³, so ours
  have that limit raised.
- The slowest vehicle sets a train's top speed, wagons included, and each platform its own docking time. So any mix works, vanilla too.
  The game's vehicles are rated 200 km/h: a Hyper locomotive with the game's wagons does 200.
- The throttle and brakes answer 4 times as fast, or a fast train is yanked to a stop at the platform.
  After a long steep descent it still is, as the game's own trains are.
- A train of mixed tiers looks twice as far ahead for its stop, for the same reason.
- Two Mk.6 belts bring a platform 2,400 items a minute, which the game's own train already carries over 1 km. Higher tiers pay off over distance,
  with fewer trains, or with Hyperbelt.
- 600 is the top: at 900 a lap was only 15% shorter, and it needs brakes that look wrong.

## Routes

A route is a named list of stops that trains run. Using a Hyper station opens the routes; the game's own station window stays one button away.
A train without a Hyper route is never touched.

- **Trains:** any train, vanilla too, can be put on a route, and several can share one (a pool). *Copy* gives a train a copy to change on its own.
- **Order:** take turns down the list, or go where stock is lowest against its target.
- **Keep:** a stop with a target is skipped while what its platforms hold, plus what is on trains on their way there, reaches it. So two
  trains are not sent to fill the same shortage.
- **Departure:** leave with at least this much of the train's room filled, but no later than after so many seconds (0: no limit).
- **Everything the game does stays the game's:** a stop keeps its docking rules and its load and unload filters.
- **Nothing to do:** a train with every stop skipped waits at the station it is in, and looks again every second.

How it works: the route is written into the train's own timetable, so the game drives, brakes and finds its path. The server picks the next stop
when a train docks and checks it again as it leaves, with `SetCurrentStop`; that was safe at every moment tried. A held train stays docked: the server makes the stay of that one
docking longer on the station itself, so the timetable always has the player's own rules, and ends it when it is time to go. When more cargo is waiting
the train docks again where it stands, as the game loads only once per dock. A change made in the game's own window is taken over by the route. It blocks the track behind it, as any docked train does.

Routes belong to `AHypertrainsSubsystem` (saved, sent to clients for the windows).

## Windows

- **Route:** the stops, their targets and rules, and the trains on it.
- **Trains:** every train with its status, next stop, load and trouble (no power, no path, derailed, waiting at a signal). From a Hyper station.

## No collisions

A session setting, off by default: trains pass through each other instead of derailing. It hooks the game's sweep between trains
(`AFGRailroadSubsystem::SweepRailroadPositions`). Signals still work.

## Upgrades

Build a tier over the game's part or another tier. Contents, name, connections, couplings and timetable stay.

## Looks

The game's models with our parts in the tier's colour, as in Hyperdrones, more of them on each tier (`models.md`). They are one mesh, `HypertrainsParts`, in
each Blueprint: on a locomotive or wagon under its body, so they move with it for every player.

## Extras asked for by a player

1. **Smart Trains and Auto Trains.** Our tiers work with both. A train that Smart Trains manages can't be put on a Hyper route: it rewrites
   the timetable within a quarter of a second. Auto Trains is told when we change a timetable, and drives without signals.
2. **Train console:** a desk that opens the Trains window from anywhere, for a command room. Its clearance is the desk alone, so a Hypermonitors screen fits above and right behind it.
