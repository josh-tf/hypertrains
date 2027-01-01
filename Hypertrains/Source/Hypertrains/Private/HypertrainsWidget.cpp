// The window of a Hyper station and of the Train Console: the routes, with their stops, trains and rules, and a list of every train.
#include "Buildables/FGBuildableRailroadStation.h"
#include "EngineUtils.h"
#include "FGHUD.h"
#include "FGInputLibrary.h"
#include "FGPlayerController.h"
#include "FGTrainStationIdentifier.h"
#include "Framework/Application/SlateApplication.h"
#include "Hypertrains.h"
#include "HypertrainsStyle.h"
#include "HypertrainsTiers.h"
#include "InputCoreTypes.h"
#include "UI/FGGameUI.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SOverlay.h"

namespace
{
using namespace HypertrainsUi;

bool IsTyping()
{
    const TSharedPtr<SWidget> Focus = FSlateApplication::Get().GetKeyboardFocusedWidget();
    return Focus && Focus->GetType() == FName(TEXT("SEditableText"));
}
FText UseKey(APlayerController *Player)
{
    const FText Key = Player ? UFGInputLibrary::GetInputActionNameAsText(Player, FName(TEXT("PlayerActions_Use"))) : FText();
    return Key.IsEmpty() ? FText::FromString(TEXT("E")) : Key;
}
FText NameOf(const AFGTrainStationIdentifier *Station)
{
    const FText Name = IsValid(Station) ? Station->GetStationName() : FText();
    return Name.IsEmpty() ? NSLOCTEXT("Hypertrains", "UiUnnamedStation", "Unnamed station") : Name;
}
FText NameOf(const FHypertrainsRoute &Route)
{
    return Route.Name.Len() ? FText::FromString(Route.Name)
           : Route.Id       ? FText::Format(NSLOCTEXT("Hypertrains", "UiUnnamedRoute", "Route {0}"), FText::AsNumber(Route.Id))
                            : NSLOCTEXT("Hypertrains", "UiNewRoute", "New route");
}
FText NameOf(const FHypertrainsTrainInfo &Train) { return Train.Name.IsEmpty() ? NSLOCTEXT("Hypertrains", "UiUnnamedTrain", "Unnamed train") : Train.Name; }
FText NameOf(EHypertrainsStatus Status)
{
    switch (Status)
    {
    case EHypertrainsStatus::Derailed: return NSLOCTEXT("Hypertrains", "StatusDerailed", "Derailed");
    case EHypertrainsStatus::NoPower: return NSLOCTEXT("Hypertrains", "StatusNoPower", "No power");
    case EHypertrainsStatus::NoPath: return NSLOCTEXT("Hypertrains", "StatusNoPath", "No path to its next stop");
    case EHypertrainsStatus::NoStops: return NSLOCTEXT("Hypertrains", "StatusNoStops", "No stops to go to");
    case EHypertrainsStatus::LongWait: return NSLOCTEXT("Hypertrains", "StatusLongWait", "Long wait at a signal");
    case EHypertrainsStatus::Driving: return NSLOCTEXT("Hypertrains", "StatusDriving", "Under way");
    case EHypertrainsStatus::Docked: return NSLOCTEXT("Hypertrains", "StatusDocked", "At a station");
    case EHypertrainsStatus::WaitStock: return NSLOCTEXT("Hypertrains", "StatusWaitStock", "Waiting: every stop has enough");
    case EHypertrainsStatus::WaitLoad: return NSLOCTEXT("Hypertrains", "StatusWaitLoad", "Waiting for a load");
    case EHypertrainsStatus::ByPlayer: return NSLOCTEXT("Hypertrains", "StatusByPlayer", "Driven by a player");
    default: return NSLOCTEXT("Hypertrains", "StatusParked", "Parked, autopilot off");
    }
}
/** A typed whole number: anything but digits is passed over, so "1,200" and "1 200" both read 1200. */
int32 Typed(const FString &Text, int32 Most)
{
    int64 Value = 0;
    for (const TCHAR Char : Text)
        if (Char >= '0' && Char <= '9')
            Value = FMath::Min<int64>(Value * 10 + (Char - '0'), Most);
    return int32(Value);
}
FText NumberOrBlank(int32 Value) { return Value > 0 ? FText::FromString(FString::FromInt(Value)) : FText::GetEmpty(); }

/** What "when full" and "or after a time" start at. */
constexpr int32 UsualLoad = 100, UsualWait = 120;

TSharedRef<SWidget> Caption(const FText &Value) { return Line(Value, 12, TextMuted, true); }
TSharedRef<SEditableTextBox> Field(const FText &Value, const TAttribute<FText> &Hint, int32 Longest, TFunction<void(const FString &)> Changed)
{
    return SNew(SEditableTextBox).Style(&InputStyle()).Text(Value).HintText(Hint).MaximumLength(Longest).SelectAllTextWhenFocused(true).ClearKeyboardFocusOnCommit(false).OnTextChanged_Lambda([Changed](const FText &Text) { Changed(Text.ToString()); });
}
TSharedRef<SWidget> Labelled(const FText &Label, const TSharedRef<SWidget> &Body)
{
    return SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 5)[Caption(Label)] + SVerticalBox::Slot().AutoHeight()[Body];
}
TSharedRef<SWidget> List(TSharedPtr<SVerticalBox> &Into, float Height)
{
    return SNew(SBox).HeightOverride(Height)[SNew(SScrollBox).ScrollWhenFocusChanges(EScrollWhenFocusChanges::InstantScroll) + SScrollBox::Slot()[SAssignNew(Into, SVerticalBox)]];
}
/** A cell of the trains list. */
TSharedRef<SWidget> Cell(const TSharedRef<SWidget> &Body, float Width) { return SNew(SBox).WidthOverride(Width).VAlign(VAlign_Center).Padding(FMargin(0, 0, 10, 0))[Body]; }
} // namespace

UHypertrainsWindow::UHypertrainsWindow(const FObjectInitializer &ObjectInitializer) : Super(ObjectInitializer)
{
    mSupportsCaching = false;
    mSupportsStacking = false;
    SetIsFocusable(true);
    mUseKeyboard = true;
    mUseMouse = true;
    mCaptureInput = true;
    mDisablePlayerActions = true;
    mDisableBuildGunActions = true;
    mDisablePlayerEquipmentManagement = true;
    mFlushMouseKeysOnOpen = true;
    mDesiredHorizontalAlignment = HAlign_Fill;
    mDesiredVerticalAlignment = VAlign_Fill;
    mDesiredAlignmentSize = FSlateChildSize(ESlateSizeRule::Fill);
}

#if WITH_DEV_AUTOMATION_TESTS
UHypertrainsRemoteCallObject *HypertrainsWikiRemote = nullptr; // Tests/HypertrainsWikiCaptureTest.cpp
#endif
UHypertrainsRemoteCallObject *UHypertrainsWindow::Remote() const
{
#if WITH_DEV_AUTOMATION_TESTS
    if (HypertrainsWikiRemote)
        return HypertrainsWikiRemote;
#endif
    auto *Player = Cast<AFGPlayerController>(GetOwningPlayer());
    return Player ? Player->GetRemoteCallObjectOfClass<UHypertrainsRemoteCallObject>() : nullptr;
}
const FHypertrainsTrainInfo *UHypertrainsWindow::InfoOf(int32 Train) const
{
    const auto *From = Remote();
    return From ? From->Trains.FindByPredicate([Train](const FHypertrainsTrainInfo &Each) { return Each.Id == Train; }) : nullptr;
}
AFGBuildableRailroadStation *UHypertrainsWindow::Here() const { return Cast<AFGBuildableRailroadStation>(mInteractObject); }

TSharedRef<SWidget> UHypertrainsWindow::RebuildWidget()
{
    if (const auto *From = Remote())
        SeenSaves = From->Saves;
    // Opens on the route that stops here, or on a new one that starts here.
    AFGTrainStationIdentifier *Station = Here() ? Here()->GetStationIdentifier() : nullptr;
    const AHypertrainsSubsystem *Subsystem = HypertrainsStore(this);
    const FHypertrainsRoute *First = Subsystem ? Subsystem->GetRoutes().FindByPredicate([Station](const FHypertrainsRoute &Route) {
        return !Station || Route.Stops.ContainsByPredicate([Station](const FHypertrainsStop &Stop) { return Stop.Station == Station; });
    }) : nullptr;
    Edited = First ? *First : FHypertrainsRoute();
    if (!First && Station)
        Edited.Stops.AddDefaulted_GetRef().Station = Station;

    const auto TabButton = [this](bool bTab, const FText &Label) {
        return SNew(SBox).MinDesiredWidth(150).HeightOverride(42)[Action(Label, [this, bTab] {
            Show(bTab);
            return FReply::Handled();
        }, [this, bTab] { return bTrains == bTab; })];
    };
    const FText Title = Here() ? NameOf(Station) : NSLOCTEXT("Hypertrains", "Console", "Train Console");
    const auto TitleBar = Surface(SNew(SHorizontalBox) + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(16, 0)[Line(Title, 18)] +
                                      SHorizontalBox::Slot().AutoWidth()[TabButton(false, NSLOCTEXT("Hypertrains", "UiRoutes", "Routes"))] +
                                      SHorizontalBox::Slot().AutoWidth().Padding(6, 0)[TabButton(true, NSLOCTEXT("Hypertrains", "UiTrains", "Trains"))] +
                                      SHorizontalBox::Slot().AutoWidth()[SNew(SBox).ToolTipText(NSLOCTEXT("Hypertrains", "UiClose", "Close")).WidthOverride(54).HeightOverride(42)[Action(FText::FromString(TEXT("×")), [this] { return Close(); })]],
                                  FSlateColor(Hex(TEXT("3E3E3E"))), FMargin(0));
    const auto Footer = Surface(
        SNew(SHorizontalBox) +
            SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 10, 0)[SNew(SBox)
                                                                        .MinDesiredWidth(140)
                                                                        .Visibility_Lambda([this] { return bTrains ? EVisibility::Collapsed : EVisibility::Visible; })[Action(
                                                                            NSLOCTEXT("Hypertrains", "UiSave", "Save"), [this] { return Save(); }, [this] { return bDirty || !Edited.Id; })]] +
            SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 14, 0)[SNew(SBox).Visibility(Here() ? EVisibility::Visible : EVisibility::Collapsed)[Action(NSLOCTEXT("Hypertrains", "UiStationMenu", "Station menu"), [this] { return StationMenu(); })]] +
            SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Line(TAttribute<FText>::CreateLambda([this, Key = UseKey(GetOwningPlayer())] {
                                                                               return Dropping >= 0         ? NSLOCTEXT("Hypertrains", "UiDrop", "This route has changes that are not saved. Click again to drop them.")
                                                                                      : bDirty && !bTrains ? NSLOCTEXT("Hypertrains", "UiDirty", "Changes are not saved yet")
                                                                                                           : FText::Format(NSLOCTEXT("Hypertrains", "UiKeys", "{0} or Esc closes this window"), Key);
                                                                           }),
                                                                           12, TextMuted)] +
            SHorizontalBox::Slot().AutoWidth()[Action(NSLOCTEXT("Hypertrains", "UiClose", "Close"), [this] { return Close(); })],
        FSlateColor(PanelRaised), FMargin(14, 10));
    const auto Window = SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight()[TitleBar] +
                        SVerticalBox::Slot().AutoHeight()[Surface(SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight()[SAssignNew(Tab, SBox).HeightOverride(700)] + SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)[Footer],
                                                                  FSlateColor(Panel), FMargin(8))];
    // Shrunk to fit a small screen or a large interface scale.
    SAssignNew(ContentRoot, SBox)[SNew(SOverlay) + SOverlay::Slot()[Surface(SNullWidget::NullWidget, FSlateColor(FLinearColor(0, 0, 0, .38f)), FMargin(0))] +
                                  SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(24)
                                      [SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)[SNew(SBox).WidthOverride(1240)[Window]]]];
    Show(bTrains);
    return ContentRoot.ToSharedRef();
}

void UHypertrainsWindow::Show(bool bTrainsTab)
{
    bTrains = bTrainsTab;
    Dropping = -1;
    if (!Tab)
        return;
    RouteList.Reset();
    StopList.Reset();
    StationList.Reset();
    TrainList.Reset();
    SeenRoutes.Reset();
    SeenTrains.Reset();
    Tab->SetContent(bTrains ? TrainsTab() : RoutesTab());
    FillRoutes();
    FillStops();
    FillStations();
    FillTrains();
}

bool UHypertrainsWindow::MayDrop(int32 For)
{
    // The first Esc can reach the window more than once, and that is not an answer.
    const double Now = FPlatformTime::Seconds();
    if (!bDirty || (Dropping == For && Now - AskedAt > .2))
        return true;
    if (Dropping != For)
        AskedAt = Now;
    Dropping = For;
    return false;
}

void UHypertrainsWindow::Open(int32 Route)
{
    if (!MayDrop(Route))
        return;
    const AHypertrainsSubsystem *Subsystem = HypertrainsStore(this);
    const FHypertrainsRoute *Found = Subsystem ? Subsystem->Find(Route) : nullptr;
    Edited = Found ? *Found : FHypertrainsRoute();
    bDirty = false;
    NewUntil = 0.;
    Joining.Reset();
    Show(false);
}

TSharedRef<SWidget> UHypertrainsWindow::RoutesTab()
{
    const auto OrderButton = [this](EHypertrainsOrder Order, const FText &Label) {
        return Action(
            Label,
            [this, Order] {
                bDirty |= Edited.Order != Order;
                Edited.Order = Order;
                return FReply::Handled();
            },
            [this, Order] { return Edited.Order == Order; });
    };
    // When a train leaves a stop that loads: once it has loaded, when full, or when full or after a time. The route's two numbers say which.
    const auto Leaves = [this] { return Edited.LongestWait ? 2 : Edited.MinLoad ? 1 : 0; };
    const auto LoadField = Field(NumberOrBlank(Edited.MinLoad), TAttribute<FText>::CreateLambda([this] { return Edited.LongestWait ? NSLOCTEXT("Hypertrains", "UiLoadAny", "Any") : FText::AsNumber(UsualLoad); }), 3,
                                 [this](const FString &Text) {
                                     Edited.MinLoad = Typed(Text, 100);
                                     if (!Edited.MinLoad && !Edited.LongestWait)
                                         Edited.MinLoad = UsualLoad; // left empty, it stays "when full"
                                     bDirty = true;
                                 });
    const auto WaitField = Field(NumberOrBlank(Edited.LongestWait), FText::AsNumber(UsualWait), 4, [this](const FString &Text) {
        Edited.LongestWait = Typed(Text, FHypertrainsRoute::MaxWait);
        if (!Edited.LongestWait)
            Edited.LongestWait = UsualWait;
        bDirty = true;
    });
    const auto LeaveButton = [this, Leaves, LoadField, WaitField](int32 When, const FText &Label) {
        return Action(
            Label,
            [this, Leaves, LoadField, WaitField, When] {
                if (Leaves() == When)
                    return FReply::Handled();
                // The fields keep what was typed while they are hidden.
                const auto Read = [](const TSharedRef<SEditableTextBox> &From, int32 Usual, int32 Most) {
                    if (!Typed(From->GetText().ToString(), Most))
                        From->SetText(NumberOrBlank(Usual));
                    return Typed(From->GetText().ToString(), Most);
                };
                const int32 Load = When > 0 ? Read(LoadField, UsualLoad, 100) : 0, Wait = When > 1 ? Read(WaitField, UsualWait, FHypertrainsRoute::MaxWait) : 0;
                Edited.MinLoad = Load;
                Edited.LongestWait = Wait;
                bDirty = true;
                return FReply::Handled();
            },
            [Leaves, When] { return Leaves() == When; });
    };
    const auto LoadBox = Labelled(NSLOCTEXT("Hypertrains", "UiFull", "FULL MEANS (%)"), LoadField), WaitBox = Labelled(NSLOCTEXT("Hypertrains", "UiLongest", "LONGEST WAIT (S)"), WaitField);
    LoadBox->SetVisibility(TAttribute<EVisibility>::CreateLambda([Leaves] { return Leaves() > 0 ? EVisibility::Visible : EVisibility::Hidden; }));
    WaitBox->SetVisibility(TAttribute<EVisibility>::CreateLambda([Leaves] { return Leaves() > 1 ? EVisibility::Visible : EVisibility::Hidden; }));
    const auto LeaveHint = TAttribute<FText>::CreateLambda([this] {
        const FText Load = FText::AsNumber(Edited.MinLoad), Wait = FText::AsNumber(Edited.LongestWait);
        return Edited.LongestWait && Edited.MinLoad ? FText::Format(NSLOCTEXT("Hypertrains", "UiLeaveTimeHint", "Leaves once the train is {0}% full, or after {1} seconds, whichever comes first."), Load, Wait)
               : Edited.LongestWait                 ? FText::Format(NSLOCTEXT("Hypertrains", "UiLeaveAnyHint", "Loads what is there, then leaves. A docking rule of the game can hold it for {0} seconds at most."), Wait)
               : Edited.MinLoad                     ? FText::Format(NSLOCTEXT("Hypertrains", "UiLeaveFullHint", "Waits until the train is {0}% full, however long that takes."), Load)
                                                    : NSLOCTEXT("Hypertrains", "UiLeaveOnceHint", "Loads what is there, then leaves.");
    });
    const auto Left = SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[Caption(NSLOCTEXT("Hypertrains", "UiRoutesCaption", "ROUTES"))] +
                      SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[Action(NSLOCTEXT("Hypertrains", "UiNewRoute", "New route"), [this] {
                          Open(0);
                          return FReply::Handled();
                      }, [this] { return !Edited.Id; })] +
                      SVerticalBox::Slot().FillHeight(1)[List(RouteList, 520)] + SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)[Action(NSLOCTEXT("Hypertrains", "UiDelete", "Delete this route"), [this] {
                          bDirty = true; // so it asks first
                          if (!Edited.Id || !MayDrop(MAX_int32))
                              return FReply::Handled();
                          if (auto *To = Remote())
                              To->Server_DeleteRoute(Edited.Id);
                          Open((bDirty = false, 0));
                          return FReply::Handled();
                      })];
    const auto Middle =
        SNew(SVerticalBox) +
        SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)[Labelled(NSLOCTEXT("Hypertrains", "UiName", "NAME"), SAssignNew(NameField, SEditableTextBox)
                                                                                                                      .Style(&InputStyle())
                                                                                                                      .Text(FText::FromString(Edited.Name))
                                                                                                                      .HintText(NameOf(Edited))
                                                                                                                      .MaximumLength(FHypertrainsRoute::MaxName)
                                                                                                                      .ClearKeyboardFocusOnCommit(false)
                                                                                                                      .OnTextChanged_Lambda([this](const FText &Text) {
                                                                                                                          Edited.Name = Text.ToString();
                                                                                                                          bDirty = true;
                                                                                                                      }))] +
        SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[Caption(NSLOCTEXT("Hypertrains", "UiStops", "STOPS, AND THE ITEMS TO KEEP AT EACH"))] + SVerticalBox::Slot().FillHeight(1)[List(StopList, 300)] +
        SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)
            [SNew(SHorizontalBox) +
             SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 16, 0)
                 [Labelled(NSLOCTEXT("Hypertrains", "UiOrder", "NEXT STOP"),
                           SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[OrderButton(EHypertrainsOrder::Turns, NSLOCTEXT("Hypertrains", "UiTurns", "In turn"))] +
                               SHorizontalBox::Slot().AutoWidth()[OrderButton(EHypertrainsOrder::LowestStock, NSLOCTEXT("Hypertrains", "UiLowest", "Lowest stock"))])]] +
        SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)
            [Labelled(NSLOCTEXT("Hypertrains", "UiLeave", "LEAVE A LOADING STOP"),
                      // One row in every language: the labels shrink to fit, so the stops keep their room.
                      SNew(SHorizontalBox) + SHorizontalBox::Slot().FillContentWidth(0, 1).Padding(0, 0, 6, 0)[LeaveButton(0, NSLOCTEXT("Hypertrains", "UiLeaveOnce", "After loading once"))] +
                          SHorizontalBox::Slot().FillContentWidth(0, 1).Padding(0, 0, 6, 0)[LeaveButton(1, NSLOCTEXT("Hypertrains", "UiLeaveFull", "When full"))] +
                          SHorizontalBox::Slot().FillContentWidth(0, 1)[LeaveButton(2, NSLOCTEXT("Hypertrains", "UiLeaveTime", "When full, or after a time"))])] +
        SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)[SNew(SHorizontalBox) + SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 12, 0)[LoadBox] + SHorizontalBox::Slot().FillWidth(1)[WaitBox]] +
        SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)[Text(LeaveHint, 12, TextMuted)] +
        SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)
            [Text(NSLOCTEXT("Hypertrains", "UiHint", "A stop is skipped once its unloading platforms hold the items to keep (m³ for fluids), counting what trains are bringing. Docking rules and filters: in the station menu's timetable."), 12, TextMuted)];
    const auto Right = SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[Caption(NSLOCTEXT("Hypertrains", "UiStations", "STATIONS"))] +
                       SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[SAssignNew(SearchField, SEditableTextBox)
                                                                                 .Style(&InputStyle())
                                                                                 .HintText(NSLOCTEXT("Hypertrains", "UiSearch", "Search"))
                                                                                 .ClearKeyboardFocusOnCommit(false)
                                                                                 .OnTextChanged_Lambda([this](const FText &) { FillStations(); })] +
                       SVerticalBox::Slot().AutoHeight()[List(StationList, 230)] +
                       SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 8)[Caption(NSLOCTEXT("Hypertrains", "UiTrainsOn", "TRAINS ON THIS ROUTE"))] + SVerticalBox::Slot().FillHeight(1)[List(TrainList, 260)];
    return SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(230)[Surface(Left, FSlateColor(PanelRaised), FMargin(14))]] +
           SHorizontalBox::Slot().FillWidth(1.35f).Padding(8, 0)[Surface(Middle, FSlateColor(PanelRaised), FMargin(14))] +
           SHorizontalBox::Slot().FillWidth(1)[Surface(Right, FSlateColor(PanelRaised), FMargin(14))];
}

TSharedRef<SWidget> UHypertrainsWindow::TrainsTab()
{
    const auto Heads = SNew(SHorizontalBox) + SHorizontalBox::Slot().FillWidth(1)[Caption(NSLOCTEXT("Hypertrains", "UiHeadTrain", "TRAIN"))] +
                       SHorizontalBox::Slot().AutoWidth()[Cell(Caption(NSLOCTEXT("Hypertrains", "UiHeadStatus", "STATUS")), 290)] +
                       SHorizontalBox::Slot().AutoWidth()[Cell(Caption(NSLOCTEXT("Hypertrains", "UiHeadStop", "STOP")), 250)] +
                       SHorizontalBox::Slot().AutoWidth()[Cell(Caption(NSLOCTEXT("Hypertrains", "UiHeadLoad", "LOAD")), 80)] +
                       SHorizontalBox::Slot().AutoWidth()[Cell(Caption(NSLOCTEXT("Hypertrains", "UiHeadRoute", "ROUTE")), 220)];
    return Surface(SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[Heads] + SVerticalBox::Slot().FillHeight(1)[List(TrainList, 580)], FSlateColor(PanelRaised), FMargin(14));
}

void UHypertrainsWindow::FillRoutes()
{
    const AHypertrainsSubsystem *Subsystem = HypertrainsStore(this);
    if (!RouteList || !Subsystem)
        return;
    FString Now;
    for (const FHypertrainsRoute &Route : Subsystem->GetRoutes())
        Now += FString::Printf(TEXT("%d:%s\n"), Route.Id, *Route.Name);
    if (Now == SeenRoutes && RouteList->NumSlots())
        return;
    SeenRoutes = Now;
    RouteList->ClearChildren();
    TArray<const FHypertrainsRoute *> Sorted;
    for (const FHypertrainsRoute &Route : Subsystem->GetRoutes())
        Sorted.Add(&Route);
    Sorted.Sort([](const FHypertrainsRoute &A, const FHypertrainsRoute &B) { return NameOf(A).CompareTo(NameOf(B)) < 0; });
    for (const FHypertrainsRoute *Route : Sorted)
        RouteList->AddSlot().AutoHeight().Padding(0, 0, 4, 6)[Action(NameOf(*Route), [this, Id = Route->Id] {
            Open(Id);
            return FReply::Handled();
        }, [this, Id = Route->Id] { return Edited.Id == Id; })];
    if (Sorted.IsEmpty())
        RouteList->AddSlot().AutoHeight()[Text(NSLOCTEXT("Hypertrains", "UiNoRoutes", "None yet."), 13, TextMuted)];
}

void UHypertrainsWindow::FillStops()
{
    if (!StopList)
        return;
    StopList->ClearChildren();
    for (int32 Index = 0; Index < Edited.Stops.Num(); ++Index)
    {
        // Every change draws the list again, so an index is good for as long as its row is there.
        const auto Move = [this, Index](int32 By) {
            if (Edited.Stops.IsValidIndex(Index) && Edited.Stops.IsValidIndex(Index + By))
                Edited.Stops.Swap(Index, Index + By);
            bDirty = true;
            FillStops();
            return FReply::Handled();
        };
        const auto Keep = Field(NumberOrBlank(Edited.Stops[Index].Keep), NSLOCTEXT("Hypertrains", "UiKeepAny", "No limit"), 9, [this, Index](const FString &Text) {
            if (Edited.Stops.IsValidIndex(Index))
                Edited.Stops[Index].Keep = Typed(Text, FHypertrainsRoute::MaxKeep);
            bDirty = true;
        });
        StopList->AddSlot().AutoHeight().Padding(0, 0, 4, 6)
            [SNew(SHorizontalBox) +
             SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Line(FText::Format(NSLOCTEXT("Hypertrains", "UiStop", "{0}. {1}"), FText::AsNumber(Index + 1), NameOf(Edited.Stops[Index].Station)), 14)] +
             SHorizontalBox::Slot().AutoWidth().Padding(6, 0)[SNew(SBox).WidthOverride(110)[Keep]] +
             SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)[Action(FText::FromString(TEXT("▲")), [Move] { return Move(-1); }, nullptr, NSLOCTEXT("Hypertrains", "UiUp", "Up"))] +
             SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)[Action(FText::FromString(TEXT("▼")), [Move] { return Move(1); }, nullptr, NSLOCTEXT("Hypertrains", "UiDown", "Down"))] +
             SHorizontalBox::Slot().AutoWidth()[Action(FText::FromString(TEXT("×")), [this, Index] {
                 if (Edited.Stops.IsValidIndex(Index))
                     Edited.Stops.RemoveAt(Index);
                 bDirty = true;
                 FillStops();
                 return FReply::Handled();
             }, nullptr, NSLOCTEXT("Hypertrains", "UiRemove", "Remove"))]];
    }
    if (Edited.Stops.IsEmpty())
        StopList->AddSlot().AutoHeight()[Text(NSLOCTEXT("Hypertrains", "UiNoStops", "None yet. Add stations from the list on the right."), 13, TextMuted)];
}

void UHypertrainsWindow::FillStations()
{
    if (!StationList)
        return;
    StationList->ClearChildren();
    const FString Search = SearchField ? SearchField->GetText().ToString().TrimStartAndEnd() : FString();
    TArray<AFGTrainStationIdentifier *> Found;
    for (TActorIterator<AFGTrainStationIdentifier> It(GetWorld()); It; ++It)
        if (Search.IsEmpty() || NameOf(*It).ToString().Contains(Search))
            Found.Add(*It);
    Found.Sort([](const AFGTrainStationIdentifier &A, const AFGTrainStationIdentifier &B) { return NameOf(&A).CompareTo(NameOf(&B)) < 0; });
    for (AFGTrainStationIdentifier *Station : Found)
        StationList->AddSlot().AutoHeight().Padding(0, 0, 4, 6)
            [SNew(SHorizontalBox) + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Line(NameOf(Station), 14)] +
             SHorizontalBox::Slot().AutoWidth()[Action(NSLOCTEXT("Hypertrains", "UiAdd", "Add"), [this, Weak = TWeakObjectPtr<AFGTrainStationIdentifier>(Station)] {
                 // Twice in a row is one stop; a second visit later in the route is fine.
                 if (Weak.IsValid() && Edited.Stops.Num() < FHypertrainsRoute::MaxStops && !(Edited.Stops.Num() && Edited.Stops.Last().Station == Weak.Get()))
                 {
                     Edited.Stops.AddDefaulted_GetRef().Station = Weak.Get();
                     bDirty = true;
                 }
                 FillStops();
                 return FReply::Handled();
             })]];
    if (Found.IsEmpty())
        StationList->AddSlot().AutoHeight()[Text(NSLOCTEXT("Hypertrains", "UiNoStations", "No stations found."), 13, TextMuted)];
}

void UHypertrainsWindow::FillTrains()
{
    const auto *From = Remote();
    if (!TrainList || !From)
        return;
    // Rows read their text live. They are only made again when trains come, go or change route, so a click isn't lost.
    FString Now = FString::Printf(TEXT("%d "), Edited.Id);
    for (const FHypertrainsTrainInfo &Train : From->Trains)
        Now += FString::Printf(TEXT("%d:%d:%d "), Train.Id, Train.Route, Train.bSmart);
    if (Now == SeenTrains && TrainList->NumSlots())
        return;
    SeenTrains = Now;
    TrainList->ClearChildren();
    if (From->Trains.IsEmpty())
    {
        TrainList->AddSlot().AutoHeight()[Text(NSLOCTEXT("Hypertrains", "UiNoTrains", "No trains yet."), 13, TextMuted)];
        return;
    }
    const auto Live = [this](int32 Id, TFunction<FText(const FHypertrainsTrainInfo &)> Of) {
        return TAttribute<FText>::CreateLambda([this, Id, Of] {
            const FHypertrainsTrainInfo *Info = InfoOf(Id);
            return Info ? Of(*Info) : FText::GetEmpty();
        });
    };
    const auto TrainName = [](const FHypertrainsTrainInfo &Info) { return NameOf(Info); };
    if (bTrains)
    {
        for (const FHypertrainsTrainInfo &Train : From->Trains)
        {
            const int32 Id = Train.Id;
            const bool bTrouble = Train.Status <= EHypertrainsStatus::LongWait;
            const auto Status = Line(Live(Id, [](const FHypertrainsTrainInfo &Info) { return NameOf(Info.Status); }), 14);
            Status->SetColorAndOpacity(TAttribute<FSlateColor>::CreateLambda([this, Id] {
                const FHypertrainsTrainInfo *Info = InfoOf(Id);
                return FSlateColor(Info && Info->Status <= EHypertrainsStatus::LongWait ? Hex(TEXT("FF6A55")) : Info && (Info->Status == EHypertrainsStatus::WaitLoad || Info->Status == EHypertrainsStatus::WaitStock) ? Orange : TextPrimary);
            }));
            const AHypertrainsSubsystem *Subsystem = HypertrainsStore(this);
            const FHypertrainsRoute *Route = Subsystem ? Subsystem->Find(Train.Route) : nullptr;
            const TSharedRef<SWidget> On = Route          ? Action(NameOf(*Route), [this, Of = Route->Id] {
                Open(Of);
                return FReply::Handled();
            })
                                           : Train.bSmart ? TSharedRef<SWidget>(Line(FText::FromString(TEXT("Smart Trains")), 13, TextMuted))
                                                          : TSharedRef<SWidget>(Line(NSLOCTEXT("Hypertrains", "UiOwnTimetable", "Its own timetable"), 13, TextMuted));
            TrainList->AddSlot().AutoHeight().Padding(0, 0, 4, 6)
                [SNew(SHorizontalBox) + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Line(Live(Id, TrainName), 14, TextPrimary, bTrouble)] + SHorizontalBox::Slot().AutoWidth()[Cell(Status, 290)] +
                 SHorizontalBox::Slot().AutoWidth()[Cell(Line(Live(Id, [](const FHypertrainsTrainInfo &Info) { return Info.Stop ? NameOf(Info.Stop) : FText::GetEmpty(); }), 14), 250)] +
                 SHorizontalBox::Slot().AutoWidth()[Cell(Line(Live(Id, [](const FHypertrainsTrainInfo &Info) { return FText::AsPercent(Info.LoadPercent / 100.); }), 14), 80)] +
                 SHorizontalBox::Slot().AutoWidth()[Cell(On, 220)]];
        }
        return;
    }
    // The ones on this route first.
    TArray<const FHypertrainsTrainInfo *> Sorted;
    for (const FHypertrainsTrainInfo &Train : From->Trains)
        Sorted.Add(&Train);
    const auto IsOn = [this](const FHypertrainsTrainInfo &Train) { return Edited.Id ? Train.Route == Edited.Id : Joining.Contains(Train.Id); };
    Sorted.StableSort([&](const FHypertrainsTrainInfo &A, const FHypertrainsTrainInfo &B) { return IsOn(A) && !IsOn(B); });
    for (const FHypertrainsTrainInfo *Train : Sorted)
    {
        const int32 Id = Train->Id;
        const TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox) + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Line(Live(Id, TrainName), 14)];
        if (Train->bSmart)
            Row->AddSlot().AutoWidth().VAlign(VAlign_Center)[Line(FText::FromString(TEXT("Smart Trains")), 12, TextMuted)];
        else
        {
            const bool bOn = IsOn(*Train);
            if (Edited.Id) // its own copy of this route
                Row->AddSlot().AutoWidth().Padding(6, 0, 0, 0)[Action(NSLOCTEXT("Hypertrains", "UiCopy", "Copy"), [this, Id] {
                    if (auto *To = Remote())
                        To->Server_Assign(Id, Edited.Id, true);
                    return FReply::Handled();
                })];
            Row->AddSlot().AutoWidth().Padding(6, 0, 0, 0)[Action(bOn ? NSLOCTEXT("Hypertrains", "UiRemove", "Remove") : NSLOCTEXT("Hypertrains", "UiAdd", "Add"), [this, Id, bOn] {
                if (!Edited.Id) // goes on once the route is saved
                {
                    if (bOn)
                        Joining.Remove(Id);
                    else
                        Joining.AddUnique(Id);
                    SeenTrains.Reset();
                    FillTrains();
                }
                else if (auto *To = Remote())
                    To->Server_Assign(Id, bOn ? 0 : Edited.Id, false);
                return FReply::Handled();
            }, [bOn] { return bOn; })];
        }
        TrainList->AddSlot().AutoHeight().Padding(0, 0, 4, 6)[Row];
    }
}

void UHypertrainsWindow::NativeConstruct()
{
    Super::NativeConstruct();
    SetAllNavigationRules(EUINavigationRule::Wrap, NAME_None); // Tab stays in the window
    // Focus on the window, not a field, so the Use key closes it straight away.
    SetKeyboardFocus();
}

void UHypertrainsWindow::NativeTick(const FGeometry &Geometry, float DeltaSeconds)
{
    Super::NativeTick(Geometry, DeltaSeconds);
    auto *From = Remote();
    if (bClosing || !From || !Tab)
        return;
    if (const double Now = FPlatformTime::Seconds(); Now >= NextLook)
    {
        NextLook = Now + 1.;
        From->Server_Look();
        FillRoutes();
    }
    if (SeenSaves != From->Saves)
    {
        SeenSaves = From->Saves;
        if (!Edited.Id && From->SavedId)
        {
            Edited.Id = From->SavedId;
            for (const int32 Train : Joining)
                From->Server_Assign(Train, Edited.Id, false);
            Joining.Reset();
            NextLook = 0.;
        }
    }
    if (SeenLists != From->Lists)
    {
        SeenLists = From->Lists;
        FillTrains();
    }
}

FReply UHypertrainsWindow::Save()
{
    // A new route has no number until the server answers: a second press before that would make it twice.
    if (const double Now = FPlatformTime::Seconds(); !Edited.Id && Now < NewUntil)
        return FReply::Handled();
    else if (!Edited.Id)
        NewUntil = Now + 3.;
    if (auto *To = Remote())
    {
        To->Server_SaveRoute(Edited);
        bDirty = false;
        Dropping = -1;
    }
    return FReply::Handled();
}

FReply UHypertrainsWindow::StationMenu()
{
    UObject *Station = Here();
    const auto *Player = GetOwningPlayer();
    auto *HUD = Player ? Cast<AFGHUD>(Player->GetHUD()) : nullptr;
    UClass *Game = LoadClass<UFGInteractWidget>(nullptr, TEXT("/Game/FactoryGame/Buildable/Factory/Train/Station/Widget_TrainStationNew.Widget_TrainStationNew_C"));
    Close(LeavingForMenu);
    if (bClosing && HUD && Station && Game)
        HUD->OpenInteractUI(Game, Station);
    return FReply::Handled();
}

// As the other Hyper mods close their windows: PopWidget is the teardown the game itself uses.
FReply UHypertrainsWindow::Close(int32 For)
{
    if (bClosing || !MayDrop(For))
        return FReply::Handled();
    bClosing = true;
    if (auto *Player = GetOwningPlayer())
        if (auto *HUD = Cast<AFGHUD>(Player->GetHUD()))
            if (auto *GameUI = HUD->GetGameUI())
                GameUI->PopWidget(this);
    SetVisibility(ESlateVisibility::Collapsed);
    if (ContentRoot)
        ContentRoot->SetContent(SNullWidget::NullWidget);
    RemoveFromParent();
    return FReply::Handled();
}

FReply UHypertrainsWindow::NativeOnPreviewKeyDown(const FGeometry &Geometry, const FKeyEvent &Key)
{
    const FKey Pressed = Key.GetKey();
    if (Pressed == EKeys::Escape)
        return Key.IsRepeat() ? FReply::Handled() : Close();
    // Not while typing, where it's a letter, and not on repeat, so holding the press that opened the window doesn't shut it.
    if (!Key.IsRepeat() && !IsTyping() && UFGInputLibrary::GetAbbreviatedKeyName(Pressed).EqualTo(UseKey(GetOwningPlayer())))
        return Close();
    if (Pressed == EKeys::Tab) // the game leaves it out of its menus too
        return FReply::Handled().SetNavigation(Key.IsShiftDown() ? EUINavigation::Previous : EUINavigation::Next, ENavigationGenesis::Keyboard);
    return Super::NativeOnPreviewKeyDown(Geometry, Key);
}

FReply UHypertrainsWindow::NativeOnKeyDown(const FGeometry &Geometry, const FKeyEvent &Key)
{
    if (Key.GetKey() == EKeys::Escape)
        return Key.IsRepeat() ? FReply::Handled() : Close();
    // What a field left over must not reach the game behind it.
    return IsTyping() ? FReply::Handled() : Super::NativeOnKeyDown(Geometry, Key);
}

void UHypertrainsWindow::ReleaseSlateResources(bool ReleaseChildren)
{
    Super::ReleaseSlateResources(ReleaseChildren);
    for (auto *Box : {&ContentRoot, &Tab})
        Box->Reset();
    for (auto *Rows : {&RouteList, &StopList, &StationList, &TrainList})
        Rows->Reset();
    for (auto *Input : {&NameField, &SearchField})
        Input->Reset();
}
