# FAQ

## What can I change in the settings?

Pause menu > **Mod Savegame Settings** > **Hypertrains**. These count for the whole save and every player, and apply straight away.

| Setting | Default | What it does |
| --- | --- | --- |
| **Research and build costs** | **Standard** | **Early game** asks for parts you can make much sooner. **Free** asks for none. See [costs](Tiers-and-Costs#costs) |
| **Power use (%)** | 100 | From 0 to 200% of the normal power. At 0% trains, stations and platforms draw next to nothing, but still need a power line |
| **No train collisions** | **Off** | Trains pass through each other instead of derailing, vanilla ones too. Signals still work |

Dismantling gives back what a part costs at the time, not what you paid.

Pause menu > **Mods** > **Hypertrains** is for your own game only:

| Setting | Default | What it does |
| --- | --- | --- |
| **Show in the Hyper build menu tab** | Off | Moves the parts to a **Hyper** tab, shared with the other Hyper mods you have |

## Trains

### My train is slower than its tier

- Check every vehicle. The slowest one sets the top speed, freight cars included.
- Fast tiers need long straights to reach their top speed.

### My train doesn't leave the station

Look at its status in the **Trains** tab. The [list of statuses](Routes#the-trains-tab-and-the-train-console) says what each one means.

- **Waiting for a load**: lower the percentage, or set a time limit.
- **Waiting: every stop has enough**: raise the items to keep, or clear the field.

### A stop is never skipped

- Its platforms have to be set to unload. Loading platforms are not counted.
- Its number may be higher than the platforms can hold.

### A stop is skipped too early

Everything on its unloading platforms counts, whatever the item, and so does the cargo of trains on their way there.

### My train stops with a jolt

After a long, steep descent a train can stop hard at a station, as the game's own trains do. It is a limit we know about.

### My changes to a route are gone

Press **Save** before you leave the window. It asks before it drops unsaved changes, but versions up to 0.2.0 don't.

### A station is missing from a route

A station that was dismantled is taken off every route. If you build one over it instead, it keeps its place.

## Multiplayer and other mods

### Does it work in multiplayer?

There are files for Windows and Linux dedicated servers. The host and every player need the same version. Routes and the settings of the save are shared by everyone.

### Does it work with Smart Trains and Auto Trains?

- **Smart Trains** can manage trains, stations and platforms from this mod. A train that it manages can't be on a Hyper route, as both would write its timetable. The windows show **Smart Trains** beside it instead of **Add**.
- **Auto Trains** drives Hyper trains too, on Hyper routes as well.

## Installing and uninstalling

### How do I install it?

Download the zip for your platform from [GitHub releases](https://github.com/josh-tf/hypertrains/releases) and extract it into `FactoryGame/Mods/Hypertrains`. When you update, replace the old folder, on the server and on every player's PC.

### How do I uninstall it?

**Hyper parts and what is in them go with the mod.** Before you remove it:

1. Make a backup of your save.
2. Delete your routes.
3. Empty the Hyper freight cars and platforms.
4. Dismantle everything from this mod, the Railcar and the Train Console too.
5. Save, then remove the mod.

Vanilla trains, stations and track are not changed.
