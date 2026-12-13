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

#include "ScaleGeometry.h"

namespace scaling {

namespace {

  int64_t clamp64(int64_t val, int64_t lo, int64_t hi)
  {
    if (val < lo)
      return lo;
    if (val > hi)
      return hi;
    return val;
  }

  int64_t floorDiv(int64_t num, int64_t den)
  {
    int64_t q = num / den;
    int64_t r = num % den;
    if (r < 0)
      q -= 1;
    return q;
  }

  int64_t ceilDiv(int64_t num, int64_t den)
  {
    int64_t q = num / den;
    int64_t r = num % den;
    if (r > 0)
      q += 1;
    return q;
  }

  int mapCoord(int pos, int srcSize, int dstSize)
  {
    if (pos < 0)
      return 0;
    if (pos >= srcSize)
      return dstSize - 1;

    int64_t num = (2 * static_cast<int64_t>(pos) + 1) *
                  static_cast<int64_t>(dstSize);
    int64_t den = 2 * static_cast<int64_t>(srcSize);
    int64_t mapped = clamp64(num / den, 0, static_cast<int64_t>(dstSize) - 1);
    return static_cast<int>(mapped);
  }

} // namespace

  core::Point fitSize(const core::Point& fb, const core::Point& avail)
  {
    if (fb.x <= 0 || fb.y <= 0 || avail.x <= 0 || avail.y <= 0)
      return fb;

    int64_t fbX = fb.x;
    int64_t fbY = fb.y;
    int64_t availX = avail.x;
    int64_t availY = avail.y;

    int64_t w, h;
    if (fbX * availY <= fbY * availX) {
      h = availY;
      w = (fbX * availY + fbY / 2) / fbY;
    } else {
      w = availX;
      h = (fbY * availX + fbX / 2) / fbX;
    }

    w = clamp64(w, 1, availX);
    h = clamp64(h, 1, availY);

    return core::Point(static_cast<int>(w), static_cast<int>(h));
  }

  core::Point toFramebuffer(const core::Point& p,
                            const core::Point& vp,
                            const core::Point& fb)
  {
    if (vp.x <= 0 || vp.y <= 0 || fb.x <= 0 || fb.y <= 0)
      return core::Point(0, 0);

    return core::Point(mapCoord(p.x, vp.x, fb.x),
                       mapCoord(p.y, vp.y, fb.y));
  }

  core::Point toViewport(const core::Point& p,
                         const core::Point& vp,
                         const core::Point& fb)
  {
    if (vp.x <= 0 || vp.y <= 0 || fb.x <= 0 || fb.y <= 0)
      return core::Point(0, 0);

    return core::Point(mapCoord(p.x, fb.x, vp.x),
                       mapCoord(p.y, fb.y, vp.y));
  }

  core::Rect toViewport(const core::Rect& r,
                        const core::Point& vp,
                        const core::Point& fb,
                        int margin)
  {
    if (vp.x <= 0 || vp.y <= 0 || fb.x <= 0 || fb.y <= 0)
      return core::Rect();

    if (vp == fb)
      return r;

    if (r.is_empty())
      return core::Rect();

    int64_t m = margin > 0 ? static_cast<int64_t>(margin) : 0;
    int64_t vpX = vp.x;
    int64_t vpY = vp.y;
    int64_t fbX = fb.x;
    int64_t fbY = fb.y;

    int64_t left = floorDiv(static_cast<int64_t>(r.tl.x) * vpX, fbX) - m;
    int64_t top = floorDiv(static_cast<int64_t>(r.tl.y) * vpY, fbY) - m;
    int64_t right = ceilDiv(static_cast<int64_t>(r.br.x) * vpX, fbX) + m;
    int64_t bottom = ceilDiv(static_cast<int64_t>(r.br.y) * vpY, fbY) + m;

    if (left < 0)
      left = 0;
    if (top < 0)
      top = 0;
    if (right > vpX)
      right = vpX;
    if (bottom > vpY)
      bottom = vpY;

    if (left >= right || top >= bottom)
      return core::Rect();

    return core::Rect(static_cast<int>(left), static_cast<int>(top),
                      static_cast<int>(right), static_cast<int>(bottom));
  }

} // namespace scaling
