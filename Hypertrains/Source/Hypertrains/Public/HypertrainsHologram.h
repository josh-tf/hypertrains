#pragma once
#include "CoreMinimal.h"
#include "FGConstructDisqualifier.h"
#include "Hologram/FGRailroadVehicleHologram.h"
#include "Hologram/FGTrainStationHologram.h"
#include "HypertrainsHologram.generated.h"

class AFGBuildableTrainPlatform;
class AFGRailroadVehicle;

/** A train stands on the platform, or it is one that can't be swapped now. */
UCLASS()
class HYPERTRAINS_API UHypertrainsBusy : public UFGConstructDisqualifier
{
    GENERATED_BODY()
  public:
    UHypertrainsBusy() { mDisqfualifyingText = NSLOCTEXT("Hypertrains", "Busy", "Stop the train first, away from its platforms"); }
};

/** A Hyper platform or station: placed as the game's, or built over one of its kind, which it takes over from. */
UCLASS()
class HYPERTRAINS_API AHypertrainsPlatformHologram : public AFGTrainStationHologram
{
    GENERATED_BODY()
  public:
    AHypertrainsPlatformHologram();
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty> &OutLifetimeProps) const override;
    virtual void BeginPlay() override;
    virtual bool IsValidHitResult(const FHitResult &Hit) const override;
    virtual bool TryUpgrade(const FHitResult &Hit) override;
    virtual void PostHologramPlacement(const FHitResult &Hit, bool bCallForChildren) override;
    virtual AActor *Construct(TArray<AActor *> &OutChildren, FNetConstructionID ConstructionID) override;
    virtual AActor *GetUpgradedActor() const override;
    virtual bool CanNudgeHologram() const override { return !mUpgradeTarget && Super::CanNudgeHologram(); }

  protected:
    virtual void CheckValidPlacement() override;
    virtual void PreConfigureActor(AFGBuildable *Building) override;
    virtual void ConfigureActor(AFGBuildable *Building) const override;
    virtual void ConfigureComponents(AFGBuildable *Building) const override;

  private:
    friend struct FHypertrainsSelfTest;
    AFGBuildableTrainPlatform *TargetOf(const FHitResult &Hit) const;
    /** CustomSerialization sends it to the server with the build, as the game's own holograms do theirs. */
    UPROPERTY(Replicated, CustomSerialization)
    TObjectPtr<AFGBuildableTrainPlatform> mUpgradeTarget;
    /** Which way it goes: the game's own station hologram's arrow. */
    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> Arrow;
};

/** The same for a locomotive or freight car. */
UCLASS()
class HYPERTRAINS_API AHypertrainsVehicleHologram : public AFGRailroadVehicleHologram
{
    GENERATED_BODY()
  public:
    AHypertrainsVehicleHologram();
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty> &OutLifetimeProps) const override;
    virtual void BeginPlay() override;
    virtual bool IsValidHitResult(const FHitResult &Hit) const override;
    virtual bool TryUpgrade(const FHitResult &Hit) override;
    virtual AActor *GetUpgradedActor() const override;

  protected:
    virtual void CheckValidPlacement() override;
    virtual AFGVehicle *ConstructVehicle(FNetConstructionID ConstructionID) const override;

  private:
    AFGRailroadVehicle *TargetOf(const FHitResult &Hit) const;
    UPROPERTY(Replicated, CustomSerialization)
    TObjectPtr<AFGRailroadVehicle> mUpgradeTarget;
    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> Arrow;
};
