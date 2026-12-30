# Other train mods, and requests

Read on 2026-12-30 from the public sources of Smart Trains 0.92.12 and Auto Trains 3.5.10. Neither repo has a licence
file, so nothing is copied from them: these are facts about how they behave. Nothing here has been tested in game yet.

## Requests (proposed, waiting for Josh's OK with the design)

1. Work with Smart Trains, without signals. Two mods are meant: Smart Trains writes timetables, Auto Trains replaces signals.
2. A console to run the trains from a command room: a building that opens the train overview window.

## Auto Trains (`AutoTrains`)

- Hooks `AFGTrain::TickAtc` (after) and `AFGRailroadSubsystem::SweepRailroadPositions`, and caps the target speed.
- Takes a train's top speed from `mConsistData.MaxSpeed`. It no longer has a top speed setting of its own.
- API by reflection on the server: actor of class `ATTrafficSubsystem`, its `Docs/API.md`. After we change a timetable, call
  `ExternalTimeTableChanged(AFGTrain*)`. `ExternalGetWaitingFor` and `ExternalGetTroubledTrains` can feed the overview.
- To test: its planning at our top speeds, and our no-collision setting beside its own pass-through (same sweep function).

## Smart Trains (`SmartTrains`)

- Finds platforms and wagons by the game's base classes, and reads a wagon's `mInventorySize` and fluid stack size.
- Writes the timetable of each train it manages, and writes it back within 0.25 s if anything else changes it.
  So a train is either managed by Smart Trains or on a Hyper route, never both.
- Its subsystem saves `mTrains`, each entry with `Train` and `bManaged`; readable by property name.
- To test: a managed train made of our tiers, and refusing a Hyper route on a managed train.

## What their notes say about the game (to check in our own measurements)

- `AFGTrain::Dock` moves the timetable to the next stop before `StartDocking`; nothing else does. While docked, the station
  keeps its own copy of the stop's rules, so writing the timetable during a dock doesn't change the stay.
- `SetSelfDrivingEnabled` clears the path when it changes. A train standing past its stop point doesn't reverse.
- The traction curve runs out near 120 km/h, so raising `mMaxVelocity` alone does nothing on flat track.
