// Hypertrains: the game's locomotives, freight cars, platforms and stations in six tiers and a Flux. Routes: HypertrainsRoutes.cpp; building
// over other parts: HypertrainsUpgrade.cpp. Design: docs/design.md; the numbers behind it: research/.
#include "Hypertrains.h"
#include "HyperCosts.h"
#include "HypertrainsHologram.h"
#include "HypertrainsTiers.h"
#include "Brushes/SlateImageBrush.h"
#include "Buildables/FGBuildableRailroadStation.h"
#include "Buildables/FGBuildableTrainPlatformCargo.h"
#include "Components/StaticMeshComponent.h"
#include "Configuration/ConfigManager.h"
#include "Configuration/Properties/ConfigPropertyBool.h"
#include "Configuration/Properties/ConfigPropertySection.h"
#include "Configuration/Properties/WidgetExtension/CP_Section.h"
#include "Curves/CurveFloat.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "FGFactorySettings.h"
#include "FGFreightWagon.h"
#include "FGInventoryComponent.h"
#include "FGLocomotive.h"
#include "FGLocomotiveMovementComponent.h"
#include "FGPipeConnectionFactory.h"
#include "FGPowerInfoComponent.h"
#include "FGRailroadSubsystem.h"
#include "FGResearchTree.h"
#include "Hologram/FGGenericBuildableHologram.h"
#include "Modules/ModuleManager.h"
#include "Patching/NativeHookManager.h"
#include "Resources/FGItemDescriptor.h"
#include <atomic>

DEFINE_LOG_CATEGORY(LogHypertrains);

const FHypertrainsTier TierRows[HypertrainsTiers] = {
    // km/h, pull, brakes, freight car and platform slots, docking and power against the game's (docs/design.md, "Tiers").
    {TEXT("Mk1"), 160.f, 1.25f, 1.25f, 40, 60, 1.25f, 1.5f},
    {TEXT("Mk2"), 200.f, 1.5f, 1.5f, 48, 72, 1.5f, 2.f},
    {TEXT("Mk3"), 250.f, 2.f, 2.f, 56, 84, 2.f, 3.f},
    {TEXT("Mk4"), 300.f, 3.f, 2.5f, 64, 96, 2.5f, 4.5f},
    {TEXT("Mk5"), 375.f, 4.f, 3.f, 80, 120, 3.f, 6.5f},
    {TEXT("Mk6"), 450.f, 5.f, 4.f, 96, 144, 3.5f, 9.f},
    {TEXT("Flux"), 600.f, 8.f, 5.f, 128, 192, 4.f, 18.f},
};
const FHypertrainsKind KindRows[HypertrainsKinds] = {
    {TEXT("HyperLocomotive"), TEXT("BP_"), TEXT("Vehicle/Train/Locomotive/BP_Locomotive"), TEXT("Vehicle/Train/Locomotive/Desc_Locomotive"), true},
    {TEXT("HyperFreightCar"), TEXT("BP_"), TEXT("Vehicle/Train/Wagon/BP_FreightWagon"), TEXT("Vehicle/Train/Wagon/Desc_FreightWagon"), true},
    {TEXT("HyperFreightPlatform"), TEXT("Build_"), TEXT("Factory/Train/Station/Build_TrainDockingStation"), TEXT("Factory/Train/Station/Desc_TrainDockingStation"), false},
    {TEXT("HyperFluidPlatform"), TEXT("Build_"), TEXT("Factory/Train/Station/Build_TrainDockingStationLiquid"), TEXT("Factory/Train/Station/Desc_TrainDockingStationLiquid"), false},
    {TEXT("HyperTrainStation"), TEXT("Build_"), TEXT("Factory/Train/Station/Build_TrainStation"), TEXT("Factory/Train/Station/Desc_TrainStation"), false},
};

namespace
{
using namespace HypertrainsGame;
constexpr float GameTop = 120.f, GamePlatformMW = 50.f;
constexpr int32 PlatformColumns = 12, GameCarSlots = 32, GamePlatformSlots = 48;
TMap<const UClass *, FHypertrainsPart> Parts; // filled at startup, read only after
FFloatInterval GameLocomotiveMW(25.f, 110.f);
// The Railcar: light, so with a fifth of the pull, the same at every speed, and a tenth of the air drag, which held it at 400 km/h (docs/railcar.md).
const FHypertrainsTier RailcarRow = {TEXT("Railcar"), 1000.f, .2f, .5f, 0, 0, 1.f, 1.f};
constexpr float RailcarKg = 30000.f, RailcarDrag = .1f, RailcarMW = 200.f;
UClass *Railcar = nullptr;

UClass *Load(const FString &Asset) { return LoadClass<UObject>(nullptr, *FString::Printf(TEXT("/Hypertrains/%s.%s_C"), *Asset, *Asset)); }
UClass *LoadResearch(int32 Tier) { return Load(FString(TEXT("Research_Hypertrains")) + TierRows[Tier].Suffix); }
UClass *Vanilla(const TCHAR *Path) { return LoadClass<UObject>(nullptr, *FString::Printf(TEXT("/Game/FactoryGame/Buildable/%s.%s_C"), Path, *FPaths::GetCleanFilename(Path))); }

float PowerUse = 1.f; // the power setting: SyncPower
/** A whole number of MW with the setting applied. Never 0: the game gives a building that draws exactly 0 no power info, and it would
 * go on running free once the setting is raised. So 1 kW at 0%, which every window shows as 0 MW. */
float ScaledMW(float MW) { return PowerUse > 0.f ? FMath::Max(1.f, float(FMath::RoundToInt(MW * PowerUse))) : .001f; }

TArray<FItemAmount> Items(std::initializer_list<TPair<const TCHAR *, int32>> List)
{
    TArray<FItemAmount> Result;
    for (const auto &[Name, Amount] : List)
        if (UClass *Item = LoadClass<UFGItemDescriptor>(nullptr, *FString::Printf(TEXT("/Game/FactoryGame/Resource/Parts/%s/Desc_%s.Desc_%s_C"), Name, Name, Name)))
            Result.Add(FItemAmount(Item, Amount));
        else
            UE_LOG(LogHypertrains, Error, TEXT("No such item: %s; left out of a cost"), Name);
    return Result;
}

/** Filed beside the vanilla entry, with its icons where make-assets.py gave us none. */
void CopyMenu(UObject *Descriptor, const UClass *From)
{
    if (!From)
        return;
    for (const TCHAR *Name : {TEXT("mCategory"), TEXT("mSubCategories"), TEXT("mSmallIcon"), TEXT("mPersistentBigIcon")})
        if (const FProperty *Property = UFGItemDescriptor::StaticClass()->FindPropertyByName(Name))
        {
            const FObjectPropertyBase *Icon = CastField<FObjectPropertyBase>(Property);
            if (!Icon || !Icon->GetObjectPropertyValue_InContainer(Descriptor))
                Property->CopyCompleteValue_InContainer(Descriptor, From->GetDefaultObject());
        }
}

/** A curve over speed (km/h): SX times as far along, SY times as high. */
void Scale(FRuntimeFloatCurve &Curve, float SX, float SY)
{
    FRichCurve New = *Curve.GetRichCurveConst();
    for (auto It = New.GetKeyHandleIterator(); It; ++It)
    {
        FRichCurveKey &Key = New.GetKey(*It);
        Key.Time *= SX;
        Key.Value *= SY;
        Key.ArriveTangent *= SY / SX;
        Key.LeaveTangent *= SY / SX;
    }
    Curve.ExternalCurve = nullptr;
    Curve.EditorCurveData = New;
}

void SetVehicle(AFGRailroadVehicle *Vehicle, const AFGRailroadVehicle *Game, const FHypertrainsTier &Row, const FText &Name, const FText &Description)
{
    const UClass *Any = AFGVehicle::StaticClass();
    Set<FText>(Vehicle, Any, TEXT("mDisplayName"), Name);
    Set<FText>(Vehicle, Any, TEXT("mDescription"), Description);
    Set<TSubclassOf<AFGHologram>>(Vehicle, Any, TEXT("mHologramClass"), AHypertrainsVehicleHologram::StaticClass());

    UFGRailroadVehicleMovementComponent *Movement = Vehicle->GetRailroadVehicleMovementComponent();
    const UFGRailroadVehicleMovementComponent *Was = Game->GetRailroadVehicleMovementComponent();
    const UClass *Base = UFGRailroadVehicleMovementComponent::StaticClass(), *Driven = UFGLocomotiveMovementComponent::StaticClass();
    if (!Movement || !Was)
    {
        UE_LOG(LogHypertrains, Error, TEXT("%s has no movement of its own"), *GetNameSafe(Vehicle->GetClass()));
        return;
    }
    Set<float>(Movement, Base, TEXT("mMaxVelocity"), Row.Kmh);
    if (const float *Brakes = Field<float>(Was, Base, TEXT("mMaxAirBrakingEffort")))
        Set<float>(Movement, Base, TEXT("mMaxAirBrakingEffort"), *Brakes * Row.Brakes);
    if (Movement->IsA(Driven))
    {
        const float Longer = FMath::Max(1.f, Row.Kmh / GameTop);
        for (const auto &[Curve, Higher] : {TPair<const TCHAR *, float>(TEXT("mTractiveEffortCurve"), Row.Pull), TPair<const TCHAR *, float>(TEXT("mDynamicBrakingEffortCurve"), Row.Brakes)})
            if (const auto *From = Field<FRuntimeFloatCurve>(Was, Driven, Curve))
            {
                FRuntimeFloatCurve New = *From;
                Scale(New, Longer, Higher);
                Set<FRuntimeFloatCurve>(Movement, Driven, Curve, New);
            }
        // Or a fast train is yanked to a stop at the platform.
        for (const TCHAR *Lever : {TEXT("mThrottleInputRate"), TEXT("mDynamicBrakeInputRate"), TEXT("mAirBrakeInputRate")})
            if (const auto *From = Field<FRailroadVehicleInputRate>(Was, Driven, Lever))
            {
                FRailroadVehicleInputRate Rate = *From;
                Rate.RiseRate *= 4.f;
                Rate.FallRate *= 4.f;
                Set<FRailroadVehicleInputRate>(Movement, Driven, Lever, Rate);
            }
    }
    if (Vehicle->IsA<AFGFreightWagon>())
    {
        const UClass *Wagon = AFGFreightWagon::StaticClass();
        Set<int32>(Vehicle, Wagon, TEXT("mInventorySize"), Row.CarSlots);
        if (const int32 *Fluid = Field<int32>(Game, Wagon, TEXT("mFluidStackSizeMultiplier")))
            Set<int32>(Vehicle, Wagon, TEXT("mFluidStackSizeMultiplier"), *Fluid * Row.CarSlots / GameCarSlots);
    }
}

void SetPlatform(AFGBuildableTrainPlatform *Platform, const AFGBuildableTrainPlatform *Game, EHypertrainsKind Kind, const FHypertrainsTier &Row, const FText &Name, const FText &Description)
{
    const UClass *Any = AFGBuildable::StaticClass(), *Cargo = AFGBuildableTrainPlatformCargo::StaticClass(), *Factory = AFGBuildableFactory::StaticClass();
    Set<FText>(Platform, Any, TEXT("mDisplayName"), Name);
    Set<FText>(Platform, Any, TEXT("mDescription"), Description);
    Set<TSubclassOf<AFGHologram>>(Platform, Any, TEXT("mHologramClass"), AHypertrainsPlatformHologram::StaticClass());
    Set<float>(Platform, Factory, TEXT("mPowerConsumption"), GamePlatformMW * Row.Power);
    if (Kind == EHypertrainsKind::Station)
    {
        Set<TSoftClassPtr<UFGInteractWidget>>(Platform, Any, TEXT("mInteractWidgetSoftClass"), TSoftClassPtr<UFGInteractWidget>(UHypertrainsWindow::StaticClass()));
        return;
    }
    if (Kind == EHypertrainsKind::Platform)
    {
        Set<int8>(Platform, Cargo, TEXT("mStorageSizeX"), int8(PlatformColumns));
        Set<int8>(Platform, Cargo, TEXT("mStorageSizeY"), int8(Row.PlatformSlots / PlatformColumns));
    }
    else if (const int32 *Fluid = Field<int32>(Game, Factory, TEXT("mFluidStackSizeMultiplier")))
        Set<int32>(Platform, Factory, TEXT("mFluidStackSizeMultiplier"), *Fluid * Row.PlatformSlots / GamePlatformSlots);
    for (const TCHAR *Time : {TEXT("mTimeToCompleteLoad"), TEXT("mTimeToSwapLoadVisibility"), TEXT("mTimeToCompleteUnload"), TEXT("mTimeToSwapUnloadVisibility")})
        if (const float *From = Field<float>(Game, Cargo, Time))
            Set<float>(Platform, Cargo, Time, *From / Row.Docking);
}

const TCHAR *const CostsKey = TEXT("Hypertrains.Costs"); // session setting: HyperCosts.h
const TCHAR *const PowerKey = TEXT("Hypertrains.Power"); // session setting, in %
/** The power setting's value in this world, on host and clients (HyperCosts.h, Sync). True when it has changed. */
bool SyncPower(const UWorld *World)
{
    const auto *Settings = World ? World->GetSubsystem<USessionSettingsManager>() : nullptr;
    const UFGUserSettingApplyType *Setting = Settings ? Settings->FindUserSetting(PowerKey) : nullptr;
    if (!Setting)
        return false;
    const FVariant Value = Setting->GetAppliedValue();
    const EVariantTypes Type = Value.GetType();
    const float Percent = Type == EVariantTypes::Float    ? Value.GetValue<float>()
                          : Type == EVariantTypes::Double ? float(Value.GetValue<double>())
                          : Type == EVariantTypes::Int32  ? float(Value.GetValue<int32>())
                                                          : 100.f;
    const float Use = FMath::Clamp(FMath::RoundToFloat(Percent), 0.f, 200.f) / 100.f;
    return Use != std::exchange(PowerUse, Use);
}
FFloatInterval ScaledLocomotive(const FHypertrainsTier &Row) { return FFloatInterval(ScaledMW(GameLocomotiveMW.Min * Row.Power), ScaledMW(GameLocomotiveMW.Max * Row.Power)); }
void SetPower(UObject *Object, const FHypertrainsPart &Part)
{
    const FHypertrainsTier &Row = TierRows[Part.Tier];
    if (Part.Kind == EHypertrainsKind::Locomotive)
        Set<FFloatInterval>(Object, AFGLocomotive::StaticClass(), TEXT("mPowerConsumption"), ScaledLocomotive(Row));
    else if (Part.Kind != EHypertrainsKind::FreightCar)
        Set<float>(Object, AFGBuildableFactory::StaticClass(), TEXT("mPowerConsumption"), ScaledMW(GamePlatformMW * Row.Power));
}
FFloatInterval RailcarPower() { return FFloatInterval(ScaledMW(GameLocomotiveMW.Min), ScaledMW(RailcarMW)); }
/** What our parts draw follows the setting: the build menu's and every new one's on the class, then the built ones and what they ask the grid for. */
void SetPower(UWorld *World)
{
    for (const auto &[Class, Part] : Parts)
        SetPower(Class->GetDefaultObject(), Part);
    if (Railcar)
        Set<FFloatInterval>(Railcar->GetDefaultObject(), AFGLocomotive::StaticClass(), TEXT("mPowerConsumption"), RailcarPower());
    for (TActorIterator<AFGLocomotive> It(World); It; ++It)
        if (IsRailcar(*It))
            Set<FFloatInterval>(*It, AFGLocomotive::StaticClass(), TEXT("mPowerConsumption"), RailcarPower());
        else
        if (const FHypertrainsPart *Part = HypertrainsPartOf(*It))
            SetPower(*It, *Part); // asks for it anew every tick
    for (TActorIterator<AFGBuildableTrainPlatform> It(World); It; ++It)
        if (const FHypertrainsPart *Part = HypertrainsPartOf(*It))
        {
            SetPower(*It, *Part);
            if (UFGPowerInfoComponent *Info = It->GetPowerInfo())
            {
                Info->SetMaximumTargetConsumption(It->GetProducingPowerConsumption());
                if (It->IsProducing()) // an idle one goes on asking for its idle draw
                    Info->SetTargetConsumption(It->GetProducingPowerConsumption());
            }
        }
}

// --- No collisions -----------------------------------------------------------------------------------------------------

const TCHAR *const GhostKey = TEXT("Hypertrains.NoCollisions"); // session setting: 0 or 1
std::atomic<bool> bNoCollisions = false;
bool SettingIsOn(const UWorld *World, const TCHAR *Key)
{
    const auto *Settings = World ? World->GetSubsystem<USessionSettingsManager>() : nullptr;
    const UFGUserSettingApplyType *Setting = Settings ? Settings->FindUserSetting(Key) : nullptr;
    const FVariant Value = Setting ? Setting->GetAppliedValue() : FVariant();
    return Value.GetType() == EVariantTypes::Int32 && Value.GetValue<int32>() == 1;
}
/** The game's sweep between two trains is private. Naming it in an explicit instantiation is allowed, so no access transformer is needed. */
void HookSweep();
template <auto Sweep> struct TSweepHook
{
    friend void HookSweep()
    {
        using FHook = HookInvoker<decltype(Sweep), Sweep>;
        FHook::InstallHook(TEXT("AFGRailroadSubsystem::SweepRailroadPositions"));
        FHook::AddHandlerBefore([](auto &Scope, AFGRailroadSubsystem *, FVector2D, FRailroadTrackPosition, float, FRailroadTrackPosition, FVector2D, FRailroadTrackPosition) {
            if (bNoCollisions)
                Scope.Override(1.f); // the whole way without a hit
        });
    }
};
template struct TSweepHook<&AFGRailroadSubsystem::SweepRailroadPositions>;
void InstallHooks()
{
    static bool bHooked = false;
    if (!WITH_EDITOR && !std::exchange(bHooked, true))
    {
        HookSweep();
        HookRailcar();
        // A building pushes and pulls at most 600 m³ a minute at each pipe port. Ours do as much as a Hyperpipe Flux carries: the game's own
        // push and pull with their time scaled up, what the pipe and the platform have room for still caps them (as Hypermachines).
        const UFGFactorySettings *Settings = UFGFactorySettings::Get();
        const auto Scale = [](int32 Game) { return Game > 0 ? FMath::Max(1.f, 1e6f / Game) : 1.f; }; // thousandths of a m³ a second
        static float PushScale = 1.f, PullScale = 1.f;
        PushScale = Scale(Settings ? Settings->mInventoryStackToFluidRate : 0);
        PullScale = Scale(Settings ? Settings->mFluidToInventoryStackRate : 0);
        SUBSCRIBE_METHOD(UFGPipeConnectionComponent::Factory_PushPipeOutput, [](auto &Scope, UFGPipeConnectionComponent *Self, float Dt, const FInventoryStack &Stack) {
            if (HypertrainsPartOf(Self->GetOwner()))
                Scope(Self, Dt * PushScale, Stack);
        });
        SUBSCRIBE_METHOD(UFGPipeConnectionComponent::Factory_PullPipeInput,
                         [](auto &Scope, UFGPipeConnectionComponent *Self, float Dt, FInventoryStack &Out, TSubclassOf<UFGItemDescriptor> Type, int32 Most) {
                             if (HypertrainsPartOf(Self->GetOwner()))
                                 Scope(Self, Dt * PullScale, Out, Type, Most);
                         });
        // Belts take from a platform's two outputs on several threads at once, and the game looks for an item and removes it without a lock: two
        // after the last one got it twice, or stopped the game ("Assertion failed: itemClass"). So one at a time, on the game's own platforms too.
        SUBSCRIBE_METHOD_VIRTUAL(AFGBuildableTrainPlatformCargo::Factory_GrabOutput_Implementation, GetDefault<AFGBuildableTrainPlatformCargo>(),
                                 [](auto &Scope, AFGBuildableTrainPlatformCargo *Self, UFGFactoryConnectionComponent *Port, FInventoryItem &Item, float &Offset, TSubclassOf<UFGItemDescriptor> Type) {
                                     static FCriticalSection Locks[64]; // shared by chance between platforms, which only makes one wait
                                     FScopeLock Locked(&Locks[GetTypeHash(Self) % UE_ARRAY_COUNT(Locks)]);
                                     Scope(Self, Port, Item, Offset, Type);
                                 });
        // The port itself flows at most FFluidBox::DEFAULT_FLOW_LIMIT (600 m³ a minute). Ours flow a Hyperpipe Flux's 60,000, in a 100 m³ box
        // to pass that at 30 Hz (Hypermachines' WidenPorts; Hyperpipes' research/feasibility.md).
        SUBSCRIBE_METHOD_VIRTUAL_AFTER(AFGBuildableTrainPlatformCargo::BeginPlay, GetDefault<AFGBuildableTrainPlatformCargo>(), [](AFGBuildableTrainPlatformCargo *Platform) {
            if (!HypertrainsPartOf(Platform))
                return;
            TInlineComponentArray<UFGPipeConnectionFactory *> Ports(Platform);
            for (UFGPipeConnectionFactory *Port : Ports)
                if (FFluidBox *Box = Port->GetFluidBox())
                {
                    Box->FlowLimit = 1000.f; // m³ a second
                    Box->MaxContent = FMath::Max(Box->MaxContent, 100.f);
                }
        });
    }
}

// --- Setup -------------------------------------------------------------------------------------------------------------

struct FWords
{
    FText Name, Info;
};
FWords WordsOf(EHypertrainsKind Kind, int32 Tier)
{
    const FHypertrainsTier &Row = TierRows[Tier];
    const bool bFlux = Tier == HypertrainsTiers - 1;
    const FText Mark = FText::AsNumber(Tier + 1), Kmh = FText::AsNumber(int32(Row.Kmh));
    FNumberFormattingOptions Tenths;
    Tenths.MaximumFractionalDigits = 1;
    const FText Seconds = FText::AsNumber(27.f / Row.Docking, &Tenths);
    const auto Named = [&](const FText &Flux, const FText &Marked) { return bFlux ? Flux : FText::Format(Marked, Mark); };
    switch (Kind)
    {
    case EHypertrainsKind::Locomotive:
        return {Named(NSLOCTEXT("Hypertrains", "LocomotiveFlux", "Hyper Locomotive Flux"), NSLOCTEXT("Hypertrains", "Locomotive", "Hyper Locomotive Mk.{0}")),
                FText::Format(NSLOCTEXT("Hypertrains", "LocomotiveInfo", "Up to {0} km/h, with {1} times the pull and {2} times the brakes of the vanilla locomotive. The slowest vehicle sets the train's top speed. Goes on any track, "
                                                                         "or build it over another locomotive."),
                              Kmh, FText::AsNumber(Row.Pull), FText::AsNumber(Row.Brakes))};
    case EHypertrainsKind::FreightCar:
        return {Named(NSLOCTEXT("Hypertrains", "FreightCarFlux", "Hyper Freight Car Flux"), NSLOCTEXT("Hypertrains", "FreightCar", "Hyper Freight Car Mk.{0}")),
                FText::Format(NSLOCTEXT("Hypertrains", "FreightCarInfo", "Carries {0} stacks or {1} m³ of fluid at up to {2} km/h. Couples to any vehicle, or build it over another freight car."), FText::AsNumber(Row.CarSlots),
                              FText::AsNumber(Row.CarSlots * 75), Kmh)};
    case EHypertrainsKind::Platform:
        return {Named(NSLOCTEXT("Hypertrains", "PlatformFlux", "Hyper Freight Platform Flux"), NSLOCTEXT("Hypertrains", "Platform", "Hyper Freight Platform Mk.{0}")),
                FText::Format(NSLOCTEXT("Hypertrains", "PlatformInfo", "Stores {0} stacks and loads or unloads a freight car in {1} seconds. Works with any station, or build it over another freight platform."), FText::AsNumber(Row.PlatformSlots), Seconds)};
    case EHypertrainsKind::FluidPlatform:
        return {Named(NSLOCTEXT("Hypertrains", "FluidPlatformFlux", "Hyper Fluid Freight Platform Flux"), NSLOCTEXT("Hypertrains", "FluidPlatform", "Hyper Fluid Freight Platform Mk.{0}")),
                FText::Format(NSLOCTEXT("Hypertrains", "FluidPlatformInfo", "Stores {0} m³ of fluid and loads or unloads a freight car in {1} seconds. Works with any station, or build it over another fluid freight platform."),
                              FText::AsNumber(3200 * Row.PlatformSlots / GamePlatformSlots), Seconds)};
    default:
        return {Named(NSLOCTEXT("Hypertrains", "StationFlux", "Hyper Train Station Flux"), NSLOCTEXT("Hypertrains", "Station", "Hyper Train Station Mk.{0}")),
                NSLOCTEXT("Hypertrains", "StationInfo", "Use it to make routes that several trains can share, with stock targets and a load to wait for. Vanilla trains and stations can be on them too. Goes where a vanilla station goes, or build it over one.")};
    }
}

/** The Railcar comes with the first tier. */
void SetUpRailcar(UHypertrainsUnlock *Unlock)
{
    const FHypertrainsKind &Kind = KindRows[int32(EHypertrainsKind::Locomotive)];
    UClass *Class = Load(TEXT("BP_HyperRailcar")), *Descriptor = Load(TEXT("Desc_HyperRailcar")), *Recipe = Load(TEXT("Recipe_HyperRailcar")), *Game = Vanilla(Kind.Game),
           *Wagon = Vanilla(KindRows[int32(EHypertrainsKind::FreightCar)].Game);
    if (!Class || !Descriptor || !Recipe || !Game || !Wagon || !Unlock || Class->GetSuperClass() != Game)
    {
        UE_LOG(LogHypertrains, Error, TEXT("Could not load the Railcar; it cannot be built"));
        return;
    }
    for (UClass *Each : {Class, Descriptor, Recipe})
        Each->AddToRoot();
    Railcar = Class;
    const FText Name = NSLOCTEXT("Hypertrains", "Railcar", "Hyper Railcar"),
                Info = FText::Format(NSLOCTEXT("Hypertrains", "RailcarInfo", "Seats four and reaches {0} km/h on straight track. Use it to drive, or to ride along when someone else is driving. Needs a powered track. With a timetable it drives "
                                                                          "itself, and turns round where it stands when the next station is behind it."),
                                     FText::AsNumber(int32(RailcarRow.Kmh)));
    auto *Car = CastChecked<AFGLocomotive>(Class->GetDefaultObject());
    SetVehicle(Car, CastChecked<AFGRailroadVehicle>(Game->GetDefaultObject()), RailcarRow, Name, Info);
    UObject *Movement = Car->GetRailroadVehicleMovementComponent();
    Set<float>(Movement, UFGRailroadVehicleMovementComponent::StaticClass(), TEXT("mMass"), RailcarKg);
    if (const float *Drag = Field<float>(CastChecked<AFGRailroadVehicle>(Game->GetDefaultObject())->GetRailroadVehicleMovementComponent(), UFGRailroadVehicleMovementComponent::StaticClass(), TEXT("mDragCoefficient")))
        Set<float>(Movement, UFGRailroadVehicleMovementComponent::StaticClass(), TEXT("mDragCoefficient"), *Drag * RailcarDrag);
    if (auto *Pull = Field<FRuntimeFloatCurve>(Movement, UFGLocomotiveMovementComponent::StaticClass(), TEXT("mTractiveEffortCurve")))
    {
        float Least, Most;
        Pull->EditorCurveData.GetValueRange(Least, Most);
        for (FRichCurveKey &Key : Pull->EditorCurveData.Keys)
        {
            Key.Value = Most;
            Key.ArriveTangent = Key.LeaveTangent = 0.f;
        }
    }
    Set<FFloatInterval>(Car, AFGLocomotive::StaticClass(), TEXT("mPowerConsumption"), RailcarPower());
    DressRailcar(Car, CastChecked<AFGRailroadVehicle>(Wagon->GetDefaultObject()));
    auto *Shown = Descriptor->GetDefaultObject<UHypertrainsVehicleDescriptor>();
    Shown->Setup(Class, Name, Info);
    CopyMenu(Shown, Vanilla(Kind.GameDescriptor));
    HyperCosts::Add(Recipe, Items({{TEXT("ModularFrame"), 10}, {TEXT("Motor"), 10}, {TEXT("SteelPlate"), 50}}));
    Recipe->GetDefaultObject<UHypertrainsRecipe>()->Setup(Descriptor, Items({{TEXT("ModularFrameHeavy"), 10}, {TEXT("Computer"), 10}, {TEXT("Motor"), 20}, {TEXT("AluminumCasing"), 50}}));
    Unlock->Add(Recipe);
}

void SetUp()
{
    // Unlocked in step with the other Hyper mods' tiers. ponytail: amounts are a first pass; balance once played.
    const TArray<FItemAmount> Research[HypertrainsTiers] = {
        Items({{TEXT("ModularFrameHeavy"), 50}, {TEXT("Computer"), 100}, {TEXT("AluminumPlate"), 200}, {TEXT("AluminumCasing"), 200}}),
        Items({{TEXT("ModularFrameFused"), 50}, {TEXT("ComputerSuper"), 50}, {TEXT("MotorLightweight"), 50}, {TEXT("SteelPipe"), 500}}),
        Items({{TEXT("FicsiteMesh"), 200}, {TEXT("TimeCrystal"), 100}, {TEXT("QuantumOscillator"), 50}}),
        Items({{TEXT("ModularFrameFused"), 50}, {TEXT("CoolingSystem"), 100}, {TEXT("ModularFrameLightweight"), 50}, {TEXT("SAMFluctuator"), 250}}),
        Items({{TEXT("DarkMatter"), 200}, {TEXT("PressureConversionCube"), 50}, {TEXT("TemporalProcessor"), 50}}),
        Items({{TEXT("SingularityCell"), 100}, {TEXT("TemporalProcessor"), 100}, {TEXT("QuantumOscillator"), 100}, {TEXT("ModularFrameFused"), 250}}),
        Items({{TEXT("SingularityCell"), 200}, {TEXT("TemporalProcessor"), 200}, {TEXT("DarkMatter"), 500}, {TEXT("QuantumOscillator"), 200}}),
    };
    const TArray<FItemAmount> StationCost[HypertrainsTiers] = {
        Items({{TEXT("ModularFrameHeavy"), 20}, {TEXT("Computer"), 20}, {TEXT("AluminumPlate"), 100}, {TEXT("AluminumCasing"), 100}}),
        Items({{TEXT("ModularFrameFused"), 10}, {TEXT("ComputerSuper"), 10}, {TEXT("MotorLightweight"), 10}, {TEXT("SteelPipe"), 200}}),
        Items({{TEXT("ModularFrameFused"), 20}, {TEXT("FicsiteMesh"), 50}, {TEXT("TimeCrystal"), 25}, {TEXT("QuantumOscillator"), 5}}),
        Items({{TEXT("ModularFrameFused"), 20}, {TEXT("CoolingSystem"), 10}, {TEXT("ModularFrameLightweight"), 10}, {TEXT("SAMFluctuator"), 50}}),
        Items({{TEXT("ModularFrameFused"), 25}, {TEXT("DarkMatter"), 50}, {TEXT("PressureConversionCube"), 10}, {TEXT("TemporalProcessor"), 5}}),
        Items({{TEXT("ModularFrameFused"), 50}, {TEXT("DarkMatter"), 100}, {TEXT("SingularityCell"), 10}, {TEXT("TemporalProcessor"), 10}, {TEXT("QuantumOscillator"), 10}}),
        Items({{TEXT("ModularFrameFused"), 50}, {TEXT("DarkMatter"), 200}, {TEXT("SingularityCell"), 20}, {TEXT("TemporalProcessor"), 20}, {TEXT("QuantumOscillator"), 20}}),
    };
    // The Early game choice of the costs setting (HyperCosts.h): no part from past Alclad.
    const TArray<FItemAmount> EarlyResearch[HypertrainsTiers] = {
        Items({{TEXT("ModularFrame"), 50}, {TEXT("Motor"), 50}, {TEXT("SteelPlate"), 200}}),
        Items({{TEXT("ModularFrame"), 100}, {TEXT("Motor"), 100}, {TEXT("SteelPlateReinforced"), 100}}),
        Items({{TEXT("ModularFrameHeavy"), 25}, {TEXT("Motor"), 100}, {TEXT("SteelPlateReinforced"), 200}}),
        Items({{TEXT("ModularFrameHeavy"), 50}, {TEXT("Computer"), 50}, {TEXT("Plastic"), 200}}),
        Items({{TEXT("ModularFrameHeavy"), 50}, {TEXT("Computer"), 100}, {TEXT("AluminumPlate"), 200}}),
        Items({{TEXT("ModularFrameHeavy"), 100}, {TEXT("Computer"), 100}, {TEXT("AluminumPlate"), 300}}),
        Items({{TEXT("ModularFrameHeavy"), 100}, {TEXT("Computer"), 200}, {TEXT("AluminumPlate"), 300}, {TEXT("AluminumCasing"), 300}}),
    };
    const TArray<FItemAmount> EarlyStation[HypertrainsTiers] = {
        Items({{TEXT("ModularFrame"), 20}, {TEXT("Motor"), 20}, {TEXT("SteelPlate"), 100}}),
        Items({{TEXT("ModularFrame"), 30}, {TEXT("Motor"), 30}, {TEXT("SteelPlateReinforced"), 60}}),
        Items({{TEXT("ModularFrameHeavy"), 10}, {TEXT("Motor"), 40}, {TEXT("SteelPlateReinforced"), 100}}),
        Items({{TEXT("ModularFrameHeavy"), 20}, {TEXT("Computer"), 20}, {TEXT("Plastic"), 100}}),
        Items({{TEXT("ModularFrameHeavy"), 30}, {TEXT("Computer"), 40}, {TEXT("AluminumPlate"), 100}}),
        Items({{TEXT("ModularFrameHeavy"), 40}, {TEXT("Computer"), 60}, {TEXT("AluminumPlate"), 200}}),
        Items({{TEXT("ModularFrameHeavy"), 60}, {TEXT("Computer"), 80}, {TEXT("AluminumPlate"), 200}, {TEXT("AluminumCasing"), 200}}),
    };
    for (int32 Tier = 0; Tier < HypertrainsTiers; ++Tier)
    {
        const FHypertrainsTier &Row = TierRows[Tier];
        UClass *Node = LoadResearch(Tier);
        auto *Unlock = Node ? Cast<UHypertrainsUnlock>(UFGSchematic::GetUnlocks(Node)[0]) : nullptr;
        if (!Unlock)
        {
            UE_LOG(LogHypertrains, Error, TEXT("Could not load the %s research; that tier cannot be unlocked"), Row.Suffix);
            continue;
        }
        Node->AddToRoot();
        for (int32 Index = 0; Index < HypertrainsKinds; ++Index)
        {
            const EHypertrainsKind Kind = EHypertrainsKind(Index);
            const FHypertrainsKind &Is = KindRows[Index];
            const FString Asset = FString(Is.Name) + Row.Suffix;
            UClass *Class = Load(Is.Prefix + Asset), *Descriptor = Load(TEXT("Desc_") + Asset), *Recipe = Load(TEXT("Recipe_") + Asset), *Game = Vanilla(Is.Game);
            if (!Class || !Descriptor || !Recipe || !Game || Class->GetSuperClass() != Game)
            {
                UE_LOG(LogHypertrains, Error, TEXT("Could not load %s; it cannot be built"), *Asset);
                continue;
            }
            // Keep them loaded: an unreferenced Blueprint class is collected between worlds and comes back vanilla.
            for (UClass *Each : {Class, Descriptor, Recipe})
                Each->AddToRoot();
            const FHypertrainsPart Part{Kind, Tier};
            Parts.Add(Class, Part);
            const FWords Words = WordsOf(Kind, Tier);
            if (Is.bVehicle)
            {
                if (Kind == EHypertrainsKind::Locomotive)
                    if (const auto *MW = Field<FFloatInterval>(Game->GetDefaultObject(), AFGLocomotive::StaticClass(), TEXT("mPowerConsumption")))
                        GameLocomotiveMW = *MW;
                SetVehicle(CastChecked<AFGRailroadVehicle>(Class->GetDefaultObject()), CastChecked<AFGRailroadVehicle>(Game->GetDefaultObject()), Row, Words.Name, Words.Info);
                Descriptor->GetDefaultObject<UHypertrainsVehicleDescriptor>()->Setup(Class, Words.Name, Words.Info);
            }
            else
            {
                SetPlatform(CastChecked<AFGBuildableTrainPlatform>(Class->GetDefaultObject()), CastChecked<AFGBuildableTrainPlatform>(Game->GetDefaultObject()), Kind, Row, Words.Name, Words.Info);
                Descriptor->GetDefaultObject<UHypertrainsBuildingDescriptor>()->Setup(Class, Words.Name, Words.Info);
            }
            SetPower(Class->GetDefaultObject(), Part);
            if (!Is.bVehicle)
                UHypertrainsReadings::Lend(Class, Kind == EHypertrainsKind::Station);
            // A stop needs one station and many of the others.
            const int32 Share = Kind == EHypertrainsKind::Station || Kind == EHypertrainsKind::Locomotive ? 2 : 4;
            TArray<FItemAmount> Cost = StationCost[Tier], Early = EarlyStation[Tier];
            for (TArray<FItemAmount> *List : {&Cost, &Early})
                for (FItemAmount &Each : *List)
                    Each.Amount = FMath::DivideAndRoundUp(Each.Amount, Share);
            HyperCosts::Add(Recipe, Early);
            Recipe->GetDefaultObject<UHypertrainsRecipe>()->Setup(Descriptor, Cost);
            Unlock->Add(Recipe);
        }
        HyperCosts::Add(Node, EarlyResearch[Tier]);
        const UClass *Shown = Load(FString(TEXT("Desc_HyperLocomotive")) + Row.Suffix);
        const FText Mark = FText::AsNumber(Tier + 1);
        Node->GetDefaultObject<UHypertrainsResearch>()->Setup(
            Tier == HypertrainsTiers - 1 ? NSLOCTEXT("Hypertrains", "ResearchFlux", "Hypertrains Flux") : FText::Format(NSLOCTEXT("Hypertrains", "Research", "Hypertrains Mk.{0}"), Mark),
            FText::Format(NSLOCTEXT("Hypertrains", "ResearchInfo", "Unlocks a locomotive, a freight car, both freight platforms and a train station: {0} stacks a freight car at up to {1} km/h."), FText::AsNumber(Row.CarSlots),
                          FText::AsNumber(int32(Row.Kmh))),
            Research[Tier], Shown ? UFGItemDescriptor::GetBigIcon(const_cast<UClass *>(Shown)) : nullptr);
    }
    // The console comes with the first tier.
    UClass *Desk = Load(TEXT("Build_HyperTrainConsole")), *DeskDesc = Load(TEXT("Desc_HyperTrainConsole")), *DeskRecipe = Load(TEXT("Recipe_HyperTrainConsole")), *First = LoadResearch(0);
    if (Desk && DeskDesc && DeskRecipe && First)
    {
        for (UClass *Each : {Desk, DeskDesc, DeskRecipe})
            Each->AddToRoot();
        const auto *Defaults = Desk->GetDefaultObject<AHypertrainsConsole>();
        DeskDesc->GetDefaultObject<UHypertrainsBuildingDescriptor>()->Setup(Desk, Defaults->mDisplayName, Defaults->mDescription);
        DeskRecipe->GetDefaultObject<UHypertrainsRecipe>()->Setup(DeskDesc, Items({{TEXT("Computer"), 2}, {TEXT("SteelPlate"), 20}, {TEXT("Cable"), 50}}));
        HyperCosts::Add(DeskRecipe, Items({{TEXT("SteelPlate"), 20}, {TEXT("Cable"), 50}}));
        if (auto *Unlock = Cast<UHypertrainsUnlock>(UFGSchematic::GetUnlocks(First)[0]))
            Unlock->Add(DeskRecipe);
    }
    else
        UE_LOG(LogHypertrains, Error, TEXT("Could not load the Train Console; it cannot be built"));
    SetUpRailcar(First ? Cast<UHypertrainsUnlock>(UFGSchematic::GetUnlocks(First)[0]) : nullptr);
    UE_LOG(LogHypertrains, Display, TEXT("%d Hypertrains parts set up"), Parts.Num());
}

// --- The Hyper tab -----------------------------------------------------------------------------------------------------

const TCHAR *const TabKey = TEXT("HyperTab");
/** The first of these that is loaded, so every installed Hyper mod lands in the same tab. The others don't know ours, so it is last. */
UClass *HyperTab()
{
    for (const TCHAR *Path : {TEXT("/Script/Hyperbelt.HyperbeltHyperCategory"), TEXT("/Script/Hyperpipes.HyperpipesHyperCategory"), TEXT("/Script/Hyperspawner.HyperspawnerHyperCategory"),
                              TEXT("/Script/Hyperdepot.HyperdepotHyperCategory"), TEXT("/Script/Hypermonitors.HypermonitorsHyperCategory"), TEXT("/Script/Hyperdrones.HyperdronesHyperCategory"),
                              TEXT("/Script/Hypermachines.HypermachinesHyperCategory"), TEXT("/Script/Hyperstorage.HyperstorageHyperCategory")})
        if (UClass *Tab = FindObject<UClass>(nullptr, Path))
            return Tab;
    return UHypertrainsHyperCategory::StaticClass();
}
UConfigPropertyBool *TabSetting(const UGameInstance *Instance)
{
    auto *Manager = Instance ? Instance->GetSubsystem<UConfigManager>() : nullptr;
    auto *Root = Manager ? Manager->GetConfigurationRootSection(FConfigId{TEXT("Hypertrains"), FString()}) : nullptr;
    auto *Found = Root ? Root->SectionProperties.Find(TabKey) : nullptr;
    return Found ? Cast<UConfigPropertyBool>(*Found) : nullptr;
}
/** Into the Hyper tab, or back beside the game's own. */
void PlaceAll(bool bInTab)
{
    const auto *Category = FindFProperty<FClassProperty>(UFGItemDescriptor::StaticClass(), TEXT("mCategory"));
    const auto *Sections = FindFProperty<FArrayProperty>(UFGItemDescriptor::StaticClass(), TEXT("mSubCategories"));
    if (!Category || !Sections)
    {
        UE_LOG(LogHypertrains, Error, TEXT("Item descriptors have no category: the game has changed"));
        return;
    }
    const auto Place = [&](const FString &Asset, const TCHAR *Game, bool bTrain, float Priority) {
        const UClass *Class = Load(TEXT("Desc_") + Asset), *From = Vanilla(Game);
        if (!Class || !From)
            return;
        UObject *Descriptor = Class->GetDefaultObject();
        Category->CopyCompleteValue_InContainer(Descriptor, From->GetDefaultObject());
        Sections->CopyCompleteValue_InContainer(Descriptor, From->GetDefaultObject());
        Set<float>(Descriptor, UFGItemDescriptor::StaticClass(), TEXT("mMenuPriority"), Priority);
        auto &In = *Sections->ContainerPtrToValuePtr<TArray<TSubclassOf<UFGCategory>>>(Descriptor);
        if (!In.IsEmpty() && In[0])
            UHypertrainsSubCategory::Place(bInTab, In[0]);
        In = {bTrain ? UHypertrainsSubCategory::StaticClass() : UHypertrainsStationSubCategory::StaticClass()};
        if (bInTab)
            Category->SetObjectPropertyValue_InContainer(Descriptor, HyperTab());
    };
    // Kind by kind, the station first.
    for (int32 Kind = 0; Kind < HypertrainsKinds; ++Kind)
        for (int32 Tier = 0; Tier < HypertrainsTiers; ++Tier)
            Place(FString(KindRows[Kind].Name) + TierRows[Tier].Suffix, KindRows[Kind].GameDescriptor, KindRows[Kind].bVehicle, 10.f * (EHypertrainsKind(Kind) == EHypertrainsKind::Station ? 0 : Kind + 1) + Tier);
    Place(TEXT("HyperTrainConsole"), KindRows[int32(EHypertrainsKind::Station)].GameDescriptor, false, 99.f);
    Place(TEXT("HyperRailcar"), KindRows[int32(EHypertrainsKind::Locomotive)].GameDescriptor, true, 98.f);
}
} // namespace

const FHypertrainsPart *HypertrainsPartOf(const UObject *Thing) { return Thing ? Parts.Find(Thing->GetClass()) : nullptr; }
bool IsRailcar(const UObject *Thing) { return Thing && Railcar && Thing->IsA(Railcar); }
int32 HypertrainsKindOf(const AActor *Thing)
{
    if (IsRailcar(Thing)) // or a locomotive could be built over it
        return INDEX_NONE;
    static const TArray<UClass *> Games = [] {
        TArray<UClass *> Found;
        for (const FHypertrainsKind &Kind : KindRows)
            Found.Add(Vanilla(Kind.Game));
        return Found;
    }();
    return Thing ? Games.IndexOfByPredicate([Thing](const UClass *Game) { return Game && Thing->IsA(Game); }) : INDEX_NONE;
}
void HypertrainsSyncSettings(UWorld *World)
{
    if (SyncPower(World))
        SetPower(World);
    bNoCollisions = SettingIsOn(World, GhostKey);
}

void HypertrainsGame::SetBool(UObject *Object, const UClass *Owner, const TCHAR *Name, bool bValue)
{
    if (const auto *Property = FindFProperty<FBoolProperty>(Owner, Name))
        Property->SetPropertyValue_InContainer(Object, bValue);
    else
        UE_LOG(LogHypertrains, Error, TEXT("%s has no %s: the game has changed"), *Owner->GetName(), Name);
}

#if HYPERTRAINS_SELFTEST
#include "SelfTest.inl"
#endif

// --- The console -------------------------------------------------------------------------------------------------------

AHypertrainsConsole::AHypertrainsConsole()
{
    bReplicates = true;
    // Private to the game, so by name.
    SetBool(this, AFGBuildable::StaticClass(), TEXT("mIsUseable"), true);
    Set<TSoftClassPtr<UFGInteractWidget>>(this, AFGBuildable::StaticClass(), TEXT("mInteractWidgetSoftClass"), TSoftClassPtr<UFGInteractWidget>(UHypertrainsTrainsWindow::StaticClass()));
    mHologramClass = AFGGenericBuildableHologram::StaticClass();
    mAllowColoring = true;
    mAllowPatterning = true;
    mShouldApplyCustomizationData = true;
    // The desk alone, so a screen can stand right behind it or hang above.
    FFGClearanceData Clearance;
    Clearance.ClearanceBox = FBox(FVector(-60, -150, 0), FVector(60, 150, 105));
    mClearanceData = {Clearance};
    mDisplayName = NSLOCTEXT("Hypertrains", "Console", "Train Console");
    mDescription = NSLOCTEXT("Hypertrains", "ConsoleInfo", "Shows every train and route from wherever you put it: status, next stop, load and problems. Needs no power. Leaves room above for Hypermonitors' screens.");
    if (!RootComponent)
        SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("HypertrainsRoot")));
    Desk = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Desk"));
    Desk->SetupAttachment(RootComponent);
    Desk->SetCollisionProfileName(TEXT("BlockAll"));
    Desk->SetRelativeRotation(FRotator(0, 90, 0)); // whoever places it stands at the keys; make-assets.py gives it its model
}

// --- Assets ------------------------------------------------------------------------------------------------------------

void UHypertrainsBuildingDescriptor::Setup(UClass *Buildable, const FText &Name, const FText &Description)
{
    mBuildableClass = Buildable;
    mUseDisplayNameAndDescription = true;
    mDisplayName = Name;
    mDescription = Description;
    const FHypertrainsPart *Part = HypertrainsPartOf(Buildable->GetDefaultObject());
    CopyMenu(this, Vanilla(KindRows[int32(Part ? Part->Kind : EHypertrainsKind::Station)].GameDescriptor));
}

void UHypertrainsVehicleDescriptor::Setup(UClass *Vehicle, const FText &Name, const FText &Description)
{
    mVehicleClass = Vehicle;
    mUseDisplayNameAndDescription = true;
    mDisplayName = Name;
    mDescription = Description;
    if (const FHypertrainsPart *Part = HypertrainsPartOf(Vehicle->GetDefaultObject()))
        CopyMenu(this, Vanilla(KindRows[int32(Part->Kind)].GameDescriptor));
}

UHypertrainsRecipe::UHypertrainsRecipe()
{
    mManufactoringDuration = 1;
    mProducedIn.Add(TSoftClassPtr<UObject>(FSoftObjectPath(TEXT("/Game/FactoryGame/Equipment/BuildGun/BP_BuildGun.BP_BuildGun_C"))));
}

UHypertrainsResearch::UHypertrainsResearch()
{
    mType = ESchematicType::EST_MAM;
    mTimeToComplete = 3.f;
    mUnlocks.Add(CreateDefaultSubobject<UHypertrainsUnlock>(TEXT("Recipes")));
}

void UHypertrainsResearch::Setup(const FText &Name, const FText &Description, const TArray<FItemAmount> &Cost, UTexture2D *Icon)
{
    mDisplayName = Name;
    mDescription = Description;
    mCost = Cost;
    mSmallSchematicIcon = Icon;
    mSchematicIcon.SetResourceObject(Icon);
    mSchematicIcon.ImageSize = FVector2D(256.f, 256.f);
}

UHypertrainsHyperCategory::UHypertrainsHyperCategory()
{
    mDisplayName = NSLOCTEXT("Hypertrains", "HyperTab", "Hyper");
    mMenuPriority = 3.5f; // between Logistics (3) and Organization (4), as the other mods'
    if (auto *Texture = LoadObject<UTexture2D>(nullptr, TEXT("/Hypertrains/Icons/T_HyperCategory_128.T_HyperCategory_128"), nullptr, LOAD_NoWarn))
    {
        Texture->AddToRoot(); // the garbage collector doesn't follow class defaults
        mCategoryIcon = FSlateImageBrush(Texture, FVector2D(128, 128));
    }
}

UHypertrainsSubCategory::UHypertrainsSubCategory() { mDisplayName = NSLOCTEXT("Hypertrains", "Section", "Hypertrains"); }
UHypertrainsStationSubCategory::UHypertrainsStationSubCategory() { mDisplayName = NSLOCTEXT("Hypertrains", "SectionStations", "Hyper Train Stations"); }
void UHypertrainsSubCategory::Place(bool bInTab, TSubclassOf<UFGCategory> Vanilla)
{
    // In the Hyper tab after Hyperdrones (50 on); inline a hair after the game's section.
    const float After = Vanilla.GetDefaultObject()->GetMenuPriorityFromInstance();
    GetMutableDefault<UHypertrainsStationSubCategory>()->mMenuPriority = bInTab ? 60.f : After + .01f;
    GetMutableDefault<UHypertrainsSubCategory>()->mMenuPriority = bInTab ? 61.f : After + .02f;
}

UHypertrainsConfig::UHypertrainsConfig()
{
    ConfigId = FConfigId{TEXT("Hypertrains"), FString()};
    DisplayName = NSLOCTEXT("Hypertrains", "ConfigName", "Hypertrains");
    Description = NSLOCTEXT("Hypertrains", "ConfigDescription", "Your own game's preferences; they change nothing for other players.");
    // As Hypermonitors: SML only draws its Blueprint property classes, and only saves what the section owns.
    static ConstructorHelpers::FClassFinder<UConfigPropertySection> SectionClass(TEXT("/SML/Interface/UI/Menu/Mods/ConfigProperties/BP_ConfigPropertySection"));
    static ConstructorHelpers::FClassFinder<UConfigPropertyBool> BoolClass(TEXT("/SML/Interface/UI/Menu/Mods/ConfigProperties/BP_ConfigPropertyBool"));
    auto *Section = Cast<UConfigPropertySection>(CreateDefaultSubobject(TEXT("RootSection"), UConfigPropertySection::StaticClass(),
                                                                         SectionClass.Succeeded() ? SectionClass.Class.Get() : UConfigPropertySection::StaticClass(), true, false));
    if (auto *Layout = Cast<UCP_Section>(Section))
        Layout->WidgetType = ECP_SectionWidgetType::CPS_Vertical;
    auto *Tab = NewObject<UConfigPropertyBool>(Section, BoolClass.Succeeded() ? BoolClass.Class.Get() : UConfigPropertyBool::StaticClass(), TEXT("HyperTab"),
                                               Section->GetMaskedFlags(RF_PropagateToSubObjects));
    Tab->DisplayName = NSLOCTEXT("Hypertrains", "HyperTabName", "Show in the Hyper build menu tab");
    Tab->Tooltip = NSLOCTEXT("Hypertrains", "HyperTabTip",
                             "Off: trains and stations sit beside the game's own.\n\nOn: they move to their own Hyper tab, which the other Hyper mods share when installed.");
    Tab->DefaultValue = Tab->Value = false;
    Section->SectionProperties.Add(TabKey, Tab);
    RootSection = Section;
}

UHypertrainsGameInstanceModule::UHypertrainsGameInstanceModule()
{
    bRootModule = true;
    ModConfigurations.Add(UHypertrainsConfig::StaticClass());
    RemoteCallObjects.Add(UHypertrainsRemoteCallObject::StaticClass());
}

void UHypertrainsGameInstanceModule::DispatchLifecycleEvent(ELifecyclePhase Phase)
{
    if (Phase == ELifecyclePhase::CONSTRUCTION)
    {
        // Costs go on in this first phase, before ContentLib's recipe and schematic patches (its Blueprint module applies them in
        // this same phase, and SML runs C++ modules first). Any later and ours would overwrite them.
        SetUp();
        InstallHooks();
    }
    if (Phase == ELifecyclePhase::INITIALIZATION)
    {
        SessionSettings.Add(HyperCosts::Create(this, CostsKey, UHypertrainsSettingsCategory::StaticClass(), 0.f,
            NSLOCTEXT("Hypertrains", "CostsName", "Research and build costs"),
            NSLOCTEXT("Hypertrains", "CostsTip", "What this mod's research and buildings cost in this save. Applies straight away.\n\nStandard: the normal costs.\n\nEarly game: "
                                "parts you can make much sooner.\n\nFree: no parts needed. Research is still done in order.\n\nDismantling gives "
                                "back what a building costs at the time, not what you paid."),
            {NSLOCTEXT("Hypertrains", "CostsStandard", "Standard"), NSLOCTEXT("Hypertrains", "CostsEarly", "Early game"), NSLOCTEXT("Hypertrains", "CostsFree", "Free")}));
        auto *Power = NewObject<USMLSessionSetting>(this, TEXT("Power"));
        Power->StrId = PowerKey;
        Power->DisplayName = NSLOCTEXT("Hypertrains", "PowerName", "Power use (%)");
        Power->ToolTip = NSLOCTEXT("Hypertrains", "PowerTip", "How much power this mod's trains, stations and platforms draw in this save, against their normal figures. Applies straight away, "
                                   "to every player.\n\nAt 0% they draw next to nothing, but still need a power line.");
        Power->WidgetsToCreate = {FSettingsWidgetLocationDescriptor(UHypertrainsSettingsCategory::StaticClass(), UHypertrainsSettingsCategory::StaticClass(), nullptr, 1.f)};
        Power->ApplyType = UFGUserSettingApplyType::StaticClass();
        auto *Slider = NewObject<UFGUserSetting_Slider>(Power);
        Slider->MinValue = Slider->MinDisplayValue = 0.f;
        Slider->MaxValue = Slider->MaxDisplayValue = 200.f;
        Slider->MaxFractionalDigits = 0;
        Slider->DefaultSliderValue = 100.f;
        Power->ValueSelector = Slider;
        SessionSettings.Add(Power);
        auto *Ghosts = NewObject<USMLSessionSetting>(this, TEXT("NoCollisions"));
        Ghosts->StrId = GhostKey;
        Ghosts->DisplayName = NSLOCTEXT("Hypertrains", "GhostName", "No train collisions");
        Ghosts->ToolTip = NSLOCTEXT("Hypertrains", "GhostTip", "Trains pass through each other instead of derailing, vanilla ones too. Applies straight away.\n\nOff: they collide, as in the game.");
        Ghosts->WidgetsToCreate = {FSettingsWidgetLocationDescriptor(UHypertrainsSettingsCategory::StaticClass(), UHypertrainsSettingsCategory::StaticClass(), nullptr, 2.f)};
        Ghosts->ApplyType = UFGUserSettingApplyType::StaticClass();
        auto *Choice = NewObject<UFGUserSetting_IntSelector>(Ghosts);
        Choice->IntegerSelectionValues.Reset(); // a new one comes with the game's graphics quality choices
        for (const FText &Name : {NSLOCTEXT("Hypertrains", "Off", "Off"), NSLOCTEXT("Hypertrains", "On", "On")})
        {
            FIntegerSelection &Value = Choice->IntegerSelectionValues.AddDefaulted_GetRef();
            Value.Name = Name;
            Value.Value = Choice->IntegerSelectionValues.Num() - 1;
        }
        Ghosts->ValueSelector = Choice;
        SessionSettings.Add(Ghosts);
    }
    Super::DispatchLifecycleEvent(Phase);
    if (Phase != ELifecyclePhase::POST_INITIALIZATION)
        return;
    // Every mod's tab class exists by now, so HyperTab() picks the same one in all of them.
    if (auto *Tab = TabSetting(GetGameInstance()))
        Tab->OnPropertyValueChanged.AddUniqueDynamic(this, &UHypertrainsGameInstanceModule::PlaceInMenu);
    PlaceInMenu();
}

void UHypertrainsGameInstanceModule::PlaceInMenu()
{
    const UConfigPropertyBool *Setting = TabSetting(GetGameInstance());
    const bool bInTab = Setting && Setting->Value;
    PlaceAll(bInTab);
    UE_LOG(LogHypertrains, Display, TEXT("Build menu: %s (tab %s)"), bInTab ? TEXT("Hyper tab") : TEXT("inline"), *GetNameSafe(HyperTab()));
}

UHypertrainsWorldModule::UHypertrainsWorldModule()
{
    bRootModule = true;
    ModSubsystems.Add(AHypertrainsSubsystem::StaticClass());
}

void UHypertrainsWorldModule::DispatchLifecycleEvent(ELifecyclePhase Phase)
{
    if (Phase == ELifecyclePhase::CONSTRUCTION)
    {
        // Before SML registers this module's content: the MAM tree and its researches.
        if (UClass *Tree = Load(TEXT("ResearchTree_Hypertrains")))
        {
            mResearchTrees.AddUnique(Tree);
            UObject *Defaults = Tree->GetDefaultObject();
            const UClass *Flux = Load(TEXT("Desc_HyperLocomotiveFlux"));
            if (UTexture2D *TreeIcon = Flux ? UFGItemDescriptor::GetBigIcon(const_cast<UClass *>(Flux)) : nullptr)
                if (auto *Brush = FindFProperty<FStructProperty>(UFGResearchTree::StaticClass(), TEXT("mResearchTreeIcon")))
                {
                    FSlateBrush *Value = Brush->ContainerPtrToValuePtr<FSlateBrush>(Defaults);
                    Value->SetResourceObject(TreeIcon);
                    Value->ImageSize = FVector2D(256.f, 256.f);
                }
            const FText Name = NSLOCTEXT("Hypertrains", "ResearchTree", "Hypertrains");
            const FText Info = NSLOCTEXT("Hypertrains", "ResearchTreeInfo", "Faster trains that carry more, and routes that send them where they are needed.");
            for (const TCHAR *Field : {TEXT("mDisplayName"), TEXT("mPreUnlockDisplayName")})
                Set<FText>(Defaults, UFGResearchTree::StaticClass(), Field, Name);
            for (const TCHAR *Field : {TEXT("mPreUnlockDescription"), TEXT("mPostUnlockDescription")})
                Set<FText>(Defaults, UFGResearchTree::StaticClass(), Field, Info);
        }
        else
            UE_LOG(LogHypertrains, Error, TEXT("Could not load the Hypertrains research tree; nothing can be unlocked"));
        for (int32 Tier = 0; Tier < HypertrainsTiers; ++Tier)
            if (UClass *Node = LoadResearch(Tier))
                mSchematics.AddUnique(Node);
    }
    Super::DispatchLifecycleEvent(Phase);
}

IMPLEMENT_MODULE(FDefaultGameModuleImpl, Hypertrains)
