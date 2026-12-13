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

  // Which source pixels each destination pixel along one axis is made
  // from, and how much of each. Destination pixel i uses the source
  // pixels first[i], first[i] + 1, ... with the weights
  // weights[start[i]] ... weights[start[i + 1] - 1]. Every weight is
  // positive and they add up to the same total for every destination
  // pixel.
  struct AxisTaps {
    std::vector<int> first;
    std::vector<int> start;
    std::vector<int> weights;
    int total;
  };

  void buildTaps(int srcSize, int dstSize, AxisTaps* taps)
  {
    int64_t S = srcSize;
    int64_t D = dstSize;

    taps->first.resize(dstSize);
    taps->start.resize(dstSize + 1);
    taps->weights.clear();

    if (dstSize <= srcSize) {
      // Area averaging. In units of 1/D source pixels, destination
      // pixel i covers [i*S, (i+1)*S) and source pixel j covers
      // [j*D, (j+1)*D). The weight is the length of the overlap.
      taps->total = srcSize;

      for (int i = 0; i < dstSize; i++) {
        int64_t lo = i * S;
        int64_t hi = (i + 1) * S;
        int64_t firstSrc = lo / D;
        int64_t lastSrc = (hi - 1) / D;

        taps->first[i] = static_cast<int>(firstSrc);
        taps->start[i] = static_cast<int>(taps->weights.size());

        for (int64_t j = firstSrc; j <= lastSrc; j++) {
          int64_t from = j * D;
          int64_t to = (j + 1) * D;

          if (from < lo)
            from = lo;
          if (to > hi)
            to = hi;

          taps->weights.push_back(static_cast<int>(to - from));
        }
      }
    } else {
      // Linear interpolation between the centres of the two nearest
      // source pixels. The centre of destination pixel i is at source
      // position ((2*i + 1) * S - D) / (2*D), counted from the centre
      // of source pixel 0. Outside the outermost centres the edge
      // pixel is used alone.
      int64_t den = 2 * D;

      taps->total = static_cast<int>(den);

      for (int i = 0; i < dstSize; i++) {
        int64_t num = (2 * static_cast<int64_t>(i) + 1) * S - D;
        int64_t j = floorDiv(num, den);
        int64_t frac = num - j * den;

        taps->start[i] = static_cast<int>(taps->weights.size());

        if (j < 0) {
          taps->first[i] = 0;
          taps->weights.push_back(static_cast<int>(den));
        } else if (j >= S - 1) {
          taps->first[i] = srcSize - 1;
          taps->weights.push_back(static_cast<int>(den));
        } else {
          taps->first[i] = static_cast<int>(j);
          taps->weights.push_back(static_cast<int>(den - frac));
          if (frac > 0)
            taps->weights.push_back(static_cast<int>(frac));
        }
      }
    }

    taps->start[dstSize] = static_cast<int>(taps->weights.size());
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

  void scaleRGBA(const uint8_t* src, int srcW, int srcH,
                 uint8_t* dst, int dstW, int dstH)
  {
    if (srcW <= 0 || srcH <= 0 || dstW <= 0 || dstH <= 0)
      return;

    // The filter below would also give this, except that it clears the
    // colour of fully transparent pixels
    if (srcW == dstW && srcH == dstH) {
      memcpy(dst, src, static_cast<size_t>(srcW) * srcH * 4);
      return;
    }

    AxisTaps tapsX, tapsY;

    buildTaps(srcW, dstW, &tapsX);
    buildTaps(srcH, dstH, &tapsY);

    // At most 2048 * 2048 for sizes up to 1024, so the sums below stay
    // far inside 64 bits (255 * 255 * 2^22 < 2^38)
    uint64_t total = static_cast<uint64_t>(tapsX.total) * tapsY.total;

    uint8_t* out = dst;

    for (int dy = 0; dy < dstH; dy++) {
      for (int dx = 0; dx < dstW; dx++) {
        // Sum of weight * alpha, and of weight * alpha * colour
        uint64_t sumA = 0;
        uint64_t sumC[3] = { 0, 0, 0 };

        for (int ty = tapsY.start[dy]; ty < tapsY.start[dy + 1]; ty++) {
          int sy = tapsY.first[dy] + (ty - tapsY.start[dy]);
          const uint8_t* row = src + static_cast<size_t>(sy) * srcW * 4;

          for (int tx = tapsX.start[dx]; tx < tapsX.start[dx + 1]; tx++) {
            int sx = tapsX.first[dx] + (tx - tapsX.start[dx]);
            const uint8_t* in = row + static_cast<size_t>(sx) * 4;
            uint64_t weight;

            if (in[3] == 0)
              continue;

            weight = static_cast<uint64_t>(tapsY.weights[ty]) *
                     tapsX.weights[tx] * in[3];

            sumA += weight;
            sumC[0] += weight * in[0];
            sumC[1] += weight * in[1];
            sumC[2] += weight * in[2];
          }
        }

        uint8_t alpha = static_cast<uint8_t>((sumA + total / 2) / total);

        if (alpha == 0) {
          out[0] = out[1] = out[2] = 0;
        } else {
          out[0] = static_cast<uint8_t>((sumC[0] + sumA / 2) / sumA);
          out[1] = static_cast<uint8_t>((sumC[1] + sumA / 2) / sumA);
          out[2] = static_cast<uint8_t>((sumC[2] + sumA / 2) / sumA);
        }
        out[3] = alpha;

        out += 4;
      }
    }
  }

} // namespace scaling
