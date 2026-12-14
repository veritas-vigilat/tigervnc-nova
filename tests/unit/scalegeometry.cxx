/* Copyright 2026 TigerVNC Nova contributors
 *
 * This is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This software is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this software; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307,
 * USA.
 */

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include <stdint.h>
#include <string.h>

#include <vector>

#include <gtest/gtest.h>

#include <core/Rect.h>

#include "ScaleGeometry.h"

TEST(ScaleGeometry, fitSizeIdentity)
{
  core::Point r;

  r = scaling::fitSize({1920, 1080}, {1920, 1080});
  EXPECT_EQ(r.x, 1920);
  EXPECT_EQ(r.y, 1080);

  r = scaling::fitSize({800, 600}, {800, 600});
  EXPECT_EQ(r.x, 800);
  EXPECT_EQ(r.y, 600);

  r = scaling::fitSize({1, 1}, {1, 1});
  EXPECT_EQ(r.x, 1);
  EXPECT_EQ(r.y, 1);
}

TEST(ScaleGeometry, fitSizeDownscaleAndUpscale)
{
  core::Point r;

  // Exact downscale
  r = scaling::fitSize({1920, 1080}, {960, 540});
  EXPECT_EQ(r.x, 960);
  EXPECT_EQ(r.y, 540);

  // Exact upscale
  r = scaling::fitSize({800, 600}, {1600, 1200});
  EXPECT_EQ(r.x, 1600);
  EXPECT_EQ(r.y, 1200);

  // Non-exact downscale with rounding (height-limited: 100*50/75 = 66.67 -> 67)
  r = scaling::fitSize({100, 75}, {100, 50});
  EXPECT_EQ(r.x, 67);
  EXPECT_EQ(r.y, 50);

  // Non-exact downscale with rounding (width-limited: 75*50/100 = 37.5 -> 38)
  r = scaling::fitSize({100, 75}, {50, 100});
  EXPECT_EQ(r.x, 50);
  EXPECT_EQ(r.y, 38);

  // Non-exact upscale with rounding (width-limited: 2*10/3 = 6.67 -> 7)
  r = scaling::fitSize({3, 2}, {10, 10});
  EXPECT_EQ(r.x, 10);
  EXPECT_EQ(r.y, 7);

  // Non-exact upscale with rounding (height-limited: 2*10/3 = 6.67 -> 7)
  r = scaling::fitSize({2, 3}, {10, 10});
  EXPECT_EQ(r.x, 7);
  EXPECT_EQ(r.y, 10);
}

TEST(ScaleGeometry, fitSizeWideVsTallLimits)
{
  core::Point r;

  // Wide fb in square avail -> width-limited (1080*1000/1920 = 562.5 -> 563)
  r = scaling::fitSize({1920, 1080}, {1000, 1000});
  EXPECT_EQ(r.x, 1000);
  EXPECT_EQ(r.y, 563);

  // Tall fb in square avail -> height-limited (1080*1000/1920 = 562.5 -> 563)
  r = scaling::fitSize({1080, 1920}, {1000, 1000});
  EXPECT_EQ(r.x, 563);
  EXPECT_EQ(r.y, 1000);

  // Wide fb in wider avail -> height-limited (1920*500/1080 = 888.89 -> 889)
  r = scaling::fitSize({1920, 1080}, {2000, 500});
  EXPECT_EQ(r.x, 889);
  EXPECT_EQ(r.y, 500);

  // Tall fb in taller avail -> width-limited (1000*300/600 = 500)
  r = scaling::fitSize({600, 1000}, {300, 1000});
  EXPECT_EQ(r.x, 300);
  EXPECT_EQ(r.y, 500);
}

TEST(ScaleGeometry, fitSizeOneByOneAndExtremeAspects)
{
  core::Point r;

  // 1x1 fb scaled up into rectangular avail
  r = scaling::fitSize({1, 1}, {800, 600});
  EXPECT_EQ(r.x, 600);
  EXPECT_EQ(r.y, 600);

  r = scaling::fitSize({1, 1}, {600, 800});
  EXPECT_EQ(r.x, 600);
  EXPECT_EQ(r.y, 600);

  // Large fb into 1x1 avail
  r = scaling::fitSize({800, 600}, {1, 1});
  EXPECT_EQ(r.x, 1);
  EXPECT_EQ(r.y, 1);

  // Extreme wide fb clamps minor dimension to 1
  r = scaling::fitSize({10000, 1}, {100, 100});
  EXPECT_EQ(r.x, 100);
  EXPECT_EQ(r.y, 1);

  // Extreme tall fb clamps minor dimension to 1
  r = scaling::fitSize({1, 10000}, {100, 100});
  EXPECT_EQ(r.x, 1);
  EXPECT_EQ(r.y, 100);

  // Barely below 0.5 rounds to 0 before minimum-1 clamp (1*49/100 = 0.49)
  r = scaling::fitSize({100, 1}, {49, 100});
  EXPECT_EQ(r.x, 49);
  EXPECT_EQ(r.y, 1);

  r = scaling::fitSize({1, 100}, {100, 49});
  EXPECT_EQ(r.x, 1);
  EXPECT_EQ(r.y, 49);
}

TEST(ScaleGeometry, fitSizeZeroAndNegativeInputs)
{
  core::Point r;

  r = scaling::fitSize({0, 600}, {800, 600});
  EXPECT_EQ(r.x, 0);
  EXPECT_EQ(r.y, 600);

  r = scaling::fitSize({800, 0}, {800, 600});
  EXPECT_EQ(r.x, 800);
  EXPECT_EQ(r.y, 0);

  r = scaling::fitSize({-100, 600}, {800, 600});
  EXPECT_EQ(r.x, -100);
  EXPECT_EQ(r.y, 600);

  r = scaling::fitSize({800, -50}, {800, 600});
  EXPECT_EQ(r.x, 800);
  EXPECT_EQ(r.y, -50);

  r = scaling::fitSize({800, 600}, {0, 600});
  EXPECT_EQ(r.x, 800);
  EXPECT_EQ(r.y, 600);

  r = scaling::fitSize({800, 600}, {800, 0});
  EXPECT_EQ(r.x, 800);
  EXPECT_EQ(r.y, 600);

  r = scaling::fitSize({800, 600}, {-10, 600});
  EXPECT_EQ(r.x, 800);
  EXPECT_EQ(r.y, 600);

  r = scaling::fitSize({800, 600}, {800, -1});
  EXPECT_EQ(r.x, 800);
  EXPECT_EQ(r.y, 600);
}

TEST(ScaleGeometry, pointIdentity)
{
  const core::Point size(800, 600);
  const core::Point samples[] = {
    {0, 0}, {1, 1}, {399, 299}, {799, 0}, {0, 599}, {799, 599}
  };

  for (const core::Point& p : samples) {
    core::Point f = scaling::toFramebuffer(p, size, size);
    EXPECT_EQ(f.x, p.x);
    EXPECT_EQ(f.y, p.y);

    core::Point v = scaling::toViewport(p, size, size);
    EXPECT_EQ(v.x, p.x);
    EXPECT_EQ(v.y, p.y);
  }
}

TEST(ScaleGeometry, pointDownscaleAndUpscale)
{
  core::Point r;

  // 2x downscale: vp=(50, 25), fb=(100, 50)
  r = scaling::toFramebuffer({0, 0}, {50, 25}, {100, 50});
  EXPECT_EQ(r.x, 1);
  EXPECT_EQ(r.y, 1);

  r = scaling::toFramebuffer({24, 12}, {50, 25}, {100, 50});
  EXPECT_EQ(r.x, 49);
  EXPECT_EQ(r.y, 25);

  r = scaling::toFramebuffer({49, 24}, {50, 25}, {100, 50});
  EXPECT_EQ(r.x, 99);
  EXPECT_EQ(r.y, 49);

  r = scaling::toViewport({0, 0}, {50, 25}, {100, 50});
  EXPECT_EQ(r.x, 0);
  EXPECT_EQ(r.y, 0);

  r = scaling::toViewport({1, 1}, {50, 25}, {100, 50});
  EXPECT_EQ(r.x, 0);
  EXPECT_EQ(r.y, 0);

  r = scaling::toViewport({2, 2}, {50, 25}, {100, 50});
  EXPECT_EQ(r.x, 1);
  EXPECT_EQ(r.y, 1);

  r = scaling::toViewport({99, 49}, {50, 25}, {100, 50});
  EXPECT_EQ(r.x, 49);
  EXPECT_EQ(r.y, 24);

  // 2x upscale: vp=(200, 100), fb=(100, 50)
  r = scaling::toFramebuffer({0, 0}, {200, 100}, {100, 50});
  EXPECT_EQ(r.x, 0);
  EXPECT_EQ(r.y, 0);

  r = scaling::toFramebuffer({1, 1}, {200, 100}, {100, 50});
  EXPECT_EQ(r.x, 0);
  EXPECT_EQ(r.y, 0);

  r = scaling::toFramebuffer({2, 2}, {200, 100}, {100, 50});
  EXPECT_EQ(r.x, 1);
  EXPECT_EQ(r.y, 1);

  r = scaling::toFramebuffer({199, 99}, {200, 100}, {100, 50});
  EXPECT_EQ(r.x, 99);
  EXPECT_EQ(r.y, 49);

  r = scaling::toViewport({0, 0}, {200, 100}, {100, 50});
  EXPECT_EQ(r.x, 1);
  EXPECT_EQ(r.y, 1);

  r = scaling::toViewport({50, 25}, {200, 100}, {100, 50});
  EXPECT_EQ(r.x, 101);
  EXPECT_EQ(r.y, 51);

  r = scaling::toViewport({99, 49}, {200, 100}, {100, 50});
  EXPECT_EQ(r.x, 199);
  EXPECT_EQ(r.y, 99);
}

TEST(ScaleGeometry, pointCornersMapToCorners)
{
  core::Point r;

  // Upscaling toFramebuffer maps all four viewport corners to fb corners
  const core::Point fb(100, 80);
  const core::Point vp(300, 240);

  r = scaling::toFramebuffer({0, 0}, vp, fb);
  EXPECT_EQ(r.x, 0);
  EXPECT_EQ(r.y, 0);

  r = scaling::toFramebuffer({299, 0}, vp, fb);
  EXPECT_EQ(r.x, 99);
  EXPECT_EQ(r.y, 0);

  r = scaling::toFramebuffer({0, 239}, vp, fb);
  EXPECT_EQ(r.x, 0);
  EXPECT_EQ(r.y, 79);

  r = scaling::toFramebuffer({299, 239}, vp, fb);
  EXPECT_EQ(r.x, 99);
  EXPECT_EQ(r.y, 79);

  // Downscaling toViewport maps all four fb corners to viewport corners
  r = scaling::toViewport({0, 0}, fb, vp);
  EXPECT_EQ(r.x, 0);
  EXPECT_EQ(r.y, 0);

  r = scaling::toViewport({299, 0}, fb, vp);
  EXPECT_EQ(r.x, 99);
  EXPECT_EQ(r.y, 0);

  r = scaling::toViewport({0, 239}, fb, vp);
  EXPECT_EQ(r.x, 0);
  EXPECT_EQ(r.y, 79);

  r = scaling::toViewport({299, 239}, fb, vp);
  EXPECT_EQ(r.x, 99);
  EXPECT_EQ(r.y, 79);

  // Moderate scaling (< 2x): both directions map corners to corners
  const core::Point midVp(150, 120);

  r = scaling::toViewport({0, 0}, midVp, fb);
  EXPECT_EQ(r.x, 0);
  EXPECT_EQ(r.y, 0);

  r = scaling::toViewport({99, 79}, midVp, fb);
  EXPECT_EQ(r.x, 149);
  EXPECT_EQ(r.y, 119);

  r = scaling::toFramebuffer({0, 0}, midVp, fb);
  EXPECT_EQ(r.x, 0);
  EXPECT_EQ(r.y, 0);

  r = scaling::toFramebuffer({149, 119}, midVp, fb);
  EXPECT_EQ(r.x, 99);
  EXPECT_EQ(r.y, 79);
}

TEST(ScaleGeometry, pointOutOfRangeClamps)
{
  core::Point r;
  const core::Point vp(200, 100);
  const core::Point fb(100, 50);

  // toFramebuffer out-of-range
  r = scaling::toFramebuffer({-1, -1}, vp, fb);
  EXPECT_EQ(r.x, 0);
  EXPECT_EQ(r.y, 0);

  r = scaling::toFramebuffer({-1000, 50}, vp, fb);
  EXPECT_EQ(r.x, 0);
  EXPECT_EQ(r.y, 25);

  r = scaling::toFramebuffer({200, 100}, vp, fb);
  EXPECT_EQ(r.x, 99);
  EXPECT_EQ(r.y, 49);

  r = scaling::toFramebuffer({9999, -5}, vp, fb);
  EXPECT_EQ(r.x, 99);
  EXPECT_EQ(r.y, 0);

  // toViewport out-of-range
  r = scaling::toViewport({-1, -1}, vp, fb);
  EXPECT_EQ(r.x, 0);
  EXPECT_EQ(r.y, 0);

  r = scaling::toViewport({100, 50}, vp, fb);
  EXPECT_EQ(r.x, 199);
  EXPECT_EQ(r.y, 99);

  r = scaling::toViewport({-50, 500}, vp, fb);
  EXPECT_EQ(r.x, 0);
  EXPECT_EQ(r.y, 99);

  // Clamping also applies when vp == fb
  r = scaling::toFramebuffer({-5, 50}, fb, fb);
  EXPECT_EQ(r.x, 0);
  EXPECT_EQ(r.y, 49);

  r = scaling::toViewport({-5, 50}, fb, fb);
  EXPECT_EQ(r.x, 0);
  EXPECT_EQ(r.y, 49);
}

TEST(ScaleGeometry, pointOneByOneAndZeroNegativeSizes)
{
  core::Point r;

  // 1x1 framebuffer in 100x100 viewport
  r = scaling::toFramebuffer({0, 0}, {100, 100}, {1, 1});
  EXPECT_EQ(r.x, 0);
  EXPECT_EQ(r.y, 0);

  r = scaling::toFramebuffer({99, 99}, {100, 100}, {1, 1});
  EXPECT_EQ(r.x, 0);
  EXPECT_EQ(r.y, 0);

  r = scaling::toViewport({0, 0}, {100, 100}, {1, 1});
  EXPECT_EQ(r.x, 50);
  EXPECT_EQ(r.y, 50);

  // 100x100 framebuffer in 1x1 viewport
  r = scaling::toFramebuffer({0, 0}, {1, 1}, {100, 100});
  EXPECT_EQ(r.x, 50);
  EXPECT_EQ(r.y, 50);

  r = scaling::toViewport({0, 0}, {1, 1}, {100, 100});
  EXPECT_EQ(r.x, 0);
  EXPECT_EQ(r.y, 0);

  r = scaling::toViewport({99, 99}, {1, 1}, {100, 100});
  EXPECT_EQ(r.x, 0);
  EXPECT_EQ(r.y, 0);

  // Zero / negative sizes return (0, 0) without dividing by zero
  r = scaling::toFramebuffer({10, 10}, {0, 100}, {100, 100});
  EXPECT_EQ(r.x, 0);
  EXPECT_EQ(r.y, 0);

  r = scaling::toFramebuffer({10, 10}, {100, -5}, {100, 100});
  EXPECT_EQ(r.x, 0);
  EXPECT_EQ(r.y, 0);

  r = scaling::toFramebuffer({10, 10}, {100, 100}, {0, 100});
  EXPECT_EQ(r.x, 0);
  EXPECT_EQ(r.y, 0);

  r = scaling::toViewport({10, 10}, {100, 100}, {100, -1});
  EXPECT_EQ(r.x, 0);
  EXPECT_EQ(r.y, 0);

  r = scaling::toViewport({10, 10}, {-1, 100}, {100, 100});
  EXPECT_EQ(r.x, 0);
  EXPECT_EQ(r.y, 0);
}

TEST(ScaleGeometry, roundTripsAndValidBounds)
{
  struct Pair {
    core::Point fb;
    core::Point vp;
  };

  // Upscaling pairs: toViewport -> toFramebuffer must recover every fb pixel
  const Pair upscalePairs[] = {
    {{5, 5}, {5, 5}},
    {{7, 5}, {23, 17}},
    {{11, 13}, {12, 14}},
    {{16, 9}, {32, 18}},
    {{1, 7}, {15, 29}},
  };

  for (const Pair& tc : upscalePairs) {
    for (int y = 0; y < tc.fb.y; y++) {
      for (int x = 0; x < tc.fb.x; x++) {
        core::Point vpPt = scaling::toViewport({x, y}, tc.vp, tc.fb);
        EXPECT_GE(vpPt.x, 0);
        EXPECT_LT(vpPt.x, tc.vp.x);
        EXPECT_GE(vpPt.y, 0);
        EXPECT_LT(vpPt.y, tc.vp.y);

        core::Point back = scaling::toFramebuffer(vpPt, tc.vp, tc.fb);
        EXPECT_EQ(back.x, x);
        EXPECT_EQ(back.y, y);
      }
    }
  }

  // Every viewport pixel maps to a valid fb pixel across upscale & downscale
  const Pair allPairs[] = {
    {{7, 5}, {23, 17}},
    {{23, 17}, {7, 5}},
    {{19, 4}, {5, 13}},
    {{1, 1}, {11, 9}},
    {{11, 9}, {1, 1}},
  };

  for (const Pair& tc : allPairs) {
    for (int y = 0; y < tc.vp.y; y++) {
      for (int x = 0; x < tc.vp.x; x++) {
        core::Point fbPt = scaling::toFramebuffer({x, y}, tc.vp, tc.fb);
        EXPECT_GE(fbPt.x, 0);
        EXPECT_LT(fbPt.x, tc.fb.x);
        EXPECT_GE(fbPt.y, 0);
        EXPECT_LT(fbPt.y, tc.fb.y);
      }
    }
  }
}

TEST(ScaleGeometry, rectIdentityAndEmpty)
{
  const core::Point size(800, 600);
  const core::Rect r(10, 20, 300, 200);

  // When vp == fb, r is returned unchanged with no margin applied
  core::Rect res = scaling::toViewport(r, size, size, 0);
  EXPECT_EQ(res.tl.x, 10);
  EXPECT_EQ(res.tl.y, 20);
  EXPECT_EQ(res.br.x, 300);
  EXPECT_EQ(res.br.y, 200);

  res = scaling::toViewport(r, size, size, 5);
  EXPECT_EQ(res.tl.x, 10);
  EXPECT_EQ(res.tl.y, 20);
  EXPECT_EQ(res.br.x, 300);
  EXPECT_EQ(res.br.y, 200);

  // Empty rects give an empty rect even with non-zero margin
  EXPECT_TRUE(scaling::toViewport(core::Rect(), {400, 300}, size, 4).is_empty());
  EXPECT_TRUE(scaling::toViewport(core::Rect(10, 10, 10, 20), {400, 300}, size, 4).is_empty());
  EXPECT_TRUE(scaling::toViewport(core::Rect(20, 10, 10, 20), {400, 300}, size, 4).is_empty());
  EXPECT_TRUE(scaling::toViewport(core::Rect(10, 10, 10, 10), size, size, 4).is_empty());

  // Zero/negative sizes give an empty rect
  EXPECT_TRUE(scaling::toViewport(r, {0, 300}, size, 2).is_empty());
  EXPECT_TRUE(scaling::toViewport(r, {400, -1}, size, 2).is_empty());
  EXPECT_TRUE(scaling::toViewport(r, {400, 300}, {0, 600}, 2).is_empty());
  EXPECT_TRUE(scaling::toViewport(r, {400, 300}, {800, -1}, 2).is_empty());
}

TEST(ScaleGeometry, rectDownscaleUpscaleMarginAndClipping)
{
  core::Rect res;

  // Downscale: fb=(100, 100), vp=(50, 50)
  res = scaling::toViewport({10, 20, 30, 40}, {50, 50}, {100, 100}, 0);
  EXPECT_EQ(res.tl.x, 5);
  EXPECT_EQ(res.tl.y, 10);
  EXPECT_EQ(res.br.x, 15);
  EXPECT_EQ(res.br.y, 20);

  // Fractional downscale rounds out: floor(1*50/100)=0, ceil(3*50/100)=2
  res = scaling::toViewport({1, 1, 3, 3}, {50, 50}, {100, 100}, 0);
  EXPECT_EQ(res.tl.x, 0);
  EXPECT_EQ(res.tl.y, 0);
  EXPECT_EQ(res.br.x, 2);
  EXPECT_EQ(res.br.y, 2);

  // Upscale: fb=(100, 100), vp=(200, 150)
  res = scaling::toViewport({10, 10, 20, 21}, {200, 150}, {100, 100}, 0);
  EXPECT_EQ(res.tl.x, 20);
  EXPECT_EQ(res.tl.y, 15);
  EXPECT_EQ(res.br.x, 40);
  EXPECT_EQ(res.br.y, 32);

  // Interior margin
  res = scaling::toViewport({10, 20, 30, 40}, {200, 200}, {100, 100}, 2);
  EXPECT_EQ(res.tl.x, 18);
  EXPECT_EQ(res.tl.y, 38);
  EXPECT_EQ(res.br.x, 62);
  EXPECT_EQ(res.br.y, 82);

  // Clipping at top-left and bottom-right with margin
  res = scaling::toViewport({0, 0, 10, 10}, {200, 200}, {100, 100}, 5);
  EXPECT_EQ(res.tl.x, 0);
  EXPECT_EQ(res.tl.y, 0);
  EXPECT_EQ(res.br.x, 25);
  EXPECT_EQ(res.br.y, 25);

  res = scaling::toViewport({95, 95, 100, 100}, {200, 200}, {100, 100}, 5);
  EXPECT_EQ(res.tl.x, 185);
  EXPECT_EQ(res.tl.y, 185);
  EXPECT_EQ(res.br.x, 200);
  EXPECT_EQ(res.br.y, 200);

  // Full framebuffer maps to full viewport
  res = scaling::toViewport({0, 0, 100, 100}, {50, 75}, {100, 100}, 3);
  EXPECT_EQ(res.tl.x, 0);
  EXPECT_EQ(res.tl.y, 0);
  EXPECT_EQ(res.br.x, 50);
  EXPECT_EQ(res.br.y, 75);

  // Negative input rect coordinates (floor/ceil toward -inf/+inf) and clipping
  res = scaling::toViewport({-20, -20, -5, -5}, {50, 50}, {100, 100}, 0);
  EXPECT_TRUE(res.is_empty());

  res = scaling::toViewport({-20, -20, -5, -5}, {50, 50}, {100, 100}, 2);
  EXPECT_TRUE(res.is_empty());

  res = scaling::toViewport({-20, -20, -5, -5}, {50, 50}, {100, 100}, 3);
  EXPECT_EQ(res.tl.x, 0);
  EXPECT_EQ(res.tl.y, 0);
  EXPECT_EQ(res.br.x, 1);
  EXPECT_EQ(res.br.y, 1);

  res = scaling::toViewport({-1, -1, 10, 10}, {50, 50}, {100, 100}, 0);
  EXPECT_EQ(res.tl.x, 0);
  EXPECT_EQ(res.tl.y, 0);
  EXPECT_EQ(res.br.x, 5);
  EXPECT_EQ(res.br.y, 5);

  // Rect completely past bottom-right clips to empty unless margin reaches in
  res = scaling::toViewport({110, 110, 120, 120}, {50, 50}, {100, 100}, 0);
  EXPECT_TRUE(res.is_empty());

  res = scaling::toViewport({110, 110, 120, 120}, {50, 50}, {100, 100}, 6);
  EXPECT_EQ(res.tl.x, 49);
  EXPECT_EQ(res.tl.y, 49);
  EXPECT_EQ(res.br.x, 50);
  EXPECT_EQ(res.br.y, 50);

  // Negative margin does not shrink below zero margin
  res = scaling::toViewport({10, 20, 30, 40}, {200, 200}, {100, 100}, -3);
  EXPECT_EQ(res.tl.x, 20);
  EXPECT_EQ(res.tl.y, 40);
  EXPECT_EQ(res.br.x, 60);
  EXPECT_EQ(res.br.y, 80);
}

TEST(ScaleGeometry, rectCoversMappedPixels)
{
  struct Pair {
    core::Point fb;
    core::Point vp;
  };

  const Pair cases[] = {
    {{7, 5}, {19, 13}},
    {{11, 7}, {4, 3}},
    {{9, 6}, {5, 13}},
    {{7, 5}, {7, 5}},
  };

  for (const Pair& tc : cases) {
    const core::Rect vpBounds(0, 0, tc.vp.x, tc.vp.y);

    for (int ry1 = 0; ry1 < tc.fb.y; ry1++) {
      for (int ry2 = ry1 + 1; ry2 <= tc.fb.y; ry2++) {
        for (int rx1 = 0; rx1 < tc.fb.x; rx1++) {
          for (int rx2 = rx1 + 1; rx2 <= tc.fb.x; rx2++) {
            core::Rect r(rx1, ry1, rx2, ry2);
            core::Rect mapped = scaling::toViewport(r, tc.vp, tc.fb, 0);

            EXPECT_TRUE(mapped.enclosed_by(vpBounds));

            for (int py = ry1; py < ry2; py++) {
              for (int px = rx1; px < rx2; px++) {
                core::Point vpPt = scaling::toViewport({px, py}, tc.vp, tc.fb);
                EXPECT_TRUE(mapped.contains(vpPt));
              }
            }
          }
        }
      }
    }
  }
}

TEST(ScaleGeometry, large16384NoOverflow)
{
  core::Point p;
  core::Rect r;

  p = scaling::fitSize({16384, 16384}, {16384, 16384});
  EXPECT_EQ(p.x, 16384);
  EXPECT_EQ(p.y, 16384);

  p = scaling::fitSize({16384, 8192}, {16384, 16384});
  EXPECT_EQ(p.x, 16384);
  EXPECT_EQ(p.y, 8192);

  // 16383^2 / 16384 = 16382 + 1/16384 -> rounds to 16382
  p = scaling::fitSize({16384, 16383}, {16383, 16384});
  EXPECT_EQ(p.x, 16383);
  EXPECT_EQ(p.y, 16382);

  p = scaling::fitSize({16384, 1}, {100, 100});
  EXPECT_EQ(p.x, 100);
  EXPECT_EQ(p.y, 1);

  p = scaling::toFramebuffer({16383, 16383}, {16384, 16384}, {16384, 16384});
  EXPECT_EQ(p.x, 16383);
  EXPECT_EQ(p.y, 16383);

  // floor((2*16383 + 1) * 16383 / (2 * 16384)) = 16382
  p = scaling::toFramebuffer({16383, 16383}, {16384, 16384}, {16383, 16383});
  EXPECT_EQ(p.x, 16382);
  EXPECT_EQ(p.y, 16382);

  // floor((2*16382 + 1) * 16384 / (2 * 16383)) = 16383
  p = scaling::toViewport({16382, 16382}, {16384, 16384}, {16383, 16383});
  EXPECT_EQ(p.x, 16383);
  EXPECT_EQ(p.y, 16383);

  r = scaling::toViewport({0, 0, 16383, 16383}, {16384, 16384}, {16383, 16383}, 0);
  EXPECT_EQ(r.tl.x, 0);
  EXPECT_EQ(r.tl.y, 0);
  EXPECT_EQ(r.br.x, 16384);
  EXPECT_EQ(r.br.y, 16384);

  // floor(16382 * 16384 / 16383) = 16382, ceil(16383 * 16384 / 16383) = 16384
  r = scaling::toViewport({16382, 16382, 16383, 16383}, {16384, 16384}, {16383, 16383}, 0);
  EXPECT_EQ(r.tl.x, 16382);
  EXPECT_EQ(r.tl.y, 16382);
  EXPECT_EQ(r.br.x, 16384);
  EXPECT_EQ(r.br.y, 16384);

  r = scaling::toViewport({8192, 8192, 16384, 16384}, {8192, 8192}, {16384, 16384}, 1);
  EXPECT_EQ(r.tl.x, 4095);
  EXPECT_EQ(r.tl.y, 4095);
  EXPECT_EQ(r.br.x, 8192);
  EXPECT_EQ(r.br.y, 8192);
}

// Checks one RGBA pixel
static void expectPixel(const uint8_t* p, int r, int g, int b, int a)
{
  EXPECT_EQ(p[0], r);
  EXPECT_EQ(p[1], g);
  EXPECT_EQ(p[2], b);
  EXPECT_EQ(p[3], a);
}

TEST(ScaleGeometry, rgbaIdentityIsExactCopy)
{
  // Includes transparent pixels with a colour, which must survive
  const uint8_t src[3 * 2 * 4] = {
    1, 2, 3, 255,      40, 50, 60, 128,   200, 100, 50, 0,
    255, 255, 255, 1,  0, 0, 0, 0,        9, 8, 7, 254
  };
  uint8_t dst[sizeof(src)];

  memset(dst, 0xaa, sizeof(dst));
  scaling::scaleRGBA(src, 3, 2, dst, 3, 2);
  EXPECT_EQ(memcmp(src, dst, sizeof(src)), 0);
}

TEST(ScaleGeometry, rgbaUniformOpaqueStaysUniform)
{
  struct Size {
    int w;
    int h;
  };

  // Down, up, mixed and non-square. Every weighted average of equal
  // opaque pixels is that same pixel, exactly.
  const Size sizes[] = {
    {1, 1}, {2, 2}, {3, 3}, {7, 5}, {8, 8}, {16, 9}, {4, 9}, {9, 4},
    {1, 16}, {16, 1}
  };

  std::vector<uint8_t> src(4 * 4 * 4);
  for (size_t i = 0; i < src.size(); i += 4) {
    src[i + 0] = 200;
    src[i + 1] = 100;
    src[i + 2] = 50;
    src[i + 3] = 255;
  }

  for (const Size& size : sizes) {
    std::vector<uint8_t> dst(size.w * size.h * 4, 0xaa);

    scaling::scaleRGBA(src.data(), 4, 4, dst.data(), size.w, size.h);

    for (size_t i = 0; i < dst.size(); i += 4)
      expectPixel(&dst[i], 200, 100, 50, 255);
  }
}

TEST(ScaleGeometry, rgbaTransparentStaysTransparent)
{
  struct Size {
    int w;
    int h;
  };

  // Not 4x4, as an identity copy keeps the colour
  const Size sizes[] = {
    {1, 1}, {2, 2}, {3, 5}, {8, 8}, {9, 2}
  };

  // Transparent, but with a colour that must not show up anywhere
  std::vector<uint8_t> src(4 * 4 * 4);
  for (size_t i = 0; i < src.size(); i += 4) {
    src[i + 0] = 10;
    src[i + 1] = 20;
    src[i + 2] = 30;
    src[i + 3] = 0;
  }

  for (const Size& size : sizes) {
    std::vector<uint8_t> dst(size.w * size.h * 4, 0xaa);

    scaling::scaleRGBA(src.data(), 4, 4, dst.data(), size.w, size.h);

    for (size_t i = 0; i < dst.size(); i += 4)
      expectPixel(&dst[i], 0, 0, 0, 0);
  }
}

TEST(ScaleGeometry, rgbaNoFringeWhenShrinking)
{
  // One opaque pixel followed by transparent magenta
  const uint8_t src[4 * 1 * 4] = {
    200, 100, 50, 255,  255, 0, 255, 0,  255, 0, 255, 0,  255, 0, 255, 0
  };
  uint8_t dst[2 * 1 * 4];

  memset(dst, 0xaa, sizeof(dst));
  scaling::scaleRGBA(src, 4, 1, dst, 2, 1);

  // Half covered: alpha (255 + 0) / 2 = 127.5 -> 128, and the colour is
  // that of the only pixel with any alpha
  expectPixel(&dst[0], 200, 100, 50, 128);
  // Not covered at all
  expectPixel(&dst[4], 0, 0, 0, 0);
}

TEST(ScaleGeometry, rgbaNoFringeWhenEnlarging)
{
  // One opaque pixel next to transparent magenta
  const uint8_t src[2 * 1 * 4] = {
    200, 100, 50, 255,  255, 0, 255, 0
  };
  uint8_t dst[4 * 1 * 4];

  memset(dst, 0xaa, sizeof(dst));
  scaling::scaleRGBA(src, 2, 1, dst, 4, 1);

  // The centres of the result pixels are at source positions -0.25,
  // 0.25, 0.75 and 1.25, counted from the centre of source pixel 0.
  // That gives the opaque pixel the weights 1, 3/4, 1/4 and 0.
  expectPixel(&dst[0], 200, 100, 50, 255);
  // 255 * 3 / 4 = 191.25 -> 191
  expectPixel(&dst[4], 200, 100, 50, 191);
  // 255 * 1 / 4 = 63.75 -> 64
  expectPixel(&dst[8], 200, 100, 50, 64);
  expectPixel(&dst[12], 0, 0, 0, 0);
}

TEST(ScaleGeometry, rgbaOneByOne)
{
  // 1x1 to NxM: every result pixel is that one pixel
  const uint8_t one[4] = { 1, 2, 3, 128 };
  std::vector<uint8_t> big(5 * 3 * 4, 0xaa);

  scaling::scaleRGBA(one, 1, 1, big.data(), 5, 3);

  for (size_t i = 0; i < big.size(); i += 4)
    expectPixel(&big[i], 1, 2, 3, 128);

  // 2x2 opaque to 1x1: the plain average
  const uint8_t opaque[2 * 2 * 4] = {
    10, 20, 30, 255,  20, 40, 60, 255,
    30, 60, 90, 255,  40, 80, 120, 255
  };
  uint8_t dst[4];

  memset(dst, 0xaa, sizeof(dst));
  scaling::scaleRGBA(opaque, 2, 2, dst, 1, 1);
  expectPixel(dst, 25, 50, 75, 255);

  // 2x2 half transparent to 1x1: alpha (255 + 255 + 0 + 0) / 4 = 127.5
  // -> 128, and red is the average of the two opaque pixels only,
  // (100 + 200) / 2 = 150, with no trace of the transparent green
  const uint8_t half[2 * 2 * 4] = {
    100, 0, 0, 255,  200, 0, 0, 255,
    0, 255, 0, 0,    0, 255, 0, 0
  };

  memset(dst, 0xaa, sizeof(dst));
  scaling::scaleRGBA(half, 2, 2, dst, 1, 1);
  expectPixel(dst, 150, 0, 0, 128);
}

TEST(ScaleGeometry, rgbaNonSquareScale)
{
  // 4x2 with an opaque left half, to 2x4: halved in x, doubled in y
  uint8_t src[4 * 2 * 4];
  uint8_t dst[2 * 4 * 4];

  for (int y = 0; y < 2; y++) {
    for (int x = 0; x < 4; x++) {
      uint8_t* p = &src[(y * 4 + x) * 4];

      if (x < 2) {
        p[0] = 200;
        p[1] = 100;
        p[2] = 50;
        p[3] = 255;
      } else {
        p[0] = 255;
        p[1] = 0;
        p[2] = 255;
        p[3] = 0;
      }
    }
  }

  memset(dst, 0xaa, sizeof(dst));
  scaling::scaleRGBA(src, 4, 2, dst, 2, 4);

  // Both rows are the same, so every result row is too: the left pixel
  // is made of the two opaque ones, the right of the two transparent
  for (int y = 0; y < 4; y++) {
    expectPixel(&dst[(y * 2 + 0) * 4], 200, 100, 50, 255);
    expectPixel(&dst[(y * 2 + 1) * 4], 0, 0, 0, 0);
  }
}

TEST(ScaleGeometry, rgbaZeroAndNegativeSizes)
{
  const uint8_t src[2 * 2 * 4] = {
    1, 2, 3, 255,  4, 5, 6, 255,
    7, 8, 9, 255,  10, 11, 12, 255
  };
  uint8_t dst[2 * 2 * 4];

  memset(dst, 0xaa, sizeof(dst));

  scaling::scaleRGBA(src, 0, 2, dst, 2, 2);
  scaling::scaleRGBA(src, 2, 0, dst, 2, 2);
  scaling::scaleRGBA(src, 2, 2, dst, 0, 2);
  scaling::scaleRGBA(src, 2, 2, dst, 2, 0);
  scaling::scaleRGBA(src, -1, 2, dst, 2, 2);
  scaling::scaleRGBA(src, 2, -1, dst, 2, 2);
  scaling::scaleRGBA(src, 2, 2, dst, -1, 2);
  scaling::scaleRGBA(src, 2, 2, dst, 2, -1);
  scaling::scaleRGBA(src, 0, 0, dst, 0, 0);

  for (size_t i = 0; i < sizeof(dst); i++)
    EXPECT_EQ(dst[i], 0xaa);
}

TEST(ScaleGeometry, rgbaLarge1024NoOverflow)
{
  // The largest possible sums: everything 255. Any overflow would make
  // the result something other than the same opaque white.
  std::vector<uint8_t> big(1024 * 1024 * 4, 255);
  uint8_t one[4];

  memset(one, 0xaa, sizeof(one));
  scaling::scaleRGBA(big.data(), 1024, 1024, one, 1, 1);
  expectPixel(one, 255, 255, 255, 255);

  // And the largest weights: 1x1 to 1024x1024
  const uint8_t white[4] = { 255, 255, 255, 255 };
  bool same = true;

  memset(big.data(), 0xaa, big.size());
  scaling::scaleRGBA(white, 1, 1, big.data(), 1024, 1024);

  for (size_t i = 0; i < big.size(); i++) {
    if (big[i] != 255)
      same = false;
  }
  EXPECT_TRUE(same);

  // A slight shrink, where every result pixel mixes four source pixels
  std::vector<uint8_t> dst(1023 * 1023 * 4, 0xaa);

  memset(big.data(), 255, big.size());
  scaling::scaleRGBA(big.data(), 1024, 1024, dst.data(), 1023, 1023);

  same = true;
  for (size_t i = 0; i < dst.size(); i++) {
    if (dst[i] != 255)
      same = false;
  }
  EXPECT_TRUE(same);
}

static void expectRect(const core::Rect& r,
                       int left, int top, int right, int bottom)
{
  EXPECT_EQ(r.tl.x, left);
  EXPECT_EQ(r.tl.y, top);
  EXPECT_EQ(r.br.x, right);
  EXPECT_EQ(r.br.y, bottom);
}

TEST(ScaleGeometry, selectAreaAllAndEmpty)
{
  const core::Point fb(3840, 1080);
  const core::Rect screens[] = {
    {0, 0, 1920, 1080},
    {1920, 0, 3840, 1080},
  };

  expectRect(scaling::selectArea("all", fb, screens, 2), 0, 0, 3840, 1080);
  expectRect(scaling::selectArea("ALL", fb, screens, 2), 0, 0, 3840, 1080);
  expectRect(scaling::selectArea("All", fb, screens, 2), 0, 0, 3840, 1080);
  expectRect(scaling::selectArea("  all  ", fb, screens, 2), 0, 0, 3840, 1080);
  expectRect(scaling::selectArea("\tAlL\r\n", fb, screens, 2), 0, 0, 3840, 1080);
  expectRect(scaling::selectArea("all", fb, nullptr, 0), 0, 0, 3840, 1080);

  // Null, empty, or whitespace-only falls back to all
  expectRect(scaling::selectArea(nullptr, fb, screens, 2), 0, 0, 3840, 1080);
  expectRect(scaling::selectArea("", fb, screens, 2), 0, 0, 3840, 1080);
  expectRect(scaling::selectArea("   \t\n ", fb, screens, 2), 0, 0, 3840, 1080);

  // Zero or negative framebuffer gives empty rect
  EXPECT_TRUE(scaling::selectArea("all", {0, 1080}, screens, 2).is_empty());
  EXPECT_TRUE(scaling::selectArea("all", {1920, 0}, screens, 2).is_empty());
  EXPECT_TRUE(scaling::selectArea("1", {-100, 1080}, screens, 2).is_empty());
}

TEST(ScaleGeometry, selectAreaPrimary)
{
  const core::Point fb(3840, 1080);

  // Screen at origin (0, 0) is chosen even when it is not screens[0]
  const core::Rect secondAtOrigin[] = {
    {1920, 0, 3840, 1080},
    {0, 0, 1920, 1080},
  };
  expectRect(scaling::selectArea("primary", fb, secondAtOrigin, 2),
             0, 0, 1920, 1080);
  expectRect(scaling::selectArea("PRIMARY", fb, secondAtOrigin, 2),
             0, 0, 1920, 1080);
  expectRect(scaling::selectArea("  Primary\t", fb, secondAtOrigin, 2),
             0, 0, 1920, 1080);

  // When no screen starts at (0, 0), falls back to screens[0]
  const core::Rect noneAtOrigin[] = {
    {100, 50, 1920, 1080},
    {1920, 0, 3840, 1080},
  };
  expectRect(scaling::selectArea("primary", fb, noneAtOrigin, 2),
             100, 50, 1920, 1080);

  // No screens available falls back to all
  expectRect(scaling::selectArea("primary", fb, secondAtOrigin, 0),
             0, 0, 3840, 1080);
  expectRect(scaling::selectArea("primary", fb, nullptr, 0),
             0, 0, 3840, 1080);
  expectRect(scaling::selectArea("primary", fb, nullptr, 2),
             0, 0, 3840, 1080);
}

TEST(ScaleGeometry, selectAreaIndex)
{
  const core::Point fb(5760, 1080);
  const core::Rect screens[] = {
    {0, 0, 1920, 1080},
    {1920, 0, 3840, 1080},
    {3840, 0, 5760, 1080},
  };

  expectRect(scaling::selectArea("1", fb, screens, 3), 0, 0, 1920, 1080);
  expectRect(scaling::selectArea("2", fb, screens, 3), 1920, 0, 3840, 1080);
  expectRect(scaling::selectArea("3", fb, screens, 3), 3840, 0, 5760, 1080);
  expectRect(scaling::selectArea("  2  ", fb, screens, 3), 1920, 0, 3840, 1080);

  // Out of range, zero, negative, or no screens falls back to all
  expectRect(scaling::selectArea("2", fb, screens, 1), 0, 0, 5760, 1080);
  expectRect(scaling::selectArea("4", fb, screens, 3), 0, 0, 5760, 1080);
  expectRect(scaling::selectArea("0", fb, screens, 3), 0, 0, 5760, 1080);
  expectRect(scaling::selectArea("-1", fb, screens, 3), 0, 0, 5760, 1080);
  expectRect(scaling::selectArea("1", fb, screens, 0), 0, 0, 5760, 1080);
  expectRect(scaling::selectArea("1", fb, nullptr, 0), 0, 0, 5760, 1080);
  expectRect(scaling::selectArea("1", fb, nullptr, 2), 0, 0, 5760, 1080);
  expectRect(scaling::selectArea("65536", fb, screens, 3), 0, 0, 5760, 1080);
  expectRect(scaling::selectArea("99999999999", fb, screens, 3), 0, 0, 5760, 1080);
}

TEST(ScaleGeometry, selectAreaGeometry)
{
  const core::Point fb(3840, 2160);

  expectRect(scaling::selectArea("1920x1080+0+0", fb, nullptr, 0),
             0, 0, 1920, 1080);
  expectRect(scaling::selectArea("1920x1080+1920+0", fb, nullptr, 0),
             1920, 0, 3840, 1080);
  expectRect(scaling::selectArea("800X600+100+200", fb, nullptr, 0),
             100, 200, 900, 800);
  expectRect(scaling::selectArea("  640x480+10+20\t", fb, nullptr, 0),
             10, 20, 650, 500);
  expectRect(scaling::selectArea("1x1+3839+2159", fb, nullptr, 0),
             3839, 2159, 3840, 2160);

  // Maximum accepted value (65535) does not overflow and clips cleanly
  expectRect(scaling::selectArea("65535x65535+0+0", fb, nullptr, 0),
             0, 0, 3840, 2160);
  expectRect(scaling::selectArea("65535x65535+65535+65535", fb, nullptr, 0),
             0, 0, 3840, 2160);
}

TEST(ScaleGeometry, selectAreaClippingAndEmptyFallback)
{
  const core::Point fb(2500, 1000);

  // Geometry partially outside framebuffer is clipped
  expectRect(scaling::selectArea("2000x1200+1000+500", fb, nullptr, 0),
             1000, 500, 2500, 1000);

  // Geometry completely outside framebuffer or zero-sized falls back to all
  expectRect(scaling::selectArea("100x100+2500+0", fb, nullptr, 0),
             0, 0, 2500, 1000);
  expectRect(scaling::selectArea("100x100+0+1000", fb, nullptr, 0),
             0, 0, 2500, 1000);
  expectRect(scaling::selectArea("0x100+0+0", fb, nullptr, 0),
             0, 0, 2500, 1000);
  expectRect(scaling::selectArea("100x0+0+0", fb, nullptr, 0),
             0, 0, 2500, 1000);

  // Screen layout rects are also intersected with the framebuffer
  const core::Rect screens[] = {
    {-100, -50, 1000, 1200},
    {3000, 0, 4000, 1000},
  };
  expectRect(scaling::selectArea("1", fb, screens, 2), 0, 0, 1000, 1000);
  expectRect(scaling::selectArea("2", fb, screens, 2), 0, 0, 2500, 1000);

  // Primary screen whose intersection with fb is empty falls back to all
  const core::Rect emptyPrimary[] = {
    {0, 0, 0, 0},
    {100, 100, 500, 500},
  };
  expectRect(scaling::selectArea("primary", fb, emptyPrimary, 2),
             0, 0, 2500, 1000);
}

TEST(ScaleGeometry, selectAreaBadSyntax)
{
  const core::Point fb(3840, 1080);
  const core::Rect screens[] = {
    {0, 0, 1920, 1080},
    {1920, 0, 3840, 1080},
  };

  const char* badInputs[] = {
    "1920x",
    "x1080+0+0",
    "-1",
    "0",
    "+1",
    "99999999999x1+0+0",
    "1x99999999999+0+0",
    "1x1+99999999999+0",
    "1x1+0+99999999999",
    "65536x100+0+0",
    "100x65536+0+0",
    "100x100+65536+0",
    "100x100+0+65536",
    "1920x1080+0",
    "1920x1080+0+",
    "1920x1080",
    "1920x1080-0+0",
    "1920x1080+0-0",
    "1920x1080+0+0junk",
    "1920x1080+0+0 extra",
    "1920 x 1080+0+0",
    "1junk",
    "1 2",
    "all extra",
    "primary2",
    "unknown",
  };

  for (const char* bad : badInputs)
    expectRect(scaling::selectArea(bad, fb, screens, 2), 0, 0, 3840, 1080);
}

int main(int argc, char** argv)
{
  testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
