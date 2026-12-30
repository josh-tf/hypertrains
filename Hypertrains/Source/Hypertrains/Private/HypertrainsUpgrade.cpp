// Building over: a Hyper part takes the place of the game's or another tier's, with its contents, name, neighbours and train.
#include "Buildables/FGBuildableRailroadStation.h"
#include "Buildables/FGBuildableRailroadTrack.h"
#include "Buildables/FGBuildableTrainPlatformCargo.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "FGFreightWagon.h"
#include "FGInventoryComponent.h"
#include "FGLocomotive.h"
#include "FGPowerConnectionComponent.h"
#include "FGRailroadSubsystem.h"
#include "FGTrain.h"
#include "FGTrainPlatformConnection.h"
#include "FGTrainStationIdentifier.h"
#include "HypertrainsHologram.h"
#include "HypertrainsTiers.h"
#include "Net/UnrealNetwork.h"

using namespace HypertrainsGame;

namespace
{
using FEnd = TObjectPtr<UFGTrainPlatformConnection>;
UClass *Platforms() { return AFGBuildableTrainPlatform::StaticClass(); }
UClass *Vehicles() { return AFGRailroadVehicle::StaticClass(); }
UFGTrainPlatformConnection *End(const AFGBuildableTrainPlatform *Platform, int32 Which)
{
    const FEnd *Is = Field<FEnd>(Platform, Platforms(), Which ? TEXT("mPlatformConnection1") : TEXT("mPlatformConnection0"));
    return Is ? Is->Get() : nullptr;
}

/** The same kind of part: a station over a station, solid freight over solid freight. */
bool IsSameKind(const UClass *Ours, const AActor *Theirs)
{
    const FHypertrainsPart *Part = Ours ? HypertrainsPartOf(Ours->GetDefaultObject()) : nullptr;
    return Part && IsValid(Theirs) && Theirs->GetClass() != Ours && HypertrainsKindOf(Theirs) == int32(Part->Kind);
}

UStaticMeshComponent *AddArrow(AActor *Hologram, const TCHAR *Material, const FTransform &At)
{
    auto *Arrow = NewObject<UStaticMeshComponent>(Hologram);
    Arrow->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Game/FactoryGame/Equipment/BuildGun/Mesh/Arrow.Arrow")));
    Arrow->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/FactoryGame/Equipment/BuildGun/Material/%s.%s"), Material, Material)));
    Arrow->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Arrow->SetMobility(EComponentMobility::Movable);
    Arrow->SetupAttachment(Hologram->GetRootComponent());
    Arrow->SetRelativeTransform(At);
    Arrow->RegisterComponent();
    return Arrow;
}
} // namespace

TSubclassOf<UFGConstructDisqualifier> HypertrainsGame::WhyNot(const AActor *Old)
{
    bool bBusy = false;
    if (const auto *Vehicle = Cast<AFGRailroadVehicle>(Old))
    {
        const AFGTrain *Train = Vehicle->GetTrain();
        const UFGRailroadVehicleMovementComponent *Movement = Vehicle->GetRailroadVehicleMovementComponent();
        bBusy = !Train || Train->IsPlayerDriven() || Train->GetDockingState() == ETrainDockingState::TDS_Docked || Train->IsDerailed() || !Movement || FMath::Abs(Movement->GetForwardSpeed()) > 10.f;
    }
    else if (const auto *Platform = Cast<AFGBuildableTrainPlatform>(Old))
    {
        bBusy = Platform->GetDockingStatus() != ETrainPlatformDockingStatus::ETPDS_None;
        // A station's own status says nothing while its train is in, so by what stands on its track.
        const AFGBuildableRailroadTrack *Track = Platform->GetTrackPosition().Track.Get();
        for (TActorIterator<AFGRailroadVehicle> It(Platform->GetWorld()); It && !bBusy; ++It)
            bBusy = Track && It->GetTrackPosition().Track == Track;
        // Also the station that has the train: its list still names this platform.
        const auto *Master = Field<TObjectPtr<AFGBuildableRailroadStation>>(Platform, Platforms(), TEXT("mStationDockingMaster"));
        bBusy |= Master && IsValid(*Master) && (*Master)->GetDockingStatus() != ETrainPlatformDockingStatus::ETPDS_None;
    }
    return bBusy ? TSubclassOf<UFGConstructDisqualifier>(UHypertrainsBusy::StaticClass()) : nullptr;
}

void HypertrainsGame::TakePlace(AFGBuildableTrainPlatform *Old, AFGBuildableTrainPlatform *New)
{
    // The track under it stays, and a train on it doesn't notice.
    auto *Track = Field<TObjectPtr<AFGBuildableRailroadTrack>>(Old, Platforms(), TEXT("mRailroadTrack"));
    auto *NewTrack = Field<TObjectPtr<AFGBuildableRailroadTrack>>(New, Platforms(), TEXT("mRailroadTrack"));
    if (!Track || !NewTrack)
        return;
    *NewTrack = *Track;
    *Track = nullptr;
    SetBool(New, Platforms(), TEXT("mIsOrientationReversed"), Old->IsOrientationReversed());
    for (int32 Which : {0, 1})
    {
        UFGTrainPlatformConnection *From = End(Old, Which), *To = End(New, Which);
        if (!From || !To)
            continue;
        To->SetRailroadConnectionReference(From->GetRailroadConnectionReference());
        if (const FProperty *Direction = FindFProperty<FProperty>(UFGTrainPlatformConnection::StaticClass(), TEXT("mComponentDirection")))
            Direction->CopyCompleteValue_InContainer(To, From);
        if (UFGTrainPlatformConnection *Neighbour = From->GetConnectedTo())
        {
            To->SetConnectedTo(Neighbour);
            Neighbour->SetConnectedTo(To);
            From->DetachFromConnection();
        }
    }
    // The name, and every timetable and route that goes there, hang on the identifier.
    if (auto *Station = Cast<AFGBuildableRailroadStation>(Old))
    {
        const UClass *Stations = AFGBuildableRailroadStation::StaticClass();
        auto *Was = Field<TObjectPtr<AFGTrainStationIdentifier>>(Station, Stations, TEXT("mStationIdentifier"));
        auto *Is = Field<TObjectPtr<AFGTrainStationIdentifier>>(New, Stations, TEXT("mStationIdentifier"));
        if (Was && Is && IsValid(*Was))
        {
            *Is = *Was;
            (*Is)->mStation = CastChecked<AFGBuildableRailroadStation>(New);
            *Was = nullptr;
        }
    }
}

void HypertrainsGame::TakeContents(AFGBuildableTrainPlatform *Old, AFGBuildableTrainPlatform *New)
{
    auto *From = Cast<AFGBuildableTrainPlatformCargo>(Old);
    auto *To = Cast<AFGBuildableTrainPlatformCargo>(New);
    if (From && To)
    {
        To->SetIsInLoadMode(From->GetIsInLoadMode());
        MoveAll(From->GetInventory(), To->GetInventory());
    }
    // Platforms draw from their station, and the station feeds the rail, over links that show no wire.
    auto *Power = Old->FindComponentByClass<UFGPowerConnectionComponent>();
    auto *NewPower = New->FindComponentByClass<UFGPowerConnectionComponent>();
    if (Power && NewPower)
    {
        TArray<UFGCircuitConnectionComponent *> Links;
        Power->GetHiddenConnections(Links);
        for (UFGCircuitConnectionComponent *Link : Links)
            if (IsValid(Link) && Link != NewPower && !NewPower->HasHiddenConnection(Link))
                NewPower->AddHiddenConnection(Link);
        Power->ClearHiddenConnections();
    }
}

AFGRailroadVehicle *HypertrainsGame::Replace(AFGRailroadVehicle *Old, UClass *NewClass)
{
    using FVehicle = TObjectPtr<AFGRailroadVehicle>;
    UWorld *World = Old->GetWorld();
    AFGRailroadSubsystem *Railroad = AFGRailroadSubsystem::Get(World);
    AFGTrain *Train = Old->GetTrain();
    const FTransform At = Old->GetActorTransform();
    auto *New = World->SpawnActorDeferred<AFGRailroadVehicle>(NewClass, At, Old->GetOwner(), Old->GetInstigator(), ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if (!New || !Train || !Railroad)
        return New;
    New->SetTrackPosition(Old->GetTrackPosition());
    SetBool(New, Vehicles(), TEXT("mIsOrientationReversed"), Old->IsOrientationReversed());
    const TCHAR *const Couplers[] = {TEXT("mCoupledVehicleFront"), TEXT("mCoupledVehicleBack")};
    for (const TCHAR *Name : Couplers)
    {
        FVehicle *Was = Field<FVehicle>(Old, Vehicles(), Name), *Is = Field<FVehicle>(New, Vehicles(), Name);
        if (!Was || !Is)
            continue;
        // A neighbour may stand the other way round, so either of its couplers can hold us.
        if (AFGRailroadVehicle *Neighbour = *Was)
            for (const TCHAR *Theirs : Couplers)
                if (FVehicle *Link = Field<FVehicle>(Neighbour, Vehicles(), Theirs); Link && *Link == Old)
                    *Link = New;
        *Is = *Was;
        *Was = nullptr;
    }
    using FTrain = TObjectPtr<AFGTrain>;
    Set<FTrain>(New, Vehicles(), TEXT("mTrain"), Train);
    Set<FTrain>(Old, Vehicles(), TEXT("mTrain"), nullptr);
    if (Train->FirstVehicle == Old)
        Train->FirstVehicle = New;
    if (Train->LastVehicle == Old)
        Train->LastVehicle = New;
    if (Train->mMultipleUnitMaster == Old)
        Train->mMultipleUnitMaster = Cast<AFGLocomotive>(New);
    // Begins play as part of the train, which then adds up its speed, mass and pull again.
    New->FinishSpawning(At);
    New->SetCustomizationData_Native(Old->GetCustomizationData_Native());
    // The old one needs a train of its own to be dismantled with.
    Railroad->AddRailroadVehicle(Old);
    if (auto *From = Cast<AFGFreightWagon>(Old), *To = Cast<AFGFreightWagon>(New); From && To)
    {
        MoveAll(From->GetFreightInventory(), To->GetFreightInventory());
        To->UpdateFreightCargoType();
        To->UpdateFreightPayloadMass();
    }
    return New;
}

// --- Platforms ---------------------------------------------------------------------------------------------------------

AHypertrainsPlatformHologram::AHypertrainsPlatformHologram()
{
    // As the game's own two station holograms.
    if (UClass *Track = LoadClass<UFGRecipe>(nullptr, TEXT("/Game/FactoryGame/Recipes/Buildings/Recipe_RailroadTrackIntegrated.Recipe_RailroadTrackIntegrated_C"), nullptr, LOAD_NoWarn))
        mRailroadTrackRecipe = Track;
}
void AHypertrainsPlatformHologram::GetLifetimeReplicatedProps(TArray<FLifetimeProperty> &OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AHypertrainsPlatformHologram, mUpgradeTarget);
}
void AHypertrainsPlatformHologram::BeginPlay()
{
    const bool bStation = mBuildClass && mBuildClass->IsChildOf<AFGBuildableRailroadStation>();
    mRequireSnapToPlatform = !bStation;
    Super::BeginPlay();
    if (bStation && GetNetMode() != NM_DedicatedServer)
        Arrow = AddArrow(this, TEXT("Hologram_Simple_Transparent_Input"), FTransform(FRotator(0, 180, 0), FVector(0, 0, 400), FVector(5, 3, 5)));
}
AFGBuildableTrainPlatform *AHypertrainsPlatformHologram::TargetOf(const FHitResult &Hit) const
{
    AActor *Aimed = Hit.GetActor();
    // The track in it counts as the platform.
    if (const auto *Track = Cast<AFGBuildableRailroadTrack>(Aimed); Track && Track->GetIsOwnedByPlatform())
        for (TActorIterator<AFGBuildableTrainPlatform> It(GetWorld()); It; ++It)
            if (It->GetTrackPosition().Track == Track)
            {
                Aimed = *It;
                break;
            }
    return IsSameKind(mBuildClass, Aimed) ? Cast<AFGBuildableTrainPlatform>(Aimed) : nullptr;
}
bool AHypertrainsPlatformHologram::IsValidHitResult(const FHitResult &Hit) const { return TargetOf(Hit) || Super::IsValidHitResult(Hit); }
bool AHypertrainsPlatformHologram::TryUpgrade(const FHitResult &Hit)
{
    mUpgradeTarget = TargetOf(Hit);
    if (mUpgradeTarget)
        SetActorTransform(mUpgradeTarget->GetActorTransform());
    // Its track is there already: the one that comes with a new platform is neither shown, paid for nor built.
    for (AFGHologram *Child : mChildren)
        if (Child)
            Child->SetDisabled(mUpgradeTarget != nullptr);
    return mUpgradeTarget != nullptr;
}
void AHypertrainsPlatformHologram::PostHologramPlacement(const FHitResult &Hit, bool bCallForChildren)
{
    // The game refuses a spot between platforms that are joined already, and the ones beside a part we build over always are.
    if (mUpgradeTarget)
        AFGFactoryHologram::PostHologramPlacement(Hit, bCallForChildren);
    else
        Super::PostHologramPlacement(Hit, bCallForChildren);
}
AActor *AHypertrainsPlatformHologram::GetUpgradedActor() const { return mUpgradeTarget; }
void AHypertrainsPlatformHologram::CheckValidPlacement()
{
    if (!mUpgradeTarget)
        return Super::CheckValidPlacement();
    if (const auto Why = WhyNot(mUpgradeTarget))
        AddConstructDisqualifier(Why);
}
AActor *AHypertrainsPlatformHologram::Construct(TArray<AActor *> &OutChildren, FNetConstructionID ConstructionID)
{
    if (!mUpgradeTarget)
        return Super::Construct(OutChildren, ConstructionID);
    // Without the train platform's own part, which builds and joins a new track.
    TArray<TObjectPtr<AFGHologram>> Kept = MoveTemp(mChildren);
    mChildren.Reset();
    AActor *Built = AFGFactoryHologram::Construct(OutChildren, ConstructionID);
    mChildren = MoveTemp(Kept);
    if (auto *Platform = Cast<AFGBuildableTrainPlatform>(Built); Platform && Platform->HasAuthority())
        TakeContents(mUpgradeTarget, Platform);
    return Built;
}
void AHypertrainsPlatformHologram::PreConfigureActor(AFGBuildable *Building)
{
    if (mUpgradeTarget)
        AFGFactoryHologram::PreConfigureActor(Building);
    else
        Super::PreConfigureActor(Building);
}
void AHypertrainsPlatformHologram::ConfigureActor(AFGBuildable *Building) const
{
    if (!mUpgradeTarget)
        return Super::ConfigureActor(Building);
    AFGFactoryHologram::ConfigureActor(Building);
    if (auto *Platform = Cast<AFGBuildableTrainPlatform>(Building); Platform && Platform->HasAuthority())
        TakePlace(mUpgradeTarget, Platform);
}
void AHypertrainsPlatformHologram::ConfigureComponents(AFGBuildable *Building) const
{
    if (mUpgradeTarget)
        AFGFactoryHologram::ConfigureComponents(Building);
    else
        Super::ConfigureComponents(Building);
}

// --- Vehicles ----------------------------------------------------------------------------------------------------------

AHypertrainsVehicleHologram::AHypertrainsVehicleHologram() = default;
void AHypertrainsVehicleHologram::GetLifetimeReplicatedProps(TArray<FLifetimeProperty> &OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AHypertrainsVehicleHologram, mUpgradeTarget);
}
void AHypertrainsVehicleHologram::BeginPlay()
{
    Super::BeginPlay();
    if (mBuildClass && mBuildClass->IsChildOf<AFGLocomotive>() && GetNetMode() != NM_DedicatedServer)
        Arrow = AddArrow(this, TEXT("Hologram_Input"), FTransform(FRotator::ZeroRotator, FVector(634.1, 0, 480.7), FVector(2.293, 1, 2.293)));
}
AFGRailroadVehicle *AHypertrainsVehicleHologram::TargetOf(const FHitResult &Hit) const { return IsSameKind(mBuildClass, Hit.GetActor()) ? Cast<AFGRailroadVehicle>(Hit.GetActor()) : nullptr; }
bool AHypertrainsVehicleHologram::IsValidHitResult(const FHitResult &Hit) const { return TargetOf(Hit) || Super::IsValidHitResult(Hit); }
bool AHypertrainsVehicleHologram::TryUpgrade(const FHitResult &Hit)
{
    mUpgradeTarget = TargetOf(Hit);
    if (mUpgradeTarget)
        SetActorTransform(mUpgradeTarget->GetActorTransform());
    return mUpgradeTarget != nullptr;
}
AActor *AHypertrainsVehicleHologram::GetUpgradedActor() const { return mUpgradeTarget; }
void AHypertrainsVehicleHologram::CheckValidPlacement()
{
    if (!mUpgradeTarget)
        return Super::CheckValidPlacement();
    if (const auto Why = WhyNot(mUpgradeTarget))
        AddConstructDisqualifier(Why);
}
AFGVehicle *AHypertrainsVehicleHologram::ConstructVehicle(FNetConstructionID ConstructionID) const
{
    if (!mUpgradeTarget)
        return Super::ConstructVehicle(ConstructionID);
    return Replace(mUpgradeTarget, mBuildClass);
}
