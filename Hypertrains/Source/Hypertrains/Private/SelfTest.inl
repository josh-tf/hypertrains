// In-game checks, compiled only into scripts/self-test.sh builds (HYPERTRAINS_SELFTEST=1). On a fresh dedicated server, 15 s after the
// world starts: builds a loop of track in the sky for every tier and every rule, runs trains on them for 330 s and logs "SELFTEST pass/FAIL"
// lines, ending with "SELFTEST done". On a save made after that and loaded again it checks that routes, names and sizes came back and that
// trains still deliver, ending with "SELFTEST loaded" (~/scratch/hypertrains-test/selftest.sh does both). Never ship it.
#include "Buildables/FGBuildableRailroadSignal.h"
#include "Buildables/FGBuildableRailroadTrack.h"
#include "Buildables/FGBuildableConveyorBelt.h"
#include "Buildables/FGBuildablePipeline.h"
#include "Buildables/FGBuildableStorage.h"
#include "FGBuildableSubsystem.h"
#include "FGCentralStorageSubsystem.h"
#include "FGCustomizationRecipe.h"
#include "FGFactoryConnectionComponent.h"
#include "FGFactoryColoringTypes.h"
#include "FGPipeConnectionComponent.h"
#include "FGPlayerController.h"
#include "FGRemoteCallObject.h"
#include "FGUnlockSubsystem.h"
#include "GameFramework/GameModeBase.h"
#include "FGCharacterPlayer.h"
#include "FGConstructDisqualifier.h"
#include "FGDismantleInterface.h"
#include "FGPowerConnectionComponent.h"
#include "FGRailroadTimeTable.h"
#include "FGRailroadTrackConnectionComponent.h"
#include "FGTrain.h"
#include "FGTrainPlatformConnection.h"
#include "FGTrainStationIdentifier.h"
#include "HAL/PlatformProcess.h"
#include "HypertrainsRailcar.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Async/ParallelFor.h"
#include "Components/SkeletalMeshComponent.h"
#include "Modules/ModuleManager.h"
#include "TimerManager.h"

struct FHypertrainsSelfTest
{
    using AStation = AFGBuildableRailroadStation;
    using ACargo = AFGBuildableTrainPlatformCargo;
    using ATrack = AFGBuildableRailroadTrack;
    static constexpr float Block = 1600.f, Sky = 80000.f; // cm: the length of every vehicle and platform, and how high the loops lie
    static constexpr int32 Van = -1;

    struct FTrain
    {
        TWeakObjectPtr<AFGTrain> Is;
        TArray<int32> Visits; // stops, in the order docked at
        bool bMoved = true, bDerailed = false;
        double Top = 0.; // km/h
        int32 FirstLoad = -1; // aboard when it first left a stop with something
        double LeftAt = -1.;
        EHypertrainsWait Wait = EHypertrainsWait::None;
        TSet<EHypertrainsWait> Waits;
        TSet<EHypertrainsStatus> Seen;
        int32 To = -1;
    };
    struct FRig
    {
        FString Name;
        int32 Tier = Van, Cars = 1;
        TArray<bool> Near, Far; // the stops on each side, true: they load
        float Run = 25000.f;    // straight track before each stop, cm
        TArray<int32> Vehicles; // tiers, the locomotive first, when they aren't Tier
        TArray<int32> Platforms; // the same for a stop: the station, then its platforms
        bool bFluid = false, bSignals = false, bPower = true;
        int32 TrainCount = 1;

        TArray<ATrack *> Tracks;
        int32 SideStart[2] = {};
        TArray<TWeakObjectPtr<AStation>> Stations;
        TArray<bool> Loads;
        TArray<bool> Tend; // keep a loading stop full and an unloading one empty
        TArray<double> Got; // taken off an unloading stop
        TArray<FTrain> Trains;
        double LoadBegan = -1., LoadTook = -1.;
        int32 MostTo = 0; // trains heading for its last stop at once
    };
    static inline TArray<TUniquePtr<FRig>> Rigs;
    static inline FTimerHandle Timer;
    static inline double Began = 0.;
    static inline float NextY = -250000.f;
    static inline UClass *Plate = nullptr, *Water = nullptr;
    static inline TArray<TFunction<void()>> Endings;
    static inline TWeakObjectPtr<AHypertrainsSubsystem> Store;

    static void Check(const FString &Name, bool bPass, const FString &Detail) { UE_LOG(LogHypertrains, Display, TEXT("SELFTEST %s %s: %s"), bPass ? TEXT("pass") : TEXT("FAIL"), *Name, *Detail); }
    static void Later(float Seconds, TFunction<void()> Do)
    {
        FTimerHandle Once;
        Store->GetWorldTimerManager().SetTimer(Once, FTimerDelegate::CreateWeakLambda(Store.Get(), [Do = MoveTemp(Do)] { Do(); }), Seconds, false);
    }
    static double Now() { return Store->GetWorld()->GetTimeSeconds() - Began; }
    static FRig &Named(const TCHAR *Name) { return **Rigs.FindByPredicate([Name](const TUniquePtr<FRig> &R) { return R->Name == Name; }); }

    // --- Building --------------------------------------------------------------------------------------------------------

    static UClass *ClassOf(EHypertrainsKind Kind, int32 Tier)
    {
        const FHypertrainsKind &Is = KindRows[int32(Kind)];
        return Tier == Van ? Vanilla(Is.Game) : Load(FString(Is.Prefix) + Is.Name + TierRows[Tier].Suffix);
    }
    static ATrack *Track(UWorld *World, const FVector &A, const FVector &TA, const FVector &B, const FVector &TB, bool bOwned)
    {
        const FTransform At(A);
        auto *Is = Cast<ATrack>(AFGBuildableSubsystem::Get(World)->BeginSpawnBuildable(
            Vanilla(bOwned ? TEXT("Factory/Train/Track/Build_RailroadTrackIntegrated") : TEXT("Factory/Train/Track/Build_RailroadTrack")), At));
        TArray<FSplinePointData> &Points = *Is->GetMutableSplinePointData();
        Points = {FSplinePointData(FVector::ZeroVector, TA), FSplinePointData(B - A, TB)};
        Is->SetIsOwnedByPlatform(bOwned);
        Is->FinishSpawning(At);
        return Is;
    }
    static void Straight(FRig &R, UWorld *World, const FVector &From, const FVector &Dir, float Length)
    {
        const int32 Pieces = FMath::Max(1, FMath::RoundToInt(Length / 10000.f));
        const FVector Step = Dir * Length / Pieces;
        for (int32 I = 0; I < Pieces; ++I)
            R.Tracks.Add(Track(World, From + Step * I, Step, From + Step * (I + 1), Step, false));
    }
    static UFGTrainPlatformConnection *End(const AFGBuildableTrainPlatform *Platform, int32 Which)
    {
        return Field<TObjectPtr<UFGTrainPlatformConnection>>(Platform, AFGBuildableTrainPlatform::StaticClass(), Which ? TEXT("mPlatformConnection1") : TEXT("mPlatformConnection0"))->Get();
    }
    /** A station with its freight platforms behind it; trains run along Dir. */
    static void Stop(FRig &R, UWorld *World, const FVector &From, const FVector &Dir, bool bLoads)
    {
        AFGBuildableTrainPlatform *Behind = nullptr;
        for (int32 I = R.Cars; I >= 0; --I)
        {
            const FVector Start = From + Dir * (R.Cars - I) * Block;
            ATrack *Own = Track(World, Start, Dir * Block, Start + Dir * Block, Dir * Block, true);
            R.Tracks.Add(Own);
            const EHypertrainsKind Kind = !I ? EHypertrainsKind::Station : R.bFluid ? EHypertrainsKind::FluidPlatform : EHypertrainsKind::Platform;
            const FTransform At((-Dir).Rotation(), Start + Dir * Block / 2);
            auto *Is = Cast<AFGBuildableTrainPlatform>(AFGBuildableSubsystem::Get(World)->BeginSpawnBuildable(ClassOf(Kind, R.Platforms.IsValidIndex(I) ? R.Platforms[I] : R.Tier), At));
            *Field<TObjectPtr<ATrack>>(Is, AFGBuildableTrainPlatform::StaticClass(), TEXT("mRailroadTrack")) = Own;
            Is->FinishSpawning(At);
            if (auto *Cargo = Cast<ACargo>(Is))
                Cargo->SetIsInLoadMode(bLoads);
            if (Behind)
            {
                End(Behind, 1)->AttachToConnection(End(Is, 0));
                End(Is, 0)->SetConnectedTo(End(Behind, 1));
            }
            Behind = Is;
        }
        auto *Station = CastChecked<AStation>(Behind);
        R.Loads.Add(bLoads);
        R.Tend.Add(true);
        R.Got.Add(0.);
        Station->GetStationIdentifier()->SetStationName(FText::FromString(FString::Printf(TEXT("%s|%d"), *R.Name, R.Stations.Num())));
        R.Stations.Add(Station);
    }
    static void Signal(UWorld *World, ATrack *Before, ATrack *After)
    {
        using FList = TArray<TObjectPtr<UFGRailroadTrackConnectionComponent>>;
        UFGRailroadTrackConnectionComponent *A = Before->GetConnection(1), *B = After->GetConnection(0);
        const FTransform At(A->GetComponentRotation(), A->GetComponentLocation());
        auto *Is = AFGBuildableSubsystem::Get(World)->BeginSpawnBuildable(Vanilla(TEXT("Factory/Train/Signal/Build_RailroadBlockSignal")), At);
        Field<FList>(Is, AFGBuildableRailroadSignal::StaticClass(), TEXT("mGuardedConnections"))->Add(A);
        Field<FList>(Is, AFGBuildableRailroadSignal::StaticClass(), TEXT("mObservedConnections"))->Add(B);
        Is->FinishSpawning(At);
    }
    /** The loop: two straights with the stops on them, joined by half circles of 50 m. */
    static FRig &Lay(FRig &&Asked)
    {
        UWorld *World = Store->GetWorld();
        FRig &R = *Rigs.Add_GetRef(MakeUnique<FRig>(MoveTemp(Asked)));
        constexpr float Radius = 5000.f;
        const float Y = NextY, StopLength = (R.Cars + 1) * Block;
        NextY += Radius * 2 + 5000.f;
        const float Length = FMath::Max(R.Near.Num(), R.Far.Num()) * (R.Run + StopLength);
        TArray<TPair<int32, int32>> Joints;
        for (int32 Side = 0; Side < 2; ++Side)
        {
            const TArray<bool> &Stops = Side ? R.Far : R.Near;
            const FVector Dir(Side ? -1 : 1, 0, 0);
            FVector At(Side ? Length / 2 : -Length / 2, Side ? Y + 2 * Radius : Y, Sky);
            R.SideStart[Side] = R.Tracks.Num();
            const float Each = Length / Stops.Num() - StopLength;
            for (const bool bLoads : Stops)
            {
                Straight(R, World, At, Dir, Each);
                At += Dir * Each;
                const int32 In = R.Tracks.Num() - 1;
                Stop(R, World, At, Dir, bLoads);
                At += Dir * StopLength;
                Joints.Add({In, R.Tracks.Num() - 1});
            }
            const FVector Centre(Side ? -Length / 2 : Length / 2, Y + Radius, Sky);
            constexpr float Turn = 90.f;
            const float Tangent = 4 * FMath::Tan(FMath::DegreesToRadians(Turn / 4)) * Radius;
            const auto On = [&](float Degrees) { return FVector(FMath::Cos(FMath::DegreesToRadians(Degrees)), FMath::Sin(FMath::DegreesToRadians(Degrees)), 0); };
            for (float From = Side ? 90.f : -90.f, I = 0; I < 2; ++I, From += Turn)
                R.Tracks.Add(Track(World, Centre + On(From) * Radius, On(From + 90) * Tangent, Centre + On(From + Turn) * Radius, On(From + Turn + 90) * Tangent, false));
        }
        for (int32 I = 0; I < R.Tracks.Num(); ++I)
        {
            UFGRailroadTrackConnectionComponent *A = R.Tracks[I]->GetConnection(1), *B = R.Tracks[(I + 1) % R.Tracks.Num()]->GetConnection(0);
            if (const float Gap = FVector::Dist(A->GetComponentLocation(), B->GetComponentLocation()); Gap > 20)
                Check(R.Name + TEXT(" track"), false, FString::Printf(TEXT("a gap of %.0f cm after track %d"), Gap, I));
            A->AddConnection(B);
        }
        // The game looks for overlapping tracks as each is built, leaving out those joined to it: a player's are by then, these only now.
        // Overlapping tracks share a signal block.
        for (ATrack *Each : R.Tracks)
            Each->UpdateOverlappingTracks();
        if (R.bSignals)
            for (const auto &[In, Out] : Joints)
                for (const int32 I : {In, Out})
                    Signal(World, R.Tracks[I], R.Tracks[(I + 1) % R.Tracks.Num()]);
        // One circuit; its first station makes the power.
        auto *Power = R.Stations[0]->FindComponentByClass<UFGPowerConnectionComponent>();
        for (int32 I = 1; I < R.Stations.Num(); ++I)
            Power->AddHiddenConnection(R.Stations[I]->FindComponentByClass<UFGPowerConnectionComponent>());
        if (R.bPower && Power->GetPowerInfo())
            Power->GetPowerInfo()->SetBaseProduction(1e6);
        return R;
    }
    static void PutTrains(FRig &R)
    {
        UWorld *World = Store->GetWorld();
        for (int32 Number = 0; Number < R.TrainCount; ++Number)
        {
            AFGRailroadVehicle *Before = nullptr;
            for (int32 I = 0; I <= R.Cars; ++I)
            {
                float Offset = (R.Cars - I + 1) * Block;
                int32 On = R.SideStart[Number % 2];
                while (Offset > R.Tracks[On]->GetLength())
                    Offset -= R.Tracks[On++]->GetLength();
                FVector At, Dir;
                const FRailroadTrackPosition Position(R.Tracks[On], Offset, 1.f);
                R.Tracks[On]->GetWorldLocationAndDirectionAtPosition(Position, At, Dir);
                const FTransform Where(Dir.Rotation(), At);
                auto *Is = World->SpawnActorDeferred<AFGRailroadVehicle>(ClassOf(I ? EHypertrainsKind::FreightCar : EHypertrainsKind::Locomotive, R.Vehicles.IsValidIndex(I) ? R.Vehicles[I] : R.Tier), Where,
                                                                           nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
                Is->SetTrackPosition(Position);
                Is->FinishSpawning(Where);
                if (Before)
                    AFGRailroadSubsystem::Get(World)->CoupleTrains(Before, Is);
                Before = Is;
            }
            AFGTrain *Train = Before->GetTrain();
            Train->SetTrainName(FText::FromString(FString::Printf(TEXT("%s|%d"), *R.Name, Number)));
            R.Trains.AddDefaulted_GetRef().Is = Train;
        }
    }
    static FHypertrainsRoute RouteFor(const FRig &R, const TArray<int32> &Keep = {})
    {
        FHypertrainsRoute Route;
        Route.Name = R.Name;
        for (int32 I = 0; I < R.Stations.Num(); ++I)
        {
            FHypertrainsStop &Stop = Route.Stops.AddDefaulted_GetRef();
            Stop.Station = R.Stations[I]->GetStationIdentifier();
            Stop.Keep = Keep.IsValidIndex(I) ? Keep[I] : 0;
        }
        return Route;
    }
    static int32 Send(FRig &R, const FHypertrainsRoute &Route)
    {
        const int32 Id = Store->SaveRoute(Route);
        for (const FTrain &Train : R.Trains)
            if (!Store->Assign(Train.Is.Get(), Id))
                Check(R.Name + TEXT(" assigned"), false, TEXT("refused"));
        return Id;
    }
    /** As a player does without this mod: every stop of the loop in the game's timetable. */
    static void ByHand(const FRig &R)
    {
        for (const FTrain &Train : R.Trains)
        {
            AFGRailroadTimeTable *Table = Train.Is->HasTimeTable() ? Train.Is->GetTimeTable() : Train.Is->NewTimeTable();
            TArray<FTimeTableStop> Stops;
            for (const auto &Station : R.Stations)
            {
                FTimeTableStop &Each = Stops.AddDefaulted_GetRef();
                Each.Station = Station->GetStationIdentifier();
                Each.DockingRuleSet.DockForDuration = 7.f + Stops.Num();
            }
            Table->SetStops(Stops);
            Train.Is->SetSelfDrivingEnabled(true);
        }
    }

    // --- Cargo -----------------------------------------------------------------------------------------------------------

    static UClass *Goods(const FRig &R) { return R.bFluid ? Water : Plate; }
    static void Fill(UFGInventoryComponent *Into, UClass *Item, int32 Slots = MAX_int32)
    {
        FInventoryStack Is;
        for (int32 Index = 0; Into && Index < FMath::Min(Slots, Into->GetSizeLinear()); ++Index)
            if (const int32 Room = Into->GetSlotSize(Index, Item) - (Into->GetStackFromIndex(Index, Is) ? Is.NumItems : 0); Room > 0)
                Into->AddStackToIndex(Index, FInventoryStack(Room, Item), true);
    }
    static int32 At(const FRig &R, int32 Stop)
    {
        int32 Total = 0;
        for (const ACargo *Each : PlatformsOf(R.Stations[Stop].Get()))
            Total += Each->GetInventory()->GetNumItems(Goods(R));
        return Total;
    }
    static void Stock(const FRig &R, int32 Stop, int32 Amount)
    {
        for (const ACargo *Each : PlatformsOf(R.Stations[Stop].Get()))
        {
            Each->GetInventory()->Empty();
            if (Amount > 0)
                Each->GetInventory()->AddStack(FInventoryStack(Amount, Goods(R)), true);
            Amount = 0;
        }
    }
    static int32 AboardOf(const AFGTrain *Train, UClass *Item)
    {
        int32 Total = 0;
        for (const AFGRailroadVehicle *Vehicle : Train->mConsistData.Vehicles)
            if (const auto *Car = Cast<AFGFreightWagon>(Vehicle))
                Total += Car->GetFreightInventory()->GetNumItems(Item);
        return Total;
    }

    // --- Running ---------------------------------------------------------------------------------------------------------

    static void Poll()
    {
        for (const TUniquePtr<FRig> &Each : Rigs)
        {
            FRig &R = *Each;
            TArray<int32> Heading;
            for (FTrain &Train : R.Trains)
            {
                const AFGTrain *Is = Train.Is.Get();
                if (!Is || Is->mConsistData.Vehicles.IsEmpty() || !IsValid(Is->mConsistData.Vehicles[0]))
                    continue;
                const double Kmh = FMath::Abs(Is->mConsistData.Vehicles[0]->GetRailroadVehicleMovementComponent()->GetForwardSpeed()) * .036;
                Train.Top = FMath::Max(Train.Top, Kmh);
                Train.bDerailed |= Is->IsDerailed();
                Train.Seen.Add(Store->StatusOf(*Is));
                const int32 Aboard = AboardOf(Is, Goods(R));
                if (Kmh > 10.)
                {
                    if (!Train.bMoved && Aboard && Train.FirstLoad < 0)
                    {
                        Train.FirstLoad = Aboard;
                        Train.LeftAt = Now();
                    }
                    Train.bMoved = true;
                }
                const AStation *Docked = Is->IsDocked() ? Is->mDockedAtStation.Get() : nullptr;
                if (R.Name == TEXT("railcar") && Kmh < .1) // nothing to load, so its dock is over within a frame: where it stands tells
                    for (int32 I = 0; I < R.Stations.Num(); ++I)
                        if (FVector::Dist2D(Is->mConsistData.Vehicles[0]->GetActorLocation(), R.Stations[I]->GetActorLocation()) < 100. && (Train.Visits.IsEmpty() || Train.Visits.Last() != I))
                            Train.Visits.Add(I);
                if (Docked && Train.bMoved && R.Name != TEXT("railcar"))
                {
                    Train.bMoved = false;
                    Train.Visits.Add(R.Stations.IndexOfByPredicate([Docked](const TWeakObjectPtr<AStation> &S) { return S.Get() == Docked; }));
                }
                if (const FHypertrainsRoute *Route = Store->RouteOf(Is))
                {
                    Train.Wait = Route->Trains.FindByPredicate([Is](const FHypertrainsRun &Run) { return Run.Train == Is; })->Wait;
                    Train.Waits.Add(Train.Wait);
                }
                const AFGRailroadTimeTable *Table = Is->GetTimeTable();
                if (!Docked && Kmh > 10. && Aboard && Table && Table->GetCurrentStop() == R.Stations.Num() - 1)
                    Heading.Add(1);
            }
            R.MostTo = FMath::Max(R.MostTo, Heading.Num());
            for (int32 I = 0; I < R.Stations.Num(); ++I)
            {
                if (!R.Stations[I].IsValid())
                    continue;
                const TArray<ACargo *> Platforms = PlatformsOf(R.Stations[I].Get());
                if (!I && Platforms.Num() && R.LoadTook < 0.)
                {
                    const ETrainPlatformDockingStatus Status = Platforms[0]->GetDockingStatus();
                    if (Status == ETrainPlatformDockingStatus::ETPDS_Loading && R.LoadBegan < 0.)
                        R.LoadBegan = Now();
                    else if (R.LoadBegan >= 0. && Status != ETrainPlatformDockingStatus::ETPDS_Loading)
                        R.LoadTook = Now() - R.LoadBegan;
                }
                for (ACargo *Platform : R.Tend[I] ? Platforms : TArray<ACargo *>())
                {
                    if (R.Loads[I])
                        Fill(Platform->GetInventory(), Goods(R));
                    else if (const int32 Has = Platform->GetInventory()->GetNumItems(Goods(R)))
                    {
                        R.Got[I] += Has;
                        Platform->GetInventory()->Empty();
                    }
                }
            }
        }
    }
    static FString Trail(const FTrain &Train)
    {
        return FString::JoinBy(Train.Visits, TEXT(" "), [](int32 Stop) { return FString::FromInt(Stop); });
    }

    static FString State(const FTrain &Train)
    {
        const AFGTrain *Is = Train.Is.Get();
        return FString::Printf(TEXT("stops '%s', status %d, driving %d, error %d, top %.0f km/h"), *Trail(Train), int32(Store->StatusOf(*Is)), Is->IsSelfDrivingEnabled(), int32(Is->GetSelfDrivingError()), Train.Top);
    }
    /** Asset built over Old as the build gun does it: the real hologram aimed at Old, then the same steps in the same order. */
    static AActor *BuildOver(AActor *Old, const FString &Asset, FString &Why)
    {
        UWorld *World = Old->GetWorld();
        FActorSpawnParameters Always;
        Always.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        const FTransform At = Old->GetActorTransform();
        auto *By = World->SpawnActor<AFGCharacterPlayer>(LoadClass<AFGCharacterPlayer>(nullptr, TEXT("/Game/FactoryGame/Character/Player/Char_Player.Char_Player_C")), At.GetLocation() + FVector(0, 0, 5000),
                                                         FRotator::ZeroRotator, Always);
        AFGHologram *H = By ? AFGHologram::SpawnHologramFromRecipe(Load(TEXT("Recipe_") + Asset), By, At.GetLocation(), By) : nullptr;
        AActor *New = nullptr;
        if (H)
        {
            const FHitResult Hit(Old, Old->FindComponentByClass<UPrimitiveComponent>(), At.GetLocation() + FVector(0, 0, 100), FVector::ForwardVector);
            if (!H->IsValidHitResult(Hit))
                Why += TEXT("not a valid target ");
            H->UpdateHologramPlacement(Hit);
            H->ValidatePlacementAndCost(By->GetInventory());
            TArray<TSubclassOf<UFGConstructDisqualifier>> Against;
            H->GetConstructDisqualifiers(Against);
            for (const TSubclassOf<UFGConstructDisqualifier> &Each : Against)
                if (!Each->GetName().Contains(TEXT("Unaffordable")) && !Each->GetName().Contains(TEXT("Initializing"))) // the test player carries nothing, and the hologram is a frame old
                    Why += Each->GetName() + TEXT(" ");
            if (H->GetUpgradedActor() == Old && Why.IsEmpty())
            {
                IFGDismantleInterface::Execute_PreUpgrade(Old);
                TArray<AActor *> Children;
                New = H->Construct(Children, FNetConstructionID());
                if (New)
                {
                    IFGDismantleInterface::Execute_Upgrade(Old, New);
                    IFGDismantleInterface::Execute_Dismantle(Old);
                }
            }
            else if (Why.IsEmpty())
                Why = FString::Printf(TEXT("%s aims at %s"), *H->GetClass()->GetName(), *GetNameSafe(H->GetUpgradedActor()));
            H->Destroy();
        }
        if (By)
            By->Destroy();
        return New && New->GetActorTransform().Equals(At, 1.f) ? New : nullptr;
    }

    // --- Checks ----------------------------------------------------------------------------------------------------------

    static void Sizes(const FRig &R)
    {
        const FHypertrainsTier &Row = TierRows[R.Tier];
        const AFGTrain *Train = R.Trains[0].Is.Get();
        const auto *Pulls = Cast<AFGLocomotive>(Train->mConsistData.Vehicles[0]);
        const auto *Car = Cast<AFGFreightWagon>(Train->mConsistData.Vehicles[1]);
        const TArray<ACargo *> Platforms = PlatformsOf(R.Stations[0].Get());
        const auto *Is = Field<FRuntimeFloatCurve>(Pulls->GetRailroadVehicleMovementComponent(), UFGLocomotiveMovementComponent::StaticClass(), TEXT("mTractiveEffortCurve"));
        const auto *Was = Field<FRuntimeFloatCurve>(ClassOf(EHypertrainsKind::Locomotive, Van)->GetDefaultObject<AFGLocomotive>()->GetRailroadVehicleMovementComponent(), UFGLocomotiveMovementComponent::StaticClass(),
                                                    TEXT("mTractiveEffortCurve"));
        const float Top = Pulls->GetRailroadVehicleMovementComponent()->GetMaxForwardSpeed() * .036f, CarTop = Car->GetRailroadVehicleMovementComponent()->GetMaxForwardSpeed() * .036f,
                    Pull = Is->GetRichCurveConst()->Eval(0.f) / Was->GetRichCurveConst()->Eval(0.f), MW = R.Stations[0]->GetDefaultProducingPowerConsumption(), Draw = Pulls->GetPowerInfo() ? Pulls->GetPowerInfo()->GetMaximumTargetConsumption() : -1.f;
        const int32 CarSlots = Car->GetFreightInventory()->GetSizeLinear(), Slots = Platforms.Num() ? Platforms[0]->GetInventory()->GetSizeLinear() : 0;
        Check(FString(Row.Suffix) + TEXT(" sizes"), FMath::IsNearlyEqual(Top, Row.Kmh, 1.f) && FMath::IsNearlyEqual(CarTop, Row.Kmh, 1.f) && FMath::IsNearlyEqual(Pull, Row.Pull, .01f) && CarSlots == Row.CarSlots &&
                                                           Slots == Row.PlatformSlots && FMath::IsNearlyEqual(MW, 50.f * Row.Power, 1.f),
              FString::Printf(TEXT("%.0f and %.0f km/h, pull x%.2f, %d and %d slots, station %.0f MW, locomotive up to %.0f MW"), Top, CarTop, Pull, CarSlots, Slots, MW, Draw));
        int32 Parts = 0;
        TArray<const AActor *> All = {Pulls, Car, R.Stations[0].Get()};
        if (Platforms.Num())
            All.Add(Platforms[0]);
        for (const AActor *Each : All)
        {
            TInlineComponentArray<UStaticMeshComponent *> Meshes(Each);
            for (const UStaticMeshComponent *Mesh : Meshes)
                Parts += Mesh->GetFName() == TEXT("HypertrainsParts") && Mesh->GetStaticMesh() && Mesh->GetStaticMesh()->GetName().EndsWith(Row.Suffix) && Mesh->GetAttachParent();
        }
        Check(FString(Row.Suffix) + TEXT(" parts"), Parts == All.Num(), FString::Printf(TEXT("%d of %d wear the tier's parts"), Parts, All.Num()));
    }

    static void Menu()
    {
        Check(TEXT("tab setting"), TabSetting(Store->GetWorld()->GetGameInstance()) != nullptr, TEXT("in the mod's settings"));
        const auto SectionsOf = [](UClass *Of) {
            TArray<TSubclassOf<UFGCategory>> Out;
            UFGItemDescriptor::GetSubCategories(Of, Out);
            return Out;
        };
        for (const auto &[Ours, Kind] : {TPair<const TCHAR *, EHypertrainsKind>(TEXT("Desc_HyperTrainStationFlux"), EHypertrainsKind::Station), TPair<const TCHAR *, EHypertrainsKind>(TEXT("Desc_HyperLocomotiveMk1"), EHypertrainsKind::Locomotive)})
        {
            UClass *Class = Load(Ours), *Game = Vanilla(KindRows[int32(Kind)].GameDescriptor);
            PlaceAll(true);
            const auto In = UFGItemDescriptor::GetCategory(Class);
            const TArray<TSubclassOf<UFGCategory>> InSections = SectionsOf(Class),
                                                   Own = {Kind == EHypertrainsKind::Station ? UHypertrainsStationSubCategory::StaticClass() : UHypertrainsSubCategory::StaticClass()};
            const float InTab = UFGCategory::GetMenuPriority(Own[0]);
            PlaceAll(false);
            const float After = UFGCategory::GetMenuPriority(Own[0]) - UFGCategory::GetMenuPriority(SectionsOf(Game)[0]);
            Check(FString(Ours) + TEXT(" menu"),
                  In == HyperTab() && InSections == Own && InTab >= 50.f && After > 0.f && After < .1f && UFGItemDescriptor::GetCategory(Class) == UFGItemDescriptor::GetCategory(Game) && SectionsOf(Class) == Own,
                  FString::Printf(TEXT("tab %s, inline %s, priority %g and %g"), *GetNameSafe(In), *GetNameSafe(UFGItemDescriptor::GetCategory(Class)), InTab, After));
        }
    }

    /** What a client may send. */
    static void Input(const FRig &R)
    {
        const int32 Before = Store->Routes.Num();
        FHypertrainsRoute Bad = RouteFor(R, {-5, 50});
        Bad.Name = TEXT("  ") + FString::ChrN(200, 'x');
        Bad.Stops.Add(FHypertrainsStop(Bad.Stops.Last())); // twice in a row
        Bad.Stops.Add({});
        Bad.MinLoad = 500;
        Bad.LongestWait = -1;
        const int32 Id = Store->SaveRoute(Bad);
        const FHypertrainsRoute *Kept = Store->Find(Id);
        Check(TEXT("bad route"), Kept && Kept->Stops.Num() == R.Stations.Num() && !Kept->Stops[0].Keep && Kept->Stops[1].Keep == 50 && Kept->MinLoad == 100 && !Kept->LongestWait && Kept->Name.Len() == FHypertrainsRoute::MaxName,
              FString::Printf(TEXT("%d stops kept, load %d, name of %d"), Kept ? Kept->Stops.Num() : -1, Kept ? Kept->MinLoad : -1, Kept ? Kept->Name.Len() : -1));
        FHypertrainsRoute Ghost = RouteFor(R);
        Ghost.Id = 99999;
        Check(TEXT("unknown route"), !Store->SaveRoute(Ghost) && !Store->Assign(R.Trains[0].Is.Get(), 99999) && !Store->Assign(nullptr, Id), TEXT("refused"));
        // Its own copy, then off it again.
        AFGTrain *Train = R.Trains[0].Is.Get();
        const FHypertrainsRoute *Was = Store->RouteOf(Train);
        const int32 WasId = Was ? Was->Id : 0;
        Store->Assign(Train, Id, true);
        const FHypertrainsRoute *Copy = Store->RouteOf(Train);
        const bool bCopied = Copy && Copy->Id != Id && Copy->Name.EndsWith(TEXT(" (2)")) && Copy->Stops.Num() == R.Stations.Num() && Copy->Stops[1].Keep == 50 && Store->Find(Id)->Trains.IsEmpty();
        Check(TEXT("copy"), bCopied, Copy ? Copy->Name.Right(8) : FString(TEXT("none")));
        const int32 CopyId = Copy ? Copy->Id : 0;
        Store->Assign(Train, WasId);
        Store->DeleteRoute(CopyId);
        Store->DeleteRoute(Id);
        Check(TEXT("deleted"), Store->Routes.Num() == Before && (Store->RouteOf(Train) ? Store->RouteOf(Train)->Id : 0) == WasId, FString::Printf(TEXT("%d routes, as before"), Store->Routes.Num()));
    }

    /** What Hypermonitors asks our parts by name (its docs/design.md, "Other mods"), the way it asks. */
    static void Monitors(const FRig &R)
    {
        struct
        {
            FText Name, Route;
        } Label, PlatformLabel;
        struct
        {
            double Moved = 0.;
            float Most = 0.f, Content = 0.f, MaxContent = 0.f;
            bool bFluid = false, bOff = false;
            TSubclassOf<UFGItemDescriptor> Item;
        } Flow;
        AStation *Station = R.Stations[0].Get();
        ACargo *Platform = PlatformsOf(Station)[0];
        UFunction *Names = Station->FindFunction(TEXT("GetMonitorLabel")), *Their = Platform->FindFunction(TEXT("GetMonitorLabel")), *Flows = Station->GetClass()->FindFunctionByName(TEXT("GetFlowReading"));
        const bool bFits = Names && Their && Flows && Names->ParmsSize == sizeof(Label) && Flows->ParmsSize == sizeof(Flow) && Flows->NumParms == 7 && Names->NumParms == 2;
        if (bFits)
        {
            Station->ProcessEvent(Names, &Label);
            Platform->ProcessEvent(Their, &PlatformLabel);
            Station->ProcessEvent(Flows, &Flow);
        }
        Check(TEXT("monitor label"), bFits && Label.Name.ToString() == R.Name + TEXT("|0") && Label.Route.ToString().StartsWith(R.Name) && PlatformLabel.Name.EqualTo(Label.Name),
              FString::Printf(TEXT("'%s', '%s'; platform '%s'"), *Label.Name.ToString(), *Label.Route.ToString(), *PlatformLabel.Name.ToString()));
        Check(TEXT("monitor flow"), Flow.Moved > 0. && Flow.Item == Plate && Flow.MaxContent > 0.f && !Flow.bFluid,
              FString::Printf(TEXT("%.0f moved, holds %.0f of %.0f %s"), Flow.Moved, Flow.Content, Flow.MaxContent, *GetNameSafe(Flow.Item)));
        Check(TEXT("monitor on vanilla"), !ClassOf(EHypertrainsKind::Station, Van)->FindFunctionByName(TEXT("GetMonitorLabel")) && !ClassOf(EHypertrainsKind::Platform, Van)->FindFunctionByName(TEXT("GetMonitorLabel")),
              TEXT("the game's own classes are left alone"));
    }

    static void Settings()
    {
        UWorld *World = Store->GetWorld();
        const auto Set = [World](const TCHAR *Key, const FVariant &Value) {
            World->GetSubsystem<USessionSettingsManager>()->ForceSetOptionValue(Key, Value, World);
            HypertrainsSyncSettings(World);
        };
        const AStation *Station = Named(TEXT("Mk3")).Stations[0].Get();
        const float Full = Station->GetProducingPowerConsumption();
        Set(PowerKey, FVariant(50.f));
        const float Half = Station->GetProducingPowerConsumption();
        Set(PowerKey, FVariant(0.f));
        const float None = Station->GetProducingPowerConsumption();
        Set(PowerKey, FVariant(100.f));
        Check(TEXT("power setting"), FMath::IsNearlyEqual(Half, Full / 2, 1.f) && FMath::IsNearlyEqual(None, .1f, .001f) /* the least the game lets a building draw */ && FMath::IsNearlyEqual(Station->GetProducingPowerConsumption(), Full, .1f), FString::Printf(TEXT("%.0f MW, %.0f at 50%%, %.3f at 0%%"), Full, Half, None));
    }
    /** Belts on several threads empty one platform: every item comes out once. The game alone hands some out twice, or stops on
     * "Assertion failed: itemClass" in UFGInventoryComponent::OnItemsRemoved. */
    static void Race()
    {
        for (const int32 Tier : {Van, HypertrainsTiers - 1})
        {
            auto *Platform = Put<ACargo>(ClassOf(EHypertrainsKind::Platform, Tier), FTransform(FVector(0, -280000, Sky)));
            UFGFactoryConnectionComponent *Port = Platform ? Platform->FindComponentByClass<UFGFactoryConnectionComponent>() : nullptr;
            const FString Name = FString(Tier == Van ? TEXT("vanilla") : TierRows[Tier].Suffix) + TEXT(" platform emptied by 4 belts at once");
            if (!Port)
            {
                Check(Name, false, TEXT("no platform"));
                continue;
            }
            constexpr int32 Rounds = 2000, Each = 50;
            std::atomic<int32> Taken = 0;
            int32 Stocked = 0;
            for (int32 Round = 0; Round < Rounds; ++Round)
            {
                Stocked += Platform->GetInventory()->AddStack(FInventoryStack(Each, Plate), true);
                ParallelFor(
                    4,
                    [&](int32) {
                        FInventoryItem Item;
                        float Offset = 0.f;
                        while (Platform->Factory_GrabOutput_Implementation(Port, Item, Offset, nullptr))
                            ++Taken;
                    },
                    EParallelForFlags::Unbalanced);
            }
            Check(Name, Stocked == Rounds * Each && Taken == Stocked && Platform->GetInventory()->IsEmpty(), FString::Printf(TEXT("%d of %d plates"), Taken.load(), Stocked));
            Platform->Destroy();
        }
    }
    static void Ghosts(bool bOn)
    {
        UWorld *World = Store->GetWorld();
        World->GetSubsystem<USessionSettingsManager>()->ForceSetOptionValue(GhostKey, FVariant(int32(bOn)), World);
        HypertrainsSyncSettings(World);
    }

    static void Build()
    {
        HyperCosts::Test(Store->GetWorld(), CostsKey, HypertrainsKinds * HypertrainsTiers + HypertrainsTiers + 2, [](bool bPass, const FString &What) { Check(TEXT("costs setting"), bPass, What); });
        Menu();
        const auto Make = [](const TCHAR *Name, int32 Tier, int32 Cars, TArray<bool> Near, TArray<bool> Far, TFunctionRef<void(FRig &)> More = [](FRig &) {}) {
            FRig R;
            R.Name = Name, R.Tier = Tier, R.Cars = Cars, R.Near = MoveTemp(Near), R.Far = MoveTemp(Far);
            More(R);
            Lay(MoveTemp(R));
        };
        constexpr int32 Mk1 = 0, Mk3 = 2, Mk6 = 5, Flux = 6;
        for (int32 Tier = 0; Tier < HypertrainsTiers; ++Tier)
            Make(TierRows[Tier].Suffix, Tier, 2, {true}, {false}, [](FRig &R) { R.Run = 250000.f; });
        Make(TEXT("fluid"), Mk6, 2, {true}, {false}, [](FRig &R) { R.bFluid = true; });
        Make(TEXT("vanilla"), Van, 2, {true}, {false}, [](FRig &R) { R.Run = 100000.f; });
        Make(TEXT("mixed"), Mk6, 2, {true}, {false}, [](FRig &R) { R.Run = 100000.f, R.Vehicles = {Van, Flux, Mk1}, R.Platforms = {Flux, Van, Mk3}; });
        Make(TEXT("turns"), Flux, 1, {true, false}, {false, false});
        Make(TEXT("lowest"), Flux, 1, {true, false}, {false, false});
        Make(TEXT("stocked"), Flux, 1, {true, false}, {false});
        Make(TEXT("load"), Mk6, 1, {true}, {false});
        Make(TEXT("wait"), Mk6, 1, {true}, {false});
        Make(TEXT("pool"), Mk6, 1, {true}, {false}, [](FRig &R) { R.Run = 60000.f, R.TrainCount = 2, R.bSignals = true; });
        Make(TEXT("window"), Flux, 1, {true}, {false, false});
        Make(TEXT("built over"), Van, 2, {true}, {false});
        Make(TEXT("on its way"), Mk1, 1, {true}, {false}, [](FRig &R) { R.Run = 100000.f; });
        Make(TEXT("gone"), Mk6, 1, {true}, {false});
        Make(TEXT("no power"), Mk6, 1, {true}, {false}, [](FRig &R) { R.bPower = false; });
        Make(TEXT("no path"), Mk6, 1, {true}, {false});
        Make(TEXT("crash"), Mk6, 1, {true}, {false}, [](FRig &R) { R.Run = 60000.f, R.TrainCount = 2; });
        Make(TEXT("belts"), Flux, 1, {true}, {false}, [](FRig &R) { R.TrainCount = 0; });
        Make(TEXT("pipes"), Flux, 1, {true}, {false}, [](FRig &R) { R.TrainCount = 0, R.bFluid = true; });
        Make(TEXT("smart"), Mk6, 1, {true}, {false}); // Smart Trains' own, idle without it
        Make(TEXT("ghosts"), Mk6, 1, {true}, {false}, [](FRig &R) { R.Run = 60000.f, R.TrainCount = 2; });
        LayRailcar();
        UE_LOG(LogHypertrains, Display, TEXT("Self-test: %d loops built"), Rigs.Num());

        Later(5.f, [] {
            for (const TUniquePtr<FRig> &R : Rigs)
                PutTrains(*R);
            PutRailcars();
        });
        Later(7.f, [] {
            Began = Store->GetWorld()->GetTimeSeconds();
            for (int32 Tier = 0; Tier < HypertrainsTiers; ++Tier)
            {
                Sizes(*Rigs[Tier]);
                Send(*Rigs[Tier], RouteFor(*Rigs[Tier]));
            }
            Settings();
            Race();
            Go();
            RideRailcar();
            Others(false);
        });
        Later(30.f, [] {
            FTimerHandle Stats;
            const FTrain &Train = Rigs[0]->Trains[0];
            UE_LOG(LogHypertrains, Display, TEXT("Self-test: after 23 s Mk1's train is in state %d at %.0f km/h"), int32(Store->StatusOf(*Train.Is)), Train.Top);
        });
        Later(337.f, [] { Finish(); });
    }

    /** Every rule, with what each needs to show. */
    static void Go()
    {
        for (const TCHAR *Name : {TEXT("fluid"), TEXT("mixed"), TEXT("turns")})
            Send(Named(Name), RouteFor(Named(Name)));
        ByHand(Named(TEXT("vanilla")));
        {
            FRig &R = Named(TEXT("lowest")); // stop 2 is the emptiest, then 3, then 1
            R.Tend = {true, false, false, false};
            Stock(R, 1, 15000), Stock(R, 2, 500), Stock(R, 3, 8000);
            FHypertrainsRoute Route = RouteFor(R, {0, 20000, 20000, 20000});
            Route.Order = EHypertrainsOrder::LowestStock;
            Send(R, Route);
        }
        {
            FRig &R = Named(TEXT("stocked")); // both hold enough
            R.Tend = {true, false, false};
            Stock(R, 1, 1200), Stock(R, 2, 1200);
            Send(R, RouteFor(R, {0, 1000, 1000}));
            Later(120.f, [&R] {
                const FTrain &Train = R.Trains[0];
                Check(TEXT("stop with enough is skipped"), Trail(Train) == TEXT("0") && Train.Wait == EHypertrainsWait::Stock, FString::Printf(TEXT("visits %s, waiting for stock %d"), *Trail(Train), Train.Wait == EHypertrainsWait::Stock));
                Stock(R, 2, 100);
            });
        }
        for (const TCHAR *Name : {TEXT("load"), TEXT("wait")})
        {
            FRig &R = Named(Name);
            R.Tend[0] = false;
            Stock(R, 0, 6000); // of the 19,200 its freight car takes
            FHypertrainsRoute Route = RouteFor(R);
            Route.MinLoad = 100;
            Route.LongestWait = R.Name == TEXT("wait") ? 40 : 0;
            Send(R, Route);
        }
        Later(110.f, [] {
            FRig &R = Named(TEXT("load"));
            Check(TEXT("held for a load"), R.Trains[0].FirstLoad < 0 && R.Trains[0].Wait == EHypertrainsWait::Load, FString::Printf(TEXT("%d aboard, waiting for a load %d"), AboardOf(R.Trains[0].Is.Get(), Plate), R.Trains[0].Wait == EHypertrainsWait::Load));
            R.Tend[0] = true;
        });
        {
            FRig &R = Named(TEXT("pool")); // one freight car is more than it needs
            R.Tend = {true, false};
            Send(R, RouteFor(R, {0, 5000}));
            Later(25.f, [&R] {
                FString Lights;
                for (TActorIterator<AFGBuildableRailroadSignal> It(Store->GetWorld()); It; ++It)
                    Lights += FString::Printf(TEXT(" %d(%d, block %d)"), int32(It->GetAspect()), int32(It->GetBlockValidation()), It->HasObservedBlock());
                for (int32 I = 0; I < R.Tracks.Num(); ++I)
                {
                    Lights += FString::Printf(TEXT(" [%d %.0f m in %x"), I, R.Tracks[I]->GetLength() / 100, uint32(uint64(R.Tracks[I]->GetSignalBlock().Pin().Get()) >> 4));
                    for (ATrack *Over : R.Tracks[I]->GetOverlappingTracks())
                        Lights += FString::Printf(TEXT(" over %d"), R.Tracks.IndexOfByKey(Over));
                    Lights += TEXT("]");
                }
                UE_LOG(LogHypertrains, Display, TEXT("Self-test: signals%s; %s; %s"), *Lights, *State(R.Trains[0]), *State(R.Trains[1]));
            });
            Later(200.f, [&R] {
                int32 Went = 0, Held = 0;
                for (const FTrain &Train : R.Trains)
                {
                    Went += Train.FirstLoad > 0;
                    Held += Train.Wait == EHypertrainsWait::Stock;
                }
                Check(TEXT("no two trains for one shortage"), Went == 1 && Held == 1 && R.MostTo == 1 && Store->RouteOf(R.Trains[0].Is.Get()) == Store->RouteOf(R.Trains[1].Is.Get()),
                      FString::Printf(TEXT("%d brought cargo, %d held, at most %d on its way; stock %d; %s; %s"), Went, Held, R.MostTo, At(R, 1), *State(R.Trains[0]), *State(R.Trains[1])));
                Stock(R, 1, 0);
            });
        }
        {
            FRig &R = Named(TEXT("window")); // the player changes the timetable in the game's own window
            const int32 Id = Send(R, RouteFor(R, {0, 30, 0}));
            Later(20.f, [&R, Id] {
                AFGRailroadTimeTable *Table = R.Trains[0].Is->GetTimeTable();
                TArray<FTimeTableStop> Stops;
                Table->GetStops(Stops);
                Stops.RemoveAt(2);
                Stops[1].DockingRuleSet.DockForDuration = 33.f;
                Table->SetStops(Stops);
                Later(2.f, [Id] {
                    const FHypertrainsRoute *Route = Store->Find(Id);
                    Check(TEXT("timetable window"), Route && Route->Stops.Num() == 2 && Route->Stops[1].Rules.DockForDuration == 33.f && Route->Stops[1].Keep == 30,
                          FString::Printf(TEXT("the route has %d stops, stays %.0f s, target %d"), Route->Stops.Num(), Route->Stops.IsValidIndex(1) ? Route->Stops[1].Rules.DockForDuration : -1.f, Route->Stops.IsValidIndex(1) ? Route->Stops[1].Keep : -1));
                });
            });
        }
        Over();
        {
            FRig &R = Named(TEXT("on its way"));
            Send(R, RouteFor(R));
            Later(45.f, [&R] { Swap(R); });
        }
        {
            FRig &R = Named(TEXT("gone"));
            const int32 Id = Send(R, RouteFor(R));
            Later(15.f, [&R, Id] {
                for (ACargo *Each : PlatformsOf(R.Stations[1].Get()))
                    IFGDismantleInterface::Execute_Dismantle(Each);
                IFGDismantleInterface::Execute_Dismantle(R.Stations[1].Get());
                Later(5.f, [Id] {
                    const FHypertrainsRoute *Route = Store->Find(Id);
                    Check(TEXT("station gone"), Route && Route->Stops.Num() == 1, FString::Printf(TEXT("%d stops left on its route"), Route ? Route->Stops.Num() : -1));
                });
            });
        }
        Send(Named(TEXT("no power")), RouteFor(Named(TEXT("no power"))));
        {
            FHypertrainsRoute Route = RouteFor(Named(TEXT("no path")));
            Route.Stops[0].Station = Named(TEXT("turns")).Stations[0]->GetStationIdentifier(); // on another loop
            Route.Stops.SetNum(1);
            Send(Named(TEXT("no path")), Route);
        }
        // One train stands on the track, another runs into it; then the same with the setting on.
        const auto RunInto = [](FRig &R) {
            R.Trains[0].Is->SetSelfDrivingEnabled(false);
            const int32 Id = Store->SaveRoute(RouteFor(R));
            Store->Assign(R.Trains[1].Is.Get(), Id);
        };
        RunInto(Named(TEXT("crash")));
        Later(100.f, [RunInto] {
            const FRig &R = Named(TEXT("crash"));
            Check(TEXT("collisions stay on by default"), R.Trains[0].bDerailed || R.Trains[1].bDerailed, FString::Printf(TEXT("derailed %d and %d"), R.Trains[0].bDerailed, R.Trains[1].bDerailed));
            Ghosts(true);
            RunInto(Named(TEXT("ghosts")));
        });

        AHypertrainsConsole *Desk = Store->GetWorld()->SpawnActor<AHypertrainsConsole>(Load(TEXT("Build_HyperTrainConsole")), FTransform(FVector(0, -270000, Sky)));
        const auto *Mesh = Desk ? Desk->FindComponentByClass<UStaticMeshComponent>() : nullptr;
        const auto *Opens = Desk ? Field<TSoftClassPtr<UFGInteractWidget>>(Desk, AFGBuildable::StaticClass(), TEXT("mInteractWidgetSoftClass")) : nullptr;
        Check(TEXT("console"), Desk && Mesh && Mesh->GetStaticMesh() && Mesh->GetCollisionEnabled() == ECollisionEnabled::QueryAndPhysics && Opens && Opens->Get() == UHypertrainsTrainsWindow::StaticClass() && IFGUseableInterface::Execute_IsUseable(Desk),
              FString::Printf(TEXT("%s, opens %s"), *GetNameSafe(Mesh ? Mesh->GetStaticMesh() : nullptr), Opens ? *Opens->ToString() : TEXT("nothing")));
        Later(2.f, [] { // the vehicles just built over are gone by then
            const TArray<FHypertrainsTrainInfo> All = Store->Look();
            int32 OnRoutes = 0;
            for (const FHypertrainsTrainInfo &Each : All)
                OnRoutes += Each.Route != 0 && Store->TrainOf(Each.Id) != nullptr;
            Check(TEXT("trains window"), All.Num() == Rigs.Num() + 2 && OnRoutes > 20, FString::Printf(TEXT("%d trains listed, %d on routes"), All.Num(), OnRoutes));
        });
        Input(Named(TEXT("turns")));
    }

    /** A whole vanilla train and both its stops built over in Mk.6, standing still with cargo and a timetable of its own. */
    static void Over()
    {
        FRig &R = Named(TEXT("built over"));
        R.Tend = {false, false};
        AFGTrain *Train = R.Trains[0].Is.Get();
        ByHand(R);
        Train->SetSelfDrivingEnabled(false);
        TArray<FTimeTableStop> Had, Has;
        Train->GetTimeTable()->GetStops(Had);
        for (AFGRailroadVehicle *Vehicle : Train->mConsistData.Vehicles)
            if (auto *Car = Cast<AFGFreightWagon>(Vehicle))
                Fill(Car->GetFreightInventory(), Plate);
        Stock(R, 0, 3000), Stock(R, 1, 700);
        const int32 Aboard = AboardOf(Train, Plate);
        FString Why;
        int32 Built = 0;
        const TArray<TObjectPtr<AFGRailroadVehicle>> Vehicles(Train->mConsistData.Vehicles);
        for (AFGRailroadVehicle *Vehicle : Vehicles)
            Built += BuildOver(Vehicle, Vehicle->IsA<AFGLocomotive>() ? TEXT("HyperLocomotiveMk6") : TEXT("HyperFreightCarMk6"), Why) != nullptr;
        for (auto &Station : R.Stations)
        {
            for (ACargo *Each : PlatformsOf(Station.Get()))
                Built += BuildOver(Each, TEXT("HyperFreightPlatformMk6"), Why) != nullptr;
            AActor *New = BuildOver(Station.Get(), TEXT("HyperTrainStationMk6"), Why);
            Built += New != nullptr;
            if (New)
                Station = CastChecked<AStation>(New);
        }
        Check(TEXT("built over"), Built == 9, FString::Printf(TEXT("%d of 9 parts %s"), Built, *Why));
        Later(2.f, [&R, Had, Aboard] {
            AFGTrain *Is = R.Trains[0].Is.Get();
            if (!Is || Is->mConsistData.Vehicles.Num() != 3 || !R.Stations[0].IsValid() || !R.Stations[1].IsValid())
                return Check(TEXT("train built over"), false, FString::Printf(TEXT("%d vehicles in the train"), Is ? Is->mConsistData.Vehicles.Num() : -1));
            TArray<FTimeTableStop> Now;
            Is->GetTimeTable()->GetStops(Now);
            bool bSame = Now.Num() == Had.Num();
            for (int32 I = 0; bSame && I < Now.Num(); ++I)
                bSame = Now[I].Station == Had[I].Station && Now[I].DockingRuleSet.DockForDuration == Had[I].DockingRuleSet.DockForDuration && Now[I].Station->GetStation() == R.Stations[I].Get();
            int32 Ours = 0;
            for (const AFGRailroadVehicle *Each : Is->mConsistData.Vehicles)
                Ours += HypertrainsPartOf(Each) != nullptr;
            Check(TEXT("train built over"), bSame && Ours == 3 && AboardOf(Is, Plate) == Aboard && Is->GetTrainName().ToString() == TEXT("built over|0"),
                  FString::Printf(TEXT("%d of 3 vehicles ours, timetable kept %d, %d of %d plates aboard, name '%s'"), Ours, bSame, AboardOf(Is, Plate), Aboard, *Is->GetTrainName().ToString()));
            const FString Name = R.Stations[0]->GetStationIdentifier()->GetStationName().ToString();
            Check(TEXT("stops built over"), PlatformsOf(R.Stations[0].Get()).Num() == 2 && PlatformsOf(R.Stations[1].Get()).Num() == 2 && At(R, 0) == 3000 && At(R, 1) == 700 && Name == TEXT("built over|0") &&
                                                PlatformsOf(R.Stations[0].Get())[0]->GetIsInLoadMode() && !PlatformsOf(R.Stations[1].Get())[0]->GetIsInLoadMode(),
                  FString::Printf(TEXT("%d and %d platforms, %d and %d plates, name '%s'"), PlatformsOf(R.Stations[0].Get()).Num(), PlatformsOf(R.Stations[1].Get()).Num(), At(R, 0), At(R, 1), *Name));
            // It makes the power here, which went with the vanilla station.
            if (UFGPowerInfoComponent *Info = R.Stations[0]->GetPowerInfo())
                Info->SetBaseProduction(1e6);
            R.Tend = {true, true};
            Send(R, RouteFor(R));
        });
    }
    /** The stop a train is on its way from is built over behind it; the train itself can't be, nor a stop with a train in. */
    static void Swap(FRig &R)
    {
        AFGTrain *Train = R.Trains[0].Is.Get();
        if (!Train->IsDocked() && FMath::Abs(Train->mConsistData.Vehicles[0]->GetRailroadVehicleMovementComponent()->GetForwardSpeed()) <= 100.f)
            return Later(.5f, [&R] { Swap(R); }); // setting off or drawing in: neither a train under way nor one at a stop
        FString Moving, Why;
        const bool bMoving = FMath::Abs(Train->mConsistData.Vehicles[0]->GetRailroadVehicleMovementComponent()->GetForwardSpeed()) > 100.f;
        const int32 Other = Train->IsDocked() && Train->mDockedAtStation == R.Stations[1].Get() ? 0 : 1;
        AActor *Refused = bMoving ? BuildOver(Train->mConsistData.Vehicles[0], TEXT("HyperLocomotiveMk6"), Moving) : BuildOver(R.Stations[1 - Other].Get(), TEXT("HyperTrainStationMk6"), Moving);
        ACargo *Platform = PlatformsOf(R.Stations[Other].Get())[0];
        const int32 Had = At(R, Other);
        const bool bNew = BuildOver(Platform, TEXT("HyperFreightPlatformFlux"), Why) != nullptr;
        AActor *New = bNew ? BuildOver(R.Stations[Other].Get(), TEXT("HyperTrainStationFlux"), Why) : nullptr;
        if (New)
            R.Stations[Other] = CastChecked<AStation>(New);
        const FHypertrainsRoute *Route = Store->RouteOf(Train);
        Check(TEXT("a busy part is not built over"), !Refused && Moving.Contains(TEXT("HypertrainsBusy")), Moving);
        Check(TEXT("stop built over under way"), New && At(R, Other) == Had && Route && Route->Stops.Num() == 2 && Route->Stops[Other].Station->GetStation() == New, FString::Printf(TEXT("moving %d, %d of %d plates, %d stops %s"), bMoving, At(R, Other), Had, Route ? Route->Stops.Num() : -1, *Why));
        if (UFGPowerInfoComponent *Info = R.Stations[0]->GetPowerInfo(); Info && !Other)
            Info->SetBaseProduction(1e6);
        R.Got[1] = 0.;
        R.Trains[0].Visits.Reset();
    }

    static void Finish()
    {
        const auto Double = [](const FRig &R) { return R.Got.Num() > 1 ? R.Got[1] : 0.; };
        for (int32 Tier = 0; Tier < HypertrainsTiers; ++Tier)
        {
            const FHypertrainsTier &Row = TierRows[Tier];
            const FRig &R = *Rigs[Tier];
            const FTrain &Train = R.Trains[0];
            const int32 Room = Row.CarSlots * 200 * 2;
            const double Wanted = 27. / Row.Docking;
            Check(FString(Row.Suffix) + TEXT(" runs"), Double(R) >= Room && Train.FirstLoad == Room && !Train.bDerailed && Train.Top <= Row.Kmh * 1.03 && Train.Top >= FMath::Min(Row.Kmh, 400.f) * .9 && FMath::Abs(R.LoadTook - Wanted) < 1.5,
                  FString::Printf(TEXT("%.0f delivered, %d of %d aboard at first, top %.0f km/h of %.0f, loading took %.1f s of %.1f, stops %s"), Double(R), Train.FirstLoad, Room, Train.Top, Row.Kmh, R.LoadTook, Wanted, *Trail(Train)));
        }
        {
            const FRig &R = Named(TEXT("fluid"));
            const int32 Room = 2 * 48 * 50000 * TierRows[5].CarSlots / 32; // litres
            Check(TEXT("fluid"), R.Got[1] >= Room && R.Trains[0].FirstLoad == Room, FString::Printf(TEXT("%.0f m³ delivered, %.0f of %.0f aboard at first"), R.Got[1] / 1000., R.Trains[0].FirstLoad / 1000., Room / 1000.));
        }
        {
            const FRig &R = Named(TEXT("vanilla"));
            const AFGTrain *Train = R.Trains[0].Is.Get();
            TArray<FTimeTableStop> Stops;
            Train->GetTimeTable()->GetStops(Stops);
            Check(TEXT("vanilla train unchanged"), !Store->RouteOf(Train) && Stops.Num() == 2 && Stops[0].DockingRuleSet.DockForDuration == 8.f && Stops[1].DockingRuleSet.DockForDuration == 9.f && R.Got[1] >= 12800 && R.Trains[0].FirstLoad == 12800 &&
                                                       FMath::Abs(R.LoadTook - 27.) < 1.5 && PlatformsOf(R.Stations[0].Get())[0]->GetInventory()->GetSizeLinear() == 48,
                  FString::Printf(TEXT("%.0f delivered, %d aboard at first, loading took %.1f s, top %.0f km/h"), R.Got[1], R.Trains[0].FirstLoad, R.LoadTook, R.Trains[0].Top));
        }
        {
            const FRig &R = Named(TEXT("mixed"));
            Check(TEXT("mixed train"), R.Got[1] > 0. && !R.Trains[0].bDerailed && R.Trains[0].Top <= 165., FString::Printf(TEXT("%.0f delivered, top %.0f km/h, stops %s"), R.Got[1], R.Trains[0].Top, *Trail(R.Trains[0])));
        }
        Check(TEXT("turns"), Trail(Named(TEXT("turns")).Trains[0]).StartsWith(TEXT("0 1 2 3 0 1")), Trail(Named(TEXT("turns")).Trains[0]));
        {
            const FTrain &Train = Named(TEXT("lowest")).Trains[0];
            Check(TEXT("lowest stock first"), Trail(Train).StartsWith(TEXT("0 2")) && Train.Visits.Contains(3) && (!Train.Visits.Contains(1) || Train.Visits.Find(3) < Train.Visits.Find(1)), Trail(Train));
        }
        {
            const FTrain &Train = Named(TEXT("stocked")).Trains[0];
            Check(TEXT("goes once stock is low"), Trail(Train).StartsWith(TEXT("0 2")) && !Train.Visits.Contains(1), Trail(Train));
        }
        {
            const FTrain &Load = Named(TEXT("load")).Trains[0], &Wait = Named(TEXT("wait")).Trains[0];
            Check(TEXT("leaves with its load"), Load.FirstLoad == 19200 && Load.Visits.Num() > 1, FString::Printf(TEXT("%d aboard, stops %s"), Load.FirstLoad, *Trail(Load)));
            Check(TEXT("leaves after its longest wait"), Wait.FirstLoad == 6000 && Wait.LeftAt > 40. && Wait.LeftAt < 90., FString::Printf(TEXT("%d aboard, left %.0f s in, stops %s"), Wait.FirstLoad, Wait.LeftAt, *Trail(Wait)));
        }
        {
            const FRig &R = Named(TEXT("pool"));
            Check(TEXT("the other train goes next"), R.Trains[0].FirstLoad > 0 && R.Trains[1].FirstLoad > 0 && !R.Trains[0].bDerailed && !R.Trains[1].bDerailed, FString::Printf(TEXT("stops %s and %s"), *Trail(R.Trains[0]), *Trail(R.Trains[1])));
        }
        for (const TCHAR *Name : {TEXT("built over"), TEXT("on its way"), TEXT("window")})
            Check(FString(Name) + TEXT(" goes on"), Named(Name).Got[1] > 0. && !Named(Name).Trains[0].bDerailed, FString::Printf(TEXT("%.0f delivered, stops %s"), Named(Name).Got[1], *Trail(Named(Name).Trains[0])));
        for (const auto &[Name, Status] : {TPair<const TCHAR *, EHypertrainsStatus>(TEXT("no power"), EHypertrainsStatus::NoPower), TPair<const TCHAR *, EHypertrainsStatus>(TEXT("no path"), EHypertrainsStatus::NoPath)})
            Check(FString(Name) + TEXT(" is told"), Store->StatusOf(*Named(Name).Trains[0].Is) == Status, FString::Printf(TEXT("status %d"), int32(Store->StatusOf(*Named(Name).Trains[0].Is))));
        {
            const FRig &R = Named(TEXT("crash"));
            Check(TEXT("derailed is told"), R.Trains[1].Seen.Contains(EHypertrainsStatus::Derailed) || R.Trains[0].Seen.Contains(EHypertrainsStatus::Derailed), TEXT("in the Trains window"));
            const FRig &G = Named(TEXT("ghosts"));
            Check(TEXT("no collisions"), !G.Trains[0].bDerailed && !G.Trains[1].bDerailed && G.Trains[1].Visits.Num() >= 3, FString::Printf(TEXT("derailed %d and %d, stops %s"), G.Trains[0].bDerailed, G.Trains[1].bDerailed, *Trail(G.Trains[1])));
        }
        Monitors(Named(TEXT("Mk3")));
        for (const TFunction<void()> &Each : Endings)
            Each();
        Later(6.f, [] { UE_LOG(LogHypertrains, Display, TEXT("SELFTEST done")); }); // some endings take a few seconds
    }

    // --- With the other mods, each only if it is there -------------------------------------------------------------------

    static bool Has(const TCHAR *Mod) { return FModuleManager::Get().IsModuleLoaded(Mod); }
    static UClass *From(const FString &Folder, const FString &Name) { return LoadClass<AFGBuildable>(nullptr, *(Folder / Name + TEXT(".") + Name + TEXT("_C"))); }
    template <typename T> static T *Put(UClass *Class, const FTransform &At, TFunctionRef<void(T *)> Before = [](T *) {})
    {
        auto *Out = Class ? Cast<T>(AFGBuildableSubsystem::Get(Store->GetWorld())->BeginSpawnBuildable(Class, At)) : nullptr;
        if (Out)
        {
            Before(Out);
            Out->FinishSpawning(At);
        }
        else
            Check(TEXT("other mods"), false, TEXT("could not build ") + GetNameSafe(Class));
        return Out;
    }
    static void Set(const TCHAR *Key, float Value) { Store->GetWorld()->GetSubsystem<USessionSettingsManager>()->ForceSetOptionValue(Key, FVariant(Value), Store->GetWorld()); }

    /** One kind of line at every port of a platform: what goes through it in ten seconds, with the other end kept full or empty. */
    template <typename TLine, typename TPort> static void Lines(const TCHAR *Name, UClass *Line, UClass *Box, const TFunction<bool(const TPort *, bool)> &IsPort, const TFunction<double(TLine *)> &RateOf, double Unit)
    {
        struct FLine
        {
            TWeakObjectPtr<TLine> Is;
            TWeakObjectPtr<UFGInventoryComponent> Far;
        };
        FRig &R = Named(Name);
        for (int32 Stop = 0; Stop < 2; ++Stop)
        {
            const bool bIn = !Stop;
            ACargo *Platform = PlatformsOf(R.Stations[Stop].Get())[0];
            R.Tend[Stop] = false;
            TSharedRef<TArray<FLine>> All = MakeShared<TArray<FLine>>();
            TInlineComponentArray<TPort *> Ports(Platform);
            for (TPort *Port : Ports)
            {
                if (!IsPort(Port, bIn))
                    continue;
                // The box stands 20 m out, turned so that its own port of the other kind faces this one.
                const FVector Out = Port->GetForwardVector(), To = Port->GetComponentLocation() + Out * 2000;
                TPort *Other = nullptr;
                auto *Holds = Put<AFGBuildable>(Box, FTransform(FRotator(0, Out.Rotation().Yaw + (bIn ? 180 : 0), 0), To + Out * 600 - FVector(0, 0, 100)));
                if (!Holds)
                    continue;
                if (auto *Cargo = Cast<ACargo>(Holds))
                    Cargo->SetIsInLoadMode(!bIn);
                if (auto *Power = Holds->FindComponentByClass<UFGPowerConnectionComponent>())
                    R.Stations[0]->FindComponentByClass<UFGPowerConnectionComponent>()->AddHiddenConnection(Power);
                TInlineComponentArray<TPort *> Theirs(Holds);
                for (TPort *Each : Theirs)
                    if (IsPort(Each, !bIn) && !Each->IsConnected() && (!Other || FVector::Dist(Each->GetComponentLocation(), To) < FVector::Dist(Other->GetComponentLocation(), To)))
                        Other = Each;
                if (!Other)
                {
                    Check(Name, false, TEXT("no port on the box"));
                    continue;
                }
                TPort *Start = bIn ? Other : Port, *Finish = bIn ? Port : Other;
                const FVector Along = Finish->GetComponentLocation() - Start->GetComponentLocation();
                TLine *New = Put<TLine>(Line, FTransform(Start->GetComponentLocation()), [&](TLine *Is) {
                    *Is->GetMutableSplinePointData() = {FSplinePointData(FVector::ZeroVector, Along), FSplinePointData(Along, Along)};
                    // At the most a Flux can be set to: 240,000 items and 60,000 m³ a minute.
                    if constexpr (std::is_same_v<TLine, AFGBuildableConveyorBelt>)
                    {
                        *Field<float>(Is, AFGBuildableConveyorBase::StaticClass(), TEXT("mSpeed")) = 480000.f;
                        Join(Is, Start, Finish);
                    }
                    else
                        *Field<float>(Is, AFGBuildablePipeline::StaticClass(), TEXT("mFlowLimit")) = 1000.f;
                });
                if constexpr (std::is_same_v<TLine, AFGBuildablePipeline>)
                    Join(New, Start, Finish); // a pipe has its ends once it stands
                All->Add({New, Holds->IsA<ACargo>() ? CastChecked<ACargo>(Holds)->GetInventory() : CastChecked<AFGBuildableStorage>(Holds)->GetStorageInventory()});
            }
            const TSharedRef<double> Moved = MakeShared<double>(0.);
            UClass *Item = Goods(R);
            UFGInventoryComponent *Own = Platform->GetInventory();
            const auto Turn = [=] {
                // Into the platform: count and take out what came. Out of it: the same at the far ends.
                const auto Take = [&](UFGInventoryComponent *Of) {
                    *Moved += Of->GetNumItems(Item);
                    Of->Empty();
                };
                for (const FLine &Each : *All)
                    if (UFGInventoryComponent *Far = Each.Far.Get())
                        bIn ? Fill(Far, Item) : Take(Far);
                bIn ? Take(Own) : Fill(Own, Item);
            };
            FTimerHandle Every;
            Store->GetWorldTimerManager().SetTimer(Every, FTimerDelegate::CreateWeakLambda(Platform, Turn), .01f, true);
            Later(10.f, [=] {
                const double Before = *Moved, Since = Now();
                Later(10.f, [=]() mutable {
                    const double Rate = (*Moved - Before) / (Now() - Since) * 60. / Unit, Want = All->Num() && (*All)[0].Is.IsValid() ? RateOf((*All)[0].Is.Get()) * All->Num() : -1.;
                    Check(FString(Name) + (bIn ? TEXT(" in") : TEXT(" out")), Want > 0. && Rate > Want * .95, FString::Printf(TEXT("%.0f a minute of %.0f over %d %s"), Rate, Want, All->Num(), *GetNameSafe(Line)));
                    Store->GetWorldTimerManager().ClearTimer(Every);
                });
            });
        }
    }

    /** What a Hypermonitors sensor on Target has read, as text. */
    static FString Read(const AFGBuildable *Target)
    {
        for (TActorIterator<AFGBuildable> It(Store->GetWorld()); It; ++It)
            if (It->GetClass()->GetName() == TEXT("HypermonitorsMonitor"))
                if (const auto *On = FindFProperty<FObjectProperty>(It->GetClass(), TEXT("Target")); On && On->GetObjectPropertyValue_InContainer(*It) == Target)
                {
                    FString Out;
                    const auto *Reading = FindFProperty<FStructProperty>(It->GetClass(), TEXT("Reading"));
                    Reading->ExportTextItem_InContainer(Out, *It, nullptr, *It, PPF_None);
                    return Out;
                }
        return TEXT("no sensor");
    }

    static void Others(bool bLoaded)
    {
        if (Has(TEXT("Hypermonitors")))
        {
            UClass *Sensor = FindObject<UClass>(nullptr, TEXT("/Script/Hypermonitors.HypermonitorsMonitor"));
            const TArray<AFGBuildable *> On = {Named(TEXT("Mk3")).Stations[0].Get(), PlatformsOf(Named(TEXT("Mk3")).Stations[0].Get())[0], PlatformsOf(Named(TEXT("fluid")).Stations[0].Get())[0]};
            for (AFGBuildable *Target : bLoaded ? TArray<AFGBuildable *>() : On)
                Put<AFGBuildable>(Sensor, FTransform(Target->GetActorLocation() + FVector(0, 0, 3000)), [&](AFGBuildable *New) {
                    FindFProperty<FObjectProperty>(Sensor, TEXT("Target"))->SetObjectPropertyValue_InContainer(New, Target);
                });
            Endings.Add([bLoaded] {
                const FRig &R = Named(TEXT("Mk3"));
                const TCHAR *Max = bLoaded && Has(TEXT("Hypertweaks")) ? TEXT("Max=33600.") : TEXT("Max=16800."); // 84 slots of 200, which Hypertweaks' ending doubles in the save
                const FString Station = Read(R.Stations[0].Get()), Platform = Read(PlatformsOf(R.Stations[0].Get())[0]), Fluid = Read(PlatformsOf(Named(TEXT("fluid")).Stations[0].Get())[0]);
                Check(TEXT("Hypermonitors on a station"), Station.Contains(TEXT("Mk3|0")) && Station.Contains(TEXT("Kind=Flow")) && Station.Contains(TEXT("Desc_IronPlate")), Station);
                Check(TEXT("Hypermonitors on a platform"), Platform.Contains(TEXT("Mk3|0")) && Platform.Contains(TEXT("Desc_IronPlate")) && Platform.Contains(Max), Platform);
                Check(TEXT("Hypermonitors on a fluid platform"), Fluid.Contains(TEXT("fluid|0")) && Fluid.Contains(TEXT("Desc_Water")), Fluid);
            });
            if (!bLoaded)
            {
                // A desk with a wall behind it: a screen above it on that wall, and one standing right behind another desk.
                const FVector At(20000, -270000, Sky), Second(30000, -270000, Sky);
                AFGBuildable *Under = Put<AFGBuildable>(Vanilla(TEXT("Factory/StorageContainerMk2/Build_StorageContainerMk2")), FTransform(Second - FVector(0, 0, 800))); // a floor to aim at
                AFGBuildable *Desk = Put<AFGBuildable>(Load(TEXT("Build_HyperTrainConsole")), FTransform(At));
                AFGBuildable *Wall = Put<AFGBuildable>(Vanilla(TEXT("Factory/StorageContainerMk2/Build_StorageContainerMk2")), FTransform(At + FVector(-900, 0, 0)));
                Put<AFGBuildable>(Load(TEXT("Build_HyperTrainConsole")), FTransform(Second));
                Later(3.f, [=] {
                    UWorld *In = Store->GetWorld();
                    FHitResult Hit;
                    const FVector Eye = At + FVector(1000, 0, 350);
                    const bool bWall = In->LineTraceSingleByChannel(Hit, Eye, Eye - FVector(3000, 0, 0), ECC_Visibility) && Hit.GetActor() == Wall;
                    FString Why, WhyStanding;
                    const bool bAbove = bWall && MayPlace(Hit, Why);
                    FHitResult Floor(Under, Under->FindComponentByClass<UPrimitiveComponent>(), Second + FVector(-75, 0, 0), FVector::UpVector);
                    Floor.bBlockingHit = true;
                    Check(TEXT("Hypermonitors screen above the console"), bAbove && Desk, FString::Printf(TEXT("wall found %d, %.0f cm behind the desk's middle %s"), bWall, At.X - Hit.ImpactPoint.X, *Why));
                    Check(TEXT("Hypermonitors screen behind the console"), MayPlace(Floor, WhyStanding), WhyStanding);
                });
            }
        }
        if (Has(TEXT("Hyperbelt")) && !bLoaded)
            Lines<AFGBuildableConveyorBelt, UFGFactoryConnectionComponent>(
                TEXT("belts"), From(TEXT("/Hyperbelt"), TEXT("Build_HyperbeltMk7")), Vanilla(TEXT("Factory/StorageContainerMk1/Build_StorageContainerMk1")),
                [](const UFGFactoryConnectionComponent *Port, bool bIn) { return Port->GetDirection() == (bIn ? EFactoryConnectionDirection::FCD_INPUT : EFactoryConnectionDirection::FCD_OUTPUT); },
                [](AFGBuildableConveyorBelt *Belt) { return double(Belt->GetSpeed()) / 2.; }, 1.);
        if (Has(TEXT("Hyperpipes")) && !bLoaded)
            Lines<AFGBuildablePipeline, UFGPipeConnectionComponent>(
                TEXT("pipes"), From(TEXT("/Hyperpipes"), TEXT("Build_HyperpipeMk7")), Load(TEXT("Build_HyperFluidPlatformFlux")),
                [](const UFGPipeConnectionComponent *Port, bool bIn) { return Port->GetPipeConnectionType() == (bIn ? EPipeConnectionType::PCT_CONSUMER : EPipeConnectionType::PCT_PRODUCER); },
                [](AFGBuildablePipeline *Pipe) { return double(Pipe->GetFlowLimit()) * 60.; }, 1000.);
        if (Has(TEXT("Hyperdepot")) && !bLoaded)
            Later(20.f, [] { Upload(); });
        if (Has(TEXT("Cladding")))
        {
            const FRig &R = Named(TEXT("Mk5"));
            const TArray<AFGBuildable *> On = {R.Stations[0].Get(), PlatformsOf(R.Stations[0].Get())[0], PlatformsOf(Named(TEXT("fluid")).Stations[0].Get())[0]};
            for (AFGBuildable *Each : On)
            {
                if (bLoaded)
                    continue;
                FFactoryCustomizationData Data;
                Data.SkinDesc = LoadClass<UFGFactoryCustomizationDescriptor_Skin>(nullptr, TEXT("/Cladding/SkinDesc_Oak.SkinDesc_Oak_C"));
                Data.NeedsSkinUpdate = true;
                Each->SetCustomizationData_Native(Data);
            }
            Later(10.f, [On] {
                for (const AFGBuildable *Each : On)
                {
                    int32 Painted = 0, Parts = 0, Lost = 0;
                    TInlineComponentArray<UMeshComponent *> Meshes(Each);
                    for (const UMeshComponent *Mesh : Meshes)
                        for (int32 Slot = 0; Slot < Mesh->GetNumMaterials(); ++Slot)
                        {
                            const FString Is = GetPathNameSafe(Mesh->GetMaterial(Slot)), Base = Mesh->GetMaterial(Slot) ? GetPathNameSafe(Mesh->GetMaterial(Slot)->GetBaseMaterial()) : FString();
                            const bool bWood = Is.Contains(TEXT("/Cladding/")) || Base.Contains(TEXT("/Cladding/")) || Is.Contains(TEXT("Oak"));
                            Painted += bWood;
                            if (Mesh->GetFName() == TEXT("HypertrainsParts") && Mesh->GetMaterialSlotNames()[Slot].ToString().Contains(TEXT("light")))
                                ++Parts, Lost += bWood;
                        }
                    Check(TEXT("Cladding on ") + Each->GetClass()->GetName(), const_cast<AFGBuildable *>(Each)->GetFactorySkinClass_Native() && Painted > 0 && Parts > 0 && !Lost, FString::Printf(TEXT("%d surfaces in oak, %d of %d lights lost"), Painted, Lost, Parts));
                }
            });
        }
        if (Has(TEXT("SmartTrains")))
        {
            if (!bLoaded)
                Smart();
            Endings.Add([] {
                const FRig &R = Named(TEXT("smart"));
                Check(TEXT("Smart Trains runs our train"), Store->IsSmart(R.Trains[0].Is.Get()) && R.Got[1] >= 19200 && !R.Trains[0].bDerailed, FString::Printf(TEXT("%.0f delivered, stops %s"), R.Got[1], *Trail(R.Trains[0])));
            });
        }
        if (Has(TEXT("Hypertweaks")))
            Endings.Add([bLoaded] {
                // Last, as every number before it counts on stacks of 200. The save keeps it, so the loaded trains run with it.
                const FRig &R = Named(TEXT("Mk6"));
                const TArray<ACargo *> Platforms = PlatformsOf(R.Stations[0].Get());
                const auto *Car = Cast<AFGFreightWagon>(R.Trains[0].Is->mConsistData.Vehicles[1]);
                if (!bLoaded)
                    Set(TEXT("Hypertweaks.StackMultiplier"), 2.f);
                Later(bLoaded ? .1f : 5.f, [=] {
                    UFGInventoryComponent *Box = Platforms[0]->GetInventory();
                    Fill(Box, Plate);
                    const int32 Each = Car->GetFreightInventory()->GetSlotSize(0, Plate), Holds = Box->GetNumItems(Plate);
                    Check(TEXT("Hypertweaks stacks"), Each == 400 && Holds == 144 * 400, FString::Printf(TEXT("%d plates a slot in the freight car, the platform holds %d"), Each, Holds));
                    if (bLoaded)
                    {
                        const int32 Aboard = R.Trains[0].FirstLoad;
                        Check(TEXT("Hypertweaks load"), Aboard == 96 * 2 * 400, FString::Printf(TEXT("%d aboard"), Aboard));
                    }
                });
            });
        UE_LOG(LogHypertrains, Display, TEXT("Self-test: other mods here: %s"), *FString::JoinBy(TArray<const TCHAR *>{TEXT("Hypermonitors"), TEXT("Hyperdepot"), TEXT("Hyperbelt"), TEXT("Hyperpipes"), TEXT("Hypertweaks"), TEXT("Cladding"), TEXT("SmartTrains"), TEXT("AutoTrains")}, TEXT(" "), [](const TCHAR *Mod) { return Has(Mod) ? FString(Mod) : FString(TEXT("-")); }));
    }
    static void Join(AFGBuildableConveyorBelt *Is, UFGFactoryConnectionComponent *Start, UFGFactoryConnectionComponent *Finish)
    {
        Is->GetConnection0()->SetDirection(EFactoryConnectionDirection::FCD_INPUT);
        Is->GetConnection1()->SetDirection(EFactoryConnectionDirection::FCD_OUTPUT);
        Is->GetConnection0()->SetConnection(Start);
        Is->GetConnection1()->SetConnection(Finish);
    }
    static void Join(AFGBuildablePipeline *Is, UFGPipeConnectionComponent *Start, UFGPipeConnectionComponent *Finish)
    {
        Is->GetPipeConnection0()->SetConnection(Start);
        Is->GetPipeConnection1()->SetConnection(Finish);
    }
    /** Whether the build gun would place a Hypermonitors screen there. */
    static bool MayPlace(const FHitResult &Hit, FString &Why)
    {
        FActorSpawnParameters Always;
        Always.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto *By = Store->GetWorld()->SpawnActor<AFGCharacterPlayer>(LoadClass<AFGCharacterPlayer>(nullptr, TEXT("/Game/FactoryGame/Character/Player/Char_Player.Char_Player_C")), Hit.ImpactPoint + FVector(0, 0, 3000), FRotator::ZeroRotator, Always);
        AFGHologram *H = By ? AFGHologram::SpawnHologramFromRecipe(FindObject<UClass>(nullptr, TEXT("/Script/Hypermonitors.HypermonitorsScreenRecipe")), By, Hit.ImpactPoint, By) : nullptr;
        if (!H)
        {
            Why = TEXT("no hologram");
            return false;
        }
        H->UpdateHologramPlacement(Hit);
        H->ValidatePlacementAndCost(By->GetInventory());
        TArray<TSubclassOf<UFGConstructDisqualifier>> Against;
        H->GetConstructDisqualifiers(Against);
        for (const TSubclassOf<UFGConstructDisqualifier> &Each : Against)
            if (!Each->GetName().Contains(TEXT("Unaffordable")) && !Each->GetName().Contains(TEXT("Initializing")))
                Why += Each->GetName() + TEXT(" ");
        H->Destroy();
        By->Destroy();
        return Why.IsEmpty();
    }
    /** What Smart Trains' own menus and chat commands call: a supplier, a consumer with belts behind it, and a train to manage. */
    static void Smart()
    {
        void *Library = FPlatformProcess::GetDllHandle(*FModuleManager::Get().GetModuleFilename(TEXT("SmartTrains")));
        const auto Role = reinterpret_cast<void (*)(AActor *, ACargo *, uint8, const TArray<TSubclassOf<UFGItemDescriptor>> &, const FString &)>(
            FPlatformProcess::GetDllExport(Library, TEXT("_ZN12ASTSubsystem17SetPlatformConfigEP30AFGBuildableTrainPlatformCargo7ESTRoleRK6TArrayI11FSTItemRule22TSizedDefaultAllocatorILi32EEERK7FString")));
        const auto Manage = reinterpret_cast<bool (*)(AActor *, AFGTrain *, bool, const FString &, FString &, bool)>(
            FPlatformProcess::GetDllExport(Library, TEXT("_ZN12ASTSubsystem15SetTrainManagedEP8AFGTrainbRK7FStringRS2_b")));
        AActor *Theirs = Store->SmartTrains.Get();
        Check(TEXT("Smart Trains is found"), Theirs && Role && Manage, GetNameSafe(Theirs));
        if (!Theirs || !Role || !Manage)
            return;
        FRig &R = Named(TEXT("smart"));
        AFGTrain *Train = R.Trains[0].Is.Get();
        Send(R, RouteFor(R));
        const FHypertrainsRoute *Route = Store->RouteOf(Train);
        const int32 Id = Route ? Route->Id : 0;
        ACargo *From = PlatformsOf(R.Stations[0].Get())[0], *To = PlatformsOf(R.Stations[1].Get())[0];
        // Its need is what the belts out of its platform carry.
        TInlineComponentArray<UFGFactoryConnectionComponent *> Ports(To);
        for (UFGFactoryConnectionComponent *Port : Ports)
            if (Port->GetDirection() == EFactoryConnectionDirection::FCD_OUTPUT)
            {
                const FVector Along = Port->GetForwardVector() * 1000;
                Put<AFGBuildableConveyorBelt>(Vanilla(TEXT("Factory/ConveyorBeltMk6/Build_ConveyorBeltMk6")), FTransform(Port->GetComponentLocation()), [&](AFGBuildableConveyorBelt *Belt) {
                    *Belt->GetMutableSplinePointData() = {FSplinePointData(FVector::ZeroVector, Along), FSplinePointData(Along, Along)};
                    Belt->GetConnection0()->SetDirection(EFactoryConnectionDirection::FCD_INPUT);
                    Belt->GetConnection1()->SetDirection(EFactoryConnectionDirection::FCD_OUTPUT);
                    Belt->GetConnection0()->SetConnection(Port);
                });
            }
        const FString By = TEXT("self-test");
        Role(Theirs, From, 1, {Plate}, By); // supply
        Role(Theirs, To, 2, {Plate}, By);   // demand
        FString Why;
        const bool bManaged = Manage(Theirs, Train, true, By, Why, true);
        Later(3.f, [=] {
            const bool bOff = !Store->RouteOf(Train), bRefused = !Store->Assign(Train, Id);
            const FHypertrainsTrainInfo *Shown = nullptr;
            const TArray<FHypertrainsTrainInfo> All = Store->Look();
            for (const FHypertrainsTrainInfo &Each : All)
                if (Store->TrainOf(Each.Id) == Train)
                    Shown = &Each;
            Check(TEXT("a train of Smart Trains has no Hyper route"), Id && bManaged && bOff && bRefused && Shown && Shown->bSmart, FString::Printf(TEXT("managed %d %s, off its route %d, refused a new one %d, told in the window %d"), bManaged, *Why, bOff, bRefused, Shown && Shown->bSmart));
            Store->DeleteRoute(Id);
        });
    }
    /** Hyperdepot's key, on a freight car of ours that stands still. */
    static void Upload()
    {
        UWorld *World = Store->GetWorld();
        const FRig &R = Named(TEXT("no power"));
        AActor *Car = R.Trains[0].Is->mConsistData.Vehicles[1];
        UFGInventoryComponent *Holds = Cast<AFGFreightWagon>(Car)->GetFreightInventory();
        Holds->Empty();
        Holds->AddStack(FInventoryStack(150, Plate), true);
        FActorSpawnParameters Always;
        Always.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto *Player = World->SpawnActor<AFGCharacterPlayer>(LoadClass<AFGCharacterPlayer>(nullptr, TEXT("/Game/FactoryGame/Character/Player/Char_Player.Char_Player_C")), FTransform(Car->GetActorLocation() + FVector(0, 0, 500)), Always);
        auto *Controller = World->SpawnActor<AFGPlayerController>(World->GetAuthGameMode()->PlayerControllerClass, Always);
        Controller->Possess(Player);
        AFGUnlockSubsystem::Get(World)->UnlockCentralStorageUploadSlots(5);
        Set(TEXT("Hyperdepot.UploadPercent"), 0.f);
        UClass *Class = FindObject<UClass>(nullptr, TEXT("/Script/Hyperdepot.HyperdepotRemoteCallObject"));
        UFGRemoteCallObject *Remote = Controller->GetRemoteCallObjectOfClass(Class);
        if (!Remote)
            Remote = Controller->RegisterRemoteCallObjectClass(Class);
        Later(2.f, [=] {
            struct
            {
                AActor *Target;
            } To{Car};
            Player->SetActorLocation(Car->GetActorLocation() + FVector(0, 0, 500));
            Remote->ProcessEvent(Remote->FindFunctionChecked(TEXT("Server_ToggleUpload")), &To);
            Later(4.f, [=] {
                const int32 Left = Holds->GetNumItems(Plate), In = AFGCentralStorageSubsystem::Get(Store->GetWorld())->GetNumItemsFromCentralStorage(Plate);
                Check(TEXT("Hyperdepot upload from a freight car"), !Left && In >= 150, FString::Printf(TEXT("%d left aboard, %d in the depot"), Left, In));
                Controller->UnPossess();
                Player->Destroy();
                Controller->Destroy();
            });
        });
    }

    // --- The Railcar -----------------------------------------------------------------------------------------------------

    struct FPerson
    {
        TWeakObjectPtr<AFGCharacterPlayer> Who;
        FVector Sat = FVector::ZeroVector;
    };
    static inline TArray<FPerson> People;
    static inline TWeakObjectPtr<AFGLocomotive> Spare;
    static AFGLocomotive *RailcarOf() { return Cast<AFGLocomotive>(Named(TEXT("railcar")).Trains[0].Is->GetFirstVehicle()); }
    /** 3 km of straight track with a station at each dead end, facing outwards; and a short track for one to be dismantled on. */
    static void LayRailcar()
    {
        UWorld *World = Store->GetWorld();
        FRig &R = *Rigs.Add_GetRef(MakeUnique<FRig>());
        R.Name = TEXT("railcar"), R.Cars = 0, R.TrainCount = 0;
        constexpr float Run = 300000.f;
        const FVector From(-Run / 2, -300000, Sky), East(1, 0, 0);
        Straight(R, World, From, East, Run);
        const int32 Last = R.Tracks.Num() - 1;
        for (int32 I = 0; I < Last; ++I)
            R.Tracks[I]->GetConnection(1)->AddConnection(R.Tracks[I + 1]->GetConnection(0));
        Stop(R, World, From + East * Run, East, true);
        Stop(R, World, From, -East, true);
        R.Tracks[Last]->GetConnection(1)->AddConnection(R.Tracks[Last + 1]->GetConnection(0));
        R.Tracks[0]->GetConnection(0)->AddConnection(R.Tracks[Last + 2]->GetConnection(0));
        auto *Power = R.Stations[0]->FindComponentByClass<UFGPowerConnectionComponent>();
        Power->AddHiddenConnection(R.Stations[1]->FindComponentByClass<UFGPowerConnectionComponent>());
        if (Power->GetPowerInfo())
            Power->GetPowerInfo()->SetBaseProduction(1e6);
        R.Tracks.Add(Track(World, From + FVector(0, -20000, 0), East * 10000, From + FVector(10000, -20000, 0), East * 10000, false));
    }
    static AFGLocomotive *PutRailcar(ATrack *On)
    {
        FVector At, Dir;
        const FRailroadTrackPosition Position(On, 5000, 1.f);
        On->GetWorldLocationAndDirectionAtPosition(Position, At, Dir);
        const FTransform Where(Dir.Rotation(), At);
        auto *Is = Store->GetWorld()->SpawnActorDeferred<AFGLocomotive>(Railcar, Where, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
        Is->SetTrackPosition(Position);
        Is->FinishSpawning(Where);
        return Is;
    }
    static void PutRailcars()
    {
        FRig &R = Named(TEXT("railcar"));
        AFGTrain *Train = PutRailcar(R.Tracks[0])->GetTrain();
        Train->SetTrainName(FText::FromString(TEXT("railcar|0")));
        R.Trains.AddDefaulted_GetRef().Is = Train;
        Spare = PutRailcar(R.Tracks.Last());
    }
    static int32 SeatsOf(const AActor *Car, bool bFree = false)
    {
        int32 Count = 0;
        for (TActorIterator<AHypertrainsSeat> It(Store->GetWorld()); It; ++It)
            Count += It->GetAttachParentActor() == Car && !(bFree && It->GetDriver());
        return Count;
    }
    static void RailcarParts(const FString &Name)
    {
        AFGLocomotive *Car = RailcarOf();
        const USkeletalMeshComponent *Mesh = Car->GetMesh();
        const UStaticMeshComponent *Cabin = nullptr, *Far = nullptr;
        TInlineComponentArray<UStaticMeshComponent *> Meshes(Car);
        for (const UStaticMeshComponent *Each : Meshes)
            if (Each->GetName().StartsWith(TEXT("HypertrainsParts")))
                Cabin = Each;
            else if (Each->GetName().StartsWith(TEXT("SM_Locomotive_LOD")))
                Far = Each;
        // The game only simulates a vehicle nobody is near, without its collision. As when someone comes near:
        Car->SetSimulated(false);
        const FTransform At = Car->GetActorTransform();
        FHitResult Hit;
        Store->GetWorld()->LineTraceSingleByChannel(Hit, At.TransformPosition(FVector(0, 900, 450)), At.TransformPosition(FVector(0, 0, 450)), ECC_Pawn);
        Check(Name + TEXT(" parts"), GetNameSafe(Mesh->GetSkeletalMeshAsset()) == TEXT("SK_Freight_Wagon") && Mesh->GetBoneIndex(TEXT("wheelbase_front")) >= 0 && GetNameSafe(Mesh->AnimClass).StartsWith(TEXT("BPA_Locomotive")) &&
                                         Cabin && Cabin->GetStaticMesh() && Cabin->GetStaticMesh()->GetName() == TEXT("SM_HyperRailcar") && Far && !Far->GetStaticMesh() && Hit.GetComponent() == Cabin && SeatsOf(Car) == 3,
              FString::Printf(TEXT("%s, %s, cabin %s, far off %s, from the side one hits %s, %d seats"), *GetNameSafe(Mesh->GetSkeletalMeshAsset()), *GetNameSafe(Mesh->AnimClass), *GetNameSafe(Cabin ? Cabin->GetStaticMesh() : nullptr),
                              *GetNameSafe(Far ? Far->GetStaticMesh() : nullptr), *GetNameSafe(Hit.GetComponent()), SeatsOf(Car)));
        const UObject *Movement = Car->GetRailroadVehicleMovementComponent();
        const float Kg = *Field<float>(Movement, UFGRailroadVehicleMovementComponent::StaticClass(), TEXT("mMass")), Draw = Car->GetPowerInfo() ? Car->GetPowerInfo()->GetMaximumTargetConsumption() : -1.f;
        const auto *Pull = Field<FRuntimeFloatCurve>(Movement, UFGLocomotiveMovementComponent::StaticClass(), TEXT("mTractiveEffortCurve"))->GetRichCurveConst();
        Check(Name + TEXT(" numbers"), Kg == RailcarKg && Pull->Eval(0.f) > 0.f && FMath::IsNearlyEqual(Pull->Eval(0.f), Pull->Eval(400.f), .01f) && HypertrainsKindOf(Car) == INDEX_NONE,
              FString::Printf(TEXT("%.0f kg, pull %g and %g, up to %.0f MW"), Kg, Pull->Eval(0.f), Pull->Eval(400.f), Draw));
    }
    static AFGCharacterPlayer *Person(const AActor *Near, int32 I)
    {
        UWorld *World = Store->GetWorld();
        FActorSpawnParameters Always;
        Always.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto *Who = World->SpawnActor<AFGCharacterPlayer>(LoadClass<AFGCharacterPlayer>(nullptr, TEXT("/Game/FactoryGame/Character/Player/Char_Player.Char_Player_C")),
                                                          FTransform(Near->GetActorLocation() + FVector(I * 200, 600, 300)), Always);
        World->SpawnActor<AFGPlayerController>(World->GetAuthGameMode()->PlayerControllerClass, Always)->Possess(Who);
        return Who;
    }
    static void Gone(AFGCharacterPlayer *Who)
    {
        if (AController *Controller = Who->GetController())
        {
            Controller->UnPossess();
            Controller->Destroy();
        }
        Who->Destroy();
    }
    static UClass *Asks(AFGLocomotive *Car, AFGCharacterPlayer *Who)
    {
        FUseState State;
        IFGUseableInterface::Execute_UpdateUseState(Car, Who, Car->GetActorLocation(), Car->GetMesh(), State);
        return State.GetState();
    }
    /** Looks at the car and presses Use, as the game does it. */
    static FString Use(AFGLocomotive *Car, AFGCharacterPlayer *Who)
    {
        FUseState State;
        IFGUseableInterface::Execute_UpdateUseState(Car, Who, Car->GetActorLocation(), Car->GetMesh(), State);
        const FString Text = GetNameSafe(State.GetState()) + TEXT(" '") + IFGUseableInterface::Execute_GetLookAtDecription(Car, Who, State).ToString() + TEXT("'");
        IFGUseableInterface::Execute_OnUse(Car, Who, State);
        return Text;
    }
    static FString Free(const AActor *Car, AFGCharacterPlayer *Who, bool &bFree)
    {
        const FVector At = Car->GetActorTransform().InverseTransformPosition(Who->GetActorLocation());
        const bool bIs = !Who->GetAttachParentActor() && Who->GetController() && Who->GetActorEnableCollision() && Who->GetCharacterMovement()->MovementMode != MOVE_None && At.Size() < 1500;
        bFree &= bIs;
        return FString::Printf(TEXT(" [free %d at %s]"), bIs, *At.ToCompactString());
    }
    static void RideRailcar()
    {
        RailcarParts(TEXT("railcar"));
        AFGLocomotive *Car = RailcarOf();
        FString Seen;
        bool bAsked = true;
        for (int32 I = 0; I < 5; ++I) // the fifth finds it full
        {
            FPerson &P = People.AddDefaulted_GetRef();
            P.Who = Person(Car, I);
            bAsked &= Asks(Car, P.Who.Get()) == (!I ? UFGUseState_Valid::StaticClass() : I < 4 ? UFGUseState_VehicleHasDriver::StaticClass() : UFGUseState_VehicleOccupied::StaticClass());
            Seen += FString::Printf(TEXT(" [%s"), *Use(Car, P.Who.Get()));
            P.Sat = Car->GetActorTransform().InverseTransformPosition(P.Who->GetActorLocation());
            Seen += FString::Printf(TEXT(" sits at %s]"), *P.Sat.ToCompactString());
        }
        const auto Aboard = [Car] {
            int32 Count = 0;
            for (const FPerson &P : People)
                Count += P.Who->GetAttachParentActor() && P.Who->GetActorTransform().GetRelativeTransform(Car->GetActorTransform()).GetLocation().Equals(P.Sat, 5.);
            return Count;
        };
        // What a player needs to see the driver sit, and to look around and get out as a passenger.
        int32 Keyed = 0;
        for (TActorIterator<AHypertrainsSeat> It(Store->GetWorld()); It; ++It)
            Keyed += It->GetAttachParentActor() == Car && It->GetDriverSeatAnimation() && *Field<TObjectPtr<UInputMappingContext>>(*It, AFGDriveablePawn::StaticClass(), TEXT("mMappingContext")) &&
                     *Field<TObjectPtr<UInputAction>>(*It, AHypertrainsSeat::StaticClass(), TEXT("LookAction"));
        Check(TEXT("railcar keys and poses"), Keyed == 3 && Car->IsDriverVisible() && Car->GetDriverSeatAnimation(), FString::Printf(TEXT("%d of 3 seats, driver %s and %s"), Keyed, Car->IsDriverVisible() ? TEXT("seen") : TEXT("hidden"), *GetNameSafe(Car->GetDriverSeatAnimation())));
        Check(TEXT("railcar seats four"), bAsked && Aboard() == 4 && Car->GetDriver() == People[0].Who.Get() && !SeatsOf(Car, true) && People[0].Sat.Equals(FVector(297, 105, 480), 5.) && People[3].Sat.Equals(FVector(-103, -105, 480), 5.), Seen);
        FRig &R = Named(TEXT("railcar"));
        AFGTrain *Train = R.Trains[0].Is.Get();
        TArray<FTimeTableStop> Stops;
        for (const auto &Station : R.Stations)
        {
            FTimeTableStop &Each = Stops.AddDefaulted_GetRef();
            Each.Station = Station->GetStationIdentifier();
            Each.DockingRuleSet.DockForDuration = 5.f;
        }
        (Train->HasTimeTable() ? Train->GetTimeTable() : Train->NewTimeTable())->SetStops(Stops);
        Train->SetSelfDrivingEnabled(true);
        Later(200.f, [&R, Car, Train, Aboard] {
            Check(TEXT("railcar turns itself round"), R.Trains[0].Visits.Num() >= 3 && !R.Trains[0].bDerailed && R.Trains[0].Top > 200., State(R.Trains[0]));
            Check(TEXT("railcar keeps everyone in their seat"), Aboard() == 4, FString::Printf(TEXT("%d of 4"), Aboard()));
            bool bFree = true;
            FString Where;
            TArray<AFGDriveablePawn *> From = {Car};
            for (TActorIterator<AHypertrainsSeat> It(Store->GetWorld()); It; ++It)
                if (It->GetAttachParentActor() == Car)
                    From.Add(*It);
            for (AFGDriveablePawn *Each : From)
            {
                AFGCharacterPlayer *Who = Each->GetDriver();
                bFree &= Who && Each->DriverLeave(false);
                if (Who)
                    Where += Free(Car, Who, bFree);
            }
            Check(TEXT("railcar lets everyone out beside it"), bFree && From.Num() == 4 && !Car->GetDriver(), Where);
            // Two get in and leave the game. The next two get their seats, and are still there in the save.
            const auto Who = [](int32 I) { return People[I].Who.Get(); };
            for (int32 I = 0; I < 2; ++I)
                Use(Car, Who(I));
            const bool bSat = Car->GetDriver() == Who(0) && Who(1)->GetAttachParentActor();
            for (int32 I = 0; I < 2; ++I)
                if (const AFGDriveablePawn *In = Who(I)->GetDrivenVehicle(); In && In->GetController()) // whoever sits somewhere controls that
                    In->GetController()->UnPossess();
            for (int32 I = 2; I < 4; ++I)
                Use(Car, Who(I));
            Check(TEXT("railcar gives away the seats of who left the game"), bSat && Car->GetDriver() == Who(2) && Who(3)->GetAttachParentActor() && !Who(0)->GetAttachParentActor() && !Who(1)->GetAttachParentActor() && SeatsOf(Car, true) == 2,
                  FString::Printf(TEXT("sat %d, driver %s, %d seats free"), bSat, *GetNameSafe(Car->GetDriver()), SeatsOf(Car, true)));
            for (int32 I : {0, 1, 4})
                Gone(Who(I));
            People.Reset();
        });
        // Taken apart with people in it.
        Later(10.f, [] {
            AFGLocomotive *Is = Spare.Get();
            TArray<AFGCharacterPlayer *> Two = {Person(Is, 0), Person(Is, 1)};
            for (AFGCharacterPlayer *Who : Two)
                Use(Is, Who);
            const FVector Stood = Is->GetActorLocation();
            const int32 Free = SeatsOf(Is, true);
            IFGDismantleInterface::Execute_Dismantle(Is);
            Later(1.f, [Two, Stood, Free] {
                FString Where;
                int32 Out = 0;
                for (AFGCharacterPlayer *Who : Two)
                {
                    Out += IsValid(Who) && !Who->GetAttachParentActor() && FVector::Dist(Who->GetActorLocation(), Stood) < 3000;
                    Where += FString::Printf(TEXT(" %.0f cm away"), FVector::Dist(Who->GetActorLocation(), Stood));
                    Gone(Who);
                }
                Check(TEXT("railcar dismantled with people aboard"), Free == 2 && Out == 2 && !Spare.IsValid() && SeatsOf(nullptr) == 0, FString::Printf(TEXT("%d seats were free;%s; %d seats left behind"), Free, *Where, SeatsOf(nullptr)));
            });
        });
    }

    // --- After a reload --------------------------------------------------------------------------------------------------

    static void Loaded()
    {
        // The loops, from the names their stations and trains were given.
        for (TActorIterator<AStation> It(Store->GetWorld()); It; ++It)
        {
            FString Name, Number;
            if (!It->GetStationIdentifier() || !It->GetStationIdentifier()->GetStationName().ToString().Split(TEXT("|"), &Name, &Number))
                continue;
            const TUniquePtr<FRig> *Has = Rigs.FindByPredicate([&](const TUniquePtr<FRig> &R) { return R->Name == Name; });
            FRig &R = Has ? **Has : *Rigs.Add_GetRef(MakeUnique<FRig>());
            R.Name = Name;
            const int32 I = FCString::Atoi(*Number), Stops = FMath::Max(I + 1, R.Stations.Num());
            R.Stations.SetNum(Stops), R.Loads.SetNumZeroed(Stops), R.Tend.SetNumZeroed(Stops), R.Got.SetNumZeroed(Stops);
            R.Stations[I] = *It;
            const TArray<ACargo *> Platforms = PlatformsOf(*It);
            R.Loads[I] = Platforms.Num() && Platforms[0]->GetIsInLoadMode();
            R.Tend[I] = true;
            R.bFluid = Name == TEXT("fluid");
            if (UFGPowerInfoComponent *Info = !I && Name != TEXT("no power") ? It->GetPowerInfo() : nullptr)
                Info->SetBaseProduction(1e6); // not saved
        }
        for (TActorIterator<AFGTrain> It(Store->GetWorld()); It; ++It)
        {
            FString Name, Number;
            if (It->GetTrainName().ToString().Split(TEXT("|"), &Name, &Number))
                if (const TUniquePtr<FRig> *Has = Rigs.FindByPredicate([&](const TUniquePtr<FRig> &R) { return R->Name == Name; }))
                {
                    (*Has)->Trains.SetNum(FMath::Max((*Has)->Trains.Num(), FCString::Atoi(*Number) + 1));
                    (*Has)->Trains[FCString::Atoi(*Number)].Is = *It;
                }
        }
        int32 OnRoutes = 0, Vehicles = 0;
        for (const FHypertrainsRoute &Route : Store->Routes)
            OnRoutes += Route.Trains.Num();
        for (TActorIterator<AFGRailroadVehicle> It(Store->GetWorld()); It; ++It)
            Vehicles += HypertrainsPartOf(*It) != nullptr;
        Check(TEXT("loaded: loops"), Rigs.Num() == 28 && Vehicles > 50, FString::Printf(TEXT("%d loops, %d Hyper vehicles"), Rigs.Num(), Vehicles));
        Check(TEXT("loaded: routes"), Store->Routes.Num() == 23 && OnRoutes == 24, FString::Printf(TEXT("%d routes, %d trains on them"), Store->Routes.Num(), OnRoutes));
        for (int32 Tier = 0; Tier < HypertrainsTiers; ++Tier)
        {
            FRig &R = Named(TierRows[Tier].Suffix);
            R.Tier = Tier;
            Sizes(R);
        }
        const FHypertrainsRoute *Route = Store->RouteOf(Named(TEXT("lowest")).Trains[0].Is.Get()), *Changed = Store->RouteOf(Named(TEXT("window")).Trains[0].Is.Get()), *Wait = Store->RouteOf(Named(TEXT("wait")).Trains[0].Is.Get());
        Check(TEXT("loaded: rules"), Route && Route->Name == TEXT("lowest") && Route->Order == EHypertrainsOrder::LowestStock && Route->Stops.Num() == 4 && Route->Stops[2].Keep == 20000 && Changed && Changed->Stops.Num() == 2 && Changed->Stops[1].Rules.DockForDuration == 33.f &&
                                         Wait && Wait->MinLoad == 100 && Wait->LongestWait == 40,
              FString::Printf(TEXT("'%s', %d stops, target %d; changed in the window: %d stops"), Route ? *Route->Name : TEXT("none"), Route ? Route->Stops.Num() : -1, Route && Route->Stops.IsValidIndex(2) ? Route->Stops[2].Keep : -1, Changed ? Changed->Stops.Num() : -1));
        int32 Desks = 0;
        for (TActorIterator<AHypertrainsConsole> It(Store->GetWorld()); It; ++It)
            ++Desks;
        Check(TEXT("loaded: console"), Desks == (Has(TEXT("Hypermonitors")) ? 3 : 1), FString::Printf(TEXT("%d"), Desks));
        Check(TEXT("loaded: no collisions setting"), bNoCollisions, TEXT("still on"));
        Others(true);
        RailcarParts(TEXT("loaded: railcar"));
        if (const AFGLocomotive *Car = RailcarOf())
        {
            FString Where;
            for (TActorIterator<AHypertrainsSeat> It(Store->GetWorld()); It; ++It)
                if (It->GetDriver())
                    Where += TEXT(" passenger at ") + Car->GetActorTransform().InverseTransformPosition(It->GetDriver()->GetActorLocation()).ToCompactString();
            Check(TEXT("loaded: railcar has its people"), Car->GetDriver() && Car->GetDriver()->GetAttachParentActor() && SeatsOf(Car, true) == 2 && Where.Contains(TEXT("X=297")), FString::Printf(TEXT("driver %s,%s"), *GetNameSafe(Car->GetDriver()), *Where));
        }
        Later(150.f, [] {
            const FTrain &Train = Named(TEXT("railcar")).Trains[0];
            Check(TEXT("loaded: railcar shuttles"), Train.Visits.Num() >= 2 && !Train.bDerailed, State(Train));
        });
        // Those that were waiting for stock have room again, as every stop is tended now.
        Later(200.f, [] {
            for (const TCHAR *Name : {TEXT("Mk1"), TEXT("Mk2"), TEXT("Mk3"), TEXT("Mk4"), TEXT("Mk5"), TEXT("Mk6"), TEXT("Flux"), TEXT("fluid"), TEXT("mixed"), TEXT("vanilla"), TEXT("turns"), TEXT("lowest"), TEXT("stocked"), TEXT("load"), TEXT("wait"), TEXT("pool"),
                                      TEXT("built over"), TEXT("on its way"), TEXT("window")})
            {
                const FRig &R = Named(Name);
                double All = 0.;
                for (const double Each : R.Got)
                    All += Each;
                Check(FString(TEXT("loaded: ")) + Name, All > 0. && !R.Trains[0].bDerailed, FString::Printf(TEXT("%.0f delivered, stops %s"), All, *Trail(R.Trains[0])));
            }
            Monitors(Named(TEXT("Mk3")));
            for (const TFunction<void()> &Each : Endings)
                Each();
            Later(6.f, [] { UE_LOG(LogHypertrains, Display, TEXT("SELFTEST loaded")); }); // some endings take a few seconds
        });
    }

    static void Start(AHypertrainsSubsystem *Subsystem)
    {
        Store = Subsystem;
        Rigs.Reset();
        Endings.Reset();
        NextY = -250000.f;
        Later(15.f, [] {
            Plate = LoadClass<UFGItemDescriptor>(nullptr, TEXT("/Game/FactoryGame/Resource/Parts/IronPlate/Desc_IronPlate.Desc_IronPlate_C"));
            Water = LoadClass<UFGItemDescriptor>(nullptr, TEXT("/Game/FactoryGame/Resource/RawResources/Water/Desc_Water.Desc_Water_C"));
            Began = Store->GetWorld()->GetTimeSeconds();
            Store->Routes.Num() ? Loaded() : Build();
            Store->GetWorldTimerManager().SetTimer(Timer, FTimerDelegate::CreateWeakLambda(Store.Get(), [] { Poll(); }), .05f, true);
        });
    }
};
void HypertrainsSelfTest(AHypertrainsSubsystem *Subsystem) { FHypertrainsSelfTest::Start(Subsystem); }
