#pragma once
#include "FGCharacterPlayer.h"
#include "FGDriveablePawn.h"
#include "RailcarSeat.generated.h"

/** A passenger's seat: the game's driveable pawn with nothing to drive, fixed to the car. Never saved. */
UCLASS()
class ARailcarSeat : public AFGDriveablePawn
{
    GENERATED_BODY()
public:
    ARailcarSeat()
    {
        RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Seat"));
        bReplicates = true;
        mIsDriverVisible = true;
    }
    /** The game puts a passenger of a pawn that isn't a vehicle at the middle of the map: put them beside the car, or on its roof if both sides are blocked. */
    virtual bool DriverLeave(bool bKeepDriving = false) override
    {
        AFGCharacterPlayer *Who = GetDriver();
        const AActor *Car = GetAttachParentActor();
        const bool bLeft = Super::DriverLeave(bKeepDriving);
        if (bLeft && Who && Car)
        {
            const FTransform At = Car->GetActorTransform();
            const FVector Seat = At.InverseTransformPosition(GetActorLocation());
            const float Side = Seat.Y < 0 ? -1 : 1;
            for (const FVector &To : {FVector(Seat.X, Side * 400, 350), FVector(Seat.X, -Side * 400, 350), FVector(Seat.X, Seat.Y, 850)})
                if (Who->TeleportTo(At.TransformPosition(To), FRotator(0, GetActorRotation().Yaw, 0)))
                    break;
        }
        return bLeft;
    }
    virtual bool ShouldSave_Implementation() const override { return false; }
};
