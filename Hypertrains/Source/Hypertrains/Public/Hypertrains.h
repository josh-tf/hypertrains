#pragma once
#include "CoreMinimal.h"
#include "Buildables/FGBuildable.h"
#include "Configuration/ModConfiguration.h"
#include "FGBuildCategory.h"
#include "FGBuildSubCategory.h"
#include "FGRecipe.h"
#include "FGRemoteCallObject.h"
#include "FGSaveInterface.h"
#include "FGSchematic.h"
#include "FGTrainDockingRules.h"
#include "Module/GameInstanceModule.h"
#include "Module/GameWorldModule.h"
#include "Resources/FGBuildingDescriptor.h"
#include "Resources/FGVehicleDescriptor.h"
#include "Settings/FGUserSettingCategory.h"
#include "Subsystem/ModSubsystem.h"
#include "UI/FGInteractWidget.h"
#include "Unlocks/FGUnlockRecipe.h"
#include "Hypertrains.generated.h"

class AFGBuildableRailroadStation;
class AFGTrain;
class AFGTrainStationIdentifier;

DECLARE_LOG_CATEGORY_EXTERN(LogHypertrains, Log, All);

/** Heading of the per-save settings (pause menu > Mod Savegame Settings). */
UCLASS()
class HYPERTRAINS_API UHypertrainsSettingsCategory : public UFGUserSettingCategory
{
    GENERATED_BODY()
  public:
    UHypertrainsSettingsCategory() { mDisplayName = NSLOCTEXT("Hypertrains", "SettingsCategory", "Hypertrains"); }
};

/** Build menu entries, recipes and researches: one Blueprint child per tier (scripts/make-assets.py), filled in at startup. */
UCLASS(Blueprintable)
class HYPERTRAINS_API UHypertrainsBuildingDescriptor : public UFGBuildingDescriptor
{
    GENERATED_BODY()
  public:
    void Setup(UClass *Buildable, const FText &Name, const FText &Description);
};

UCLASS(Blueprintable)
class HYPERTRAINS_API UHypertrainsVehicleDescriptor : public UFGVehicleDescriptor
{
    GENERATED_BODY()
  public:
    void Setup(UClass *Vehicle, const FText &Name, const FText &Description);
};

UCLASS(Blueprintable)
class HYPERTRAINS_API UHypertrainsRecipe : public UFGRecipe
{
    GENERATED_BODY()
  public:
    UHypertrainsRecipe();
    void Setup(TSubclassOf<UFGItemDescriptor> Descriptor, const TArray<FItemAmount> &Cost)
    {
        mProduct = {FItemAmount(Descriptor, 1)};
        mIngredients = Cost;
    }
};

UCLASS()
class HYPERTRAINS_API UHypertrainsUnlock : public UFGUnlockRecipe
{
    GENERATED_BODY()
  public:
    void Add(TSubclassOf<UFGRecipe> Recipe) { mRecipes.AddUnique(Recipe); }
};

UCLASS(Blueprintable)
class HYPERTRAINS_API UHypertrainsResearch : public UFGSchematic
{
    GENERATED_BODY()
  public:
    UHypertrainsResearch();
    void Setup(const FText &Name, const FText &Description, const TArray<FItemAmount> &Cost, UTexture2D *Icon);
};

/** The shared "Hyper" build menu tab. The other Hyper mods define the same one; all use the first one loaded, ours last. */
UCLASS()
class HYPERTRAINS_API UHypertrainsHyperCategory : public UFGBuildCategory
{
    GENERATED_BODY()
  public:
    UHypertrainsHyperCategory();
};

/** Our build menu sections: stations and platforms, then trains. In the Hyper tab, or after the game's Trains. */
UCLASS()
class HYPERTRAINS_API UHypertrainsSubCategory : public UFGBuildSubCategory
{
    GENERATED_BODY()
  public:
    UHypertrainsSubCategory();
    /** Both sections into their Hyper tab order, or after Vanilla. */
    static void Place(bool bInTab, TSubclassOf<UFGCategory> Vanilla);
};
UCLASS()
class HYPERTRAINS_API UHypertrainsStationSubCategory : public UHypertrainsSubCategory
{
    GENERATED_BODY()
  public:
    UHypertrainsStationSubCategory();
};

/** Client-side preferences (pause menu > Mods): where the build menu shows our parts. */
UCLASS()
class HYPERTRAINS_API UHypertrainsConfig : public UModConfiguration
{
    GENERATED_BODY()
  public:
    UHypertrainsConfig();
};

// --- Routes ------------------------------------------------------------------------------------------------------------

UENUM()
enum class EHypertrainsOrder : uint8
{
    Turns,
    LowestStock,
};

/** What a train on a route is held at a station for. */
UENUM()
enum class EHypertrainsWait : uint8
{
    None,
    Stock, // every stop has what it needs
    Load,  // not enough cargo yet
};

/** What a train does now, worst first, for the Trains window. */
UENUM()
enum class EHypertrainsStatus : uint8
{
    Derailed,
    NoPower,
    NoPath,
    NoStops,
    LongWait, // at a signal
    Driving,  // to its next stop
    Docked,
    WaitStock,
    WaitLoad,
    ByPlayer,
    Parked,
};

USTRUCT()
struct FHypertrainsStop
{
    GENERATED_BODY()
    UPROPERTY(SaveGame)
    TObjectPtr<AFGTrainStationIdentifier> Station;
    /** The game's own docking rules and filters: what the game's timetable window sets. */
    UPROPERTY(SaveGame)
    FTrainDockingRuleSet Rules;
    /** Items or m³ to keep on its unloading platforms, 0 for no target. */
    UPROPERTY(SaveGame)
    int32 Keep = 0;
};

/** A train on a route. Server only. */
USTRUCT()
struct FHypertrainsRun
{
    GENERATED_BODY()
    UPROPERTY(SaveGame)
    TObjectPtr<AFGTrain> Train;
    /** When it came to the stop it is at (-1: under way), and when it last docked and was last seen docked there: docking again for more cargo is
     *  the same visit. */
    double Since = -1., Docked = 0., Seen = 0.;
    double NextLook = 0.;
    /** Told to go, and not off yet. */
    bool bLeaving = false;
    /** Its time was up, and it docked once more for what was waiting. */
    bool bLast = false;
    /** The route's Version its timetable was written from. */
    int32 Written = -1;
    EHypertrainsWait Wait = EHypertrainsWait::None;
};

USTRUCT()
struct FHypertrainsRoute
{
    GENERATED_BODY()
    static constexpr int32 MaxStops = 100, MaxKeep = 10000000, MaxWait = 3600, MaxName = 48;

    UPROPERTY(SaveGame)
    int32 Id = 0;
    UPROPERTY(SaveGame)
    FString Name;
    UPROPERTY(SaveGame)
    TArray<FHypertrainsStop> Stops;
    UPROPERTY(SaveGame)
    EHypertrainsOrder Order = EHypertrainsOrder::Turns;
    /** Percent of the train's room to fill before it leaves a stop that loads, and the longest to wait for that in seconds (0: no limit). */
    UPROPERTY(SaveGame)
    int32 MinLoad = 0;
    UPROPERTY(SaveGame)
    int32 LongestWait = 0;

    UPROPERTY(SaveGame, NotReplicated)
    TArray<FHypertrainsRun> Trains;
    int32 Version = 0;
};

/** One line of the Trains window. Clients don't have every train, nor what is in it, so the server sends this while a window is open. */
USTRUCT()
struct FHypertrainsTrainInfo
{
    GENERATED_BODY()
    /** The train for this session: AFGTrain's unique id on the server. */
    UPROPERTY()
    int32 Id = 0;
    UPROPERTY()
    FText Name;
    UPROPERTY()
    EHypertrainsStatus Status = EHypertrainsStatus::Parked;
    /** Where it is docked, or else where it goes. */
    UPROPERTY()
    TObjectPtr<AFGTrainStationIdentifier> Stop;
    UPROPERTY()
    uint8 LoadPercent = 0;
    UPROPERTY()
    int32 Route = 0;
    /** Smart Trains writes its timetable. */
    UPROPERTY()
    bool bSmart = false;
};

/** Keeps the routes (saved, and sent to clients for the windows) and picks each train's next stop. */
UCLASS()
class HYPERTRAINS_API AHypertrainsSubsystem : public AModSubsystem, public IFGSaveInterface
{
    GENERATED_BODY()
  public:
    AHypertrainsSubsystem();
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty> &OutLifetimeProps) const override;
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual bool ShouldSave_Implementation() const override { return true; }

    const TArray<FHypertrainsRoute> &GetRoutes() const { return Routes; }
    const FHypertrainsRoute *Find(int32 Id) const;
    const FHypertrainsRoute *RouteOf(const AFGTrain *Train) const;

    // Server. All of it checks what it is given: it comes from clients.
    /** A new route (Id 0) or a change to one. Returns its id, 0 if refused. */
    int32 SaveRoute(FHypertrainsRoute Route);
    void DeleteRoute(int32 Id);
    /** Onto a route; 0 takes it off and leaves the stops in its timetable as they are. bCopy: onto its own copy of that route. */
    bool Assign(AFGTrain *Train, int32 Id, bool bCopy = false);
    TArray<FHypertrainsTrainInfo> Look() const;
    EHypertrainsStatus StatusOf(const AFGTrain &Train) const;
    /** What trains have loaded and unloaded at one of our stations since the game started, for a monitor there. */
    struct FFlow
    {
        double Moved = 0.; // items or m³
        TSubclassOf<UFGItemDescriptor> Item;
    };
    FFlow FlowAt(const AFGBuildableRailroadStation *Station) const { return Flows.FindRef(Station); }
    AFGTrain *TrainOf(int32 Id) const;

  private:
    friend struct FHypertrainsSelfTest;
    void Run(FHypertrainsRoute &Route, FHypertrainsRun &Run);
    /** The timetable says what the route says. What the player changed in the game's own window goes into the route. */
    void Sync(FHypertrainsRoute &Route, FHypertrainsRun &Run);
    void Go(AFGTrain *Train, int32 Stop);
    void Tell(AFGTrain *Train) const;
    int32 Next(const FHypertrainsRoute &Route, const FHypertrainsRun &Run, int32 At) const;
    /** How full a stop is against its target, with what is on its way: 1 or more needs nothing. */
    float Level(const FHypertrainsStop &Stop, const AFGTrain *Except) const;
    bool IsSmart(const AFGTrain *Train) const;
    void CountFlow(const AFGTrain &Train);

    UPROPERTY(SaveGame, Replicated)
    TArray<FHypertrainsRoute> Routes;
    UPROPERTY(SaveGame)
    int32 LastId = 0;

    /** How far each train looked ahead for its stop when last set (HypertrainsGame::IsMixed). */
    TMap<TWeakObjectPtr<AFGTrain>, float> Ahead;
    /** When a Railcar last turned round for the station it is still trying to reach. */
    TMap<TWeakObjectPtr<AFGTrain>, TPair<double, int32>> Turned; // when, and how often without a way found
    TMap<TWeakObjectPtr<const AFGBuildableRailroadStation>, FFlow> Flows;
    /** What was in each freight car of a docked train when last counted. */
    TMap<TWeakObjectPtr<const AActor>, double> Held;
    TWeakObjectPtr<AActor> AutoTrains, SmartTrains;
    double NextRun = 0., NextFind = 0.;
};

/** The way from a player's window to the server and back. */
UCLASS()
class HYPERTRAINS_API UHypertrainsRemoteCallObject : public UFGRemoteCallObject
{
    GENERATED_BODY()
  public:
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty> &OutLifetimeProps) const override;
    UFUNCTION(Server, Reliable)
    void Server_SaveRoute(const FHypertrainsRoute &Route);
    UFUNCTION(Server, Reliable)
    void Server_DeleteRoute(int32 Id);
    UFUNCTION(Server, Reliable)
    void Server_Assign(int32 Train, int32 Route, bool bCopy);
    /** Asked every second while a window is open. */
    UFUNCTION(Server, Reliable)
    void Server_Look();
    UFUNCTION(Client, Reliable)
    void Client_Trains(const TArray<FHypertrainsTrainInfo> &Some, bool bFirst, bool bLast);
    /** The route just saved, so its window goes on with it. */
    UFUNCTION(Client, Reliable)
    void Client_Saved(int32 Id);

    /** Client: the last full list, how many have come, and the last route saved. */
    UPROPERTY(Transient)
    TArray<FHypertrainsTrainInfo> Trains;
    int32 Lists = 0, Saves = 0, SavedId = 0;

  private:
    UPROPERTY(Transient)
    TArray<FHypertrainsTrainInfo> Coming;
    UPROPERTY(Replicated)
    bool mForceNetField_UHypertrainsRemoteCallObject = false;
};

// --- Buildings and windows ---------------------------------------------------------------------------------------------

/** A desk that opens the Trains window from anywhere. */
UCLASS()
class HYPERTRAINS_API AHypertrainsConsole : public AFGBuildable
{
    GENERATED_BODY()
  public:
    AHypertrainsConsole();
    virtual bool IsUseable_Implementation() const override { return true; }

  private:
    UPROPERTY(VisibleAnywhere)
    TObjectPtr<UStaticMeshComponent> Desk;
};

/** Both windows in one, with a tab each: the routes, and every train. */
UCLASS()
class HYPERTRAINS_API UHypertrainsWindow : public UFGInteractWidget
{
    GENERATED_BODY()
  public:
    UHypertrainsWindow(const FObjectInitializer &ObjectInitializer);

  protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual void NativeConstruct() override;
    virtual void NativeTick(const FGeometry &Geometry, float DeltaSeconds) override;
    virtual void OnEscapePressed_Implementation() override { Close(); }
    virtual FReply NativeOnPreviewKeyDown(const FGeometry &Geometry, const FKeyEvent &Key) override;
    virtual FReply NativeOnKeyDown(const FGeometry &Geometry, const FKeyEvent &Key) override;
    virtual void ReleaseSlateResources(bool ReleaseChildren) override;
    /** The window opens on this tab. */
    bool bTrains = false;

  private:
#if WITH_DEV_AUTOMATION_TESTS
    friend class FHypertrainsWikiCaptureTest;
#endif
    UHypertrainsRemoteCallObject *Remote() const;
    const FHypertrainsTrainInfo *InfoOf(int32 Train) const;
    AFGBuildableRailroadStation *Here() const;
    void Show(bool bTrainsTab);
    void Open(int32 Route);
    /** Asks before unsaved changes are dropped: true the second time. For: the route to open, or a way to leave. */
    bool MayDrop(int32 For);
    static constexpr int32 LeavingWindow = MAX_int32 - 1;
    static constexpr int32 LeavingForMenu = MAX_int32 - 2;
    TSharedRef<SWidget> RoutesTab();
    TSharedRef<SWidget> TrainsTab();
    void FillRoutes();
    void FillStops();
    void FillStations();
    void FillTrains();
    FReply Save();
    FReply StationMenu();
    FReply Close(int32 For = LeavingWindow);

    UPROPERTY(Transient)
    FHypertrainsRoute Edited;
    bool bClosing = false, bDirty = false;
    int32 SeenLists = -1, SeenSaves = 0, Dropping = -1;
    /** Trains to put on a new route once it is saved. */
    TArray<int32> Joining;
    /** What the lists were drawn from. */
    FString SeenRoutes, SeenTrains;
    double NextLook = 0., NewUntil = 0., AskedAt = 0.;
    TSharedPtr<class SBox> ContentRoot, Tab;
    TSharedPtr<class SVerticalBox> RouteList, StopList, StationList, TrainList;
    TSharedPtr<class SEditableTextBox> NameField, SearchField;
};
UCLASS()
class HYPERTRAINS_API UHypertrainsTrainsWindow : public UHypertrainsWindow
{
    GENERATED_BODY()
  public:
    UHypertrainsTrainsWindow(const FObjectInitializer &ObjectInitializer) : Super(ObjectInitializer) { bTrains = true; }
};

/** What Hypermonitors asks a building by name (its docs/design.md, "Other mods"). Ours are Blueprints of the game's classes, which can't have
 *  functions of their own, so these are lent to them at startup (Lend). */
UCLASS()
class HYPERTRAINS_API UHypertrainsReadings : public UObject
{
    GENERATED_BODY()
  public:
    /** The station a platform belongs to; the routes that stop there, and the train that is in. */
    UFUNCTION(BlueprintPure, CustomThunk, Category = "Hypertrains")
    void GetMonitorLabel(FText &Name, FText &Route) const { checkNoEntry(); }
    DECLARE_FUNCTION(execGetMonitorLabel);
    /** A station: what trains load and unload there, and what its platforms hold. The platforms themselves are read as the game's are. */
    UFUNCTION(BlueprintPure, CustomThunk, Category = "Hypertrains")
    void GetFlowReading(double &Moved, float &Most, float &Content, float &MaxContent, bool &bFluid, bool &bOff, TSubclassOf<UFGItemDescriptor> &Item) const { checkNoEntry(); }
    DECLARE_FUNCTION(execGetFlowReading);
    static void Lend(UClass *Building, bool bStation);
};

// --- Modules -----------------------------------------------------------------------------------------------------------

UCLASS()
class HYPERTRAINS_API UHypertrainsGameInstanceModule : public UGameInstanceModule
{
    GENERATED_BODY()
  public:
    UHypertrainsGameInstanceModule();
    virtual void DispatchLifecycleEvent(ELifecyclePhase Phase) override;

  private:
    UFUNCTION()
    void PlaceInMenu();
};

UCLASS()
class HYPERTRAINS_API UHypertrainsWorldModule : public UGameWorldModule
{
    GENERATED_BODY()
  public:
    UHypertrainsWorldModule();
    virtual void DispatchLifecycleEvent(ELifecyclePhase Phase) override;
};
