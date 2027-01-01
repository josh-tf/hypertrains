#pragma once
// Slate helpers of the route window: the Hyper mods' colours, font, buttons and fields. Client only.
#include "Brushes/SlateColorBrush.h"
#include "Rendering/DrawElements.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/Font.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateTypes.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Text/STextBlock.h"

namespace HypertrainsUi
{
inline FLinearColor Hex(const TCHAR *Value) { return FLinearColor(FColor::FromHex(Value)); }
inline const FLinearColor TextPrimary = Hex(TEXT("E8E8E8")), TextMuted = Hex(TEXT("ADADAD")), Orange = Hex(TEXT("E8963C"));
inline const FLinearColor Panel = Hex(TEXT("202021")), PanelRaised = Hex(TEXT("333333")), Well = Hex(TEXT("141414"));

inline FSlateFontInfo Font(float Size, bool bBold = false)
{
    Size *= .9f;
    // The game's composite font, so its weights and language fallbacks resolve.
    static TStrongObjectPtr<UFont> Family(LoadObject<UFont>(nullptr, TEXT("/Game/FactoryGame/Interface/Font/DescriptionText.DescriptionText")));
    return Family.IsValid() ? FSlateFontInfo(Family.Get(), Size, bBold ? TEXT("Bold") : TEXT("Regular"))
                            : FCoreStyle::GetDefaultFontStyle(bBold ? TEXT("Bold") : TEXT("Regular"), Size);
}
/** One line, cut with an ellipsis where it doesn't fit. */
inline TSharedRef<STextBlock> Line(const TAttribute<FText> &Value, float Size, const FLinearColor &Color = TextPrimary, bool bBold = false)
{
    return SNew(STextBlock).Text(Value).Font(Font(Size, bBold)).ColorAndOpacity(Color).OverflowPolicy(ETextOverflowPolicy::Ellipsis);
}
/** Wraps. Not on a display: wrapping needs a second frame, and those draw once. */
inline TSharedRef<STextBlock> Text(const TAttribute<FText> &Value, float Size = 15, const FLinearColor &Color = TextPrimary, bool bBold = false)
{
    return SNew(STextBlock).Text(Value).Font(Font(Size, bBold)).ColorAndOpacity(Color).AutoWrapText(true);
}
/** Lighter than the panels, and a darker orange that white text reads on. */
inline const FLinearColor ButtonGrey = Hex(TEXT("414141")), ButtonOrange = Hex(TEXT("8F5015"));
/** A button for the keyboard too: the game never draws the focus, and leaves Enter and Space out of its menus. */
class SHypertrainsButton : public SButton
{
  public:
    virtual FReply OnKeyDown(const FGeometry &Geometry, const FKeyEvent &Key) override
    {
        if (Key.GetKey() != EKeys::Enter && Key.GetKey() != EKeys::SpaceBar)
            return SButton::OnKeyDown(Geometry, Key);
        return Key.IsRepeat() ? FReply::Handled() : ExecuteOnClick();
    }
    virtual int32 OnPaint(const FPaintArgs &Args, const FGeometry &Geometry, const FSlateRect &Culling, FSlateWindowElementList &Out, int32 Layer, const FWidgetStyle &Parent, bool bParentEnabled) const override
    {
        Layer = SButton::OnPaint(Args, Geometry, Culling, Out, Layer, Parent, bParentEnabled);
        // Not after a click.
        if (HasAnyUserFocus().Get(EFocusCause::Cleared) != EFocusCause::Navigation)
            return Layer;
        static const FSlateRoundedBoxBrush Ring(FLinearColor::Transparent, 0.f, FLinearColor::White, 2.f);
        FSlateDrawElement::MakeBox(Out, ++Layer, Geometry.ToPaintGeometry(), &Ring, ESlateDrawEffect::None, FLinearColor::Transparent);
        return Layer;
    }
};
/** Shades of the button's own colour, its ButtonColorAndOpacity. */
inline const FButtonStyle &ButtonStyle()
{
    static const FButtonStyle Style = [] {
        FButtonStyle V;
        V.SetNormal(FSlateColorBrush(FLinearColor::White));
        V.SetHovered(FSlateColorBrush(FLinearColor(1.5f, 1.5f, 1.5f)));
        V.SetPressed(FSlateColorBrush(FLinearColor(2.2f, 2.2f, 2.2f)));
        V.SetDisabled(FSlateColorBrush(FLinearColor(.4f, .4f, .4f)));
        V.SetNormalPadding(FMargin(10, 5));
        V.SetPressedPadding(FMargin(10, 5));
        return V;
    }();
    return Style;
}
inline const FEditableTextBoxStyle &InputStyle()
{
    static const FEditableTextBoxStyle Style = [] {
        auto V = FCoreStyle::Get().GetWidgetStyle<FEditableTextBoxStyle>(TEXT("NormalEditableTextBox"));
        V.SetFont(Font(17)).SetForegroundColor(TextPrimary).SetFocusedForegroundColor(TextPrimary).SetBackgroundColor(FLinearColor::White).SetPadding(FMargin(12, 7));
        V.SetBackgroundImageNormal(FSlateColorBrush(Well));
        V.SetBackgroundImageHovered(FSlateColorBrush(Hex(TEXT("202020"))));
        V.SetBackgroundImageFocused(FSlateRoundedBoxBrush(Hex(TEXT("3A2F22")), 0.f, Orange, 2.f));
        V.SetBackgroundImageReadOnly(FSlateColorBrush(Hex(TEXT("242424"))));
        return V;
    }();
    return Style;
}
inline TSharedRef<SWidget> Surface(const TSharedRef<SWidget> &Body, const TAttribute<FSlateColor> &Color = FSlateColor(Panel), const FMargin &Padding = FMargin(12))
{
    return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush(TEXT("GenericWhiteBox"))).BorderBackgroundColor(Color).Padding(Padding)[Body];
}
/** Orange while Active says so: a primary button, or the chosen one of several. */
inline TSharedRef<SWidget> Action(const FText &Label, TFunction<FReply()> Callback, TFunction<bool()> Active = nullptr, const FText &Tip = FText::GetEmpty())
{
    return SNew(SHypertrainsButton)
        .ButtonStyle(&ButtonStyle())
        .ToolTipText(Tip)
        .ContentPadding(FMargin(10, 5))
        .ButtonColorAndOpacity_Lambda([Active] { return FSlateColor(Active && Active() ? ButtonOrange : ButtonGrey); })
        .HAlign(HAlign_Center)
        .VAlign(VAlign_Center)
        .OnClicked_Lambda([Callback] { return Callback(); })
            [SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
                 [SNew(STextBlock).Text(Label).Font(Font(14)).ColorAndOpacity(FLinearColor::White)]];
}
} // namespace HypertrainsUi
