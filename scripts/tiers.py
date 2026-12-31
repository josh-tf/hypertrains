"""The tiers and the generated assets' names, for make-assets.py and build.sh. The game-side half is TierRows and KindRows in Hypertrains.cpp."""
TIERS = ["Mk%d" % n for n in range(1, 7)] + ["Flux"]
BUILDABLE = "/Game/FactoryGame/Buildable/"
# Ours: Blueprint prefix, the game's class it is a child of.
KINDS = {"HyperLocomotive": ("BP_", "Vehicle/Train/Locomotive/BP_Locomotive"), "HyperFreightCar": ("BP_", "Vehicle/Train/Wagon/BP_FreightWagon"),
         "HyperFreightPlatform": ("Build_", "Factory/Train/Station/Build_TrainDockingStation"),
         "HyperFluidPlatform": ("Build_", "Factory/Train/Station/Build_TrainDockingStationLiquid"), "HyperTrainStation": ("Build_", "Factory/Train/Station/Build_TrainStation")}


def assets():
    return [prefix + kind + tier for kind, (own, _) in KINDS.items() for prefix in (own, "Desc_", "Recipe_") for tier in TIERS] + \
        ["Research_Hypertrains" + tier for tier in TIERS] + ["Build_HyperTrainConsole", "Desc_HyperTrainConsole", "Recipe_HyperTrainConsole",
                                                                  "BP_HyperRailcar", "Desc_HyperRailcar", "Recipe_HyperRailcar", "ResearchTree_Hypertrains"]


if __name__ == "__main__":
    print(" ".join(assets()))
