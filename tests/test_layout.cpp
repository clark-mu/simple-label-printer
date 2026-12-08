#include "label_layout.h"
#include "test_util.h"

#include <cmath>

TEST_CASE(mm_to_px_rounds_half_away_from_zero) {
    CHECK_EQ(MmToPx(1.0, 3.779527559), 4);
    CHECK_EQ(MmToPx(-1.0, 3.779527559), -4);
    CHECK_EQ(MmToPx(0.0, 3.779527559), 0);
}
TEST_CASE(screen_px_per_mm) {
    CHECK(std::abs(ScreenPxPerMm(96) - 96.0 / 25.4) < 1e-12);
    CHECK(std::abs(ScreenPxPerMm(120, 2.0) - 240.0 / 25.4) < 1e-12);
}
TEST_CASE(fit_viewport_60x40_in_1100x760) {
    CanvasViewport vp = ComputeFitViewport(1100, 760, 60, 40, 96, 24);
    CHECK_EQ(vp.widthPx, 1052);
    CHECK_EQ(vp.heightPx, 701);
    CHECK_EQ(vp.leftPx, 24);
    CHECK_EQ(vp.topPx, 29);
    CHECK(vp.zoom > 4.63 && vp.zoom < 4.65);
}
TEST_CASE(fit_viewport_clamps_min_zoom_on_tiny_client) {
    CanvasViewport vp = ComputeFitViewport(100, 100, 60, 40, 96, 24);
    CHECK(vp.zoom >= 0.25 - 1e-12);
    CHECK(vp.widthPx > 0 && vp.heightPx > 0);
    CHECK(vp.leftPx >= 0 && vp.topPx >= 0);
}
TEST_CASE(fit_viewport_survives_margin_larger_than_client) {
    CanvasViewport vp = ComputeFitViewport(20, 20, 60, 40, 96, 24);
    CHECK(vp.widthPx > 0 && vp.heightPx > 0);
}
TEST_CASE(clamp_pan_px_to_edges) {
    CHECK_EQ(ClampPanPx(500, 800, 1000, 24), 124);
    CHECK_EQ(ClampPanPx(-500, 800, 1000, 24), -124);
    CHECK_EQ(ClampPanPx(100, 800, 500, 24), 24);
    CHECK_EQ(ClampPanPx(-100, 800, 500, 24), -24);
}
TEST_CASE(zoomed_viewport_centers_at_100_percent) {
    CanvasViewport vp = ComputeZoomedViewport(1100, 760, 60, 40, 96, 24, 1.0, 0, 0);
    CHECK_EQ(vp.widthPx, 227);
    CHECK_EQ(vp.heightPx, 151);
    CHECK_EQ(vp.leftPx, 436);
    CHECK_EQ(vp.topPx, 304);
    CHECK(vp.zoom == 1.0);
}
TEST_CASE(zoomed_viewport_clamps_pan) {
    CanvasViewport vp = ComputeZoomedViewport(1100, 760, 60, 40, 96, 24, 4.0, 100, 100);
    CHECK_EQ(vp.widthPx, 907);
    CHECK_EQ(vp.heightPx, 605);
    CHECK_EQ(vp.leftPx, 120);
    CHECK_EQ(vp.topPx, 101);
    vp = ComputeZoomedViewport(1100, 760, 60, 40, 96, 24, 8.0, 500, 500);
    CHECK_EQ(vp.widthPx, 1814);
    CHECK_EQ(vp.heightPx, 1209);
    CHECK_EQ(vp.leftPx, 24);
    CHECK_EQ(vp.topPx, 24);
}
TEST_CASE(zoomed_viewport_clamps_zoom) {
    CanvasViewport vp = ComputeZoomedViewport(1100, 760, 60, 40, 96, 24, 100.0, 0, 0);
    CHECK(vp.zoom <= 16.0 + 1e-12);
    vp = ComputeZoomedViewport(1100, 760, 60, 40, 96, 24, 0.01, 0, 0);
    CHECK(vp.zoom >= 0.25 - 1e-12);
}
