// The Railcar: the game's locomotive on the freight car's frame, with our cabin on it, three more seats, and a way to turn round where it stands, as
// the autopilot never drives backwards. Its numbers are set in Hypertrains.cpp. Design: docs/railcar.md.
#include "HypertrainsRailcar.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "EnhancedInputComponent.h"
#include "FGCharacterPlayer.h"
#include "FGGameUserSettings.h"
#include "FGLocomotive.h"
#include "FGTrain.h"
#include "FGUseableInterface.h"
#include "GameFramework/SpringArmComponent.h"
#include "HypertrainsTiers.h"
#include "InputActionValue.h"
#include "Particles/ParticleSystemComponent.h"
#include "Patching/NativeHookManager.h"

namespace
{
using namespace HypertrainsGame;
// Where whoever sits there has their middle, for scripts/railcar.py's chairs and the Factory Cart's way of sitting.
const FVector DriversSeat(297, 105, 480), Seats[] = {{297, -105, 480}, {-103, 105, 480}, {-103, -105, 480}};
const FVector ViewFrom(0, 0, 878.7); // the locomotive's own view: from above its middle, 15 m back

/** Beside the car where there is ground, or on its roof. The game's own way puts whoever finds no room, or leaves a pawn that isn't a vehicle, at the middle of the map. */
void PutBeside(AFGCharacterPlayer *Who, const AActor *Car, const FVector &Seat)
{
    const FRotator Facing(0, Car->GetActorRotation().Yaw, 0); // upright, also when the car lies on its side
    const FTransform At(Facing, Car->GetActorLocation());
    const float Side = FMath::Sign(Seat.Y) * 400;
    const FVector Own = At.TransformPosition(FVector(Seat.X, Side, 350)), Other = At.TransformPosition(FVector(Seat.X, -Side, 350)), Roof = At.TransformPosition(FVector(Seat.X, Seat.Y, 850));
    FCollisionQueryParams Not(NAME_None, false, Car);
    Not.AddIgnoredActor(Who);
    const auto Stands = [&](const FVector &There) {
        return Car->GetWorld()->LineTraceTestByChannel(There, There - FVector(0, 0, 1000), ECC_Pawn, Not) && Who->TeleportTo(There, Facing);
    };
    if (!Stands(Own) && !Stands(Other) && !Who->TeleportTo(Roof, Facing))
        Who->SetActorLocation(Roof, false, nullptr, ETeleportType::TeleportPhysics);
}
} // namespace

// --- Seats -------------------------------------------------------------------------------------------------------------

AHypertrainsSeat::AHypertrainsSeat()
{
    PrimaryActorTick.bCanEverTick = true;
    bReplicates = bAlwaysRelevant = true;
    mIsDriverVisible = true;
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Seat"));
    Arm = CreateDefaultSubobject<USpringArmComponent>(TEXT("Arm"));
    Arm->SetupAttachment(RootComponent);
    Arm->TargetArmLength = 1500.f;
    Arm->bDoCollisionTest = Arm->bInheritPitch = Arm->bInheritRoll = false;
    View = CreateDefaultSubobject<UCameraComponent>(TEXT("View"));
    View->SetupAttachment(Arm);
    View->SetRelativeRotation(FRotator(-4.58, 0, 0));
}
void AHypertrainsSeat::Setup(UInputMappingContext *Keys, UInputAction *Look, UAnimSequence *Pose)
{
    auto *Seat = GetMutableDefault<AHypertrainsSeat>();
    Seat->mMappingContext = Keys;
    Seat->LookAction = Look;
    Seat->mDriverSeatAnimation = Pose;
}
void AHypertrainsSeat::PreInitializeComponents()
{
    // A class of C++ doesn't hand on what its defaults were given after startup.
    const auto *From = GetDefault<AHypertrainsSeat>();
    mMappingContext = From->mMappingContext;
    LookAction = From->LookAction;
    mDriverSeatAnimation = From->mDriverSeatAnimation;
    Super::PreInitializeComponents();
}
void AHypertrainsSeat::PutIn(AFGLocomotive *Car)
{
    AHypertrainsSeat *Mine[UE_ARRAY_COUNT(Seats)] = {}; // from the save, maybe with someone in them already
    for (TActorIterator<AHypertrainsSeat> It(Car->GetWorld()); It; ++It)
        if (It->Of == Car && It->Place >= 0 && It->Place < UE_ARRAY_COUNT(Seats))
            Mine[It->Place] = *It;
    FActorSpawnParameters Always;
    Always.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    for (int32 Place = 0; Place < UE_ARRAY_COUNT(Seats); ++Place)
        if (AHypertrainsSeat *Seat = Mine[Place] ? Mine[Place] : Car->GetWorld()->SpawnActor<AHypertrainsSeat>(StaticClass(), Car->GetActorTransform(), Always))
        {
            Seat->Of = Car;
            Seat->Place = Place;
            Seat->AttachToActor(Car, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
            Seat->SetActorRelativeLocation(Seats[Place]);
            Car->OnDestroyed.AddUniqueDynamic(Seat, &AHypertrainsSeat::CarGone);
        }
}
AHypertrainsSeat *AHypertrainsSeat::FreeIn(const AFGLocomotive *Car)
{
    for (TActorIterator<AHypertrainsSeat> It(Car->GetWorld()); It; ++It)
        if (It->GetAttachParentActor() == Car && !It->HasActiveDriver()) // someone who left the game keeps the seat only until it is asked for
            return *It;
    return nullptr;
}
void AHypertrainsSeat::CarGone(AActor *)
{
    if (GetDriver())
        DriverLeave();
    Destroy();
}
bool AHypertrainsSeat::DriverLeave(bool bKeepDriving)
{
    AFGCharacterPlayer *Who = GetDriver();
    const AActor *Car = GetAttachParentActor();
    if (!Super::DriverLeave(bKeepDriving))
        return false;
    if (Who && Car)
        PutBeside(Who, Car, Car->GetActorTransform().InverseTransformPosition(GetActorLocation()));
    return true;
}
void AHypertrainsSeat::AddInputBindings(UInputComponent *Into)
{
    Super::AddInputBindings(Into);
    if (auto *Keys = Cast<UEnhancedInputComponent>(Into); Keys && LookAction)
        Keys->BindAction(LookAction, ETriggerEvent::Triggered, this, &AHypertrainsSeat::LookAround);
}
void AHypertrainsSeat::LookAround(const FInputActionValue &Value)
{
    const FVector2D By = Value.Get<FVector2D>();
    const UFGGameUserSettings *Settings = UFGGameUserSettings::GetFGGameUserSettings();
    const FVariant Invert = Settings ? Settings->GetOptionValue(TEXT("FG.InvertLookY")) : FVariant();
    const bool bInvert = (Invert.GetType() == EVariantTypes::Bool && Invert.GetValue<bool>()) || (Invert.GetType() == EVariantTypes::Int32 && Invert.GetValue<int32>());
    Turned.Yaw = FRotator::NormalizeAxis(Turned.Yaw + By.X);
    Turned.Pitch = FMath::Clamp(Turned.Pitch + (bInvert ? -By.Y : By.Y), -89., 89.);
}
void AHypertrainsSeat::Tick(float Dt)
{
    Super::Tick(Dt);
    const AActor *Car = GetAttachParentActor();
    if (!Car && HasAuthority()) // saved, but its car is gone
        CarGone(nullptr);
    if (!Car || !IsLocallyControlled())
        return;
    Arm->SetWorldLocation(Car->GetActorTransform().TransformPosition(ViewFrom));
    Arm->SetRelativeRotation(Turned);
}

// --- The car -----------------------------------------------------------------------------------------------------------

void HypertrainsGame::TurnRound(AFGTrain &Train)
{
    auto *Car = Cast<AFGLocomotive>(Train.GetFirstVehicle());
    if (!Car || Train.mConsistData.Vehicles.Num() != 1)
        return;
    const FRailroadTrackPosition Now = Car->GetTrackPosition(), To(Now.Track.Get(), Now.Offset, -Now.Forward);
    if (!Now.Track.IsValid())
        return;
    FVector Where, Dir;
    To.GetWorldLocationAndDirection(Where, Dir);
    if (Dir.Dot(Car->GetActorForwardVector()) > 0) // whichever way that function points
        Dir = -Dir;
    Car->SetTrackPosition(To);
    Car->SetActorRotation(Dir.Rotation(), ETeleportType::TeleportPhysics);
    Train.mSimulationData.Velocity = 0;
    Train.mAtcData.ClearPath();
    Train.RebuildConsist_Server();
}
bool HypertrainsGame::NeedsTurn(const AFGTrain &Train)
{
    return Train.mConsistData.Vehicles.Num() == 1 && IsRailcar(Train.mConsistData.Vehicles[0]) && Train.IsSelfDrivingEnabled() && !Train.IsDocked() && !Train.IsDerailed() &&
           FMath::Abs(Train.mSimulationData.Velocity) < 1.f && (Train.GetSelfDrivingError() == ESelfDrivingLocomotiveError::SDLE_StationUnreachable || Train.GetSelfDrivingError() == ESelfDrivingLocomotiveError::SDLE_StationUnreachableWithSignals);
}

void HypertrainsGame::HookRailcar()
{
    const auto *Sample = GetDefault<AFGLocomotive>();
    SUBSCRIBE_METHOD_VIRTUAL_AFTER(AFGLocomotive::BeginPlay, Sample, [](AFGLocomotive *Car) {
        if (!IsRailcar(Car))
            return;
        // What the locomotive wears that doesn't fit: its far-off stand-in, and the smoke of an engine this one doesn't have.
        TInlineComponentArray<UStaticMeshComponent *> Meshes(Car);
        for (UStaticMeshComponent *Mesh : Meshes)
            if (Mesh->GetName().StartsWith(TEXT("SM_Locomotive_LOD")))
                Mesh->SetStaticMesh(nullptr);
        TInlineComponentArray<UParticleSystemComponent *> Smoke(Car);
        for (UParticleSystemComponent *Each : Smoke)
            Each->SetTemplate(nullptr);
        if (Car->HasAuthority())
            AHypertrainsSeat::PutIn(Car);
    });
    // The game hides a locomotive's driver, and sits them at a socket of the vehicle's mesh, which the freight car's hasn't got. Set on each car, as
    // one doesn't take these two from its class.
    SUBSCRIBE_METHOD_VIRTUAL(AFGDriveablePawn::AttachDriver, Sample, [](auto &Scope, AFGDriveablePawn *Car, AFGCharacterPlayer *Driver) {
        if (!Driver || !IsRailcar(Car))
            return;
        Car->mIsDriverVisible = true;
        Car->mDriverSeatAnimation = GetDefault<AHypertrainsSeat>()->mDriverSeatAnimation;
        Scope(Car, Driver);
        Driver->SetActorRelativeLocation(DriversSeat);
    });
    SUBSCRIBE_METHOD_VIRTUAL(AFGLocomotive::DriverLeave, Sample, [](auto &Scope, AFGLocomotive *Car, bool bKeepDriving) {
        AFGCharacterPlayer *Who = IsRailcar(Car) ? Car->GetDriver() : nullptr;
        if (Who && Scope(Car, bKeepDriving))
            PutBeside(Who, Car, DriversSeat);
    });
}

DEFINE_FUNCTION(UHypertrainsRailcarUse::execUpdateUseState)
{
    P_GET_OBJECT(AFGCharacterPlayer, By);
    P_GET_STRUCT_REF(FVector, At);
    P_GET_OBJECT(UPrimitiveComponent, Part);
    P_GET_STRUCT_REF(FUseState, State);
    P_FINISH;
    auto *Car = CastChecked<AFGLocomotive>(Context);
    Car->UpdateUseState_Implementation(By, At, Part, State);
    // Use takes the next free seat when someone is driving.
    if (Car->HasActiveDriver() && !Car->IsDerailed() && AHypertrainsSeat::FreeIn(Car))
        State.SetUseState(UFGUseState_VehicleHasDriver::StaticClass());
}
DEFINE_FUNCTION(UHypertrainsRailcarUse::execOnUse)
{
    P_GET_OBJECT(AFGCharacterPlayer, By);
    P_GET_STRUCT_REF(FUseState, State);
    P_FINISH;
    auto *Car = CastChecked<AFGLocomotive>(Context);
    if (!Car->HasActiveDriver() || Car->IsDerailed())
        return Car->OnUse_Implementation(By, State);
    if (AHypertrainsSeat *Seat = Car->HasAuthority() && By ? AHypertrainsSeat::FreeIn(Car) : nullptr; Seat && Seat->CanDriverEnter(By))
        Seat->DriverEnter(By);
}
DEFINE_FUNCTION(UHypertrainsRailcarUse::execDismantle)
{
    P_FINISH;
    auto *Car = CastChecked<AFGLocomotive>(Context);
    // While the car is still there to stand beside. The passengers' seats see to themselves.
    if (Car->HasAuthority() && Car->GetDriver())
        Car->DriverLeave(false);
    Car->Dismantle_Implementation();
}
void UHypertrainsRailcarUse::Lend(UClass *Car)
{
    for (const FName Name : {FName(TEXT("UpdateUseState")), FName(TEXT("OnUse")), FName(TEXT("Dismantle"))})
        Car->AddFunctionToFunctionMap(StaticClass()->FindFunctionByName(Name), Name);
}
void HypertrainsGame::DressRailcar(AFGRailroadVehicle *Car, const AFGRailroadVehicle *Wagon)
{
    // The freight car's frame and wheels, which have the locomotive's bones. Its animation stays the locomotive's: the freight car's has no brake
    // curve, which the game reads for any locomotive, and crashes.
    USkeletalMeshComponent *Mine = Car->GetMesh();
    const USkeletalMeshComponent *Theirs = Wagon->GetMesh();
    for (const TCHAR *Name : {TEXT("SkeletalMesh"), TEXT("SkinnedAsset")})
        if (const FProperty *Property = Mine && Theirs ? FindFProperty<FProperty>(USkeletalMeshComponent::StaticClass(), Name) : nullptr)
            Property->CopyCompleteValue_InContainer(Mine, Theirs);
    const auto Game = [](auto *&Out, const TCHAR *Path) {
        Out = LoadObject<std::remove_reference_t<decltype(*Out)>>(nullptr, *FString::Printf(TEXT("/Game/FactoryGame/%s.%s"), Path, *FPaths::GetCleanFilename(Path)));
        if (Out)
            Out->AddToRoot(); // the garbage collector doesn't follow class defaults
        else
            UE_LOG(LogHypertrains, Error, TEXT("The game has no %s any more"), Path);
    };
    UAnimSequence *Pose;
    UInputMappingContext *Keys;
    UInputAction *Look;
    Game(Pose, TEXT("Character/Player/Animation/ThirdPerson/CartDriving_01"));
    Game(Keys, TEXT("Inputs/Vehicles/Context/MC_Trains"));
    Game(Look, TEXT("Inputs/Player/Movement/IA_LookAxis"));
    AHypertrainsSeat::Setup(Keys, Look, Pose);
    UHypertrainsRailcarUse::Lend(Car->GetClass());
}
