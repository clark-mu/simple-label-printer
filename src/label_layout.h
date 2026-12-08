#pragma once

struct CanvasViewport {
    double zoom = 1.0;
    int leftPx = 0;
    int topPx = 0;
    int widthPx = 0;
    int heightPx = 0;
};

double ScreenPxPerMm(int dpi, double zoom = 1.0);
int MmToPx(double mm, double pxPerMm);
CanvasViewport ComputeFitViewport(int clientWidth, int clientHeight,
                                  double labelWidthMm, double labelHeightMm,
                                  int screenDpi, int marginPx,
                                  double minZoom = 0.25, double maxZoom = 16.0);
int ClampPanPx(int panPx, int clientSize, int contentSize, int marginPx);
CanvasViewport ComputeZoomedViewport(int clientWidth, int clientHeight,
                                     double labelWidthMm, double labelHeightMm,
                                     int screenDpi, int marginPx,
                                     double zoom, int panXPx, int panYPx,
                                     double minZoom = 0.25, double maxZoom = 16.0);
