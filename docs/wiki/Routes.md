# Routes

A route is a list of stops that one or more trains share. It can skip stops that have enough, send trains where stock is lowest, and hold a train until it has a proper load.

Any train and any station can be on a route, vanilla ones too. A train without a route keeps the game's own timetable.

## The Routes tab

Use a **Hyper Train Station** to open it. It opens on a route that stops there, or on a new one that starts there. A [Train Console](#the-trains-tab-and-the-train-console) has the same tab, so one Hyper station or console is enough to manage every train.

![The Routes tab of a Hyper Train Station: routes on the left, the stops and rules of the open route in the middle, stations and trains on the right](images/ui-route-stock.png)

To make a route:

1. Press **New route** and type a name.
2. Under **STATIONS**, press **Add** beside each station, in the order you want. Move a stop with **▲** and **▼**, or take it off with **×**.
3. Set the [rules](#rules).
4. Press **Add** beside each train that should run it.
5. Press **Save**.

![A new route that is not saved yet, with two stops and one train](images/ui-route-new.png)

Trains join a new route when you save it. After that, **Add** and **Remove** beside a train work straight away, without **Save**. Adding a train also turns on its autopilot, unless someone is driving it.

**Closing the window with unsaved changes asks first**, and so does **Station menu**. Press **Save** to keep them, or do the same again to drop them.

Tab moves between the buttons and fields, and Enter or Space presses the button with the white outline.

- **Copy** puts that train on its own copy of the route, which you can then change without touching the others.
- **Remove** takes a train off the route. It keeps the stops in its own timetable.
- **Delete this route** asks you to click again. Its trains also keep the stops they had.

## Rules

| Setting | What it does | Left empty |
| --- | --- | --- |
| Items to keep, beside each stop | Skips the stop while it has this many | **No limit**: never skipped for its stock |
| **NEXT STOP** | **In turn** goes down the list. **Lowest stock** goes where cargo is needed most | |
| **LEAVE A LOADING STOP** | **After loading once** takes what is there and goes. **When full** waits as long as it takes. **When full, or after a time** goes at whichever comes first | |
| **FULL MEANS (%)** | How full the train has to be | 100 for **When full**. **Any** with a time: loads once and goes |
| **LONGEST WAIT (S)** | The longest wait, in seconds, up to 3600 | 120 |

### Items to keep

The count is everything on the station's **unloading** platforms, plus what trains on their way there are bringing. So two trains are not sent to fill the same gap. For fluids the number is in m³.

- It has no effect at a stop that only loads.
- All items count together. Give each item its own station if you want a target for each.
- A target higher than the platforms can hold is never reached.

If every other stop has enough, the train waits where it is and looks again about once a second.

### Lowest stock

![A loaded train at Iron Hub goes to Motor Plant, which has 25% of its target. Frame Factory has 75% and is next in need. North Outpost has 100% and is skipped.](images/lowest-stock.png)

A train with cargo goes to the stop that is furthest below its target. A stop without a target is judged by how full its platforms are. An empty train goes to the loading stop with the fullest platforms.

### Waiting for a load

The percentage is of the whole train, all freight cars together. A platform can only fill the freight car in front of it, so a train with a freight car that never gets anything can't reach 100%, and **When full** would hold it for good. Choose **When full, or after a time** to be safe.

**A waiting train blocks the track behind it,** as any docked train does. Give a busy station a siding.

## Docking rules and filters

**Station menu** opens the game's own station window. Item filters and docking rules that you set there, in a train's timetable, count for every train on its route. Stops you add, move or remove in that timetable change the route too.

**LONGEST WAIT (S)** also ends a wait that comes from the game's own rules, such as waiting to be fully loaded.

## Example: keep three factories stocked

Iron Hub makes iron plates. Three factories use them at different speeds, and two trains serve them all. This is the route in the first picture.

1. At Iron Hub, set the freight platforms to load. At the other stations, set them to unload.
2. Make a route with **Iron Hub**, **Motor Plant**, **Frame Factory** and **North Outpost**.
3. Set the items to keep: **9600**, **4800** and **2400**. Leave Iron Hub empty.
4. Choose **Lowest stock**.
5. Choose **When full, or after a time**, with **80**% and **120** seconds.
6. Add both trains and press **Save**.

Each train fills up at Iron Hub and goes to the factory that is shortest of plates. With plates left over it goes on to the next one, and once empty it goes back for more. When all three have enough, the trains wait where they are until one runs low. If a factory uses more later, raise its number.

## Example: full trains of coal

Two trains bring coal from Coal Ridge to Steel Works, and should never leave half empty.

![The route Coal to Steel Works: two stops in turn, waiting for a load of 100 percent with no time limit](images/ui-route-load.png)

1. Make a route with **Coal Ridge** and **Steel Works**.
2. Leave both stops at **No limit** and choose **In turn**.
3. Choose **When full**, with **100**%.
4. Add both trains and press **Save**.

The second train queues while the first one loads, so leave room for it off your main line.

## The Trains tab and the Train Console

![The Trains tab with eight trains: their status, stop, load and route](images/ui-trains.png)

The **Trains** tab lists every train in the world, the ones with a problem first. **STOP** is where a train is docked, or else where it is going. Click a route to open it.

| Status | Meaning |
| --- | --- |
| **Derailed** | Needs you to put it back on the track |
| **No power** | The track has no power |
| **No path to its next stop** | No track leads there in the direction it is facing, or the signals don't allow it |
| **No stops to go to** | Its timetable is empty, or its next stop is gone |
| **Long wait at a signal** | Something ahead has blocked it for a while |
| **Waiting: every stop has enough** | Held by its items to keep |
| **Waiting for a load** | Held until it is full enough |
| **Under way**, **At a station** | All is well |
| **Driven by a player** | Someone is at the controls |
| **Parked, autopilot off** | Turn on its autopilot, or add it to a route |

The first five are shown in red, the two waits in orange.

![The Train Console, a wide desk with a map of the line, screens and a keyboard](images/train-console.png)

The **Train Console** is a desk that opens this list from wherever you put it, such as a command room. It comes with Mk.1 and needs no power. There is room for Hypermonitors' screens above and behind it.
