// Pictures of the real windows for the wiki, drawn offscreen by Slate with made-up data.
// Does nothing without -WikiCapture=<folder>. They come out with gamma applied twice; crop and correct each with:
// magick in.png -trim +repage -set colorspace sRGB -colorspace RGB -set colorspace sRGB out.png
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../HypertrainsTiers.h"
#include "Buildables/FGBuildableRailroadStation.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "FGPlayerController.h"
#include "FGTrainStationIdentifier.h"
#include "ImageUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Slate/WidgetRenderer.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"

extern UHypertrainsRemoteCallObject *HypertrainsWikiRemote;
extern AHypertrainsSubsystem *HypertrainsWikiStore;

/** Presses the button with this label. */
static bool Press(const TSharedRef<SWidget> &In, const FString &Label, TSharedPtr<SWidget> Button = nullptr)
{
    if (In->GetTypeAsString().EndsWith(TEXT("Button")))
        Button = In;
    if (Button && In->GetTypeAsString() == TEXT("STextBlock") && StaticCastSharedRef<STextBlock>(In)->GetText().ToString() == Label)
    {
        StaticCastSharedPtr<SButton>(Button)->SimulateClick();
        return true;
    }
    FChildren *Children = In->GetChildren();
    for (int32 Index = 0; Index < Children->Num(); ++Index)
        if (Press(Children->GetChildAt(Index), Label, Button))
            return true;
    return false;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHypertrainsWikiCaptureTest, "Hypertrains.Wiki.Capture", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FHypertrainsWikiCaptureTest::RunTest(const FString &)
{
    FString Out;
    if (!FParse::Value(FCommandLine::Get(), TEXT("WikiCapture="), Out))
        return true;

    // A world of its own, for the stations the window lists and the routes it reads.
    UWorld *World = UWorld::CreateWorld(EWorldType::GamePreview, false);
    HypertrainsWikiStore = World->SpawnActor<AHypertrainsSubsystem>();
    TStrongObjectPtr<UHypertrainsRemoteCallObject> Remote(NewObject<UHypertrainsRemoteCallObject>(GetMutableDefault<AFGPlayerController>()));
    HypertrainsWikiRemote = Remote.Get();
    const auto Station = [World](const TCHAR *Name) {
        auto *Is = World->SpawnActor<AFGTrainStationIdentifier>();
        HypertrainsGame::Set<FText>(Is, AFGTrainStationIdentifier::StaticClass(), TEXT("mStationName"), FText::FromString(Name));
        return Is;
    };
    auto *Hub = Station(TEXT("Iron Hub")), *Motors = Station(TEXT("Motor Plant")), *Frames = Station(TEXT("Frame Factory")), *Outpost = Station(TEXT("North Outpost")), *Coal = Station(TEXT("Coal Ridge")),
         *Steel = Station(TEXT("Steel Works")), *Oil = Station(TEXT("Oil Coast")), *Refinery = Station(TEXT("Desert Refinery")), *Quartz = Station(TEXT("Quartz Cave"));
    const auto Route = [](const TCHAR *Name, std::initializer_list<TPair<AFGTrainStationIdentifier *, int32>> Stops, EHypertrainsOrder Order, int32 Load, int32 Wait) {
        FHypertrainsRoute R;
        R.Name = Name;
        for (const auto &[At, Keep] : Stops)
        {
            auto &Stop = R.Stops.AddDefaulted_GetRef();
            Stop.Station = At;
            Stop.Keep = Keep;
        }
        R.Order = Order;
        R.MinLoad = Load;
        R.LongestWait = Wait;
        return HypertrainsWikiStore->SaveRoute(R);
    };
    const int32 Plates = Route(TEXT("Iron plates"), {{Hub, 0}, {Motors, 9600}, {Frames, 4800}, {Outpost, 2400}}, EHypertrainsOrder::LowestStock, 80, 120);
    const int32 CoalRun = Route(TEXT("Coal to Steel Works"), {{Coal, 0}, {Steel, 0}}, EHypertrainsOrder::Turns, 100, 0);
    const int32 Fuel = Route(TEXT("Crude oil"), {{Oil, 0}, {Refinery, 6000}}, EHypertrainsOrder::Turns, 50, 300);
    const auto Train = [&Remote](const TCHAR *Name, EHypertrainsStatus Status, AFGTrainStationIdentifier *Stop, uint8 Load, int32 On) {
        auto &Info = Remote->Trains.AddDefaulted_GetRef();
        Info.Id = Remote->Trains.Num();
        Info.Name = FText::FromString(Name);
        Info.Status = Status;
        Info.Stop = Stop;
        Info.LoadPercent = Load;
        Info.Route = On;
    };
    // In the order the server sends them: trouble first, then by name.
    Train(TEXT("Old Reliable"), EHypertrainsStatus::NoPower, Quartz, 18, 0);
    Train(TEXT("Quartz Line"), EHypertrainsStatus::LongWait, Quartz, 0, 0);
    Train(TEXT("Coal Runner"), EHypertrainsStatus::WaitLoad, Coal, 62, CoalRun);
    Train(TEXT("Coal Runner 2"), EHypertrainsStatus::Driving, Steel, 100, CoalRun);
    Train(TEXT("Iron Express"), EHypertrainsStatus::Driving, Frames, 100, Plates);
    Train(TEXT("Iron Express 2"), EHypertrainsStatus::WaitStock, Hub, 100, Plates);
    Train(TEXT("Oil Tanker"), EHypertrainsStatus::Docked, Refinery, 45, Fuel);
    Train(TEXT("Railcar"), EHypertrainsStatus::ByPlayer, nullptr, 0, 0);
    Remote->Lists = 1;

    auto *Building = GetMutableDefault<AFGBuildableRailroadStation>();
    auto *Identifier = HypertrainsGame::Field<TObjectPtr<AFGTrainStationIdentifier>>(Building, AFGBuildableRailroadStation::StaticClass(), TEXT("mStationIdentifier"));
    const auto Shoot = [&](const TCHAR *Name, UClass *Class, AFGTrainStationIdentifier *At, TFunction<void(UHypertrainsWindow &)> Edit = {}) {
        *Identifier = At;
        TStrongObjectPtr<UHypertrainsWindow> W(NewObject<UHypertrainsWindow>(World, Class));
        W->Initialize();
        W->mInteractObject = At ? Building : nullptr;
        W->NextLook = MAX_dbl; // or it asks a server that isn't there
        const TSharedRef<SWidget> Slate = W->TakeWidget();
        if (Edit)
            Edit(*W);
        // More than the window; what is round it is trimmed off.
        const FVector2D Pixels = FVector2D(1340, 880) * 1.5;
        FWidgetRenderer Renderer(true, true);
        TStrongObjectPtr<UTextureRenderTarget2D> Target(FWidgetRenderer::CreateTargetFor(Pixels, TF_Bilinear, true));
        for (int32 Pass = 0; Pass < 3; ++Pass) // text that depends on size settles after the first
        {
            Renderer.DrawWidget(Target.Get(), Slate, 1.5f, Pixels, 0);
            FlushRenderingCommands();
        }
        TArray<FColor> Data;
        Target->GameThread_GetRenderTargetResource()->ReadPixels(Data);
        for (FColor &Colour : Data)
            Colour.A = 255;
        TArray64<uint8> PNG;
        FImageUtils::PNGCompressImageArray(Pixels.X, Pixels.Y, Data, PNG);
        TestTrue(FString::Printf(TEXT("Saved %s"), Name), FFileHelper::SaveArrayToFile(PNG, *(Out / Name + TEXT(".png"))));
    };
    UClass *Routes = UHypertrainsWindow::StaticClass();
    Shoot(TEXT("ui-route-stock"), Routes, Hub);
    Shoot(TEXT("ui-route-load"), Routes, Coal);
    Shoot(TEXT("ui-route-new"), Routes, Quartz, [&](UHypertrainsWindow &W) {
        W.Edited.Name = TEXT("Quartz to Oil Coast");
        W.Edited.Stops.AddDefaulted_GetRef().Station = Oil;
        W.Joining = {2};
        W.bDirty = true;
        W.Show(false);
    });
    Shoot(TEXT("ui-route-leave"), Routes, Coal, [&](UHypertrainsWindow &W) {
        const auto Is = [&](const TCHAR *Label, int32 Load, int32 Wait) {
            const bool bPressed = Press(W.ContentRoot.ToSharedRef(), Label);
            TestTrue(FString::Printf(TEXT("%s: %d%%, %d s"), Label, W.Edited.MinLoad, W.Edited.LongestWait), bPressed && W.Edited.MinLoad == Load && W.Edited.LongestWait == Wait);
        };
        Is(TEXT("When full"), 100, 0);
        TestFalse(TEXT("Pressing the chosen button changes nothing"), W.bDirty);
        Is(TEXT("When full, or after a time"), 100, 120);
        Is(TEXT("After loading once"), 0, 0);
        TestTrue(TEXT("A change to save"), W.bDirty);
        Is(TEXT("When full"), 100, 0);
        Is(TEXT("After loading once"), 0, 0);
    });
    Shoot(TEXT("ui-route-unsaved"), Routes, Hub, [&](UHypertrainsWindow &W) {
        W.bDirty = true;
        W.Close();
        W.Close(); // the same press, heard twice
        TestFalse(TEXT("Asks before it drops changes"), W.bClosing);
        W.AskedAt -= 1.;
        W.StationMenu();
        TestFalse(TEXT("Station menu asks for itself"), W.bClosing);
    });
    {
        TStrongObjectPtr<UHypertrainsWindow> W(NewObject<UHypertrainsWindow>(World));
        W->Close();
        TestTrue(TEXT("Closes at once without changes"), W->bClosing);
        W.Reset(NewObject<UHypertrainsWindow>(World));
        W->bDirty = true;
        W->Close();
        W->AskedAt -= 1.;
        W->Close();
        TestTrue(TEXT("Closes when asked again"), W->bClosing);
    }
    Shoot(TEXT("ui-trains"), UHypertrainsTrainsWindow::StaticClass(), nullptr);

    *Identifier = nullptr;
    HypertrainsWikiStore = nullptr;
    HypertrainsWikiRemote = nullptr;
    World->DestroyWorld(false);
    return true;
}
#endif
