#include "label_layout.h"

#include "units.h"

#include <algorithm>
#include <cmath>

double ScreenPxPerMm(int dpi, double zoom) {
    if (dpi <= 0 || zoom <= 0.0) return 0.0;
    return static_cast<double>(dpi) * zoom / kMmPerInch;
}

int MmToPx(double mm, double pxPerMm) {
    return static_cast<int>(std::lround(mm * pxPerMm));
}

CanvasViewport ComputeFitViewport(int clientWidth, int clientHeight,
                                  double labelWidthMm, double labelHeightMm,
                                  int screenDpi, int marginPx,
                                  double minZoom, double maxZoom) {
    CanvasViewport viewport;
    if (clientWidth <= 0 || clientHeight <= 0 || labelWidthMm <= 0.0 ||
        labelHeightMm <= 0.0 || screenDpi <= 0 || marginPx < 0 ||
        minZoom <= 0.0 || maxZoom < minZoom) {
        viewport.zoom = 1.0;
        viewport.widthPx = 1;
        viewport.heightPx = 1;
        return viewport;
    }

    const int usableWidth = std::max(1, clientWidth - 2 * marginPx);
    const int usableHeight = std::max(1, clientHeight - 2 * marginPx);
    const double pxPerMm = ScreenPxPerMm(screenDpi, 1.0);

    const double fitWidth = static_cast<double>(usableWidth) / (labelWidthMm * pxPerMm);
    const double fitHeight = static_cast<double>(usableHeight) / (labelHeightMm * pxPerMm);
    viewport.zoom = std::clamp(std::min(fitWidth, fitHeight), minZoom, maxZoom);

    viewport.widthPx = std::max(1, MmToPx(labelWidthMm, pxPerMm * viewport.zoom));
    viewport.heightPx = std::max(1, MmToPx(labelHeightMm, pxPerMm * viewport.zoom));
    viewport.leftPx = (clientWidth - viewport.widthPx) / 2;
    viewport.topPx = (clientHeight - viewport.heightPx) / 2;
    return viewport;
}

int ClampPanPx(int panPx, int clientSize, int contentSize, int marginPx) {
    const int extra = std::max(0, contentSize - clientSize);
    const int maxPan = extra / 2 + std::max(0, marginPx);
    return std::clamp(panPx, -maxPan, maxPan);
}

CanvasViewport ComputeZoomedViewport(int clientWidth, int clientHeight,
                                     double labelWidthMm, double labelHeightMm,
                                     int screenDpi, int marginPx,
                                     double zoom, int panXPx, int panYPx,
                                     double minZoom, double maxZoom) {
    CanvasViewport viewport;
    if (clientWidth <= 0 || clientHeight <= 0 || labelWidthMm <= 0.0 ||
        labelHeightMm <= 0.0 || screenDpi <= 0 || marginPx < 0 ||
        minZoom <= 0.0 || maxZoom < minZoom) {
        viewport.zoom = 1.0;
        viewport.widthPx = 1;
        viewport.heightPx = 1;
        return viewport;
    }

    viewport.zoom = std::clamp(zoom, minZoom, maxZoom);
    const double pxPerMm = ScreenPxPerMm(screenDpi, viewport.zoom);
    viewport.widthPx = std::max(1, MmToPx(labelWidthMm, pxPerMm));
    viewport.heightPx = std::max(1, MmToPx(labelHeightMm, pxPerMm));

    const int clampedPanX = ClampPanPx(panXPx, clientWidth, viewport.widthPx, marginPx);
    const int clampedPanY = ClampPanPx(panYPx, clientHeight, viewport.heightPx, marginPx);
    viewport.leftPx = (clientWidth - viewport.widthPx) / 2 + clampedPanX;
    viewport.topPx = (clientHeight - viewport.heightPx) / 2 + clampedPanY;
    return viewport;
}
