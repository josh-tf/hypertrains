# Tiers and costs

Each tier has five parts: a locomotive, a freight car, a freight platform, a fluid freight platform and a train station. The [Railcar](Railcar) and the [Train Console](Routes#the-trains-tab-and-the-train-console) come with Mk.1.

## Trains

| Tier | Top speed | Pull | Brakes | Freight car | Fluid in a freight car | Locomotive power, at most |
| --- | --- | --- | --- | --- | --- | --- |
| Vanilla | 120 km/h | x1 | x1 | 32 stacks | 2,400 m³ | 110 MW |
| Mk.1 | 160 km/h | x1.25 | x1.25 | 40 stacks | 3,000 m³ | 165 MW |
| Mk.2 | 200 km/h | x1.5 | x1.5 | 48 stacks | 3,600 m³ | 220 MW |
| Mk.3 | 250 km/h | x2 | x2 | 56 stacks | 4,200 m³ | 330 MW |
| Mk.4 | 300 km/h | x3 | x2.5 | 64 stacks | 4,800 m³ | 495 MW |
| Mk.5 | 375 km/h | x4 | x3 | 80 stacks | 6,000 m³ | 715 MW |
| Mk.6 | 450 km/h | x5 | x4 | 96 stacks | 7,200 m³ | 990 MW |
| Flux | 600 km/h | x8 | x5 | 128 stacks | 9,600 m³ | 1,980 MW |

**The slowest vehicle sets the top speed,** freight cars included. A vanilla train is held to 120 km/h by its locomotive. Vanilla freight cars behind a Hyper locomotive can do 200 km/h, so upgrade the freight cars too from Mk.3 on.

![Hyper Freight Cars Mk.1 to Mk.6 and the Flux, from 40 to 128 stacks](images/lineup-freight-cars.png)

## Stations and platforms

| Tier | Freight platform | Fluid freight platform | Loading or unloading | Power, each |
| --- | --- | --- | --- | --- |
| Vanilla | 48 stacks | 3,200 m³ | 27 s | 50 MW |
| Mk.1 | 60 stacks | 4,000 m³ | 21.6 s | 75 MW |
| Mk.2 | 72 stacks | 4,800 m³ | 18 s | 100 MW |
| Mk.3 | 84 stacks | 5,600 m³ | 13.5 s | 150 MW |
| Mk.4 | 96 stacks | 6,400 m³ | 10.8 s | 225 MW |
| Mk.5 | 120 stacks | 8,000 m³ | 9 s | 325 MW |
| Mk.6 | 144 stacks | 9,600 m³ | 7.7 s | 450 MW |
| Flux | 192 stacks | 12,800 m³ | 6.8 s | 900 MW |

The time depends on the platform's own tier, not on the station's or the train's.

**From Mk.4 on, use a [route](Routes).** The game's own timetable keeps a train at each stop for at least 15 seconds unless you change that. On a route it leaves as soon as it is loaded.

![Hyper Freight Platforms Mk.1 to Mk.6 and the Flux, and a Hyper Fluid Freight Platform](images/lineup-platforms.png)

![Hyper Train Stations Mk.1 to Mk.6 and the Flux, and the Train Console](images/lineup-stations.png)

## How much a train moves

Measured on a loop with two 1 km straights: one train with four freight cars of iron plates, and all parts of the same tier. Each stop lasted at least 15 seconds.

| Tier | One lap | Iron plates a minute |
| --- | --- | --- |
| Vanilla | 160 s | 9,575 |
| Mk.1 | 130 s | 14,821 |
| Mk.2 | 114 s | 20,165 |
| Mk.3 | 98 s | 27,369 |
| Mk.4 | 89 s | 34,420 |
| Mk.5 | 86 s | 44,875 |
| Mk.6 | 80 s | 57,590 |
| Flux | 74 s | 83,072 |

Speed pays off over distance. On short lines, larger freight cars and faster platforms do most of the work, and belts are often the real limit: two of the game's Mk.6 belts bring a platform 2,400 items a minute.

## Upgrading in place

Aim a Hyper part at a vanilla one, or at another tier, and build it right there. Contents, name, belts, power, couplings and timetables stay.

- Stop the train away from its platforms first, or the build is refused.
- It has to be the same kind of part: a fluid platform doesn't go over a freight platform.
- Before you go down to a smaller tier, empty the part.

## Costs

Costs depend on **Research and build costs**, a [setting](FAQ#what-can-i-change-in-the-settings) of each save. **Standard** and **Early game** are below. With **Free** nothing costs parts, but research is still done in order.

A freight car or platform costs half of what a locomotive or station does, rounded up.

### Standard

| Tier | Research | Locomotive or station |
| --- | --- | --- |
| Mk.1 | 50 Heavy Modular Frame, 100 Computer, 200 Alclad Aluminum Sheet, 200 Aluminum Casing | 10 Heavy Modular Frame, 10 Computer, 50 Alclad Aluminum Sheet, 50 Aluminum Casing |
| Mk.2 | 50 Fused Modular Frame, 50 Supercomputer, 50 Turbo Motor, 500 Steel Pipe | 5 Fused Modular Frame, 5 Supercomputer, 5 Turbo Motor, 100 Steel Pipe |
| Mk.3 | 200 Ficsite Trigon, 100 Time Crystal, 50 Superposition Oscillator | 10 Fused Modular Frame, 25 Ficsite Trigon, 13 Time Crystal, 3 Superposition Oscillator |
| Mk.4 | 50 Fused Modular Frame, 100 Cooling System, 50 Radio Control Unit, 250 SAM Fluctuator | 10 Fused Modular Frame, 5 Cooling System, 5 Radio Control Unit, 25 SAM Fluctuator |
| Mk.5 | 200 Dark Matter Crystal, 50 Pressure Conversion Cube, 50 Neural-Quantum Processor | 13 Fused Modular Frame, 25 Dark Matter Crystal, 5 Pressure Conversion Cube, 3 Neural-Quantum Processor |
| Mk.6 | 100 Singularity Cell, 100 Neural-Quantum Processor, 100 Superposition Oscillator, 250 Fused Modular Frame | 25 Fused Modular Frame, 50 Dark Matter Crystal, 5 Singularity Cell, 5 Neural-Quantum Processor, 5 Superposition Oscillator |
| Flux | 200 Singularity Cell, 200 Neural-Quantum Processor, 500 Dark Matter Crystal, 200 Superposition Oscillator | 25 Fused Modular Frame, 100 Dark Matter Crystal, 10 Singularity Cell, 10 Neural-Quantum Processor, 10 Superposition Oscillator |

### Early game

| Tier | Research | Locomotive or station |
| --- | --- | --- |
| Mk.1 | 50 Modular Frame, 50 Motor, 200 Steel Beam | 10 Modular Frame, 10 Motor, 50 Steel Beam |
| Mk.2 | 100 Modular Frame, 100 Motor, 100 Encased Industrial Beam | 15 Modular Frame, 15 Motor, 30 Encased Industrial Beam |
| Mk.3 | 25 Heavy Modular Frame, 100 Motor, 200 Encased Industrial Beam | 5 Heavy Modular Frame, 20 Motor, 50 Encased Industrial Beam |
| Mk.4 | 50 Heavy Modular Frame, 50 Computer, 200 Plastic | 10 Heavy Modular Frame, 10 Computer, 50 Plastic |
| Mk.5 | 50 Heavy Modular Frame, 100 Computer, 200 Alclad Aluminum Sheet | 15 Heavy Modular Frame, 20 Computer, 50 Alclad Aluminum Sheet |
| Mk.6 | 100 Heavy Modular Frame, 100 Computer, 300 Alclad Aluminum Sheet | 20 Heavy Modular Frame, 30 Computer, 100 Alclad Aluminum Sheet |
| Flux | 100 Heavy Modular Frame, 200 Computer, 300 Alclad Aluminum Sheet, 300 Aluminum Casing | 30 Heavy Modular Frame, 40 Computer, 100 Alclad Aluminum Sheet, 100 Aluminum Casing |

### Railcar and Train Console

| Part | Standard | Early game |
| --- | --- | --- |
| Hyper Railcar | 10 Heavy Modular Frame, 10 Computer, 20 Motor, 50 Aluminum Casing | 10 Modular Frame, 10 Motor, 50 Steel Beam |
| Train Console | 2 Computer, 20 Steel Beam, 50 Cable | 20 Steel Beam, 50 Cable |
