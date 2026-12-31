// The Railcar's risky parts (docs/railcar.md), in place of the rigs when TRAINTEST_RIGS names a file with "railcar" in it: a locomotive with the freight
// car's mesh on 8 km of track with a station at each dead end, facing outwards. Drives there on a one-stop timetable, is turned round where it stands, comes
// back with a driver and three passengers, is driven by hand, everyone leaves ("RAILCAR done"). On that save loaded again it drives once more ("RAILCAR loaded").
// Two more lines only measure other strengths.
namespace Railcar
{
constexpr float Run = 800000.f;
struct FLine
{
    FRig R; // Station[0] at the west end, [1] at the east end
    TWeakObjectPtr<AFGTrain> Train;
    int32 Step = 0;
    double At = 0, Top = 0, Low = 0, MaxAcc = 0, MaxDec = 0, LastV = 0, LastAt = 0, Power = 0, To90 = 0, SetOff = 0;
    FVector Was = FVector::ZeroVector;
};
TArray<TUniquePtr<FLine>> Lines;
struct FPerson { TWeakObjectPtr<AFGCharacterPlayer> Who; TWeakObjectPtr<AFGDriveablePawn> Seat; FVector Sat = FVector::ZeroVector; double Drift = 0; };
TArray<FPerson> People;

void Check(const FString &What, bool bPass, const FString &Detail) { UE_LOG(LogTrainTest, Display, TEXT("RAILCAR %s %s: %s"), bPass ? TEXT("pass") : TEXT("FAIL"), *What, *Detail); }

FString Bones(USkinnedMeshComponent *Mesh)
{
    FString Out = GetNameSafe(Mesh ? Mesh->GetSkinnedAsset() : nullptr) + TEXT(":");
    for (const TCHAR *Name : {TEXT("wheelbase_front"), TEXT("wheelbase_back"), TEXT("connector_front"), TEXT("connector_back")})
        Out += FString::Printf(TEXT(" %s %d"), Name, Mesh ? Mesh->GetBoneIndex(Name) : -1);
    return Out;
}

bool bSteady = true;
/** Before it finishes spawning. */
void Dress(AFGRailroadVehicle *V)
{
    auto *Mesh = Cast<USkeletalMeshComponent>(V->GetRailroadVehicleMovementComponent()->GetMesh());
    if (!Mesh)
        Mesh = V->FindComponentByClass<USkeletalMeshComponent>();
    USkeletalMeshComponent *Theirs = nullptr;
    for (UClass *C = WagonClass; C && !Theirs; C = C->GetSuperClass())
        if (auto *Blueprint = Cast<UBlueprintGeneratedClass>(C); Blueprint && Blueprint->SimpleConstructionScript)
            for (USCS_Node *Node : Blueprint->SimpleConstructionScript->GetAllNodes())
                if (auto *Is = Cast<USkeletalMeshComponent>(Node->ComponentTemplate); Is && Is->GetSkeletalMeshAsset())
                    Theirs = Is;
    if (!Theirs)
        Theirs = Cast<AActor>(WagonClass->GetDefaultObject())->FindComponentByClass<USkeletalMeshComponent>();
    UE_LOG(LogTrainTest, Display, TEXT("RAILCAR locomotive's mesh %s"), *Bones(Mesh));
    if (Mesh && Theirs)
    {
        UE_LOG(LogTrainTest, Display, TEXT("RAILCAR anim classes: locomotive %s, freight car %s of %s; skeletons %s, %s"), *GetNameSafe(Mesh->AnimClass), *GetNameSafe(Theirs->AnimClass), *GetNameSafe(Theirs->AnimClass ? Theirs->AnimClass->GetSuperClass() : nullptr),
               *GetPathNameSafe(Mesh->GetSkeletalMeshAsset()->GetSkeleton()), *GetPathNameSafe(Theirs->GetSkeletalMeshAsset()->GetSkeleton()));
        Mesh->SetSkeletalMesh(Theirs->GetSkeletalMeshAsset());
    }
    Check(TEXT("wears the freight car's mesh"), Mesh && Theirs && Mesh->GetBoneIndex(TEXT("wheelbase_front")) >= 0 && Mesh->GetBoneIndex(TEXT("connector_back")) >= 0, Bones(Mesh));
    *At<float>(V->GetRailroadVehicleMovementComponent(), UFGRailroadVehicleMovementComponent::StaticClass(), TEXT("mMass")) = 30000;
    FRuntimeFloatCurve &Pull = *At<FRuntimeFloatCurve>(V->GetRailroadVehicleMovementComponent(), UFGLocomotiveMovementComponent::StaticClass(), TEXT("mTractiveEffortCurve"));
    float Lowest, Most;
    Pull.GetRichCurveConst()->GetValueRange(Lowest, Most);
    UE_LOG(LogTrainTest, Display, TEXT("RAILCAR pull from %g to %g, steady %d"), Lowest, Most, bSteady);
    if (bSteady) // the same at every speed
        for (FRichCurveKey &Key : Pull.EditorCurveData.Keys)
            Key.Value = Most, Key.ArriveTangent = Key.LeaveTangent = 0;
    At<FFloatInterval>(V, AFGLocomotive::StaticClass(), TEXT("mPowerConsumption"))->Max = 100;
}

void PowerUp(FRig &R)
{
    if (UFGPowerInfoComponent *Info = R.Station[0]->FindComponentByClass<UFGPowerConnectionComponent>()->GetPowerInfo())
        Info->SetBaseProduction(1e6);
}

void Build(UWorld *W)
{
    Lines.Reset(), People.Reset();
    for (TActorIterator<AFGBuildableRailroadStation> It(W); It; ++It)
        if (AFGTrainStationIdentifier *Id = It->GetStationIdentifier(); Id && Id->GetStationName().ToString().StartsWith(TEXT("railcar0 ")))
        {
            if (Lines.IsEmpty())
                Lines.Add_GetRef(MakeUnique<FLine>())->Step = 100;
            Lines[0]->R.Station[Id->GetStationName().ToString().EndsWith(TEXT("E"))] = *It;
        }
    if (Lines.Num())
    {
        for (TActorIterator<AFGTrain> It(W); It; ++It)
            if (It->GetTrainName().ToString() == TEXT("railcar0"))
                Lines[0]->Train = *It;
        PowerUp(Lines[0]->R);
        return;
    }
    for (int32 I = 0; I < 3; ++I)
    {
        FLine &L = *Lines.Add_GetRef(MakeUnique<FLine>());
        L.R.C.Name = FString::Printf(TEXT("railcar%d"), I), L.R.C.Act = TEXT("railcar"), L.R.C.Top = 500;
        L.R.C.Pull = I == 0 ? .1f : I == 1 ? .15f : .2f, L.R.C.Brake = I == 0 ? .25f : .4f;
        const FVector From(-Run / 2, I * 20000.f, 80000);
        TArray<FPiece> Pieces;
        Straight(Pieces, From, FVector::ForwardVector, Run, 0);
        for (const FPiece &P : Pieces)
            L.R.Tracks.Add(Track(W, TrackClass, P, false));
        for (int32 T = 1; T < L.R.Tracks.Num(); ++T)
            L.R.Tracks[T - 1]->GetConnection(1)->AddConnection(L.R.Tracks[T]->GetConnection(0));
        for (int32 Side = 0; Side < 2; ++Side)
        {
            const FVector Dir(Side ? 1 : -1, 0, 0), Start = Side ? From + FVector(Run, 0, 0) : From;
            AFGBuildableRailroadTrack *Own = Track(W, OwnTrackClass, {Start, Dir * Car, Start + Dir * Car, Dir * Car}, true);
            L.R.Station[Side] = Platform<AFGBuildableRailroadStation>(W, StationClass, Start + Dir * Car / 2, Dir, Own, 1);
            (Side ? L.R.Tracks.Last()->GetConnection(1) : L.R.Tracks[0]->GetConnection(0))->AddConnection(Own->GetConnection(0));
        }
        L.R.Station[0]->FindComponentByClass<UFGPowerConnectionComponent>()->AddHiddenConnection(L.R.Station[1]->FindComponentByClass<UFGPowerConnectionComponent>());
        PowerUp(L.R);
    }
}

void Trains(UWorld *W)
{
    for (auto &L : Lines)
    {
        if (L->Step >= 100)
            continue;
        for (int32 Side = 0; Side < 2; ++Side)
            L->R.Station[Side]->GetStationIdentifier()->SetStationName(FText::FromString(L->R.C.Name + (Side ? TEXT(" E") : TEXT(" W"))));
        bSteady = L->R.C.Pull < .18f;
        if (AFGRailroadVehicle *V = Vehicle(W, LocoClass, L->R, L->R.Tracks[0], 5000))
        {
            L->Train = V->GetTrain();
            L->Train->SetTrainName(FText::FromString(L->R.C.Name));
        }
    }
}

AFGLocomotive *CarOf(FLine &L) { return Cast<AFGLocomotive>(L.Train->GetFirstVehicle()); }
void Next(FLine &L, int32 Step)
{
    L.Step = Step, L.At = TestWorld->GetTimeSeconds(), L.Top = L.Low = L.Power = L.MaxAcc = L.MaxDec = L.To90 = 0, L.Was = CarOf(L)->GetActorLocation();
}

void GoTo(FLine &L, int32 Side, int32 Step)
{
    AFGTrain *T = L.Train.Get();
    AFGRailroadTimeTable *Table = T->HasTimeTable() ? T->GetTimeTable() : T->NewTimeTable();
    FTimeTableStop Stop;
    Stop.Station = L.R.Station[Side]->GetStationIdentifier();
    Stop.DockingRuleSet.DockForDuration = 0;
    Table->SetStops({Stop});
    Table->SetCurrentStop(0);
    T->SetSelfDrivingEnabled(true);
    Next(L, Step);
}
void Clear(FLine &L)
{
    L.Train->SetSelfDrivingEnabled(false);
    L.Train->GetTimeTable()->SetStops({});
}
/** 0 on its way, 1 there and its stop cleared, -1 not there in time. The dock itself is over within a frame, so where it stands tells. */
int32 Arrived(FLine &L, int32 Side, double For)
{
    if (For > 3 && FMath::Abs(L.Train->mSimulationData.Velocity) < 1 && !L.Train->IsDocked() && FVector::Dist2D(CarOf(L)->GetActorLocation(), L.R.Station[Side]->GetActorLocation()) < 100)
        return Clear(L), 1;
    return For > 200 ? (Clear(L), -1) : 0;
}

void Turn(FLine &L)
{
    AFGLocomotive *V = CarOf(L);
    const FRailroadTrackPosition Now = V->GetTrackPosition(), To(Now.Track.Get(), Now.Offset, -Now.Forward);
    FVector Where, Dir;
    To.GetWorldLocationAndDirection(Where, Dir);
    if (Dir.Dot(V->GetActorForwardVector()) > 0) // whichever way that function points
        Dir = -Dir;
    V->SetTrackPosition(To);
    V->SetActorRotation(Dir.Rotation(), ETeleportType::TeleportPhysics);
    L.Train->mSimulationData.Velocity = 0;
    L.Train->mAtcData.ClearPath();
    L.Train->RebuildConsist_Server();
}

void Board(FLine &L)
{
    UWorld *W = TestWorld.Get();
    AFGLocomotive *V = CarOf(L);
    FActorSpawnParameters Always;
    Always.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    UClass *Class = LoadClass<AFGCharacterPlayer>(nullptr, TEXT("/Game/FactoryGame/Character/Player/Char_Player.Char_Player_C"));
    int32 In = 0;
    for (int32 I = 0; I < 4; ++I)
    {
        FPerson &P = People.AddDefaulted_GetRef();
        auto *Who = W->SpawnActor<AFGCharacterPlayer>(Class, FTransform(V->GetActorLocation() + FVector(I * 200, 600, 300)), Always);
        auto *Controller = W->SpawnActor<AFGPlayerController>(W->GetAuthGameMode()->PlayerControllerClass, Always);
        Controller->Possess(Who);
        P.Who = Who;
        if (I)
        {
            auto *Seat = W->SpawnActor<ARailcarSeat>(ARailcarSeat::StaticClass(), V->GetActorTransform(), Always);
            Seat->AttachToActor(V, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
            Seat->SetActorRelativeLocation(FVector(I == 1 ? 262 : -138, I == 2 ? -105 : 105, 400)); // the model's chairs
            P.Seat = Seat;
        }
        else
            P.Seat = V;
        const bool bCan = P.Seat->CanDriverEnter(Who), bEntered = P.Seat->DriverEnter(Who);
        In += bEntered && P.Seat->GetDriver() == Who;
        UE_LOG(LogTrainTest, Display, TEXT("RAILCAR seat %d: can %d entered %d, driver %s, attached to %s, controls %s"), I, bCan, bEntered, *GetNameSafe(P.Seat->GetDriver()), *GetNameSafe(Who->GetAttachParentActor()),
               *GetNameSafe(Controller->GetPawn()));
    }
    Check(TEXT("a driver and three passengers get in"), In == 4, FString::Printf(TEXT("%d of 4"), In));
    Check(TEXT("a taken seat is refused"), !People[1].Seat->CanDriverEnter(People[2].Who.Get()), TEXT("asked by another passenger"));
}
void Sit(FLine &L)
{
    for (FPerson &P : People)
        P.Sat = CarOf(L)->GetActorTransform().InverseTransformPosition(P.Who->GetActorLocation()), P.Drift = 0;
}
void Seated(FLine &L, const FString &What)
{
    int32 In = 0;
    FString Drift;
    for (FPerson &P : People)
        In += P.Seat->GetDriver() == P.Who.Get() && P.Drift < 5, Drift += FString::Printf(TEXT(" %.1f at %s"), P.Drift, *P.Sat.ToCompactString());
    Check(What, In == 4, FString::Printf(TEXT("%d of 4 in their seats, moved in the car by (cm)%s"), In, *Drift));
}

void Poll(FLine &L, double Now)
{
    if (!L.Train.IsValid() || !CarOf(L) || L.Step < 0)
    {
        if (L.Step >= 0)
            Check(L.R.C.Name + TEXT(" exists"), false, TEXT("no train")), L.Step = -1;
        return;
    }
    AFGTrain *T = L.Train.Get();
    AFGLocomotive *V = CarOf(L);
    UFGLocomotiveMovementComponent *M = V->GetLocomotiveMovementComponent();
    const double Speed = FVector::DotProduct(V->GetVelocity(), V->GetActorForwardVector()), Sim = T->mSimulationData.Velocity, For = Now - L.At, Dt = Now - L.LastAt;
    if (Dt > 0 && L.LastAt > 0)
        L.MaxAcc = FMath::Max(L.MaxAcc, (FMath::Abs(Sim) - L.LastV) / Dt / 100), L.MaxDec = FMath::Max(L.MaxDec, (L.LastV - FMath::Abs(Sim)) / Dt / 100);
    L.LastV = FMath::Abs(Sim), L.LastAt = Now;
    L.Top = FMath::Max(L.Top, Sim), L.Low = FMath::Min(L.Low, Sim);
    if (!L.To90 && FMath::Abs(Sim) * Kmh > 450)
        L.To90 = For;
    L.Power = FMath::Max(L.Power, V->GetPowerInfo() ? V->GetPowerInfo()->GetTargetConsumption() : -1);
    if (&L == Lines[0].Get())
        for (FPerson &P : People)
            if (P.Who.IsValid() && P.Seat.IsValid() && P.Seat->GetDriver())
                P.Drift = FMath::Max(P.Drift, FVector::Dist(P.Sat, V->GetActorTransform().InverseTransformPosition(P.Who->GetActorLocation())));
    const FString Trip = FString::Printf(TEXT("%.0f s, top %.0f km/h, 450 after %.0f s, speeds up %.1f, brakes %.1f m/s2, %.0f MW, power %d, error %d, derailed %d, %.0f m from where it set off, %.0f cm from the station's middle"), For,
                                         FMath::Max(L.Top, -L.Low) * Kmh, L.To90, L.MaxAcc, L.MaxDec, L.Power, V->HasPower(), int32(T->GetSelfDrivingError()), T->IsDerailed(), FVector::Dist(L.Was, V->GetActorLocation()) / 100,
                                         FMath::Min(FVector::Dist2D(V->GetActorLocation(), L.R.Station[0]->GetActorLocation()), FVector::Dist2D(V->GetActorLocation(), L.R.Station[1]->GetActorLocation())));
    const bool bMain = &L == Lines[0].Get();
    const float Faces = V->GetActorForwardVector().X;
    auto Bail = [&] { UE_LOG(LogTrainTest, Display, TEXT("RAILCAR done early at step %d"), L.Step); L.Step = -1; };
    switch (L.Step)
    {
    case 0:
        if (For > 5)
            GoTo(L, 1, 1);
        break;
    case 1:
        if (const int32 Is = Arrived(L, 1, For))
        {
            Check(FString::Printf(TEXT("goes to the far station, pull x%g%s brakes x%g"), L.R.C.Pull, L.R.C.Pull < .18f ? TEXT(" steady") : TEXT(""), L.R.C.Brake), Is > 0 && !T->IsDerailed(), Trip);
            if (!bMain)
                L.Step = -1;
            else if (Is < 0)
                Bail();
            else
                Next(L, 2);
        }
        break;
    case 2:
        if (For > 5)
        {
            Check(TEXT("stays there once cleared"), !T->IsSelfDrivingEnabled() && FMath::Abs(Sim) < 1 && !T->GetTimeTable()->GetNumStops(), Trip);
            GoTo(L, 0, 3);
        }
        break;
    case 3:
        if (For > 15)
        {
            Check(TEXT("can't go back without turning"), FVector::Dist(L.Was, V->GetActorLocation()) < 100, Trip);
            Clear(L);
            Turn(L);
            Next(L, 4);
        }
        break;
    case 4:
        if (For > 3)
        {
            Check(TEXT("turned round where it stood"), Faces < -.99 && !T->IsDerailed() && FVector::Dist(L.Was, V->GetActorLocation()) < 5, FString::Printf(TEXT("faces %.2f, %s"), Faces, *Trip));
            Board(L);
            Next(L, 5);
        }
        break;
    case 5:
        if (For > 2)
            Sit(L), GoTo(L, 0, 6);
        break;
    case 6:
        if (const int32 Is = Arrived(L, 0, For))
        {
            Check(TEXT("comes back with four aboard"), Is > 0 && !T->IsDerailed(), Trip);
            Seated(L, TEXT("everyone stays in their seat on the way"));
            if (Is < 0)
                return Bail();
            Sit(L), Turn(L);
            Next(L, 7);
        }
        break;
    case 7:
        if (For > 3)
        {
            Check(TEXT("turns round with people aboard"), Faces > .99 && !T->IsDerailed(), FString::Printf(TEXT("faces %.2f, %s"), Faces, *Trip));
            Seated(L, TEXT("everyone turns with it"));
            Next(L, 8);
        }
        break;
    case 8: // by hand
    case 9:
    case 10:
    {
        struct
        {
            int32 Reverser, Steering;
            float Throttle, Dynamic, Air;
            bool bHorn;
        } In{L.Step == 10 ? -1 : 1, 0, L.Step == 9 ? 0.f : 1.f, 0, L.Step == 9 ? 1.f : 0.f, false};
        M->ProcessEvent(M->FindFunctionChecked(TEXT("ServerUpdateState")), &In);
        if (L.Step == 8 && For > 10)
            Check(TEXT("drives forwards by hand"), L.Top > 500 && FVector::Dist(L.Was, V->GetActorLocation()) > 500, Trip), Next(L, 9);
        else if (L.Step == 9 && (FMath::Abs(Sim) < 1 || For > 60))
            Check(TEXT("brakes by hand"), FMath::Abs(Sim) < 1, Trip), Next(L, 10);
        else if (L.Step == 10 && For > 5)
            Check(TEXT("drives backwards by hand"), L.Low < -500 && Faces > .99, FString::Printf(TEXT("lowest %.0f km/h, body speed %.0f, %s"), L.Low * Kmh, Speed * Kmh, *Trip)), Next(L, 11);
        break;
    }
    case 11:
    {
        struct
        {
            int32 Reverser = 1, Steering = 0;
            float Throttle = 0, Dynamic = 0, Air = 1;
            bool bHorn = false;
        } In;
        M->ProcessEvent(M->FindFunctionChecked(TEXT("ServerUpdateState")), &In);
        if (FMath::Abs(Sim) < 1 || For > 60)
        {
            int32 Left = 0;
            for (FPerson &P : People)
                Left += P.Seat->DriverLeave(false);
            Check(TEXT("everyone may leave"), Left == 4, FString::Printf(TEXT("%d of 4"), Left));
            Next(L, 12);
        }
        break;
    }
    case 12:
        if (For > .1)
        {
            int32 Out = 0;
            FString Each;
            for (FPerson &P : People)
            {
                const FVector At = V->GetActorTransform().InverseTransformPosition(P.Who->GetActorLocation());
                const bool bFree = !P.Who->GetAttachParentActor() && !P.Seat->GetDriver() && P.Who->GetCharacterMovement()->MovementMode != MOVE_None && P.Who->GetActorEnableCollision() && P.Who->GetController();
                Out += bFree && At.Size() < 1500;
                Each += FString::Printf(TEXT(" [free %d mode %d at %s]"), bFree, int32(P.Who->GetCharacterMovement()->MovementMode), *At.ToCompactString());
            }
            Check(TEXT("everyone stands beside it, free to walk"), Out == 4, Each);
            for (FPerson &P : People)
            {
                AController *Controller = P.Who->GetController();
                if (Controller)
                    Controller->UnPossess(), Controller->Destroy();
                P.Who->Destroy();
                if (P.Seat->IsA<ARailcarSeat>())
                    P.Seat->Destroy();
            }
            People.Reset();
            Next(L, 13);
        }
        break;
    case 13:
        if (For > 3)
        {
            UE_LOG(LogTrainTest, Display, TEXT("RAILCAR done facing %.2f"), Faces);
            L.Step = -1;
        }
        break;
    case 100:
        L.At = Now, L.Step = 101;
        break;
    case 101:
        if (For > 10)
        {
            Check(TEXT("loaded: still turned round"), Faces > .99 && !T->IsDerailed(), FString::Printf(TEXT("faces %.2f, %d cars"), Faces, T->mConsistData.Vehicles.Num()));
            GoTo(L, 1, 102);
        }
        break;
    case 102:
        if (const int32 Is = Arrived(L, 1, For))
        {
            Check(TEXT("loaded: goes to the far station (with a plain locomotive's numbers)"), Is > 0, Trip);
            UE_LOG(LogTrainTest, Display, TEXT("RAILCAR loaded"));
            L.Step = -1;
        }
        break;
    }
}
} // namespace Railcar
