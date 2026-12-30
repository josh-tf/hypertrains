# Train test (2026-12-30)

Loops of track on a dedicated server (game 1.2.6), each with two stations, a platform per wagon, and one train on autopilot. Four wagons of iron
plates (200 a stack) unless said. Vehicles and platforms are the game's, with their numbers changed before they spawn. The plugin is `TrainTest/`,
the loops are `rigs-*.txt`. Laps repeat within about 1%.

## The game's train

- Rated 200 km/h, but on flat track it tops out at 120: the locomotive's pull runs out at 121. A higher rating alone does nothing.
- The autopilot drives at the rating of the slowest vehicle, so wagons need it too.
- It slows to 15 km/h over the last 30 m, stops 8 m from the end of the station and 10 m before a signal.
- Docking takes 27.1 s, and at least 15 s whatever the platform's speed: the timetable's default stay is 15 s.

## Speed

Two straights of the length given, 50 m curves. `p` multiplies pull, `b` braking.

| Train | Straight | Lap | Items a minute |
| --- | --- | --- | --- |
| vanilla | 1 km | 160 s | 9,575 |
| 300 km/h, p3 b3 | 1 km | 110 s | 14,012 |
| 600 km/h, p8 b8 | 1 km | 85 s | 18,154 |
| 600 km/h, p8 b8, 15 s docking | 1 km | 61 s | 25,406 |
| vanilla | 3 km | 280 s | 5,480 |
| 200 km/h, p2 b2 | 3 km | 194 s | 7,904 |
| 300 km/h, p3 b3 | 3 km | 156 s | 9,854 |
| 450 km/h, p5 b5 | 3 km | 126 s | 12,158 |
| 600 km/h, p8 b8 | 3 km | 111 s | 13,868 |
| 900 km/h, p14 b14 | 3 km | 95 s | 16,213 |
| 600 km/h, p8 b8, 16 wagons | 3 km | 123 s | 49,946 |

Every train stayed on the track and docked on every lap: 20 m curves, a 20% hill, 16 wagons, 886 km/h. No path or docking errors.

## The draft tiers

1 km straights, wagon slots and docking as in `docs/design.md`, throttle and brakes 4 times as fast. Stops still lasted at least 15 s here, the
timetable's default, so Mk.4 and up are faster on a route, which stays only as long as the docking takes.

| Tier | Lap | Items a minute | Fastest |
| --- | --- | --- | --- |
| vanilla (first run) | 160 s | 9,575 | 120 km/h |
| Mk.1 | 130 s | 14,821 | 155 |
| Mk.2 | 114 s | 20,165 | 195 |
| Mk.3 | 98 s | 27,369 | 244 |
| Mk.4 | 89 s | 34,420 | 295 |
| Mk.5 | 86 s | 44,875 | 367 |
| Mk.6 | 80 s | 57,590 | 434 |
| Flux | 74 s | 83,072 | 552 |
| Flux, 3 km | 99 s | 61,900 | 594 |
| Flux, 16 wagons | 80 s | 306,504 | 506 |
| Flux locomotive, vanilla wagons and platforms | 102 s | 15,036 | 200 |

## Stopping

Fast trains reached the last 12 m well over 15 km/h and were pulled up in one step (600 km/h: from 150 km/h). The throttle and the brakes take about
half a second to answer, which the autopilot doesn't count on. With both answering 4 times as fast the braking stays at the rated value, up to
600 km/h.

Two cases still jolt:

- After a long 20% descent the tiers tried do, as the game's own train does (vanilla from 73 to 121 km/h, Mk.1 39 to 71, Mk.3 65, Flux 29 to 118; on
  a shorter descent Flux did not). Looking further ahead did not help.
- A Flux locomotive with vanilla wagons, from 65 to 88 km/h: it brakes in 76 m, too short for the autopilot. Doubling the distance
  it looks ahead (`mConsistData.MaxBrakeDistance`) cured it; the train then ran at up to 230 km/h instead of 200.

## Next stop and holding

| What | Result |
| --- | --- |
| Next stop changed while docked | works |
| changed at 90 km/h | works: one tick without a path, then on to the new stop |
| changed 60 m before the station | works: the train runs through and goes round |
| set to the station it is docked at | docks again where it stands, straight after |
| autopilot off for 20 s after a dock | works, drives on when it is back |
| a stay of 10,000 s, ended with `ClearRuleSetTimeRequirement` | holds, and leaves at once |

During a long stay the train loads once, then never again. With *fully load*, a platform hands over nothing until it can fill the whole wagon.
What works for leaving at a share of the load: hold on a long stay, and set the next stop to the same station whenever more is waiting. The train
docked again where it stood, went from 1,000 to 2,000 to 3,000 items as they came in, and left at the 3,000 asked for.

## Signals and collisions

- A held train keeps its block. The next train stopped 10 m before the signal and waited, from 120 and from 600 km/h, and went on when it cleared.
- Without signals, a train that ran into the held one at 120 km/h derailed both.

## Not measured

Fluid platforms, Smart Trains and Auto Trains, and how any of it looks to a player.
