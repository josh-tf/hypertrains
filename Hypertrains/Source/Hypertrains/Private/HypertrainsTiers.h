#pragma once
#include "CoreMinimal.h"
#include "Hypertrains.h"

class AFGBuildable;
class AFGBuildableRailroadStation;
class AFGFreightWagon;
class AFGTrain;
class AFGBuildableTrainPlatform;
class AFGBuildableTrainPlatformCargo;
class AFGRailroadVehicle;
class UFGInventoryComponent;

/** One tier: its assets' suffix, top speed, pull and brakes against the game's, slots of a freight car and of a platform, how many times
 *  faster it loads, and its power against the game's. */
struct FHypertrainsTier
{
    const TCHAR *Suffix;
    float Kmh, Pull, Brakes;
    int32 CarSlots, PlatformSlots;
    float Docking, Power;
};
constexpr int32 HypertrainsTiers = 7;
extern const FHypertrainsTier TierRows[HypertrainsTiers];

enum class EHypertrainsKind : uint8 { Locomotive, FreightCar, Platform, FluidPlatform, Station, Num };
/** What each kind is made from: our assets' name, and the game's classes under /Game/FactoryGame/Buildable/. */
struct FHypertrainsKind
{
    const TCHAR *Name, *Prefix, *Game, *GameDescriptor;
    bool bVehicle;
};
constexpr int32 HypertrainsKinds = int32(EHypertrainsKind::Num);
extern const FHypertrainsKind KindRows[HypertrainsKinds];

struct FHypertrainsPart
{
    EHypertrainsKind Kind;
    int32 Tier;
};
/** Null for a vanilla part. */
const FHypertrainsPart *HypertrainsPartOf(const UObject *Thing);

/** Which kind a part is, the game's and other mods' children of it too; INDEX_NONE for anything else. */
int32 HypertrainsKindOf(const AActor *Thing);
/** Our fast car for people: one of its own, in no tier. */
bool IsRailcar(const UObject *Thing);
/** The power and collision settings of this world. */
void HypertrainsSyncSettings(UWorld *World);

#if HYPERTRAINS_SELFTEST
void HypertrainsSelfTest(AHypertrainsSubsystem *Subsystem);
#endif
AHypertrainsSubsystem *HypertrainsStore(const UObject *Context);

namespace HypertrainsGame
{
/** One of the game's private fields, by name, so with no access transformers. Only ever null if the game has changed. */
template <class T> T *Field(const UObject *Object, const UClass *Owner, const TCHAR *Name)
{
    const FProperty *Property = FindFProperty<FProperty>(Owner, Name);
    if (Object && Property && ensure(Property->GetSize() == sizeof(T)))
        return const_cast<T *>(Property->ContainerPtrToValuePtr<T>(Object));
    UE_LOG(LogHypertrains, Error, TEXT("%s has no %s as expected: the game has changed"), *GetNameSafe(Owner), Name);
    return nullptr;
}
template <class T> void Set(UObject *Object, const UClass *Owner, const TCHAR *Name, const T &Value)
{
    if (T *Is = Field<T>(Object, Owner, Name))
        *Is = Value;
}
void SetBool(UObject *Object, const UClass *Owner, const TCHAR *Name, bool bValue);

/** As much of From as Into has room for. */
void MoveAll(UFGInventoryComponent *From, UFGInventoryComponent *Into);
/** The freight platforms behind a station, nearest first. */
TArray<AFGBuildableTrainPlatformCargo *> PlatformsOf(AFGBuildableRailroadStation *Station);
AFGBuildableRailroadStation *StationOf(const AFGBuildableTrainPlatform *Platform);
/** How much of a freight car's or platform's room is filled, 0 to 1. */
float ShareOf(const AFGFreightWagon &Car);
float ShareOf(const AFGBuildableTrainPlatformCargo &Platform);
/** The same for all freight cars of a train; 0 without any. */
float ShareOf(const AFGTrain &Train);
/** A train of parts that run at different speeds has to look further ahead for its stop (docs/design.md, "Tiers"). */
bool IsMixed(const AFGTrain &Train);

// HypertrainsRailcar.cpp
void HookRailcar();
/** Everything of the Railcar's class but its numbers. */
void DressRailcar(AFGRailroadVehicle *Car, const AFGRailroadVehicle *Wagon);
/** Server: it stands there because its next station can only be reached the other way. */
bool NeedsTurn(const AFGTrain &Train);
/** Server: a train of one vehicle turns round where it stands. */
void TurnRound(AFGTrain &Train);

// HypertrainsUpgrade.cpp: server, a part built over Old, just before the build gun dismantles Old.
/** Before New begins play: the track, neighbours and station name become New's. */
void TakePlace(AFGBuildableTrainPlatform *Old, AFGBuildableTrainPlatform *New);
/** After it: contents, load mode and hidden power links. */
void TakeContents(AFGBuildableTrainPlatform *Old, AFGBuildableTrainPlatform *New);
/** New stands on Old's spot in Old's train. */
AFGRailroadVehicle *Replace(AFGRailroadVehicle *Old, UClass *NewClass);
/** Why Old can't be built over now; null if it can. */
TSubclassOf<class UFGConstructDisqualifier> WhyNot(const AActor *Old);
} // namespace HypertrainsGame
