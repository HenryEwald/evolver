// gui/fluid/overlaylayout.h
#pragma once
#include <QMargins>
#include <QRect>
#include <QSize>

namespace Fluid {
// D-211 / VA-13, VA-14, VA-21: one placement policy for the Design viewport
// overlays, in viewportCentre coordinates. An empty size means hidden.
// Bottom row: the Section tray (left lane, sketch status above it), the HUD
// centred in the lane beside it, the sketch hint above the HUD. The HUD is
// lifted above the left lane when the lane beside it is too narrow. The
// Browser (top left) and the Sketch Palette (top right, below the view cube)
// are shortened so they end above any bottom-row overlay in their columns.
struct OverlayRequest {
    QSize centre;
    int historyReserve = 0;   // Shell::historyReserve()
    int cubeReserve = 0;      // height kept free at the top right (view cube)
    QSize browser, hud, section, palette, hint, status, field;
    QSize startCard;          // centred in fitInsets; does not displace other overlays,
    int startCardMinimum = 0; // except that the Browser narrows (to BrowserMinimum) so
                              // this much card width fits beside it (QA-009)
    int startCardMinimumHeight = 0; // QA-024: a shorter clear area hides the card
    int browserMinimumHeight = 0;   // QA-024: the folded Browser (header only); a HUD
                                    // that leaves less room in its column goes compact
};
struct OverlayPlacement {
    QRect browser, hud, section, palette, hint, status, field;
    QRect startCard;
    bool hudLifted = false;   // HUD moved above the left lane
    bool hudCompact = false;  // even the full width is too narrow: use the collapsed HUD
                              // (QA-024: or the HUD leaves the Browser no room for its header)
    int browserRoom = 0;      // height available to the Browser in its column (QA-024)
    QMargins fitInsets;       // area covered by overlays; Design Fit frames inside the rest
};
constexpr int OverlayMargin = 14;
constexpr int OverlayGap = 8;
constexpr int BrowserInset = 8;
constexpr int BrowserMinimum = 120;
OverlayPlacement placeOverlays(const OverlayRequest &);
bool overlaysCollide(const OverlayPlacement &);
}
