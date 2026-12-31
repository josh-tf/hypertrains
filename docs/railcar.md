# Railcar design

A fast car for people, on the game's own track. The car itself is in the mod (`HypertrainsRailcar.cpp`, `scripts/railcar.py`); **Go to** and **Call** are not yet.
Points marked **test** have not been seen on a screen.

## What it does

- **Seats:** a driver and three passengers. *Use* takes the driver's seat, or the next free one when someone is driving. A passenger moves up when the
  driver's seat is free.
- **Timetable:** it drives itself between stations with the game's own timetable, as any train.
- **Go to** (not yet)**:** the driver picks a station from a list and it drives there by itself. Or drive it by hand, like a locomotive.
- **Call** (not yet)**:** from a Hyper station or the Train Console, the nearest free Railcar comes to that station. The console has no track of its own, so there you pick
  the station.
- **One model**, no tiers. No freight.

| | Railcar | Flux locomotive |
| --- | --- | --- |
| Top speed | 1,000 km/h | 600 km/h |
| Mass | 30 t | 300 t |
| Power, at most | 200 MW | 1,980 MW |

400 km/h was the first version: air drag held it there. It now has a tenth of a locomotive's drag, a fifth of its pull and half its brakes.

## Looks

The Bullet, chosen by Josh: a low wedge with a clear front and back, as it only drives forwards. One dark band of glass runs down each side with no door lines, only
a handle and a step. Engine pods with a ridge that rises to the back grow out of the roof's edges. The tail is cut off square, with one large booster and two small
ones. Behind the cabin is a bulkhead with lockers; all four seats face forward, in two rows. Body panels come down over the freight car's frame.

## How it works

- **A child of the game's locomotive.** It keeps track, signals, power from the rail, autopilot, saving and derailing.
- **Drawn as the freight car's frame with our cabin on it.** The freight car's mesh has the same wheel and coupler bones as the locomotive's, and both
  are 16 m long (`BP_Locomotive`, `BP_FreightWagon`). It keeps the locomotive's animation: the freight car's own has no brake curve, which crashes the game on a locomotive. Only the locomotive's far-off stand-in and engine smoke are taken away. Wheels turning on screen: **test.**
- **Go to:** a one-stop timetable, written as the routes already do. It is cleared on arrival. A Railcar can be on a route, as any train.
- **Going back:** the game's autopilot never drives a locomotive backwards, and the mouse wheel turns one only while building. So where there is no loop we
  turn it round when it stands still: flip its track position, turn the actor, rebuild the train's consist. It is seen to turn. `AHypertrainsSubsystem::Tick` does this when the autopilot says the next station can't be reached,
  once, and back again after 30 s if that didn't help.
- **Passenger seats:** a pawn of ours each (a child of `AFGDriveablePawn`), fixed to the car and saved with it. The game's own entering and leaving works with it, except that it
  puts whoever leaves at the middle of the map, so ours puts them beside the car where there is ground, or on the roof. The view from the seat: **test**.

## Tested

In the mod (`scripts/self-test.sh`, 2026-12-31, all 120 checks passed): 3 km of straight track with a station at each dead end, on a server with no screen, the people
made by the test. It reached 721 km/h.

- The driver and three passengers get in, a fifth person is told it is full. All four keep their seats through the turns and get out beside the car.
- It turns itself round at each end and shuttles, also after saving and loading.
- Dismantled with people aboard, it puts them beside it. The game puts a driver it finds no room for at the middle of the map, so the driver's way out is ours too.
- Someone who leaves the game while seated keeps the seat only until another player asks for it.
- A driver and a passenger who were saved aboard are still in their seats after loading.
- The cabin is solid. The game takes any train's collision away while nobody is near.

On a test track in the sky (9.7 km, with curves, a hill and four stops), driving itself for one lap, never derailed:

| Set to | Pull | Drag | Brakes | Top speed |
| --- | --- | --- | --- | --- |
| **1,000 km/h** | x0.2 | x0.1 | x0.5 | 997 km/h |
| 1,200 km/h | x0.25 | x0.08 | x0.75 | 1,197 km/h |

Before that, as a plain version:

`../research/TrainTest` with `rigs-railcar.txt`: a locomotive with the freight car's mesh and a mass of 30 t, on straight, level track with a station at each dead
end. No screen, and the four people were made by the test, not real players.

- Drives to a station on a one-stop timetable, stops within 3 cm of its middle, and stays there once the stop is cleared.
- Can't go back without turning ("station unreachable"). Turned round where it stood, it drove back; the same with four people aboard.
- A driver and three passengers get in, keep their seats for 8 km and through the turn, and get out beside the car (the driver on its roof). A taken seat is refused.
- By hand: forwards, brakes, backwards. Saved and loaded, it still faces the way it was turned and drives on.

| Pull (of a locomotive's) | Brakes | Track | Top speed | Speeds up, at most |
| --- | --- | --- | --- | --- |
| x1 | x1 | 3 km | 457 km/h | 39 m/s2 |
| x0.2 | x0.4 | 8 km | 404 km/h | 13 m/s2 |
| x0.15, the same at every speed | x0.4 | 8 km | 430 km/h | 10 m/s2 |
| **x0.1, the same at every speed** | x0.25 | 8 km | 405 km/h | 6.5 m/s2 |

None reached the 500 km/h it was set to, because of the drag. Not tried: turning anywhere but at a station, coupled cars, and a real player leaving at speed,
disconnecting or coming back to a seat.

## Limits

- It obeys signals, so it waits behind slow freight trains. Its own track avoids that, or the *no collisions* setting with a track without signals.
- It needs a powered track and a station to go to. A station is entered from one side only, so one at a dead end has to face outwards.
- Coupled to a freight train it is only a weak locomotive.

## Next

1. Two real players try it: glass, wheels, how people sit, the views and the turn.
2. A turn seen from another player's game, leaving at speed, and disconnecting and coming back while seated.
3. Go to and Call, in the station's window and the console's.
