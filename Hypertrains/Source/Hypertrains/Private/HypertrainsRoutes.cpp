// Routes: which stop each train goes to next, and when it leaves (docs/design.md, "Routes"). The game drives, docks and loads.
#include "Buildables/FGBuildableRailroadStation.h"
#include "Buildables/FGBuildableTrainPlatformCargo.h"
#include "EngineUtils.h"
#include "FGFreightWagon.h"
#include "FGInventoryComponent.h"
#include "FGPlayerController.h"
#include "FGRailroadSubsystem.h"
#include "FGRailroadTimeTable.h"
#include "FGTrain.h"
#include "FGTrainPlatformConnection.h"
#include "FGTrainStationIdentifier.h"
#include "Hypertrains.h"
#include "HypertrainsTiers.h"
#include "Net/UnrealNetwork.h"
#include "Resources/FGItemDescriptor.h"
#include "Subsystem/SubsystemActorManager.h"

using namespace HypertrainsGame;

// --- What is where -----------------------------------------------------------------------------------------------------

void HypertrainsGame::MoveAll(UFGInventoryComponent *From, UFGInventoryComponent *Into)
{
    FInventoryStack Stack;
    for (int32 Index = 0; From && Into && Index < From->GetSizeLinear(); ++Index)
        if (From->GetStackFromIndex(Index, Stack) && Stack.HasItems())
            if (const int32 Moved = Into->AddStack(Stack, true); Moved > 0)
                From->RemoveFromIndex(Index, Moved);
}

namespace
{
constexpr float HoldFor = 10000.f; // s; ended by the server, not by the clock

bool IsFluid(const TSubclassOf<UFGItemDescriptor> &Item)
{
    const EResourceForm Form = UFGItemDescriptor::GetForm(Item);
    return Form == EResourceForm::RF_LIQUID || Form == EResourceForm::RF_GAS;
}
/** FluidRoom: a freight car takes one fluid in place of all its slots. */
float ShareOf(const UFGInventoryComponent *Inventory, int32 FluidRoom)
{
    float Share = 0.f;
    FInventoryStack Stack;
    for (int32 Index = 0; Inventory && Index < Inventory->GetSizeLinear(); ++Index)
        if (Inventory->GetStackFromIndex(Index, Stack) && Stack.HasItems())
        {
            const TSubclassOf<UFGItemDescriptor> Item = Stack.Item.GetItemClass();
            Share += IsFluid(Item) ? float(Stack.NumItems) / FMath::Max(1, FluidRoom) : float(Stack.NumItems) / (float(FMath::Max(1, Inventory->GetSlotSize(Index, Item))) * Inventory->GetSizeLinear());
        }
    return FMath::Min(Share, 1.f);
}
/** Items, or m³ of fluid; only what the filter lets through, all of it when that is empty. */
double Count(const UFGInventoryComponent *Inventory, const TArray<TSubclassOf<UFGItemDescriptor>> &Filter = {})
{
    double Total = 0.;
    FInventoryStack Stack;
    for (int32 Index = 0; Inventory && Index < Inventory->GetSizeLinear(); ++Index)
        if (Inventory->GetStackFromIndex(Index, Stack) && Stack.HasItems() && (Filter.IsEmpty() || Filter.Contains(Stack.Item.GetItemClass())))
            Total += Stack.NumItems / (IsFluid(Stack.Item.GetItemClass()) ? 1000. : 1.);
    return Total;
}
double Aboard(const AFGTrain &Train, const TArray<TSubclassOf<UFGItemDescriptor>> &Filter = {})
{
    double Total = 0.;
    for (const AFGRailroadVehicle *Vehicle : Train.mConsistData.Vehicles)
        if (const auto *Car = Cast<AFGFreightWagon>(Vehicle))
            Total += Count(Car->GetFreightInventory(), Filter);
    return Total;
}

AFGTrainStationIdentifier *StationNow(const AFGTrain &Train) { return Train.IsDocked() && IsValid(Train.mDockedAtStation) ? Train.mDockedAtStation->GetStationIdentifier() : nullptr; }
AFGTrainStationIdentifier *StationNext(const AFGTrain &Train)
{
    const AFGRailroadTimeTable *Table = Train.GetTimeTable();
    return Table && Table->IsValidStop(Table->GetCurrentStop()) ? Table->GetStop(Table->GetCurrentStop()).Station : nullptr;
}

/** The platforms at a stop, by what they do. */
struct FPlatforms
{
    TArray<AFGBuildableTrainPlatformCargo *> Loading, Unloading;
    explicit FPlatforms(const FHypertrainsStop &Stop)
    {
        for (AFGBuildableTrainPlatformCargo *Platform : PlatformsOf(IsValid(Stop.Station) ? Stop.Station->GetStation() : nullptr))
            (Platform->GetIsInLoadMode() ? Loading : Unloading).Add(Platform);
    }
};

bool IsSame(const FTrainDockingRuleSet &A, const FTrainDockingRuleSet &B)
{
    return A.DockingDefinition == B.DockingDefinition && A.DockForDuration == B.DockForDuration && A.IsDurationAndRule == B.IsDurationAndRule &&
           A.IgnoreFullLoadUnloadIfTransferBlockedByFilters == B.IgnoreFullLoadUnloadIfTransferBlockedByFilters && A.LoadFilterDescriptors == B.LoadFilterDescriptors && A.UnloadFilterDescriptors == B.UnloadFilterDescriptors;
}

/** The rules a docked train is under, at the station: its timetable keeps the player's own. */
FTrainDockingRuleSet *RulesNow(const AFGTrain &Train)
{
    return Train.IsDocked() && IsValid(Train.mDockedAtStation) ? Field<FTrainDockingRuleSet>(Train.mDockedAtStation, AFGBuildableRailroadStation::StaticClass(), TEXT("mCurrentDockedWithRuleSet")) : nullptr;
}
void Hold(const AFGTrain &Train)
{
    if (FTrainDockingRuleSet *Rules = RulesNow(Train))
    {
        Rules->DockForDuration = HoldFor;
        Rules->IsDurationAndRule = true;
    }
}
void Release(const AFGTrain &Train)
{
    if (const FTrainDockingRuleSet *Rules = RulesNow(Train); Rules && Rules->DockForDuration >= HoldFor)
        Train.mDockedAtStation->ClearRuleSetTimeRequirement();
}
} // namespace

float HypertrainsGame::ShareOf(const AFGFreightWagon &Car) { return ::ShareOf(Car.GetFreightInventory(), Car.GetScaledFluidStackSize()); }
float HypertrainsGame::ShareOf(const AFGBuildableTrainPlatformCargo &Platform) { return ::ShareOf(Platform.GetInventory(), Platform.GetScaledFluidStackSize()); }
float HypertrainsGame::ShareOf(const AFGTrain &Train)
{
    float Total = 0.f;
    int32 Cars = 0;
    for (const AFGRailroadVehicle *Vehicle : Train.mConsistData.Vehicles)
        if (const auto *Car = Cast<AFGFreightWagon>(Vehicle))
        {
            Total += ShareOf(*Car);
            ++Cars;
        }
    return Cars ? Total / Cars : 0.f;
}

TArray<AFGBuildableTrainPlatformCargo *> HypertrainsGame::PlatformsOf(AFGBuildableRailroadStation *Station)
{
    TArray<AFGBuildableTrainPlatformCargo *> Found;
    const UFGTrainPlatformConnection *From = Station ? Station->GetStationOutputConnection() : nullptr;
    for (int32 Step = 0; From && From->GetConnectedTo() && Step < 200; ++Step)
    {
        const UFGTrainPlatformConnection *Into = From->GetConnectedTo();
        auto *Platform = Cast<AFGBuildableTrainPlatform>(Into->GetOwner());
        if (!IsValid(Platform) || Platform->IsA<AFGBuildableRailroadStation>())
            break;
        if (auto *Cargo = Cast<AFGBuildableTrainPlatformCargo>(Platform))
            Found.Add(Cargo);
        From = Platform->GetConnectionInOppositeDirection(Into);
    }
    return Found;
}
AFGBuildableRailroadStation *HypertrainsGame::StationOf(const AFGBuildableTrainPlatform *Platform)
{
    if (const auto *Station = Cast<AFGBuildableRailroadStation>(Platform))
        return const_cast<AFGBuildableRailroadStation *>(Station);
    for (const TCHAR *End : {TEXT("mPlatformConnection0"), TEXT("mPlatformConnection1")})
    {
        const auto *Start = Field<TObjectPtr<UFGTrainPlatformConnection>>(Platform, AFGBuildableTrainPlatform::StaticClass(), End);
        const UFGTrainPlatformConnection *From = Start ? Start->Get() : nullptr;
        for (int32 Step = 0; From && From->GetConnectedTo() && Step < 200; ++Step)
        {
            const UFGTrainPlatformConnection *Into = From->GetConnectedTo();
            auto *Next = Cast<AFGBuildableTrainPlatform>(Into->GetOwner());
            if (auto *Station = Cast<AFGBuildableRailroadStation>(Next))
            {
                if (Station->GetStationOutputConnection() == Into)
                    return Station;
                break; // the back of another one
            }
            From = Next ? Next->GetConnectionInOppositeDirection(Into) : nullptr;
        }
    }
    return nullptr;
}

bool HypertrainsGame::IsMixed(const AFGTrain &Train)
{
    bool bOurs = false, bMixed = false;
    float First = -1.f;
    for (const AFGRailroadVehicle *Vehicle : Train.mConsistData.Vehicles)
    {
        const UFGRailroadVehicleMovementComponent *Movement = IsValid(Vehicle) ? Vehicle->GetRailroadVehicleMovementComponent() : nullptr;
        if (!Movement)
            continue;
        bOurs |= HypertrainsPartOf(Vehicle) || IsRailcar(Vehicle);
        const float Top = Movement->GetMaxForwardSpeed();
        bMixed |= First >= 0.f && !FMath::IsNearlyEqual(First, Top);
        First = Top;
    }
    return bOurs && bMixed;
}

// --- The subsystem -----------------------------------------------------------------------------------------------------

#if WITH_DEV_AUTOMATION_TESTS
AHypertrainsSubsystem *HypertrainsWikiStore = nullptr; // Tests/HypertrainsWikiCaptureTest.cpp
#endif
AHypertrainsSubsystem *HypertrainsStore(const UObject *Context)
{
#if WITH_DEV_AUTOMATION_TESTS
    if (HypertrainsWikiStore)
        return HypertrainsWikiStore;
#endif
    UWorld *World = Context ? Context->GetWorld() : nullptr;
    auto *Manager = World ? World->GetSubsystem<USubsystemActorManager>() : nullptr;
    return Manager ? Manager->GetSubsystemActor<AHypertrainsSubsystem>() : nullptr;
}

AHypertrainsSubsystem::AHypertrainsSubsystem()
{
    ReplicationPolicy = ESubsystemReplicationPolicy::SpawnOnServer_Replicate;
    PrimaryActorTick.bCanEverTick = true;
}

void AHypertrainsSubsystem::GetLifetimeReplicatedProps(TArray<FLifetimeProperty> &OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AHypertrainsSubsystem, Routes);
}

void AHypertrainsSubsystem::BeginPlay()
{
    Super::BeginPlay();
    if (HasAuthority())
        UE_LOG(LogHypertrains, Display, TEXT("%d routes loaded"), Routes.Num());
#if HYPERTRAINS_SELFTEST
    if (HasAuthority())
        HypertrainsSelfTest(this);
#endif
}

const FHypertrainsRoute *AHypertrainsSubsystem::Find(int32 Id) const
{
    return Id ? Routes.FindByPredicate([Id](const FHypertrainsRoute &Route) { return Route.Id == Id; }) : nullptr;
}
const FHypertrainsRoute *AHypertrainsSubsystem::RouteOf(const AFGTrain *Train) const
{
    return Routes.FindByPredicate([Train](const FHypertrainsRoute &Route) { return Route.Trains.ContainsByPredicate([Train](const FHypertrainsRun &Run) { return Run.Train == Train; }); });
}
AFGTrain *AHypertrainsSubsystem::TrainOf(int32 Id) const
{
    for (TActorIterator<AFGTrain> It(GetWorld()); It; ++It)
        if (int32(It->GetUniqueID()) == Id)
            return *It;
    return nullptr;
}

int32 AHypertrainsSubsystem::SaveRoute(FHypertrainsRoute Route)
{
    constexpr int32 MaxRoutes = 1000;
    FHypertrainsRoute *Old = Routes.FindByPredicate([&](const FHypertrainsRoute &Each) { return Each.Id == Route.Id; });
    if (!HasAuthority() || (Route.Id && !Old) || (!Old && Routes.Num() >= MaxRoutes))
        return 0;
    TArray<FHypertrainsStop> Stops, Were = Old ? Old->Stops : TArray<FHypertrainsStop>();
    for (FHypertrainsStop &Stop : Route.Stops)
        if (IsValid(Stop.Station) && Stops.Num() < FHypertrainsRoute::MaxStops && !(Stops.Num() && Stops.Last().Station == Stop.Station))
        {
            // Docking rules are changed in the game's own window only, so those here are the ones that count.
            const int32 Was = Were.IndexOfByPredicate([&](const FHypertrainsStop &Each) { return Each.Station == Stop.Station; });
            Stop.Rules = Was != INDEX_NONE ? Were[Was].Rules : FTrainDockingRuleSet();
            if (Was != INDEX_NONE)
                Were.RemoveAt(Was); // a second visit has its own
            Stop.Keep = FMath::Clamp(Stop.Keep, 0, FHypertrainsRoute::MaxKeep);
            Stops.Add(Stop);
        }
    Route.Stops = MoveTemp(Stops);
    Route.Name = Route.Name.TrimStartAndEnd().Left(FHypertrainsRoute::MaxName);
    Route.Order = Route.Order == EHypertrainsOrder::LowestStock ? EHypertrainsOrder::LowestStock : EHypertrainsOrder::Turns;
    Route.MinLoad = FMath::Clamp(Route.MinLoad, 0, 100);
    Route.LongestWait = FMath::Clamp(Route.LongestWait, 0, FHypertrainsRoute::MaxWait);
    Route.Trains = Old ? MoveTemp(Old->Trains) : TArray<FHypertrainsRun>();
    Route.Version = Old ? Old->Version + 1 : 1;
    if (Old)
        *Old = MoveTemp(Route);
    else
    {
        Route.Id = ++LastId;
        Old = &Routes.Add_GetRef(MoveTemp(Route));
    }
    return Old->Id;
}

void AHypertrainsSubsystem::DeleteRoute(int32 Id)
{
    if (const FHypertrainsRoute *Route = HasAuthority() ? Find(Id) : nullptr)
    {
        for (const FHypertrainsRun &Run : Route->Trains)
            if (IsValid(Run.Train))
                Release(*Run.Train);
        Routes.RemoveAll([Id](const FHypertrainsRoute &Each) { return Each.Id == Id; });
    }
}

bool AHypertrainsSubsystem::Assign(AFGTrain *Train, int32 Id, bool bCopy)
{
    const FHypertrainsRoute *Onto = Find(Id);
    if (!HasAuthority() || !IsValid(Train) || (Id && (!Onto || IsSmart(Train))))
        return false;
    if (Onto && bCopy)
    {
        FHypertrainsRoute Copy = *Onto;
        Copy.Id = 0;
        Copy.Trains.Reset();
        // The next free number: "Iron (2)", then "Iron (3)".
        FString Name = Onto->Name;
        if (int32 Bracket; Name.EndsWith(TEXT(")")) && Name.FindLastChar(TEXT('('), Bracket) && Name.Mid(Bracket + 1, Name.Len() - Bracket - 2).IsNumeric())
            Name = Name.Left(Bracket).TrimEnd();
        for (int32 Number = 2; Number < 1000; ++Number)
        {
            Copy.Name = FString::Printf(TEXT("%s (%d)"), *Name.Left(FHypertrainsRoute::MaxName - 6), Number);
            if (!Routes.ContainsByPredicate([&](const FHypertrainsRoute &Each) { return Each.Name == Copy.Name; }))
                break;
        }
        const TArray<FHypertrainsStop> Stops = Onto->Stops;
        Id = SaveRoute(MoveTemp(Copy));
        FHypertrainsRoute *Made = Routes.FindByPredicate([Id](const FHypertrainsRoute &Each) { return Each.Id == Id; });
        if (!Id || !Made)
            return false;
        Made->Stops = Stops; // with their docking rules
    }
    for (FHypertrainsRoute &Route : Routes)
        if (Route.Id != Id)
            Route.Trains.RemoveAll([Train](const FHypertrainsRun &Run) { return Run.Train == Train; });
    FHypertrainsRoute *Route = Id ? Routes.FindByPredicate([Id](const FHypertrainsRoute &Each) { return Each.Id == Id; }) : nullptr;
    if (!Route)
    {
        Release(*Train);
        return true;
    }
    if (Route->Trains.ContainsByPredicate([Train](const FHypertrainsRun &Run) { return Run.Train == Train; }))
        return true;
    FHypertrainsRun &Run = Route->Trains.AddDefaulted_GetRef();
    Run.Train = Train;
    if (Route->Stops.IsEmpty())
        return true;
    Sync(*Route, Run);
    if (!StationNow(*Train))
        if (const int32 First = Next(*Route, Run, INDEX_NONE); First != INDEX_NONE)
            Go(Train, First);
    if (!Train->IsPlayerDriven())
        Train->SetSelfDrivingEnabled(true);
    return true;
}

void AHypertrainsSubsystem::Tell(AFGTrain *Train) const
{
    // Auto Trains plans ahead from the timetable, and asks to be told of a change.
    if (AActor *Other = AutoTrains.Get())
        if (UFunction *Changed = Other->FindFunction(TEXT("ExternalTimeTableChanged")); Changed && Changed->NumParms == 1 && Changed->ParmsSize == sizeof(AFGTrain *))
            Other->ProcessEvent(Changed, &Train);
}
void AHypertrainsSubsystem::Go(AFGTrain *Train, int32 Stop)
{
    AFGRailroadTimeTable *Table = Train->GetTimeTable();
    if (Table && Table->IsValidStop(Stop) && Table->GetCurrentStop() != Stop)
    {
        Table->SetCurrentStop(Stop);
        Tell(Train);
    }
}

bool AHypertrainsSubsystem::IsSmart(const AFGTrain *Train) const
{
    // Smart Trains rewrites the timetables of the trains it manages. Its list is read by name: an array of structs with a Train and a bManaged.
    const AActor *Other = SmartTrains.Get();
    const auto *List = Other ? FindFProperty<FArrayProperty>(Other->GetClass(), TEXT("mTrains")) : nullptr;
    const auto *Row = List ? CastField<FStructProperty>(List->Inner) : nullptr;
    const auto *Of = Row ? FindFProperty<FObjectPropertyBase>(Row->Struct, TEXT("Train")) : nullptr;
    const auto *Managed = Row ? FindFProperty<FBoolProperty>(Row->Struct, TEXT("bManaged")) : nullptr;
    if (!Of || !Managed)
        return false;
    FScriptArrayHelper_InContainer Rows(List, Other);
    for (int32 Index = 0; Index < Rows.Num(); ++Index)
        if (Of->GetObjectPropertyValue_InContainer(Rows.GetRawPtr(Index)) == Train)
            return Managed->GetPropertyValue_InContainer(Rows.GetRawPtr(Index));
    return false;
}

void AHypertrainsSubsystem::Sync(FHypertrainsRoute &Route, FHypertrainsRun &Run)
{
    AFGRailroadTimeTable *Table = Run.Train->HasTimeTable() ? Run.Train->GetTimeTable() : Run.Train->NewTimeTable();
    if (!Table || Route.Stops.IsEmpty())
        return;
    TArray<FTimeTableStop> Has;
    Table->GetStops(Has);
    bool bSame = Has.Num() == Route.Stops.Num();
    for (int32 Index = 0; bSame && Index < Has.Num(); ++Index)
        bSame = Has[Index].Station == Route.Stops[Index].Station && IsSame(Has[Index].DockingRuleSet, Route.Stops[Index].Rules);
    if (bSame)
    {
        Run.Written = Route.Version;
        return;
    }
    if (Run.Written == Route.Version && Has.Num())
    {
        // Changed in the game's own window: for every train of the route. A target stays with its station.
        TArray<FHypertrainsStop> Stops;
        for (const FTimeTableStop &Stop : Has)
            if (IsValid(Stop.Station))
            {
                const FHypertrainsStop *Was = Route.Stops.FindByPredicate([&](const FHypertrainsStop &Each) { return Each.Station == Stop.Station; });
                FHypertrainsStop &New = Stops.AddDefaulted_GetRef();
                New.Station = Stop.Station;
                New.Rules = Stop.DockingRuleSet;
                New.Keep = Was ? Was->Keep : 0;
            }
        if (Stops.Num())
        {
            Route.Stops = MoveTemp(Stops);
            Run.Written = ++Route.Version;
            return;
        }
    }
    const AFGTrainStationIdentifier *To = StationNext(*Run.Train);
    TArray<FTimeTableStop> Stops;
    for (const FHypertrainsStop &Stop : Route.Stops)
    {
        FTimeTableStop &New = Stops.AddDefaulted_GetRef();
        New.Station = Stop.Station;
        New.DockingRuleSet = Stop.Rules;
    }
    Table->SetStops(Stops);
    Run.Written = Route.Version;
    const int32 Same = Route.Stops.IndexOfByPredicate([To](const FHypertrainsStop &Stop) { return Stop.Station == To; });
    Table->SetCurrentStop(FMath::Max(0, Same));
    Tell(Run.Train);
}

float AHypertrainsSubsystem::Level(const FHypertrainsStop &Stop, const AFGTrain *Except) const
{
    const FPlatforms At(Stop);
    double Stock = 0.;
    float Share = 0.f;
    for (const AFGBuildableTrainPlatformCargo *Platform : At.Unloading)
    {
        Stock += Count(Platform->GetInventory());
        Share += ShareOf(*Platform) / At.Unloading.Num();
    }
    if (Stop.Keep <= 0)
        return Share;
    for (TActorIterator<AFGTrain> It(GetWorld()); It; ++It)
    {
        if (*It == Except || !It->IsSelfDrivingEnabled() || It->IsDerailed() || StationNext(**It) != Stop.Station)
            continue;
        // One that is held where it stands brings nothing.
        const FHypertrainsRoute *Route = RouteOf(*It);
        const FHypertrainsRun *Run = Route ? Route->Trains.FindByPredicate([&](const FHypertrainsRun &Each) { return Each.Train == *It; }) : nullptr;
        if (!Run || Run->Wait == EHypertrainsWait::None)
            Stock += Aboard(**It, Stop.Rules.UnloadFilterDescriptors);
    }
    return float(Stock / Stop.Keep);
}

int32 AHypertrainsSubsystem::Next(const FHypertrainsRoute &Route, const FHypertrainsRun &Run, int32 At) const
{
    const int32 Stops = Route.Stops.Num();
    int32 Best = INDEX_NONE;
    float Lowest = MAX_flt;
    for (int32 Step = 1; Step <= Stops; ++Step) // from the one after this, so equal stock takes turns too
    {
        const int32 Index = (At + Step) % Stops;
        const FHypertrainsStop &Stop = Route.Stops[Index];
        if (!IsValid(Stop.Station) || !IsValid(Stop.Station->GetStation()))
            continue;
        const FPlatforms Is(Stop);
        const bool bUnloads = Is.Unloading.Num() > 0, bBrings = bUnloads && Aboard(*Run.Train, Stop.Rules.UnloadFilterDescriptors) > 0.;
        const float Stock = bUnloads ? Level(Stop, Run.Train) : 0.f;
        if (Index == At)
        {
            // Stays for more only where it has something to drop off that is needed again.
            if (Stop.Keep <= 0 || !bBrings || Stock >= 1.f)
                continue;
        }
        else if (bUnloads && Stop.Keep > 0 && Stock >= 1.f)
            continue;
        if (Route.Order == EHypertrainsOrder::Turns)
            return Index;
        // Where it is needed most; to load only when there is nothing to bring anywhere, and then where most is waiting.
        float Score = 3.f;
        if (bBrings)
        {
            if (Stock >= 1.f)
                continue;
            Score = Stock;
        }
        else if (Is.Loading.Num())
        {
            float Waiting = 0.f;
            for (const AFGBuildableTrainPlatformCargo *Platform : Is.Loading)
                Waiting += ShareOf(*Platform) / Is.Loading.Num();
            Score = 2.f - Waiting;
        }
        if (Score < Lowest)
        {
            Lowest = Score;
            Best = Index;
        }
    }
    return Best;
}

void AHypertrainsSubsystem::Run(FHypertrainsRoute &Route, FHypertrainsRun &Run)
{
    AFGTrain *Train = Run.Train;
    const double Now = GetWorld()->GetTimeSeconds();
    AFGTrainStationIdentifier *Here = StationNow(*Train);
    if (!Here || !Train->IsSelfDrivingEnabled() || Train->IsDerailed())
    {
        Run.bLeaving = false;
        if (Now - Run.Seen > 30.) // or it is only docking again
            Run.Since = -1.;
        if (Run.Since < 0.)
            Run.Wait = EHypertrainsWait::None;
        return;
    }
    if (Now - Run.Seen > .2)
        Run.Docked = Now;
    Run.Seen = Now;
    if (Run.bLeaving || Now < Run.NextLook)
        return;
    Run.NextLook = Now + .25;

    // The game has moved the timetable on to the stop after this one.
    const int32 Stops = Route.Stops.Num(), Current = Train->GetTimeTable()->GetCurrentStop(), Before = (Current - 1 + Stops) % Stops;
    const auto IsHere = [&](int32 Index) { return Route.Stops.IsValidIndex(Index) && Route.Stops[Index].Station == Here; };
    const int32 At = Run.Since >= 0. && IsHere(Current) ? Current
                     : IsHere(Before)                   ? Before
                     : IsHere(Current)                  ? Current
                                                        : Route.Stops.IndexOfByPredicate([Here](const FHypertrainsStop &Stop) { return Stop.Station == Here; });
    AFGBuildableRailroadStation *Station = Train->mDockedAtStation;
    const auto Leave = [&](int32 To) {
        Go(Train, To);
        Release(*Train);
        Run.bLeaving = true;
        Run.NextLook = 0.;
        if (To == At) // docks again where it stands
            return;
        Run.Since = -1.;
        Run.Wait = EHypertrainsWait::None;
    };
    if (At == INDEX_NONE) // it was here before it had this route
    {
        if (const int32 First = Next(Route, Run, INDEX_NONE); First != INDEX_NONE)
            Leave(First);
        return;
    }
    if (Run.Since < 0.)
    {
        Run.Since = Now;
        Run.bLast = false;
        Run.Wait = EHypertrainsWait::None;
    }
    Hold(*Train);
    Go(Train, At); // stays the stop it is at until it leaves, so nothing counts on its cargo elsewhere yet

    const FTrainDockingRuleSet &Rules = Route.Stops[At].Rules;
    bool bWorking = false, bStuck = false, bLoads = false, bFull = false;
    float Room = 0.f; // of the train that what waits here would fill
    int32 Cars = 0, Docked = 0;
    for (const AFGRailroadVehicle *Vehicle : Train->mConsistData.Vehicles)
        Cars += Vehicle && Vehicle->IsA<AFGFreightWagon>();
    for (const AFGBuildableTrainPlatformCargo *Platform : PlatformsOf(Station))
    {
        const auto *Car = Cast<AFGFreightWagon>(Platform->GetDockedActor());
        if (!Car || Car->GetTrain() != Train)
            continue;
        ++Docked;
        const ETrainPlatformDockingStatus Status = Platform->GetDockingStatus();
        bStuck |= Status == ETrainPlatformDockingStatus::ETPDS_WaitForTransferCondition;
        bWorking |= Status == ETrainPlatformDockingStatus::ETPDS_WaitingToStart || Status == ETrainPlatformDockingStatus::ETPDS_Loading || Status == ETrainPlatformDockingStatus::ETPDS_Unloading ||
                    Status == ETrainPlatformDockingStatus::ETPDS_WaitingForTransfer;
        if (!Platform->GetIsInLoadMode())
            continue;
        bLoads = true;
        const UFGInventoryComponent *Holds = Platform->GetInventory();
        const float Waiting = ShareOf(*Platform);
        // In freight cars, not platforms: a tier apart they differ in size.
        const float PerCar = Platform->GetInventory()->GetSizeLinear() > 1 ? float(Holds->GetSizeLinear()) / FMath::Max(1, Car->GetFreightInventory()->GetSizeLinear())
                                                                           : float(Platform->GetScaledFluidStackSize()) / FMath::Max(1, Car->GetScaledFluidStackSize());
        Room += FMath::Min(Waiting * PerCar, 1.f - ShareOf(*Car)) / FMath::Max(1, Cars);
        bool bNoSlot = Holds->GetSizeLinear() > 1 || Waiting > .999f;
        for (int32 Index = 0; bNoSlot && Holds->GetSizeLinear() > 1 && Index < Holds->GetSizeLinear(); ++Index)
            bNoSlot = !Holds->IsIndexEmpty(Index);
        bFull |= bNoSlot && ShareOf(*Car) < .999f;
    }
    const double Stayed = Now - Run.Since;
    const bool bTimeUp = Route.LongestWait > 0 && Stayed >= Route.LongestWait;
    if (bStuck && !bWorking)
    {
        // Its own rule waits for a whole load or an empty car. The route's longest wait, or the rule's own time, ends that.
        Run.Wait = EHypertrainsWait::Load;
        if (bTimeUp || (!Rules.IsDurationAndRule && Rules.DockForDuration > 0.f && Stayed >= Rules.DockForDuration))
            if (const int32 To = Next(Route, Run, At); To != INDEX_NONE && To != At)
            {
                Leave(To);
                Train->CancelDockingSequence();
            }
        return;
    }
    if (bWorking || (Docked && Now - Run.Docked < 2.))
        return;
    if (Rules.IsDurationAndRule && Stayed < Rules.DockForDuration)
        return;
    const float Least = Route.MinLoad / 100.f - .0005f, Load = ShareOf(*Train);
    if (bLoads && Load < Least && !Run.bLast)
    {
        Run.Wait = EHypertrainsWait::Load;
        // The game loads once each time it docks. So again, once that would do, or when no more can gather here.
        if (Room > .0005f && (Load + Room >= Least || bFull || bTimeUp))
        {
            Run.bLast = bTimeUp;
            Leave(At);
            return;
        }
        if (!bTimeUp)
            return;
    }
    const int32 To = Next(Route, Run, At);
    if (To == INDEX_NONE)
    {
        Run.Wait = EHypertrainsWait::Stock;
        Run.NextLook = Now + FMath::FRandRange(.8, 1.2); // many can be held for long: not all in one tick
        return;
    }
    Leave(To);
}

void AHypertrainsSubsystem::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    HypertrainsSyncSettings(GetWorld());
    if (!HasAuthority() || !AFGRailroadSubsystem::Get(GetWorld()))
        return;
    const double Now = GetWorld()->GetTimeSeconds();
    if (Now >= NextFind)
    {
        NextFind = Now + 1.;
        for (const auto &[Path, Found] : {TPair<const TCHAR *, TWeakObjectPtr<AActor> *>(TEXT("/Script/AutoTrains.ATTrafficSubsystem"), &AutoTrains), TPair<const TCHAR *, TWeakObjectPtr<AActor> *>(TEXT("/Script/SmartTrains.STSubsystem"), &SmartTrains)})
            if (UClass *Class = Found->IsValid() ? nullptr : FindObject<UClass>(nullptr, Path))
                for (TActorIterator<AActor> It(GetWorld(), Class); It; ++It)
                    *Found = *It;
        for (FHypertrainsRoute &Route : Routes)
        {
            Route.Trains.RemoveAll([this](const FHypertrainsRun &Run) { return !IsValid(Run.Train) || IsSmart(Run.Train); });
            if (Route.Stops.RemoveAll([](const FHypertrainsStop &Stop) { return !IsValid(Stop.Station); }))
                ++Route.Version;
        }
        const auto Forget = [](auto &Map) {
            for (auto It = Map.CreateIterator(); It; ++It)
                if (!It.Key().IsValid())
                    It.RemoveCurrent();
        };
        Forget(Ahead);
        Forget(Turned);
        Forget(Flows);
        Forget(Held);
    }
    for (int32 Index = 0; Index < Routes.Num(); ++Index)
        for (FHypertrainsRun &Each : Routes[Index].Trains)
            if (IsValid(Each.Train) && Routes[Index].Stops.Num())
            {
                Sync(Routes[Index], Each);
                if (Each.Train->GetTimeTable())
                    Run(Routes[Index], Each);
            }
    if (Now < NextRun)
        return;
    NextRun = Now + .25;
    for (TActorIterator<AFGTrain> It(GetWorld()); It; ++It)
    {
        CountFlow(**It);
        if (It->GetSelfDrivingError() == ESelfDrivingLocomotiveError::SDLE_NoError || !It->IsSelfDrivingEnabled())
            Turned.Remove(*It);
        else if (NeedsTurn(**It))
            // Once, and back again if that didn't help. No more, or it would spin for a station that can't be reached at all.
            if (auto &[Last, Times] = Turned.FindOrAdd(*It, {0., 0}); !Times || (Times == 1 && Now - Last > 30.))
            {
                TurnRound(**It);
                Last = Now;
                ++Times;
            }
        float &Looks = It->mConsistData.MaxBrakeDistance;
        float &Was = Ahead.FindOrAdd(*It, -1.f);
        if (Looks == Was)
            continue;
        if (IsMixed(**It)) // the game has worked it out anew
            Looks *= 2.f;
        Was = Looks;
    }
}

EHypertrainsStatus AHypertrainsSubsystem::StatusOf(const AFGTrain &Train) const
{
    EHypertrainsWait Wait = EHypertrainsWait::None;
    if (const FHypertrainsRoute *Route = RouteOf(&Train))
        Wait = Route->Trains.FindByPredicate([&](const FHypertrainsRun &Run) { return Run.Train == &Train; })->Wait;
    const ESelfDrivingLocomotiveError Error = Train.GetSelfDrivingError();
    return Train.IsDerailed()                                            ? EHypertrainsStatus::Derailed
           : Train.IsPlayerDriven()                                      ? EHypertrainsStatus::ByPlayer
           : !Train.IsSelfDrivingEnabled()                               ? EHypertrainsStatus::Parked
           : Wait == EHypertrainsWait::Stock                             ? EHypertrainsStatus::WaitStock
           : Wait == EHypertrainsWait::Load                              ? EHypertrainsStatus::WaitLoad
           : StationNow(Train)                                           ? EHypertrainsStatus::Docked
           : Error == ESelfDrivingLocomotiveError::SDLE_NoError          ? EHypertrainsStatus::Driving
           : Error == ESelfDrivingLocomotiveError::SDLE_NoPower          ? EHypertrainsStatus::NoPower
           : Error == ESelfDrivingLocomotiveError::SDLE_LongWaitAtSignal ? EHypertrainsStatus::LongWait
           : Error == ESelfDrivingLocomotiveError::SDLE_NoTimeTable || Error == ESelfDrivingLocomotiveError::SDLE_InvalidNextStop
               ? EHypertrainsStatus::NoStops
               : EHypertrainsStatus::NoPath;
}

void AHypertrainsSubsystem::CountFlow(const AFGTrain &Train)
{
    const AFGBuildableRailroadStation *Station = Train.IsDocked() && HypertrainsPartOf(Train.mDockedAtStation) ? Train.mDockedAtStation.Get() : nullptr;
    for (const AFGRailroadVehicle *Vehicle : Train.mConsistData.Vehicles)
    {
        const auto *Car = Cast<AFGFreightWagon>(Vehicle);
        if (!Car)
            continue;
        if (!Station)
        {
            Held.Remove(Car);
            continue;
        }
        const double Now = Count(Car->GetFreightInventory());
        double &Was = Held.FindOrAdd(Car, Now);
        if (Was == Now)
            continue;
        FFlow &Flow = Flows.FindOrAdd(Station);
        Flow.Moved += FMath::Abs(Now - Was);
        Was = Now;
        FInventoryStack Stack;
        if (const int32 First = Car->GetFreightInventory()->GetFirstIndexWithItem(); First != INDEX_NONE && Car->GetFreightInventory()->GetStackFromIndex(First, Stack))
            Flow.Item = Stack.Item.GetItemClass();
    }
}

TArray<FHypertrainsTrainInfo> AHypertrainsSubsystem::Look() const
{
    TArray<FHypertrainsTrainInfo> Found;
    for (TActorIterator<AFGTrain> It(GetWorld()); It; ++It)
    {
        const AFGTrain &Train = **It;
        FHypertrainsTrainInfo &Info = Found.AddDefaulted_GetRef();
        Info.Id = int32(Train.GetUniqueID());
        Info.Name = Train.GetTrainName();
        Info.LoadPercent = uint8(FMath::RoundToInt(ShareOf(Train) * 100.f));
        Info.bSmart = IsSmart(&Train);
        AFGTrainStationIdentifier *Here = StationNow(Train);
        Info.Stop = Here ? Here : StationNext(Train);
        if (const FHypertrainsRoute *Route = RouteOf(&Train))
            Info.Route = Route->Id;
        Info.Status = StatusOf(Train);
    }
    // What needs a look first, then by name.
    const auto Rank = [](const FHypertrainsTrainInfo &Info) { return Info.Status <= EHypertrainsStatus::LongWait ? int32(Info.Status) : 100; };
    Found.Sort([&](const FHypertrainsTrainInfo &A, const FHypertrainsTrainInfo &B) {
        return Rank(A) != Rank(B) ? Rank(A) < Rank(B) : A.Name.CompareTo(B.Name) != 0 ? A.Name.CompareTo(B.Name) < 0 : A.Id < B.Id;
    });
    return Found;
}

// --- From the windows --------------------------------------------------------------------------------------------------

void UHypertrainsRemoteCallObject::GetLifetimeReplicatedProps(TArray<FLifetimeProperty> &OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UHypertrainsRemoteCallObject, mForceNetField_UHypertrainsRemoteCallObject);
}
void UHypertrainsRemoteCallObject::Server_SaveRoute_Implementation(const FHypertrainsRoute &Route)
{
    if (auto *Subsystem = HypertrainsStore(this))
        Client_Saved(Subsystem->SaveRoute(Route));
}
void UHypertrainsRemoteCallObject::Server_DeleteRoute_Implementation(int32 Id)
{
    if (auto *Subsystem = HypertrainsStore(this))
        Subsystem->DeleteRoute(Id);
}
void UHypertrainsRemoteCallObject::Server_Assign_Implementation(int32 Train, int32 Route, bool bCopy)
{
    if (auto *Subsystem = HypertrainsStore(this))
        Subsystem->Assign(Subsystem->TrainOf(Train), Route, bCopy);
}
void UHypertrainsRemoteCallObject::Server_Look_Implementation()
{
    constexpr int32 PerMessage = 100; // well under the engine's 64 KB a message
    const auto *Subsystem = HypertrainsStore(this);
    const TArray<FHypertrainsTrainInfo> All = Subsystem ? Subsystem->Look() : TArray<FHypertrainsTrainInfo>();
    for (int32 From = 0; From == 0 || From < All.Num(); From += PerMessage)
        Client_Trains(TArray<FHypertrainsTrainInfo>(All.GetData() + From, FMath::Min(PerMessage, All.Num() - From)), From == 0, From + PerMessage >= All.Num());
}
void UHypertrainsRemoteCallObject::Client_Trains_Implementation(const TArray<FHypertrainsTrainInfo> &Some, bool bFirst, bool bLast)
{
    if (bFirst)
        Coming.Reset();
    Coming.Append(Some);
    if (!bLast)
        return;
    Trains = MoveTemp(Coming);
    ++Lists;
}
void UHypertrainsRemoteCallObject::Client_Saved_Implementation(int32 Id)
{
    SavedId = Id;
    ++Saves;
}

// --- For Hypermonitors -------------------------------------------------------------------------------------------------

DEFINE_FUNCTION(UHypertrainsReadings::execGetMonitorLabel)
{
    P_GET_PROPERTY_REF(FTextProperty, Name);
    P_GET_PROPERTY_REF(FTextProperty, Route);
    P_FINISH;
    P_NATIVE_BEGIN;
    // Context is the building it was lent to.
    const AFGBuildableRailroadStation *Station = StationOf(Cast<AFGBuildableTrainPlatform>(Context));
    const AFGTrainStationIdentifier *Here = Station ? Station->GetStationIdentifier() : nullptr;
    if (Here)
        Name = Here->GetStationName();
    TArray<FString> Names;
    if (const auto *Subsystem = Here ? HypertrainsStore(Context) : nullptr)
        for (const FHypertrainsRoute &Each : Subsystem->GetRoutes())
            if (Each.Name.Len() && Each.Stops.ContainsByPredicate([Here](const FHypertrainsStop &Stop) { return Stop.Station == Here; }))
                Names.Add(Each.Name);
    Route = FText::FromString(FString::Join(Names, TEXT(", ")));
    // The train that is in, and why it is held.
    const AFGTrain *In = nullptr;
    if (Station)
        for (TActorIterator<AFGTrain> It(Station->GetWorld()); It && !In; ++It)
            if (It->IsDocked() && It->mDockedAtStation == Station)
                In = *It;
    if (const auto *Subsystem = In ? HypertrainsStore(Context) : nullptr)
    {
        const EHypertrainsStatus Status = Subsystem->StatusOf(*In);
        const FText Train = FText::Format(Status == EHypertrainsStatus::WaitLoad    ? NSLOCTEXT("Hypertrains", "MonitorLoad", "{0} waiting for a load")
                                          : Status == EHypertrainsStatus::WaitStock ? NSLOCTEXT("Hypertrains", "MonitorStock", "{0} waiting, all stops stocked")
                                                                                    : NSLOCTEXT("Hypertrains", "MonitorDocked", "{0} docked"),
                                          In->GetTrainName());
        Route = Route.IsEmpty() ? Train : FText::Format(INVTEXT("{0}, {1}"), Route, Train);
    }
    P_NATIVE_END;
}
DEFINE_FUNCTION(UHypertrainsReadings::execGetFlowReading)
{
    P_GET_PROPERTY_REF(FDoubleProperty, Moved);
    P_GET_PROPERTY_REF(FFloatProperty, Most);
    P_GET_PROPERTY_REF(FFloatProperty, Content);
    P_GET_PROPERTY_REF(FFloatProperty, MaxContent);
    P_GET_UBOOL_REF(bFluid);
    P_GET_UBOOL_REF(bOff);
    P_GET_OBJECT_REF_NO_PTR(TSubclassOf<UFGItemDescriptor>, Item);
    P_FINISH;
    P_NATIVE_BEGIN;
    auto *Station = Cast<AFGBuildableRailroadStation>(Context);
    if (const auto *Subsystem = Station ? HypertrainsStore(Context) : nullptr)
    {
        const AHypertrainsSubsystem::FFlow Flow = Subsystem->FlowAt(Station);
        Moved = Flow.Moved;
        Item = Flow.Item;
        Most = 0.f;
        bFluid = Flow.Item && IsFluid(Flow.Item);
        bOff = false;
        Content = MaxContent = 0.f;
        for (const AFGBuildableTrainPlatformCargo *Platform : PlatformsOf(Station))
        {
            const float Share = ShareOf(*Platform);
            const double Has = Count(Platform->GetInventory());
            Content += Has;
            MaxContent += Share > 0.f ? Has / Share : 0.f; // an empty one has room for anything
        }
    }
    P_NATIVE_END;
}
void UHypertrainsReadings::Lend(UClass *Building, bool bStation)
{
    for (const FName Name : {FName(TEXT("GetMonitorLabel")), FName(TEXT("GetFlowReading"))})
        if (UFunction *Function = StaticClass()->FindFunctionByName(Name); Function && !Building->FindFunctionByName(Name) && (bStation || Name == TEXT("GetMonitorLabel")))
            Building->AddFunctionToFunctionMap(Function, Name);
}
