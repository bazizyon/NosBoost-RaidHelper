#include "ZoneWarning.h"

#include <algorithm>
#include <cstring>
#define NOMINMAX
#include <windows.h>

#include "Memory.h"
#include "TEWControlWidget.h"
#include "TEWLabel.h"
#include "TLBSWidget.h"
#include "WidgetKit.h"

namespace ZoneWarning {
    namespace {
        constexpr int32_t GaugeAtlas = 1593835568;
        constexpr AtlasFrame WhitePixel{510, 1, 1, 1};
        constexpr AtlasFrame WarningSign{272, 107, 12, 12};
        constexpr int16_t Top = 90;
        constexpr int16_t SignSize = 24;
        constexpr int16_t PadX = 12;
        constexpr int16_t TitleY = 6;
        constexpr int16_t DetailY = 26;
        constexpr int16_t Height = 46;
        constexpr ULONGLONG FlashMs = 400;
        const Color Backing(170, 20, 10, 10);
        const Color TitleColor(255, 255, 90, 70);
        const Color DetailColor(255, 255, 230, 160);

        Memory::RootLookup NaviLookup("TNaviWidget");
        TLBSWidget* AttachedTo = nullptr;
        TLBSWidget* Container = nullptr;
        TEWControlWidget* Back = nullptr;
        TEWControlWidget* LeftSign = nullptr;
        TEWControlWidget* RightSign = nullptr;
        TEWLabel* TitleLabel = nullptr;
        TEWLabel* DetailLabel = nullptr;
        std::wstring ShownTitle, ShownDetail;
        int ShownWidth = -1;
        int ShownRootWidth = -1;
        bool Bright = true;
        ULONGLONG LastFlash = 0;
        ULONGLONG LastOrderCheck = 0;

        void Attach(TLBSWidget* Parent, TLBSWidget* Child) {
            if (!Parent || !Child || !Parent->childrenList) return;
            Child->parent = Parent;
            Parent->childrenList->push_back(Child);
        }

        void Place(TLBSWidget* Widget, const int X, const int Y, const int Width, const int H) {
            if (!Widget) return;
            const Rect Wanted{static_cast<int16_t>(X), static_cast<int16_t>(Y), static_cast<int16_t>(X + Width),
                              static_cast<int16_t>(Y + H)};
            if (std::memcmp(&Widget->rect, &Wanted, sizeof(Rect)) != 0) Widget->rect = Wanted;
        }

        void SetVisible(TLBSWidget* Widget, const bool Visible) {
            if (Widget && Widget->isVisible != Visible) Widget->isVisible = Visible;
        }

        TEWControlWidget* Picture(const ModHost* Host, const AtlasFrame Frame) {
            auto* Widget = Widget::Create<TEWControlWidget>(Host);
            if (!Widget) return nullptr;
            Widget->isInteractable = false;
            delete[] Widget->imageData.atlasFrames;
            Widget->imageData.atlasFrames = new AtlasFrame[1]{Frame};
            Widget->imageData.frameCount = 1;
            Widget->imageData.imageName = GaugeAtlas;
            Widget->imageData.imageWidth = 512;
            Widget->imageData.imageHeight = 512;
            Widget->currentImage = 0;
            Widget->rect = {0, 0, 0, 0};
            Attach(Container, Widget);
            return Widget;
        }

        TEWLabel* Text(const ModHost* Host, const uint8_t Font, const Color Tint) {
            auto* Label = Widget::Create<TEWLabel>(Host);
            if (!Label) return nullptr;
            Label->isInteractable = false;
            Label->fontStyle = Font;
            Label->textAlignment = 3;
            Label->textColor = Tint;
            Label->shadowStyle = 255;
            Label->shadowColor = Color(255, 0, 0, 0);
            Label->SetText(L"");
            Attach(Container, Label);
            return Label;
        }

        bool Ensure(const ModHost* Host, TLBSWidget* Root) {
            if (!Root || !Root->childrenList) return false;
            if (!Container) {
                Container = Widget::Create<TLBSWidget>(Host);
                if (!Container) return false;
                Container->isInteractable = false;
                Container->isVisible = false;
                Back = Picture(Host, WhitePixel);
                if (Back) Back->color = Backing;
                LeftSign = Picture(Host, WarningSign);
                RightSign = Picture(Host, WarningSign);
                TitleLabel = Text(Host, 2, TitleColor);
                DetailLabel = Text(Host, 1, DetailColor);
                ShownTitle.clear();
                ShownDetail.clear();
                ShownWidth = ShownRootWidth = -1;
            }
            TLBSWidgetList* Children = Root->childrenList;
            const ULONGLONG Now = GetTickCount64();
            if (AttachedTo != Root || Now - LastOrderCheck > 250) {
                LastOrderCheck = Now;
                if (Children->index_of(Container) < 0) {
                    Attach(Root, Container);
                    AttachedTo = Root;
                }
                if (TLBSWidget* Navi = NaviLookup.First(Root)) {
                    const int32_t NaviIndex = Children->index_of(Navi);
                    const int32_t Index = Children->index_of(Container);
                    if (NaviIndex >= 0 && Index >= 0 && Index < NaviIndex) {
                        Children->move_to_index(Container, static_cast<uint32_t>(NaviIndex));
                    } else if (NaviIndex >= 0 && Index == static_cast<int32_t>(Children->count) - 1 && Index > NaviIndex + 1) {
                        Children->move_to_index(Container, static_cast<uint32_t>(NaviIndex + 1));
                    }
                }
            }
            return TitleLabel && DetailLabel;
        }

        void Layout(const TLBSWidget* Root) {
            const int RootWidth = Root->rect.right - Root->rect.left;
            const int TextWidth = std::max(WidgetKit::MeasureText(2, ShownTitle.c_str()) + 8,
                                           WidgetKit::MeasureText(1, ShownDetail.c_str()) + 8);
            const int Width = TextWidth + 2 * (PadX + SignSize + 8);
            if (Width == ShownWidth && RootWidth == ShownRootWidth) return;
            ShownWidth = Width;
            ShownRootWidth = RootWidth;
            const int Left = std::max(0, (RootWidth - Width) / 2);
            Place(Container, Left, Top, Width, Height);
            Place(Back, 0, 0, Width, Height);
            Place(LeftSign, PadX, (Height - SignSize) / 2, SignSize, SignSize);
            Place(RightSign, Width - PadX - SignSize, (Height - SignSize) / 2, SignSize, SignSize);
            for (TEWLabel* Label : {TitleLabel, DetailLabel}) {
                Label->pxPerLine = static_cast<int16_t>(Width);
            }
            Place(TitleLabel, 0, TitleY, Width, 20);
            Place(DetailLabel, 0, DetailY, Width, 18);
        }

        void SetBright(const bool On) {
            Bright = On;
            const uint8_t Alpha = On ? 255 : 90;
            for (TEWControlWidget* Sign : {LeftSign, RightSign}) {
                if (Sign) Sign->color = Color(Alpha, 255, 255, 255);
            }
            if (TitleLabel) TitleLabel->textColor = Color(Alpha, TitleColor.red, TitleColor.green, TitleColor.blue);
        }
    }

    void Show(const ModHost* Host, TLBSWidget* Root, const std::wstring& Title, const std::wstring& Detail) {
        if (!Ensure(Host, Root)) return;
        bool Changed = false;
        if (Title != ShownTitle) {
            ShownTitle = Title;
            TitleLabel->SetText(Title.c_str());
            Changed = true;
        }
        if (Detail != ShownDetail) {
            ShownDetail = Detail;
            DetailLabel->SetText(Detail.c_str());
            Changed = true;
        }
        if (Changed || Root->rect.right - Root->rect.left != ShownRootWidth) Layout(Root);
        const ULONGLONG Now = GetTickCount64();
        if (!Container->isVisible) {
            SetVisible(Container, true);
            LastFlash = Now;
            SetBright(true);
        } else if (Now - LastFlash >= FlashMs) {
            LastFlash = Now;
            SetBright(!Bright);
        }
    }

    void Hide() {
        SetVisible(Container, false);
    }

    void Remove() {
        if (Container && Container->parent && Container->parent->childrenList) {
            Container->parent->childrenList->remove(Container);
            Container->parent = nullptr;
        }
        Container = nullptr;
        Back = LeftSign = RightSign = nullptr;
        TitleLabel = DetailLabel = nullptr;
        AttachedTo = nullptr;
    }
}
