/* Copyright 2016 Pierre Ossman for Cendio AB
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

#include <assert.h>

#include <FL/Fl_RGB_Image.H>
#include <FL/x.H>

#include <core/Exception.h>

#include "Surface.h"

void Surface::clear(unsigned char r, unsigned char g, unsigned char b, unsigned char a)
{
  RGBQUAD* out;
  int x, y;

  r = (unsigned)r * a / 255;
  g = (unsigned)g * a / 255;
  b = (unsigned)b * a / 255;

  out = data;
  for (y = 0;y < width();y++) {
    for (x = 0;x < height();x++) {
      out->rgbRed = r;
      out->rgbGreen = g;
      out->rgbBlue = b;
      out->rgbReserved = a;
      out++;
    }
  }
}

void Surface::draw(int src_x, int src_y, int dst_x, int dst_y,
                   int dst_w, int dst_h)
{
  HDC dc;

  dc = CreateCompatibleDC(fl_gc);
  if (!dc)
    throw core::win32_error("CreateCompatibleDC", GetLastError());

  if (!SelectObject(dc, bitmap))
    throw core::win32_error("SelectObject", GetLastError());

  if (!BitBlt(fl_gc, dst_x, dst_y, dst_w, dst_h,
              dc, src_x, src_y, SRCCOPY)) {
    // If the desktop we're rendering to is inactive (like when the screen
    // is locked or the UAC is active), then GDI calls will randomly fail.
    // This is completely undocumented so we have no idea how best to deal
    // with it. For now, we've only seen this error and for this function
    // so only ignore this combination.
    if (GetLastError() != ERROR_INVALID_HANDLE)
      throw core::win32_error("BitBlt", GetLastError());
  }

  DeleteDC(dc);
}

void Surface::draw(Surface* dst, int src_x, int src_y,
                   int dst_x, int dst_y, int dst_w, int dst_h)
{
  HDC origdc, dstdc;

  dstdc = CreateCompatibleDC(nullptr);
  if (!dstdc)
    throw core::win32_error("CreateCompatibleDC", GetLastError());

  if (!SelectObject(dstdc, dst->bitmap))
    throw core::win32_error("SelectObject", GetLastError());

  origdc = fl_gc;
  fl_gc = dstdc;
  draw(src_x, src_y, dst_x, dst_y, dst_w, dst_h);
  fl_gc = origdc;

  DeleteDC(dstdc);
}

void Surface::drawScaled(int dst_x, int dst_y, int dst_w, int dst_h,
                         int clip_x, int clip_y, int clip_w, int clip_h)
{
  HDC dc;
  HGDIOBJ oldbmp;
  int saved;
  int clipres;
  int cx1, cy1, cx2, cy2;

  if ((width() <= 0) || (height() <= 0) ||
      (dst_w <= 0) || (dst_h <= 0) ||
      (clip_w <= 0) || (clip_h <= 0))
    return;

  cx1 = (clip_x > dst_x) ? clip_x : dst_x;
  cy1 = (clip_y > dst_y) ? clip_y : dst_y;
  cx2 = (clip_x + clip_w < dst_x + dst_w) ? (clip_x + clip_w) : (dst_x + dst_w);
  cy2 = (clip_y + clip_h < dst_y + dst_h) ? (clip_y + clip_h) : (dst_y + dst_h);
  if ((cx2 <= cx1) || (cy2 <= cy1))
    return;

  if ((dst_w == width()) && (dst_h == height())) {
    draw(cx1 - dst_x, cy1 - dst_y, cx1, cy1, cx2 - cx1, cy2 - cy1);
    return;
  }

  dc = CreateCompatibleDC(fl_gc);
  if (!dc)
    throw core::win32_error("CreateCompatibleDC", GetLastError());

  oldbmp = SelectObject(dc, bitmap);
  if (!oldbmp) {
    DWORD err = GetLastError();
    DeleteDC(dc);
    throw core::win32_error("SelectObject", err);
  }

  saved = SaveDC(fl_gc);
  if (!saved) {
    DWORD err = GetLastError();
    SelectObject(dc, oldbmp);
    DeleteDC(dc);
    if (err != ERROR_INVALID_HANDLE)
      throw core::win32_error("SaveDC", err);
    return;
  }

  clipres = IntersectClipRect(fl_gc, cx1, cy1, cx2, cy2);
  if (clipres == ERROR) {
    DWORD err = GetLastError();
    RestoreDC(fl_gc, saved);
    SelectObject(dc, oldbmp);
    DeleteDC(dc);
    if (err != ERROR_INVALID_HANDLE)
      throw core::win32_error("IntersectClipRect", err);
    return;
  }

  if (clipres != NULLREGION) {
    if (!SetStretchBltMode(fl_gc, HALFTONE)) {
      DWORD err = GetLastError();
      RestoreDC(fl_gc, saved);
      SelectObject(dc, oldbmp);
      DeleteDC(dc);
      if (err != ERROR_INVALID_HANDLE)
        throw core::win32_error("SetStretchBltMode", err);
      return;
    }

    if (!SetBrushOrgEx(fl_gc, 0, 0, nullptr)) {
      DWORD err = GetLastError();
      RestoreDC(fl_gc, saved);
      SelectObject(dc, oldbmp);
      DeleteDC(dc);
      if (err != ERROR_INVALID_HANDLE)
        throw core::win32_error("SetBrushOrgEx", err);
      return;
    }

    if (!StretchBlt(fl_gc, dst_x, dst_y, dst_w, dst_h,
                    dc, 0, 0, width(), height(), SRCCOPY)) {
      DWORD err = GetLastError();
      RestoreDC(fl_gc, saved);
      SelectObject(dc, oldbmp);
      DeleteDC(dc);
      // If the desktop we're rendering to is inactive (like when the screen
      // is locked or the UAC is active), then GDI calls will randomly fail.
      // This is completely undocumented so we have no idea how best to deal
      // with it. For now, we've only seen this error and for this function
      // so only ignore this combination.
      if (err != ERROR_INVALID_HANDLE)
        throw core::win32_error("StretchBlt", err);
      return;
    }
  }

  RestoreDC(fl_gc, saved);
  SelectObject(dc, oldbmp);
  DeleteDC(dc);
}

void Surface::drawScaled(Surface* dst, int dst_x, int dst_y, int dst_w, int dst_h,
                         int clip_x, int clip_y, int clip_w, int clip_h)
{
  HDC origdc, dstdc;
  HGDIOBJ oldbmp;
  int cx1, cy1, cx2, cy2;

  if ((width() <= 0) || (height() <= 0) ||
      (dst_w <= 0) || (dst_h <= 0) ||
      (clip_w <= 0) || (clip_h <= 0))
    return;

  cx1 = (clip_x > dst_x) ? clip_x : dst_x;
  cy1 = (clip_y > dst_y) ? clip_y : dst_y;
  cx2 = (clip_x + clip_w < dst_x + dst_w) ? (clip_x + clip_w) : (dst_x + dst_w);
  cy2 = (clip_y + clip_h < dst_y + dst_h) ? (clip_y + clip_h) : (dst_y + dst_h);
  if ((cx2 <= cx1) || (cy2 <= cy1))
    return;

  dstdc = CreateCompatibleDC(nullptr);
  if (!dstdc)
    throw core::win32_error("CreateCompatibleDC", GetLastError());

  oldbmp = SelectObject(dstdc, dst->bitmap);
  if (!oldbmp) {
    DWORD err = GetLastError();
    DeleteDC(dstdc);
    throw core::win32_error("SelectObject", err);
  }

  origdc = fl_gc;
  fl_gc = dstdc;
  try {
    drawScaled(dst_x, dst_y, dst_w, dst_h, clip_x, clip_y, clip_w, clip_h);
  } catch (...) {
    fl_gc = origdc;
    SelectObject(dstdc, oldbmp);
    DeleteDC(dstdc);
    throw;
  }
  fl_gc = origdc;

  SelectObject(dstdc, oldbmp);
  DeleteDC(dstdc);
}

void Surface::blend(int /*src_x*/, int /*src_y*/,
                    int /*dst_x*/, int /*dst_y*/,
                    int /*dst_w*/, int /*dst_h*/,
                    int /*a*/)
{
  // Compositing doesn't work properly for window DC:s
  assert(false);
}

void Surface::blend(Surface* dst, int src_x, int src_y,
                    int dst_x, int dst_y, int dst_w, int dst_h, int a)
{
  HDC dstdc, srcdc;
  BLENDFUNCTION blend;

  dstdc = CreateCompatibleDC(nullptr);
  if (!dstdc)
    throw core::win32_error("CreateCompatibleDC", GetLastError());
  srcdc = CreateCompatibleDC(nullptr);
  if (!srcdc)
    throw core::win32_error("CreateCompatibleDC", GetLastError());

  if (!SelectObject(dstdc, dst->bitmap))
    throw core::win32_error("SelectObject", GetLastError());
  if (!SelectObject(srcdc, bitmap))
    throw core::win32_error("SelectObject", GetLastError());

  blend.BlendOp = AC_SRC_OVER;
  blend.BlendFlags = 0;
  blend.SourceConstantAlpha = a;
  blend.AlphaFormat = AC_SRC_ALPHA;

  if (!AlphaBlend(dstdc, dst_x, dst_y, dst_w, dst_h,
                  srcdc, src_x, src_y, dst_w, dst_h, blend)) {
    // If the desktop we're rendering to is inactive (like when the screen
    // is locked or the UAC is active), then GDI calls will randomly fail.
    // This is completely undocumented so we have no idea how best to deal
    // with it. For now, we've only seen this error and for this function
    // so only ignore this combination.
    if (GetLastError() != ERROR_INVALID_HANDLE)
      throw core::win32_error("BitBlt", GetLastError());
  }

  DeleteDC(srcdc);
  DeleteDC(dstdc);
}

void Surface::alloc()
{
  BITMAPINFOHEADER bih;

  memset(&bih, 0, sizeof(bih));

  bih.biSize         = sizeof(BITMAPINFOHEADER);
  bih.biBitCount     = 32;
  bih.biPlanes       = 1;
  bih.biWidth        = width();
  bih.biHeight       = -height(); // Negative to get top-down
  bih.biCompression  = BI_RGB;

  bitmap = CreateDIBSection(nullptr, (BITMAPINFO*)&bih,
                            DIB_RGB_COLORS, (void**)&data, nullptr, 0);
  if (!bitmap)
    throw core::win32_error("CreateDIBSection", GetLastError());
}

void Surface::dealloc()
{
  DeleteObject(bitmap);
}

void Surface::update(const Fl_RGB_Image* image)
{
  const unsigned char* in;
  RGBQUAD* out;
  int x, y;

  assert(image->w() == width());
  assert(image->h() == height());

  // Convert data and pre-multiply alpha
  in = (const unsigned char*)image->data()[0];
  out = data;
  for (y = 0;y < image->w();y++) {
    for (x = 0;x < image->h();x++) {
      switch (image->d()) {
      case 1:
        out->rgbBlue = in[0];
        out->rgbGreen = in[0];
        out->rgbRed = in[0];
        out->rgbReserved = 0xff;
        break;
      case 2:
        out->rgbBlue = (unsigned)in[0] * in[1] / 255;
        out->rgbGreen = (unsigned)in[0] * in[1] / 255;
        out->rgbRed = (unsigned)in[0] * in[1] / 255;
        out->rgbReserved = in[1];
        break;
      case 3:
        out->rgbBlue = in[2];
        out->rgbGreen = in[1];
        out->rgbRed = in[0];
        out->rgbReserved = 0xff;
        break;
      case 4:
        out->rgbBlue = (unsigned)in[2] * in[3] / 255;
        out->rgbGreen = (unsigned)in[1] * in[3] / 255;
        out->rgbRed = (unsigned)in[0] * in[3] / 255;
        out->rgbReserved = in[3];
        break;
      }
      in += image->d();
      out++;
    }
    if (image->ld() != 0)
      in += image->ld() - image->w() * image->d();
  }
}

