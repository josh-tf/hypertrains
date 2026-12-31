#pragma once
#include "FGDriveablePawn.h"
#include "FGUseableInterface.h"
#include "HypertrainsRailcar.generated.h"

class AFGLocomotive;
class UCameraComponent;
class UInputAction;
class UInputMappingContext;
class USpringArmComponent;

/** How the Railcar answers the Use key and the dismantle tool. The game asks an actor by function name, so these are lent to our Blueprint of its
 *  locomotive at startup (as UHypertrainsReadings): a hook on the C++ functions misses calls that go through the interface. */
UCLASS()
class UHypertrainsRailcarUse : public UObject
{
    GENERATED_BODY()
  public:
    UFUNCTION(CustomThunk)
    void UpdateUseState(AFGCharacterPlayer *ByCharacter, const FVector &AtLocation, UPrimitiveComponent *ComponentHit, UPARAM(ref) FUseState &State) { checkNoEntry(); }
    DECLARE_FUNCTION(execUpdateUseState);
    UFUNCTION(CustomThunk)
    void OnUse(AFGCharacterPlayer *ByCharacter, const FUseState &State) { checkNoEntry(); }
    DECLARE_FUNCTION(execOnUse);
    UFUNCTION(CustomThunk)
    void Dismantle() { checkNoEntry(); }
    DECLARE_FUNCTION(execDismantle);
    static void Lend(UClass *Car);
};

/** A passenger's seat in the Railcar: the game's driveable pawn with nothing to drive, fixed to the car. The server makes them. They are saved, as the game puts people
 *  back in the vehicle they were saved in. */
UCLASS()
class AHypertrainsSeat : public AFGDriveablePawn
{
    GENERATED_BODY()
  public:
    AHypertrainsSeat();
    /** The keys, view and pose, on the class. */
    static void Setup(UInputMappingContext *Keys, UInputAction *Look, UAnimSequence *Pose);
    /** The free seat of a car, or null. */
    static AHypertrainsSeat *FreeIn(const AFGLocomotive *Car);
    static void PutIn(AFGLocomotive *Car);
    virtual void PreInitializeComponents() override;
    virtual void Tick(float Dt) override;
    virtual bool DriverLeave(bool bKeepDriving = false) override;
    virtual bool ShouldSave_Implementation() const override { return true; }

  protected:
    virtual void AddInputBindings(UInputComponent *Into) override;

  private:
    UPROPERTY(SaveGame)
    TObjectPtr<AFGLocomotive> Of;
    UPROPERTY(SaveGame)
    int32 Place = 0;
    UFUNCTION()
    void CarGone(AActor *Car);
    void LookAround(const struct FInputActionValue &Value);

    UPROPERTY()
    TObjectPtr<USpringArmComponent> Arm;
    UPROPERTY()
    TObjectPtr<UCameraComponent> View;
    UPROPERTY()
    TObjectPtr<UInputAction> LookAction;
    FRotator Turned = FRotator(-15., 0., 0.);
};
