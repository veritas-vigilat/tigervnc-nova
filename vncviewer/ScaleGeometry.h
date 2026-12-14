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

#ifndef __SCALEGEOMETRY_H__
#define __SCALEGEOMETRY_H__

#include <stdint.h>

#include <core/Rect.h>

// Coordinate maths for showing a framebuffer of one size (fb) inside a
// viewport widget of another size (vp). "Viewport" coordinates are
// relative to the top left corner of the viewport widget. All functions
// are pure and must cope with any positive sizes without overflow for
// dimensions up to 16384.

namespace scaling {

  // The largest size that has the aspect ratio of fb and fits inside
  // avail. Scales both up and down. Each dimension is at least 1. If
  // any input is <= 0 then fb is returned unchanged.
  core::Point fitSize(const core::Point& fb, const core::Point& avail);

  // The framebuffer pixel shown at viewport position p. The result is
  // clamped to [0, fb.x - 1] x [0, fb.y - 1]. Identity when vp == fb.
  core::Point toFramebuffer(const core::Point& p,
                            const core::Point& vp,
                            const core::Point& fb);

  // The viewport position showing (the centre of) framebuffer pixel p,
  // clamped to the viewport. Identity when vp == fb.
  core::Point toViewport(const core::Point& p,
                         const core::Point& vp,
                         const core::Point& fb);

  // The smallest viewport rect that covers every viewport pixel whose
  // colour can depend on the framebuffer rect r, grown by margin
  // viewport pixels on each side (for the scaling filter) and clipped
  // to the viewport. Returns r unchanged when vp == fb.
  core::Rect toViewport(const core::Rect& r,
                        const core::Point& vp,
                        const core::Point& fb,
                        int margin);

  // Resamples the image src (srcW x srcH) to dst (dstW x dstH). Both
  // are 4 bytes per pixel in the order R, G, B, A, without padding
  // between rows, and with straight (not premultiplied) alpha. Each
  // axis is area averaged when it shrinks and linearly interpolated
  // when it grows. Colours are weighted by their alpha, so transparent
  // pixels never tint their neighbours, and a result pixel with alpha
  // 0 gets colour 0. Equal sizes give an exact copy. Does nothing if
  // any size is <= 0. Integer maths only, without overflow for sizes
  // up to 1024.
  void scaleRGBA(const uint8_t* src, int srcW, int srcH,
                 uint8_t* dst, int dstW, int dstH);

  // The framebuffer area to show for a RemoteDisplay setting ("all",
  // "primary", a 1-based screen index "N", or a geometry "WxH+X+Y").
  // Keywords are case-insensitive and surrounding whitespace is
  // ignored. The chosen area is intersected with the framebuffer; any
  // invalid setting, missing screen layout, or empty intersection
  // falls back to the full framebuffer (0, 0, fb.x, fb.y).
  core::Rect selectArea(const char* choice, const core::Point& fb,
                        const core::Rect* screens, int numScreens);

}

#endif
