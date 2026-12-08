#include "ZoneWarning.h"

#include <algorithm>
#include <cstring>
#define NOMINMAX
#include <windows.h>

#include <cmath>
#include <map>

#include "MapImage.h"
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
        constexpr int16_t DefaultTop = 190;
        constexpr int16_t UnderGauge = 3 + 14 + 8 + 100;
        constexpr int16_t SignSize = 40;
        constexpr int16_t PadX = 14;
        constexpr int16_t TitleY = 4;
        constexpr int TitleFontPx = 30;
        constexpr int TitleEdge = 3;
        constexpr int16_t DetailY = 46;
        constexpr int16_t Height = 70;
        constexpr ULONGLONG FlashMs = 400;
        const Color Backing(170, 20, 10, 10);
        const Color TitleColor(255, 255, 90, 70);
        const Color DetailColor(255, 255, 230, 160);

        Memory::RootLookup NaviLookup("TNaviWidget");
        Memory::RootLookup GaugeLookup("TNTBossGauge");
        int Top = DefaultTop;
        int ShownTop = -1;
        TLBSWidget* AttachedTo = nullptr;
        TLBSWidget* Container = nullptr;
        TEWControlWidget* Back = nullptr;
        TEWControlWidget* LeftSign = nullptr;
        TEWControlWidget* RightSign = nullptr;
        TEWLabel* TitleLabel = nullptr;
        TEWControlWidget* TitleImage = nullptr;
        std::map<std::wstring, WidgetKit::UiImage> TitleImages;
        WidgetKit::UiImage ShownImage;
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


        MapImage::Picture PaintTitle(const std::wstring& Text) {
            MapImage::Picture P;
            HDC Dc = CreateCompatibleDC(nullptr);
            HFONT Font = CreateFontW(-TitleFontPx, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                     CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Tahoma");
            HGDIOBJ OldFont = SelectObject(Dc, Font);
            SIZE Size{};
            GetTextExtentPoint32W(Dc, Text.c_str(), static_cast<int>(Text.size()), &Size);
            P.Width = Size.cx + 2 * TitleEdge;
            P.Height = Size.cy + 2 * TitleEdge;
            BITMAPINFO Info{};
            Info.bmiHeader = {sizeof(BITMAPINFOHEADER), P.Width, -P.Height, 1, 32, BI_RGB};
            void* Bits = nullptr;
            HBITMAP Bitmap = CreateDIBSection(Dc, &Info, DIB_RGB_COLORS, &Bits, nullptr, 0);
            std::vector<float> Cover(static_cast<size_t>(P.Width) * P.Height, 0.f);
            if (Bitmap && Bits) {
                HGDIOBJ OldBitmap = SelectObject(Dc, Bitmap);
                std::memset(Bits, 0, static_cast<size_t>(P.Width) * P.Height * 4);
                SetBkMode(Dc, TRANSPARENT);
                SetTextColor(Dc, RGB(255, 255, 255));
                TextOutW(Dc, TitleEdge, TitleEdge, Text.c_str(), static_cast<int>(Text.size()));
                GdiFlush();
                const auto* Px = static_cast<const uint8_t*>(Bits);
                for (size_t i = 0; i < Cover.size(); i++) Cover[i] = Px[i * 4 + 1] / 255.f;
                SelectObject(Dc, OldBitmap);
                DeleteObject(Bitmap);
            }
            SelectObject(Dc, OldFont);
            DeleteObject(Font);
            DeleteDC(Dc);
            P.Rgba.assign(static_cast<size_t>(P.Width) * P.Height * 4, 0);
            for (int y = 0; y < P.Height; y++) {
                for (int x = 0; x < P.Width; x++) {
                    float Edge = 0;
                    for (int dy = -2; dy <= 2; dy++) {
                        for (int dx = -2; dx <= 2; dx++) {
                            const int X = x + dx, Y = y + dy;
                            if (X >= 0 && Y >= 0 && X < P.Width && Y < P.Height && dx * dx + dy * dy <= 5)
                                Edge = std::max(Edge, Cover[static_cast<size_t>(Y) * P.Width + X]);
                        }
                    }
                    const float Letter = Cover[static_cast<size_t>(y) * P.Width + x];
                    const float A = Letter + (1 - Letter) * Edge;
                    if (A <= 0) continue;
                    const float T = static_cast<float>(y) / P.Height;
                    const float R = 255, G = 110 - 50 * T, B = 80 - 50 * T;
                    uint8_t* D = &P.Rgba[(static_cast<size_t>(y) * P.Width + x) * 4];
                    D[0] = static_cast<uint8_t>(std::lround(R * Letter / A));
                    D[1] = static_cast<uint8_t>(std::lround(G * Letter / A));
                    D[2] = static_cast<uint8_t>(std::lround(B * Letter / A));
                    D[3] = static_cast<uint8_t>(std::lround(std::min(A, 1.f) * 255));
                }
            }
            return P;
        }

        WidgetKit::UiImage TitlePicture(const ModHost* Host, const std::wstring& Text) {
            if (!Host || !Host->LoadUiImage || Text.empty()) return {};
            WidgetKit::UiImage& Img = TitleImages[Text];
            if (!Img) {
                const auto Png = MapImage::EncodePng(PaintTitle(Text));
                Img.Id = Host->LoadUiImage(Png.data(), static_cast<uint32_t>(Png.size()), &Img.Width, &Img.Height);
            }
            return Img;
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
                TitleLabel = Text(Host, 3, TitleColor);
                DetailLabel = Text(Host, 2, DetailColor);
                TitleImage = nullptr;
                ShownImage = {};
                ShownTitle.clear();
                ShownDetail.clear();
                ShownWidth = ShownRootWidth = ShownTop = -1;
            }
            TLBSWidgetList* Children = Root->childrenList;
            const ULONGLONG Now = GetTickCount64();
            if (AttachedTo != Root || Now - LastOrderCheck > 250) {
                LastOrderCheck = Now;
                const TLBSWidget* Gauge = GaugeLookup.First(Root);
                Top = Gauge && Gauge->isVisible ? std::max<int>(DefaultTop, Gauge->rect.bottom + UnderGauge) : DefaultTop;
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
            const int TitleWidth = ShownImage ? ShownImage.Width : WidgetKit::MeasureText(3, ShownTitle.c_str());
            const int TextWidth = std::max(TitleWidth + 8,
                                           WidgetKit::MeasureText(2, ShownDetail.c_str()) + 8);
            const int Width = TextWidth + 2 * (PadX + SignSize + 8);
            if (Width == ShownWidth && RootWidth == ShownRootWidth && Top == ShownTop) return;
            ShownTop = Top;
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
            Place(TitleLabel, 0, TitleY + 8, Width, 24);
            if (TitleImage && ShownImage) {
                Place(TitleImage, (Width - ShownImage.Width) / 2, TitleY, ShownImage.Width, ShownImage.Height);
            }
            Place(DetailLabel, 0, DetailY, Width, 18);
        }

        void SetBright(const bool On) {
            Bright = On;
            const uint8_t Alpha = On ? 255 : 90;
            for (TEWControlWidget* Sign : {LeftSign, RightSign}) {
                if (Sign) Sign->color = Color(Alpha, 255, 255, 255);
            }
            if (TitleImage) TitleImage->color = Color(Alpha, 255, 255, 255);
            if (TitleLabel) TitleLabel->textColor = Color(Alpha, TitleColor.red, TitleColor.green, TitleColor.blue);
        }
    }

    void Show(const ModHost* Host, TLBSWidget* Root, const std::wstring& Title, const std::wstring& Detail) {
        if (!Ensure(Host, Root)) return;
        bool Changed = false;
        if (Title != ShownTitle) {
            ShownTitle = Title;
            ShownImage = TitlePicture(Host, Title);
            if (ShownImage && !TitleImage) {
                TitleImage = WidgetKit::CreateImage(Host, ShownImage, 0, 0);
                if (TitleImage) {
                    TitleImage->isInteractable = false;
                    Attach(Container, TitleImage);
                }
            }
            if (TitleImage && ShownImage) {
                TitleImage->imageData.imageName = ShownImage.Id;
                TitleImage->imageData.imageWidth = ShownImage.Width;
                TitleImage->imageData.imageHeight = ShownImage.Height;
                if (TitleImage->imageData.atlasFrames)
                    TitleImage->imageData.atlasFrames[0] = {0, 0, static_cast<int16_t>(ShownImage.Width), static_cast<int16_t>(ShownImage.Height)};
            }
            TitleLabel->SetText(TitleImage && ShownImage ? L"" : Title.c_str());
            SetVisible(TitleImage, static_cast<bool>(ShownImage));
            Changed = true;
        }
        if (Detail != ShownDetail) {
            ShownDetail = Detail;
            DetailLabel->SetText(Detail.c_str());
            Changed = true;
        }
        if (Changed || Root->rect.right - Root->rect.left != ShownRootWidth || Top != ShownTop) Layout(Root);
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
        Back = LeftSign = RightSign = TitleImage = nullptr;
        ShownImage = {};
        TitleLabel = DetailLabel = nullptr;
        AttachedTo = nullptr;
    }
}
