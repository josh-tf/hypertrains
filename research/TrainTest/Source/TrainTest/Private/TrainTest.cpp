// Throwaway test: loops of track in the sky, each with two stations, their platforms and one train with its own numbers.
// Rigs come from the text file in the environment variable TRAINTEST_RIGS, one per line:
//   name top[km/h] pull[x] brake[x] wagons straight[m] radius[m] grade[%] dockdiv load(0/1) [action] [wagon slots] [wagon top km/h]
// A platform holds one and a half wagons.
// Actions: turnback (next stop back to A at speed), late (the same, 60 m before B), redock (next stop A while docked at A),
//   off (autopilot off for 20 s as a dock ends), hold (stop A waits 10000 s, released after 60 s, cargo trickling in),
//   full (fully load at A, cargo trickling in, dock cancelled at 3000 aboard), full2 (the same, released by clearing the platforms' rule),
//   topup (docks for ever at A, docks again where it stands whenever 1000 more wait, leaves at 3000 aboard),
//   lookN (as rate4, and the autopilot looks for stops N times as far ahead),
//   quick (stops of no fixed length), rateN (throttle and brakes answer N times as fast), queue (block signals round both stations, a
//   second train behind one held at A for 90 s), crash (the same without signals).
#include "Buildables/FGBuildableRailroadSignal.h"
#include "Buildables/FGBuildableRailroadStation.h"
#include "Buildables/FGBuildableRailroadTrack.h"
#include "Buildables/FGBuildableTrainPlatformCargo.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "FGBuildableSubsystem.h"
#include "FGFreightWagon.h"
#include "FGInventoryComponent.h"
#include "FGLocomotive.h"
#include "FGLocomotiveMovementComponent.h"
#include "FGPowerConnectionComponent.h"
#include "FGPowerInfoComponent.h"
#include "FGRailroadSubsystem.h"
#include "FGRailroadTimeTable.h"
#include "FGRailroadTrackConnectionComponent.h"
#include "FGTrain.h"
#include "FGTrainPlatformConnection.h"
#include "FGTrainStationIdentifier.h"
#include "Misc/FileHelper.h"
#include "Modules/ModuleManager.h"
#include "Resources/FGItemDescriptor.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "EngineUtils.h"
#include "FGCharacterPlayer.h"
#include "FGPlayerController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameModeBase.h"
#include "RailcarSeat.h"

DEFINE_LOG_CATEGORY_STATIC(LogTrainTest, Display, All);

namespace
{
constexpr float Car = 1600.f, Kmh = 0.036f;
struct FConfig { FString Name; float Top = 0, Pull = 1, Brake = 1, Straight = 1000, Radius = 50, Grade = 0, DockDiv = 1; int32 Wagons = 4; bool bLoad = true; FString Act; int32 Slots = 0; float WagonTop = 0; };
struct FPiece { FVector A, TA, B, TB; };
struct FRig
{
    FConfig C;
    TArray<AFGBuildableRailroadTrack *> Tracks;
    TWeakObjectPtr<AFGBuildableRailroadStation> Station[2];
    TArray<TWeakObjectPtr<AFGBuildableTrainPlatformCargo>> Cargo[2];
    TWeakObjectPtr<AFGTrain> Train, Second;
    TArray<TWeakObjectPtr<AFGBuildableRailroadSignal>> Signals;
    int32 Joints[4] = {}, SecondState = -1;
    bool bSecondDerailed = false;
    int32 State = -1, Legs = 0, Error = -1;
    double StateAt = 0, LegAt = 0, LapAt = -1, MaxV = 0, MaxAcc = 0, MaxDec = 0, MinV = 1e9, LastV = 0, LastAt = 0, TopAt = 0, MaxStep = 0, MaxGap = 0;
    FVector Last = FVector::ZeroVector;
    int64 Delivered = 0, AtLap = 0;
    bool bDerailed = false;
    int32 Step = 0;
    float Ahead = -1;
    double StepAt = 0, DecV = 0, DecDist = 0, NextNote = 0;
};
TArray<FRig> Rigs;
TWeakObjectPtr<UWorld> TestWorld;
TSubclassOf<UFGItemDescriptor> Plate;
UClass *TrackClass, *OwnTrackClass, *StationClass, *CargoClass, *LocoClass, *WagonClass, *SignalClass;
double Started = 0;

template <class T> T *At(UObject *O, UClass *Owner, const TCHAR *Name)
{
    FProperty *P = FindFProperty<FProperty>(Owner, Name);
    if (!P)
        UE_LOG(LogTrainTest, Error, TEXT("No property %s"), Name);
    return P ? P->ContainerPtrToValuePtr<T>(O) : nullptr;
}

// Curve keys: X (km/h) stretched by SX, Y by SY.
void Scale(FRuntimeFloatCurve &Curve, float SX, float SY)
{
    FRichCurve New = *Curve.GetRichCurveConst();
    for (auto It = New.GetKeyHandleIterator(); It; ++It)
    {
        FRichCurveKey &K = New.GetKey(*It);
        K.Time *= SX, K.Value *= SY, K.ArriveTangent *= SY / SX, K.LeaveTangent *= SY / SX;
    }
    Curve.ExternalCurve = nullptr;
    Curve.EditorCurveData = New;
}

AFGBuildableRailroadTrack *Track(UWorld *W, UClass *Class, const FPiece &P, bool bOwned)
{
    const FTransform T(P.A);
    auto *Tr = Cast<AFGBuildableRailroadTrack>(AFGBuildableSubsystem::Get(W)->BeginSpawnBuildable(Class, T));
    if (!Tr)
        return nullptr;
    TArray<FSplinePointData> &S = *Tr->GetMutableSplinePointData();
    S.Reset();
    S.Add(FSplinePointData(FVector::ZeroVector, P.TA));
    S.Add(FSplinePointData(P.B - P.A, P.TB));
    Tr->SetIsOwnedByPlatform(bOwned);
    Tr->FinishSpawning(T);
    return Tr;
}

// A platform whose own track runs along Dir through At (its middle). Trains run along Dir, the station first, so its platforms lie at -Dir.
template <class T> T *Platform(UWorld *W, UClass *Class, const FVector &Mid, const FVector &Dir, AFGBuildableRailroadTrack *Own, float DockDiv, int32 Slots = 0)
{
    const FTransform Tm((-Dir).Rotation(), Mid);
    auto *P = Cast<T>(AFGBuildableSubsystem::Get(W)->BeginSpawnBuildable(Class, Tm));
    if (!P)
        return nullptr;
    *At<TObjectPtr<AFGBuildableRailroadTrack>>(P, AFGBuildableTrainPlatform::StaticClass(), TEXT("mRailroadTrack")) = Own;
    if (P->template IsA<AFGBuildableTrainPlatformCargo>())
        for (const TCHAR *Name : {TEXT("mTimeToCompleteLoad"), TEXT("mTimeToSwapLoadVisibility"), TEXT("mTimeToCompleteUnload"), TEXT("mTimeToSwapUnloadVisibility")})
            *At<float>(P, AFGBuildableTrainPlatformCargo::StaticClass(), Name) /= DockDiv;
    if (Slots && P->template IsA<AFGBuildableTrainPlatformCargo>())
        *At<int8>(P, AFGBuildableTrainPlatformCargo::StaticClass(), TEXT("mStorageSizeX")) = 12, *At<int8>(P, AFGBuildableTrainPlatformCargo::StaticClass(), TEXT("mStorageSizeY")) = Slots / 8;
    P->FinishSpawning(Tm);
    return P;
}
UFGTrainPlatformConnection *End(AFGBuildableTrainPlatform *P, int32 I)
{
    return At<TObjectPtr<UFGTrainPlatformConnection>>(P, AFGBuildableTrainPlatform::StaticClass(), I ? TEXT("mPlatformConnection1") : TEXT("mPlatformConnection0"))->Get();
}

namespace Railcar { void Dress(AFGRailroadVehicle *V); }
AFGRailroadVehicle *Vehicle(UWorld *W, UClass *Class, const FRig &R, AFGBuildableRailroadTrack *On, float Offset)
{
    FVector Loc, Dir;
    const FRailroadTrackPosition Pos(On, Offset, 1.f);
    On->GetWorldLocationAndDirectionAtPosition(Pos, Loc, Dir);
    const FTransform T(Dir.Rotation(), Loc);
    auto *V = W->SpawnActorDeferred<AFGRailroadVehicle>(Class, T, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if (!V)
        return nullptr;
    UFGRailroadVehicleMovementComponent *M = V->GetRailroadVehicleMovementComponent();
    UClass *Base = UFGRailroadVehicleMovementComponent::StaticClass(), *Loco = UFGLocomotiveMovementComponent::StaticClass();
    static TSet<UClass *> Told;
    if (M && !Told.Contains(Class))
    {
        Told.Add(Class);
        for (const TCHAR *Name : {TEXT("mMaxVelocity"), TEXT("mMass"), TEXT("mMaxPayloadMass"), TEXT("mDragCoefficient"), TEXT("mChassisWidth"), TEXT("mChassisHeight"),
                                  TEXT("mRollingResistanceCoefficient"), TEXT("mCurvatureResistanceCoefficient"), TEXT("mMaxAirBrakingEffort")})
            UE_LOG(LogTrainTest, Display, TEXT("DEFAULT %s %s = %g"), *Class->GetName(), Name, *At<float>(M, Base, Name));
    }
    if (M && R.C.Top > 0)
    {
        *At<float>(M, Base, TEXT("mMaxVelocity")) = !M->IsA(Loco) && R.C.WagonTop > 0 ? R.C.WagonTop : R.C.Top;
        *At<float>(M, Base, TEXT("mMaxAirBrakingEffort")) *= R.C.Brake;
        if (M->IsA(Loco))
        {
            const float SX = FMath::Max(1.f, R.C.Top / 120.f);
            Scale(*At<FRuntimeFloatCurve>(M, Loco, TEXT("mTractiveEffortCurve")), SX, R.C.Pull);
            Scale(*At<FRuntimeFloatCurve>(M, Loco, TEXT("mDynamicBrakingEffortCurve")), SX, R.C.Brake);
        }
    }
    if (M && M->IsA(Loco) && (R.C.Act.StartsWith(TEXT("rate")) || R.C.Act.StartsWith(TEXT("look"))))
        for (const TCHAR *Name : {TEXT("mThrottleInputRate"), TEXT("mDynamicBrakeInputRate"), TEXT("mAirBrakeInputRate")})
        {
            auto *Rate = At<FRailroadVehicleInputRate>(M, Loco, Name);
            const float By = R.C.Act.StartsWith(TEXT("look")) ? 4 : FCString::Atof(*R.C.Act.Mid(4));
            Rate->RiseRate *= By, Rate->FallRate *= By;
        }
    if (R.C.Slots && V->IsA<AFGFreightWagon>())
        *At<int32>(V, AFGFreightWagon::StaticClass(), TEXT("mInventorySize")) = R.C.Slots;
    if (R.C.Act == TEXT("railcar"))
        Railcar::Dress(V);
    V->SetTrackPosition(Pos);
    V->FinishSpawning(T);
    return V;
}

void Straight(TArray<FPiece> &Out, FVector From, const FVector &Dir, float Length, float Grade)
{
    const int32 N = FMath::Max(1, FMath::RoundToInt(Length / 10000.f));
    const float Step = Length / N, H = Grade / 100.f * Length / PI; // one smooth hill whose steepest part is Grade
    auto Z = [&](float S) { return H / 2 * (1 - FMath::Cos(2 * PI * S / Length)); };
    auto Slope = [&](float S) { return H * PI / Length * FMath::Sin(2 * PI * S / Length); };
    for (int32 I = 0; I < N; ++I)
    {
        const float S = I * Step, E = S + Step;
        Out.Add({From + Dir * S + FVector(0, 0, Z(S)), (Dir + FVector(0, 0, Slope(S))) * Step, From + Dir * E + FVector(0, 0, Z(E)), (Dir + FVector(0, 0, Slope(E))) * Step});
    }
}
void Turn(TArray<FPiece> &Out, const FVector &Centre, float R, float FromDeg)
{
    const int32 N = FMath::Max(2, FMath::CeilToInt(PI * R / 9000.f));
    const float Step = 180.f / N, Tan = 4 * FMath::Tan(FMath::DegreesToRadians(Step / 4)) * R;
    auto P = [&](float D) { return Centre + FVector(FMath::Cos(FMath::DegreesToRadians(D)), FMath::Sin(FMath::DegreesToRadians(D)), 0) * R; };
    auto T = [&](float D) { return FVector(-FMath::Sin(FMath::DegreesToRadians(D)), FMath::Cos(FMath::DegreesToRadians(D)), 0) * Tan; };
    for (int32 I = 0; I < N; ++I)
        Out.Add({P(FromDeg + I * Step), T(FromDeg + I * Step), P(FromDeg + (I + 1) * Step), T(FromDeg + (I + 1) * Step)});
}

bool BuildRig(UWorld *W, FRig &R, float Y, float Z)
{
    const FConfig &C = R.C;
    const float L = C.Straight * 100, Rad = C.Radius * 100, Block = (C.Wagons + 1) * Car, Run = L - Block;
    for (int32 Side = 0; Side < 2; ++Side)
    {
        const FVector Dir(Side ? -1 : 1, 0, 0), From(Side ? L / 2 : -L / 2, Side ? Y + 2 * Rad : Y, Z);
        TArray<FPiece> Pieces;
        Straight(Pieces, From, Dir, Run, C.Grade);
        for (const FPiece &P : Pieces)
            R.Tracks.Add(Track(W, TrackClass, P, false));
        R.Joints[Side * 2] = R.Tracks.Num() - 1; // signals stand after these tracks: before the platforms and after the station
        // The last wagon's platform comes first, the station last.
        AFGBuildableTrainPlatform *Behind = nullptr;
        for (int32 I = C.Wagons; I >= 0; --I)
        {
            const FVector Start = From + Dir * (Run + (C.Wagons - I) * Car);
            AFGBuildableRailroadTrack *Own = Track(W, OwnTrackClass, {Start, Dir * Car, Start + Dir * Car, Dir * Car}, true);
            R.Tracks.Add(Own);
            AFGBuildableTrainPlatform *P;
            if (I)
            {
                auto *G = Platform<AFGBuildableTrainPlatformCargo>(W, CargoClass, Start + Dir * Car / 2, Dir, Own, C.DockDiv, C.Slots);
                if (!G)
                    return false;
                G->SetIsInLoadMode(Side == 0);
                R.Cargo[Side].Add(G);
                P = G;
            }
            else
            {
                auto *S = Platform<AFGBuildableRailroadStation>(W, StationClass, Start + Dir * Car / 2, Dir, Own, 1);
                R.Station[Side] = S;
                P = S;
            }
            if (!P)
                return false;
            if (Behind)
                End(Behind, 1)->AttachToConnection(End(P, 0)), End(P, 0)->SetConnectedTo(End(Behind, 1));
            Behind = P;
        }
        R.Joints[Side * 2 + 1] = R.Tracks.Num() - 1;
        Pieces.Reset();
        Turn(Pieces, FVector(Side ? -L / 2 : L / 2, Y + Rad, Z), Rad, Side ? 90 : -90);
        for (const FPiece &P : Pieces)
            R.Tracks.Add(Track(W, TrackClass, P, false));
    }
    if (R.Tracks.Contains(nullptr))
        return false;
    for (int32 I = 0; I < R.Tracks.Num(); ++I)
    {
        UFGRailroadTrackConnectionComponent *A = R.Tracks[I]->GetConnection(1), *B = R.Tracks[(I + 1) % R.Tracks.Num()]->GetConnection(0);
        const float Gap = FVector::Dist(A->GetComponentLocation(), B->GetComponentLocation());
        if (Gap > 20)
            UE_LOG(LogTrainTest, Error, TEXT("%s: gap of %.0f cm after track %d"), *C.Name, Gap, I);
        A->AddConnection(B);
    }
    if (C.Act == TEXT("queue"))
        for (int32 J : R.Joints)
        {
            UFGRailroadTrackConnectionComponent *A = R.Tracks[J]->GetConnection(1), *B = R.Tracks[(J + 1) % R.Tracks.Num()]->GetConnection(0);
            const FTransform T(A->GetComponentRotation(), A->GetComponentLocation());
            auto *S = Cast<AFGBuildableRailroadSignal>(AFGBuildableSubsystem::Get(W)->BeginSpawnBuildable(SignalClass, T));
            using FList = TArray<TObjectPtr<UFGRailroadTrackConnectionComponent>>;
            At<FList>(S, AFGBuildableRailroadSignal::StaticClass(), TEXT("mGuardedConnections"))->Add(A);
            At<FList>(S, AFGBuildableRailroadSignal::StaticClass(), TEXT("mObservedConnections"))->Add(B);
            S->FinishSpawning(T);
            R.Signals.Add(S);
        }
    // One circuit through both stations; the first one makes the power, so locomotives never run short.
    auto *Power = R.Station[0]->FindComponentByClass<UFGPowerConnectionComponent>();
    Power->AddHiddenConnection(R.Station[1]->FindComponentByClass<UFGPowerConnectionComponent>());
    if (UFGPowerInfoComponent *Info = Power->GetPowerInfo())
        Info->SetBaseProduction(1e6);
    else
        UE_LOG(LogTrainTest, Error, TEXT("%s: no power info"), *C.Name);
    return true;
}

bool BuildTrain(UWorld *W, FRig &R, bool bSecond = false)
{
    // Vehicles stand on the first straight, front first, from as far as the train is long.
    AFGRailroadVehicle *Front = nullptr, *Before = nullptr;
    for (int32 I = 0; I <= R.C.Wagons; ++I)
    {
        float S = (R.C.Wagons - I + 1) * Car;
        int32 T = bSecond ? R.Tracks.Num() / 2 : 0; // the second train starts on the way to B
        while (S > R.Tracks[T]->GetLength())
            S -= R.Tracks[T++]->GetLength();
        AFGRailroadVehicle *V = Vehicle(W, I ? WagonClass : LocoClass, R, R.Tracks[T], S);
        if (!V)
            return false;
        if (Before)
            AFGRailroadSubsystem::Get(W)->CoupleTrains(Before, V);
        else
            Front = V;
        Before = V;
    }
    AFGTrain *Train = Front->GetTrain();
    if (!Train)
        return false;
    (bSecond ? R.Second : R.Train) = Train;
    Train->SetTrainName(FText::FromString(R.C.Name));
    AFGRailroadTimeTable *Table = Train->HasTimeTable() ? Train->GetTimeTable() : Train->NewTimeTable();
    for (int32 Side = 0; Side < 2; ++Side)
    {
        FTimeTableStop Stop;
        Stop.Station = R.Station[Side]->GetStationIdentifier();
        if (!Stop.Station)
            return false;
        if (R.C.Act == TEXT("quick"))
            Stop.DockingRuleSet.DockForDuration = 0;
        if (Side == 0 && !bSecond && R.C.Act.StartsWith(TEXT("full")))
            Stop.DockingRuleSet.DockingDefinition = ETrainDockingDefinition::TDD_FullyLoadUnload, Stop.DockingRuleSet.DockForDuration = 0, Stop.DockingRuleSet.IsDurationAndRule = true;
        if (Side == 0 && !bSecond && (R.C.Act == TEXT("hold") || R.C.Act == TEXT("topup") || R.C.Act == TEXT("queue") || R.C.Act == TEXT("crash")))
            Stop.DockingRuleSet.DockForDuration = 10000, Stop.DockingRuleSet.IsDurationAndRule = true;
        Stop.Station->SetStationName(FText::FromString(R.C.Name + (Side ? TEXT(" B") : TEXT(" A"))));
        Table->AddStop(Side, Stop);
    }
    Table->SetCurrentStop(bSecond ? 1 : 0);
    Train->SetSelfDrivingEnabled(true);
    return true;
}

void Consts()
{
    UE_LOG(LogTrainTest, Display, TEXT("CONST catch %g dock-stop %g signal-stop %g dock-dist %g dock-speed %g restricted %g restricted-dist %g derail-min %g"), TrainConstants::CATCH_DISTANCE,
           TrainConstants::DOCK_STOP_OFFSET, TrainConstants::SIGNAL_STOP_OFFSET, TrainConstants::DOCK_DISTANCE, TrainConstants::DOCK_SPEED, TrainConstants::RESTRICTED_SPEED,
           TrainConstants::RESTRICTED_SPEED_DISTANCE, TrainConstants::MIN_SPEED_FOR_DERAILMENT);
}

namespace Railcar { void Build(UWorld *W); }
void Build(UWorld *W)
{
    Rigs.Reset();
    const FString Root = TEXT("/Game/FactoryGame/Buildable/");
    auto Load = [&](const TCHAR *Path) {
        UClass *C = LoadClass<UObject>(nullptr, *(Root + Path));
        if (!C)
            UE_LOG(LogTrainTest, Error, TEXT("Missing class %s"), Path);
        return C;
    };
    TrackClass = Load(TEXT("Factory/Train/Track/Build_RailroadTrack.Build_RailroadTrack_C"));
    OwnTrackClass = Load(TEXT("Factory/Train/Track/Build_RailroadTrackIntegrated.Build_RailroadTrackIntegrated_C"));
    StationClass = Load(TEXT("Factory/Train/Station/Build_TrainStation.Build_TrainStation_C"));
    CargoClass = Load(TEXT("Factory/Train/Station/Build_TrainDockingStation.Build_TrainDockingStation_C"));
    LocoClass = Load(TEXT("Vehicle/Train/Locomotive/BP_Locomotive.BP_Locomotive_C"));
    WagonClass = Load(TEXT("Vehicle/Train/Wagon/BP_FreightWagon.BP_FreightWagon_C"));
    SignalClass = Load(TEXT("Factory/Train/Signal/Build_RailroadBlockSignal.Build_RailroadBlockSignal_C"));
    Plate = LoadClass<UFGItemDescriptor>(nullptr, TEXT("/Game/FactoryGame/Resource/Parts/IronPlate/Desc_IronPlate.Desc_IronPlate_C"));
    FString Path = FPlatformMisc::GetEnvironmentVariable(TEXT("TRAINTEST_RIGS"));
    TArray<FString> Lines;
    if (!TrackClass || !OwnTrackClass || !StationClass || !CargoClass || !LocoClass || !WagonClass || !Plate || !FFileHelper::LoadFileToStringArray(Lines, *Path))
    {
        UE_LOG(LogTrainTest, Error, TEXT("No classes or no rigs file '%s'"), *Path);
        return;
    }
    Consts();
    if (Path.Contains(TEXT("railcar")))
        Railcar::Build(W);
    float Y = -250000;
    for (const FString &Line : Lines)
    {
        TArray<FString> F;
        if (Line.StartsWith(TEXT("#")) || Line.ParseIntoArrayWS(F) < 10)
            continue;
        FRig R;
        R.C.Name = F[0], R.C.Top = FCString::Atof(*F[1]), R.C.Pull = FCString::Atof(*F[2]), R.C.Brake = FCString::Atof(*F[3]), R.C.Wagons = FCString::Atoi(*F[4]);
        R.C.Straight = FCString::Atof(*F[5]), R.C.Radius = FCString::Atof(*F[6]), R.C.Grade = FCString::Atof(*F[7]), R.C.DockDiv = FCString::Atof(*F[8]), R.C.bLoad = F[9] != TEXT("0"), R.C.Act = F.Num() > 10 ? F[10] : FString();
        R.C.Slots = F.Num() > 11 ? FCString::Atoi(*F[11]) : 0, R.C.WagonTop = F.Num() > 12 ? FCString::Atof(*F[12]) : 0;
        const bool bTrack = BuildRig(W, R, Y, 80000);
        Y += R.C.Radius * 200 + 5000;
        if (!bTrack)
        {
            UE_LOG(LogTrainTest, Error, TEXT("%s: not built"), *R.C.Name);
            continue;
        }
        Rigs.Add(MoveTemp(R));
    }
    Started = W->GetTimeSeconds();
}

void Fill(UFGInventoryComponent *I)
{
    for (int32 J = 0; I && J < I->GetSizeLinear(); ++J)
    {
        FInventoryStack S;
        const int32 Have = I->GetStackFromIndex(J, S) ? S.NumItems : 0, Room = I->GetSlotSize(J, Plate) - Have;
        if (Room > 0)
            I->AddStackToIndex(J, FInventoryStack(Room, Plate), true);
    }
}

int64 Aboard(AFGTrain *T)
{
    int64 N = 0;
    for (AFGRailroadVehicle *V : T->mConsistData.Vehicles)
        if (auto *Wagon = Cast<AFGFreightWagon>(V); Wagon && Wagon->GetFreightInventory())
            N += Wagon->GetFreightInventory()->GetNumItems(Plate);
    return N;
}

int64 Waiting(const FRig &R)
{
    int64 N = 0;
    for (auto &P : R.Cargo[0])
        N += P.IsValid() ? P->GetInventory()->GetNumItems(Plate) : 0;
    return N;
}

void Act(FRig &R, AFGTrain *T, double V, double Now)
{
    const FString &A = R.C.Act;
    AFGRailroadTimeTable *Table = T->GetTimeTable();
    if (A.IsEmpty() || !Table)
        return;
    const int32 State = int32(T->mSelfDrivingData.State);
    auto Do = [&](const TCHAR *What) {
        ++R.Step, R.StepAt = Now;
        UE_LOG(LogTrainTest, Display, TEXT("ACT %s: %s at %.0f km/h, state %d, stop %d, aboard %lld"), *R.C.Name, What, V * Kmh, State, Table->GetCurrentStop(), Aboard(T));
    };
    if ((A == TEXT("hold") || A == TEXT("topup") || A.StartsWith(TEXT("full"))) && Now >= R.NextNote)
    {
        // 600 plates a minute into each loading platform.
        R.NextNote = Now + 5;
        for (auto &P : R.Cargo[0])
            if (P.IsValid())
                P->GetInventory()->AddStack(FInventoryStack(50, Plate), true);
        if (T->IsDocked() && R.Station[0].IsValid())
            UE_LOG(LogTrainTest, Display, TEXT("HOLD %s stop %d docked for %.0f s, aboard %lld, in platform %d, platform status %d"), *R.C.Name, Table->GetCurrentStop(), R.Station[0]->GetCurrentDockForDuration(),
                   Aboard(T), R.Cargo[0][0]->GetInventory()->GetNumItems(Plate), int32(R.Cargo[0][0]->GetDockingStatus()));
    }
    // Table points at the stop after the one docked at.
    const bool bAtA = T->IsDocked() && Table->GetCurrentStop() == 1;
    if (R.Step == 0)
    {
        if (A == TEXT("turnback") && State == 1 && Table->GetCurrentStop() == 1 && V * Kmh > 90)
            Table->SetCurrentStop(0), Do(TEXT("next stop back to A at speed"));
        else if (A == TEXT("late") && State == 1 && Table->GetCurrentStop() == 1 && V > 0 && V * Kmh < 30 && T->mAtcData.NextRestrictiveSignalDistance > 0 && T->mAtcData.NextRestrictiveSignalDistance < 6000)
            Table->SetCurrentStop(0), Do(TEXT("next stop back to A just before B"));
        else if (A == TEXT("redock") && bAtA)
            Table->SetCurrentStop(0), Do(TEXT("next stop A while docked at A"));
        else if (A == TEXT("off") && State == 3 && Table->GetCurrentStop() == 1)
            T->SetSelfDrivingEnabled(false), Do(TEXT("autopilot off as the dock ends"));
        else if (A == TEXT("hold") && bAtA && Now - R.StateAt > 60)
            R.Station[0]->ClearRuleSetTimeRequirement(), Do(TEXT("released"));
        else if ((A == TEXT("queue") || A == TEXT("crash")) && bAtA && Now - R.StateAt > 90)
            R.Station[0]->ClearRuleSetTimeRequirement(), Do(TEXT("released"));
        else if (A == TEXT("full") && bAtA && Waiting(R) >= 3000)
            Do(TEXT("cancelling the dock")), T->CancelDockingSequence();
        else if (A == TEXT("full2") && bAtA && Waiting(R) >= 3000)
        {
            Do(TEXT("clearing the full load rule"));
            for (auto &P : R.Cargo[0])
            {
                At<FTrainDockingRuleSet>(P.Get(), AFGBuildableTrainPlatformCargo::StaticClass(), TEXT("mDockingRuleSet"))->DockingDefinition = ETrainDockingDefinition::TDD_LoadUnloadOnce;
                FindFProperty<FBoolProperty>(AFGBuildableTrainPlatformCargo::StaticClass(), TEXT("mHasFullyLoadUnloadRule"))->SetPropertyValue_InContainer(P.Get(), false);
            }
        }
    }
    if (A == TEXT("topup") && bAtA && R.Step < 90 && int32(R.Cargo[0][0]->GetDockingStatus()) == 7)
    {
        if (Aboard(T) >= 3000)
            R.Step = 100, R.Station[0]->ClearRuleSetTimeRequirement(), Do(TEXT("enough, leaving"));
        else if (Waiting(R) >= 1000)
            Table->SetCurrentStop(0), R.Station[0]->ClearRuleSetTimeRequirement(), Do(TEXT("docking again for more"));
    }
    else if (R.Step == 1 && A == TEXT("off") && Now - R.StepAt > 20)
        T->SetSelfDrivingEnabled(true), Do(TEXT("autopilot on again"));
}

void Poll(FRig &R, double Now)
{
    AFGTrain *T = R.Train.Get();
    if (!T)
        return;
    const TCHAR *Name = *R.C.Name;
    if (float &Ahead = T->mConsistData.MaxBrakeDistance; Ahead != R.Ahead)
    {
        UE_LOG(LogTrainTest, Display, TEXT("AHEAD %s %.0f m, top %.0f km/h, brake %.2f m/s2"), Name, Ahead / 100, T->mConsistData.MaxSpeed * Kmh, T->mConsistData.MaxBrakeDeceleration / 100);
        if (R.C.Act.StartsWith(TEXT("look")))
            Ahead *= FCString::Atof(*R.C.Act.Mid(4));
        R.Ahead = Ahead;
    }
    const double V = FMath::Abs(T->mSimulationData.Velocity), Dt = Now - R.LastAt;
    if (R.LastAt > 0 && Dt > 0)
    {
        const double A = (V - R.LastV) / Dt / 100;
        R.MaxAcc = FMath::Max(R.MaxAcc, A);
        if (-A > R.MaxDec)
            R.MaxDec = -A, R.DecV = R.LastV, R.DecDist = T->mAtcData.CurrentConnectionDistance;
    }
    R.LastV = V, R.LastAt = Now;
    if (V > R.MaxV)
        R.MaxV = V, R.TopAt = Now;
    const TArray<TObjectPtr<AFGRailroadVehicle>> &Cars = T->mConsistData.Vehicles;
    for (int32 I = 1; I < Cars.Num(); ++I)
        if (Cars[I] && Cars[I - 1])
            R.MaxGap = FMath::Max(R.MaxGap, FMath::Abs(FVector::Dist(Cars[I]->GetActorLocation(), Cars[I - 1]->GetActorLocation()) - Car));
    Act(R, T, V, Now);
    if (R.C.bLoad && R.C.Act != TEXT("hold") && R.C.Act != TEXT("topup") && !R.C.Act.StartsWith(TEXT("full")))
        for (auto &P : R.Cargo[0])
            if (P.IsValid())
                Fill(P->GetInventory());
    for (auto &P : R.Cargo[1])
        if (UFGInventoryComponent *I = P.IsValid() ? P->GetInventory() : nullptr)
            if (const int32 N = I->GetNumItems(Plate))
                I->Remove(Plate, N), R.Delivered += N;
    if (T->IsDerailed() != R.bDerailed)
    {
        R.bDerailed = T->IsDerailed();
        UE_LOG(LogTrainTest, Warning, TEXT("DERAIL %s %d at %.0f km/h"), Name, R.bDerailed, V * Kmh);
    }
    if (const int32 Err = int32(T->GetSelfDrivingError()); Err != R.Error)
    {
        UE_LOG(LogTrainTest, Display, TEXT("ERROR-STATE %s %d -> %d at %.1f s"), Name, R.Error, Err, Now - Started);
        R.Error = Err;
    }

    if (AFGTrain *O = R.Second.Get())
    {
        const int32 St = int32(O->mSelfDrivingData.State), Err = int32(O->GetSelfDrivingError());
        if (O->IsDerailed() != R.bSecondDerailed)
        {
            R.bSecondDerailed = O->IsDerailed();
            UE_LOG(LogTrainTest, Warning, TEXT("DERAIL %s second %d"), Name, R.bSecondDerailed);
        }
        if (St != R.SecondState || Now >= R.NextNote)
        {
            FString Lights;
            for (auto &S : R.Signals)
                Lights += FString::Printf(TEXT(" %d/%d"), int32(S->GetAspect()), int32(S->GetBlockValidation()));
            UE_LOG(LogTrainTest, Display, TEXT("SECOND %s at %.0f s: state %d error %d stop %d v %.0f km/h, aspect ahead %d in %.0f m, waited %.0f s | first: state %d stop %d v %.0f | signals%s"), Name, Now - Started, St, Err,
                   O->GetTimeTable()->GetCurrentStop(), FMath::Abs(O->mSimulationData.Velocity) * Kmh, int32(O->mAtcData.NextRestrictiveSignalAspect), O->mAtcData.NextRestrictiveSignalDistance / 100,
                   O->mSelfDrivingData.TimeWaitingAtSignal, R.State, T->GetTimeTable()->GetCurrentStop(), V * Kmh, *Lights);
            R.SecondState = St, R.NextNote = Now + 5;
        }
    }
    const int32 State = int32(T->mSelfDrivingData.State);
    if (State == R.State)
        return;
    const AFGLocomotive *Loco = T->GetMultipleUnitMaster();
    const int32 Stop = T->GetTimeTable() ? T->GetTimeTable()->GetCurrentStop() : -1;
    UE_LOG(LogTrainTest, Display, TEXT("STATE %s %d -> %d after %.2f s | next stop %d dock %d v %.0f km/h max %.0f km/h | acc %.2f dec %.2f m/s2 (from %.0f km/h, %.0f cm to end) gap %.1f cm | to end %.0f cm power %d mass %.0f t top %.0f brake %.2f m/s2"),
           Name, R.State, State, Now - R.StateAt, Stop, int32(T->GetDockingState()), V * Kmh, R.MaxV * Kmh, R.MaxAcc, R.MaxDec, R.DecV * Kmh, R.DecDist, R.MaxGap, T->mAtcData.CurrentConnectionDistance,
           Loco && Loco->HasPower(), T->mConsistData.Mass / 1000, T->mConsistData.MaxSpeed * Kmh, T->mConsistData.MaxBrakeDeceleration / 100);
    if (State == int32(ESelfDrivingLocomotiveState::SDLS_Docking) && Stop == 1) // docked at A: a full lap
    {
        if (R.LapAt >= 0)
            UE_LOG(LogTrainTest, Display, TEXT("LAP %s %.1f s, delivered %lld = %.0f/min"), Name, Now - R.LapAt, R.Delivered - R.AtLap, (R.Delivered - R.AtLap) * 60.0 / (Now - R.LapAt));
        R.LapAt = Now, R.AtLap = R.Delivered;
    }
    R.State = State, R.StateAt = Now;
    R.MaxV = R.MaxAcc = R.MaxDec = R.MaxGap = 0;
}
#include "RailcarTest.inl"
} // namespace

class FTrainTestModule : public FDefaultGameModuleImpl
{
  public:
    virtual void StartupModule() override
    {
        FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float) {
            if (!GEngine)
                return true;
            for (const FWorldContext &Context : GEngine->GetWorldContexts())
            {
                UWorld *W = Context.World();
                if (!W || !W->IsGameWorld() || W->GetNetMode() != NM_DedicatedServer || !W->HasBegunPlay() || !AFGRailroadSubsystem::Get(W) || !AFGBuildableSubsystem::Get(W) ||
                    W->GetTimeSeconds() < 20)
                    continue;
                static bool bTrains = false;
                if (TestWorld.Get() != W)
                    TestWorld = W, bTrains = false, Build(W);
                // Tracks first, trains once the graphs are made.
                if (!bTrains && W->GetTimeSeconds() > Started + 5)
                {
                    bTrains = true;
                    Railcar::Trains(W);
                    for (FRig &R : Rigs)
                        if (R.C.Act == TEXT("queue") || R.C.Act == TEXT("crash"))
                            BuildTrain(W, R, true);
                    for (FRig &R : Rigs)
                        UE_LOG(LogTrainTest, Display, TEXT("BUILT %s train %d, %d tracks, graph %d, station graph %d"), *R.C.Name, BuildTrain(W, R), R.Tracks.Num(), R.Tracks[0]->GetTrackGraphID(),
                               R.Station[1]->GetTrackGraphID());
                }
                for (FRig &R : Rigs)
                    Poll(R, W->GetTimeSeconds());
                if (bTrains)
                    for (auto &L : Railcar::Lines)
                        Railcar::Poll(*L, W->GetTimeSeconds());
            }
            return true;
        }));
    }
};
IMPLEMENT_MODULE(FTrainTestModule, TrainTest)
