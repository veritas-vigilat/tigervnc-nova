/* Copyright (C) 2002-2005 RealVNC Ltd.  All Rights Reserved.
 * Copyright 2011-2025 Pierre Ossman for Cendio AB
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
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <stdexcept>

#include <core/LogWriter.h>
#include <core/i18n.h>
#include <core/string.h>

#include <rfb/CMsgWriter.h>
#include <rfb/Cursor.h>
#include <rfb/KeysymStr.h>
#include <rfb/ledStates.h>

// FLTK can pull in the X11 headers on some systems
#ifndef XK_VoidSymbol
#define XK_LATIN1
#define XK_MISCELLANY
#include <rfb/keysymdef.h>
#endif

#ifndef NoSymbol
#define NoSymbol 0
#endif

#include "fltk/layout.h"
#include "fltk/util.h"
#include "Viewport.h"
#include "CConn.h"
#include "OptionsDialog.h"
#include "DesktopWindow.h"
#include "parameters.h"
#include "vncviewer.h"

#include "PlatformPixelBuffer.h"
#include "ScaleGeometry.h"

#include <FL/fl_draw.H>
#include <FL/fl_ask.H>

#include <FL/Fl_Menu.H>
#include <FL/Fl_Menu_Button.H>
#include <FL/x.H>

#if defined(WIN32)
#include "KeyboardWin32.h"
#elif defined(__APPLE__)
#include "KeyboardMacOS.h"
#else
#include "KeyboardX11.h"
#endif

#ifdef __APPLE__
#include "cocoa.h"
#endif

static core::LogWriter vlog("Viewport");

// Menu constants

enum { ID_DISCONNECT, ID_FULLSCREEN, ID_MINIMIZE, ID_RESIZE,
       ID_SCALE, ID_CTRL, ID_ALT, ID_CTRLALTDEL,
       ID_REFRESH, ID_OPTIONS, ID_INFO, ID_ABOUT,
       // Must be last, as one id follows for each remote display
       ID_DISPLAY_ALL, ID_DISPLAY_FIRST };

// Used for fake key presses from the menu
static const int FAKE_CTRL_KEY_CODE = 0x10001;
static const int FAKE_ALT_KEY_CODE = 0x10002;
static const int FAKE_DEL_KEY_CODE = 0x10003;

// Used for fake key presses for lock key sync
static const int FAKE_KEY_CODE = 0xffff;

// Largest side of a cursor image that has been scaled with the picture
static const int maxScaledCursorSize = 256;
// A cursor isn't shrunk with the picture to less than this on its
// longest side, as it would be too hard to see
static const int minScaledCursorSize = 16;

Viewport::Viewport(int w, int h, CConn* cc_)
  : Fl_Widget(0, 0, w, h), cc(cc_), frameBuffer(nullptr),
    lastPointerPos(0, 0), lastButtonMask(0),
    keyboard(nullptr), shortcutBypass(false), shortcutActive(false),
    firstLEDState(true), pendingClientClipboard(false),
    menuCtrlKey(false), menuAltKey(false), cursor(nullptr),
    cursorIsBlank(false)
{
#if defined(WIN32)
  keyboard = new KeyboardWin32(this);
#elif defined(__APPLE__)
  keyboard = new KeyboardMacOS(this);
#else
  keyboard = new KeyboardX11(this);
#endif

  Fl::add_clipboard_notify(handleClipboardChange, this);

  // We need to intercept keyboard events early
  Fl::add_system_handler(handleSystemEvent, this);

  // FIXME: We should only disable this whilst we have keyboard focus,
  //        but we also need to keep it disabled when we lose focus to
  //        any layout selector so it can properly filter out the
  //        layouts we don't support
  Fl::disable_im();

  frameBuffer = new PlatformPixelBuffer(w, h);
  assert(frameBuffer);
  cc->setFramebuffer(frameBuffer);
  viewArea.setXYWH(0, 0, w, h);

  contextMenu = new Fl_Menu_Button(0, 0, 0, 0);
  // Setting box type to FL_NO_BOX prevents it from trying to draw the
  // button component (which we don't want)
  contextMenu->box(FL_NO_BOX);

  // The (invisible) button associated with this widget can mess with
  // things like Fl_Scroll so we need to get rid of any parents.
  // Unfortunately that's not possible because of STR #2654, but
  // reparenting to the current window works for most cases.
  window()->add(contextMenu);

  unsigned modifierMask = 0;
  for (core::EnumListEntry key : shortcutModifiers)
    modifierMask |= ShortcutHandler::parseModifier(key.getValueStr().c_str());

  shortcutHandler.setModifiers(modifierMask);

  OptionsDialog::addCallback(handleOptions, this);

  // Make sure we have an initial blank cursor set
  setCursor();
}


Viewport::~Viewport()
{
  // Unregister all timeouts in case they get a change tro trigger
  // again later when this object is already gone.
  Fl::remove_timeout(handlePointerTimeout, this);

  Fl::remove_system_handler(handleSystemEvent);

  Fl::remove_clipboard_notify(handleClipboardChange);

  OptionsDialog::removeCallback(handleOptions);

  if (cursor) {
    if (!cursor->alloc_array)
      delete [] cursor->array;
    delete cursor;
  }

  delete keyboard;
  Fl::enable_im();

  // FLTK automatically deletes all child widgets, so we shouldn't touch
  // them ourselves here
}


// Copy the areas of the framebuffer that have been changed (damaged)
// to the displayed window.

void Viewport::updateWindow()
{
  core::Rect r;

  r = frameBuffer->getDamage();
  if (r.is_empty())
    return;

  // Only the view area is shown, and the widget starts at its origin
  r = r.intersect(viewArea);
  if (r.is_empty())
    return;
  r = r.translate(viewArea.tl.negate());

  // The scaling filter makes a framebuffer pixel affect a few of its
  // neighbours on screen as well, hence the margin. That reach grows
  // with the scale when the picture is enlarged. The filters differ
  // between platforms and are not all documented, so be generous.
  if (isScaled()) {
    int margin;

    margin = w() / viewArea.width();
    if (margin < h() / viewArea.height())
      margin = h() / viewArea.height();
    margin = margin * 3 + 4;

    r = scaling::toViewport(r, {w(), h()}, viewArea.dimensions(), margin);
  }

  damage(FL_DAMAGE_USER1, r.tl.x + x(), r.tl.y + y(), r.width(), r.height());
}

static const char * dotcursor_xpm[] = {
  "5 5 2 1",
  ".	c #000000",
  " 	c #FFFFFF",
  "     ",
  " ... ",
  " ... ",
  " ... ",
  "     "};

void Viewport::setCursor()
{
  int width, height;
  core::Point hotspot;
  const uint8_t* data;

  int i;

  if (cursor) {
    if (!cursor->alloc_array)
      delete [] cursor->array;
    delete cursor;
  }

  // Remember what scale this image is for, see resize()
  cursorVpSize = {0, 0};
  cursorAreaSize = {0, 0};
  if (isScaled() && (w() > 0) && (h() > 0) && !viewArea.is_empty()) {
    cursorVpSize = {w(), h()};
    cursorAreaSize = viewArea.dimensions();
  }

  width = cc->server.cursor().width();
  height = cc->server.cursor().height();
  hotspot = cc->server.cursor().hotspot();
  data = cc->server.cursor().getBuffer();

  for (i = 0; i < width*height; i++)
    if (data[i*4 + 3] != 0) break;

  cursorIsBlank = i == width*height;

  if (cursorIsBlank && alwaysCursor) {
    // This is the default in case the local cursor should be displayed yet cursorType is invalid.
    // Since the cursor variable isn't used if the cursorType is system, we can do this without checking the current
    // type which helps handle changing the type while the viewer is running.
    vlog.debug("Cursor is empty, using dot");

    Fl_Pixmap pxm(dotcursor_xpm);
    cursor = new Fl_RGB_Image(&pxm);
    cursorHotspot.x = cursorHotspot.y = 2;
  } else {
    if ((width == 0) || (height == 0)) {
      uint8_t *buffer = new uint8_t[4];
      memset(buffer, 0, 4);
      cursor = new Fl_RGB_Image(buffer, 1, 1, 4);
      cursorHotspot.x = cursorHotspot.y = 0;
    } else if (cursorVpSize.x != 0) {
      // The cursor has to follow the scale of the picture
      int64_t scaledWidth, scaledHeight;
      int64_t minSize;
      int64_t hotX, hotY;

      scaledWidth = ((int64_t)width * cursorVpSize.x +
                     cursorAreaSize.x / 2) / cursorAreaSize.x;
      scaledHeight = ((int64_t)height * cursorVpSize.y +
                      cursorAreaSize.y / 2) / cursorAreaSize.y;

      // Systems have limits on cursor sizes, so keep a much enlarged
      // cursor sane, without changing its shape
      if ((scaledWidth > maxScaledCursorSize) &&
          (scaledWidth >= scaledHeight)) {
        scaledHeight = (scaledHeight * maxScaledCursorSize +
                        scaledWidth / 2) / scaledWidth;
        scaledWidth = maxScaledCursorSize;
      } else if (scaledHeight > maxScaledCursorSize) {
        scaledWidth = (scaledWidth * maxScaledCursorSize +
                       scaledHeight / 2) / scaledHeight;
        scaledHeight = maxScaledCursorSize;
      }

      // And keep a much shrunk cursor visible, also without changing
      // its shape. A cursor that is tiny to begin with is left alone.
      minSize = (width > height) ? width : height;
      if (minSize > minScaledCursorSize)
        minSize = minScaledCursorSize;

      if ((scaledWidth < minSize) && (scaledHeight < minSize)) {
        if (width >= height) {
          scaledWidth = minSize;
          scaledHeight = ((int64_t)height * minSize + width / 2) / width;
        } else {
          scaledHeight = minSize;
          scaledWidth = ((int64_t)width * minSize + height / 2) / height;
        }
      }

      if (scaledWidth < 1)
        scaledWidth = 1;
      if (scaledHeight < 1)
        scaledHeight = 1;

      // The pixel that shows the (centre of the) hotspot pixel
      hotX = ((2 * (int64_t)hotspot.x + 1) * scaledWidth) / (2 * width);
      hotY = ((2 * (int64_t)hotspot.y + 1) * scaledHeight) / (2 * height);

      if ((hotspot.x < 0) || (hotX < 0))
        hotX = 0;
      if (hotX > scaledWidth - 1)
        hotX = scaledWidth - 1;
      if ((hotspot.y < 0) || (hotY < 0))
        hotY = 0;
      if (hotY > scaledHeight - 1)
        hotY = scaledHeight - 1;

      uint8_t *buffer = new uint8_t[scaledWidth * scaledHeight * 4];
      scaling::scaleRGBA(data, width, height,
                         buffer, (int)scaledWidth, (int)scaledHeight);
      cursor = new Fl_RGB_Image(buffer, (int)scaledWidth,
                                (int)scaledHeight, 4);
      cursorHotspot.x = (int)hotX;
      cursorHotspot.y = (int)hotY;
    } else {
      uint8_t *buffer = new uint8_t[width * height * 4];
      memcpy(buffer, data, width * height * 4);
      cursor = new Fl_RGB_Image(buffer, width, height, 4);
      cursorHotspot = hotspot;
    }
  }

  if (Fl::belowmouse() == this)
    showCursor();
}

void Viewport::showCursor()
{
  if (viewOnly) {
    window()->cursor(FL_CURSOR_DEFAULT);
    return;
  }

  if (cursorIsBlank && alwaysCursor && (cursorType == "system")) {
    window()->cursor(FL_CURSOR_DEFAULT);
  } else {
    window()->cursor(cursor, cursorHotspot.x, cursorHotspot.y);
  }
}

void Viewport::handleClipboardRequest()
{
  if (viewOnly)
    return;

  Fl::paste(*this, clipboardSource);
}

void Viewport::handleClipboardAnnounce(bool available)
{
  if (viewOnly)
    return;

  if (!acceptClipboard)
    return;

  if (!available) {
    vlog.debug("Clipboard is no longer available on server");
    return;
  }

  if (!hasFocus()) {
    vlog.debug("Got notification of new clipboard on server whilst not focused, ignoring");
    return;
  }

  pendingClientClipboard = false;

  vlog.debug("Got notification of new clipboard on server, requesting data");
  cc->requestClipboard();
}

void Viewport::handleClipboardData(const char* data)
{
  size_t len;

  if (!hasFocus())
    return;

  len = strlen(data);

  vlog.debug("Got clipboard data (%d bytes)", (int)len);

  // RFB doesn't have separate selection and clipboard concepts, so we
  // dump the data into both variants.
#if !defined(WIN32) && !defined(__APPLE__)
  if (setPrimary)
    Fl::copy(data, len, 0);
#endif
  Fl::copy(data, len, 1);
}

void Viewport::setLEDState(unsigned int ledState)
{
  vlog.debug("Got server LED state: 0x%08x", ledState);

  // The first message is just considered to be the server announcing
  // support for this extension. We will push our state to sync up the
  // server when we get focus. If we already have focus we need to push
  // it here though.
  if (firstLEDState) {
    firstLEDState = false;
    if (hasFocus())
      pushLEDState();
    return;
  }

  if (viewOnly)
    return;

  if (!hasFocus())
    return;

  keyboard->setLEDState(ledState);
}

void Viewport::pushLEDState()
{
  unsigned int ledState;

  if (viewOnly)
    return;

  // Server support?
  if (cc->server.ledState() == rfb::ledUnknown)
    return;

  ledState = keyboard->getLEDState();
  if (ledState == rfb::ledUnknown)
    return;

#if defined(__APPLE__)
  // No support for Scroll Lock //
  ledState |= (cc->server.ledState() & rfb::ledScrollLock);
#endif

  if ((ledState & rfb::ledCapsLock) !=
      (cc->server.ledState() & rfb::ledCapsLock)) {
    vlog.debug("Inserting fake CapsLock to get in sync with server");
    sendKeyPress(FAKE_KEY_CODE, 0x3a, XK_Caps_Lock);
    sendKeyRelease(FAKE_KEY_CODE);
  }
  if ((ledState & rfb::ledNumLock) !=
      (cc->server.ledState() & rfb::ledNumLock)) {
    vlog.debug("Inserting fake NumLock to get in sync with server");
    sendKeyPress(FAKE_KEY_CODE, 0x45, XK_Num_Lock);
    sendKeyRelease(FAKE_KEY_CODE);
  }
  if ((ledState & rfb::ledScrollLock) !=
      (cc->server.ledState() & rfb::ledScrollLock)) {
    vlog.debug("Inserting fake ScrollLock to get in sync with server");
    sendKeyPress(FAKE_KEY_CODE, 0x46, XK_Scroll_Lock);
    sendKeyRelease(FAKE_KEY_CODE);
  }
}


void Viewport::draw(Surface* dst)
{
  int X, Y, W, H;

  // Check what actually needs updating
  fl_clip_box(x(), y(), w(), h(), X, Y, W, H);
  if ((W == 0) || (H == 0))
    return;

  if (isScaled()) {
    core::Rect r;

    r = scaledFramebufferRect();
    frameBuffer->drawScaled(dst, r.tl.x, r.tl.y, r.width(), r.height(),
                            X, Y, W, H);
    return;
  }

  frameBuffer->draw(dst, X - x() + viewArea.tl.x, Y - y() + viewArea.tl.y,
                    X, Y, W, H);
}


void Viewport::draw()
{
  int X, Y, W, H;

  // Check what actually needs updating
  fl_clip_box(x(), y(), w(), h(), X, Y, W, H);
  if ((W == 0) || (H == 0))
    return;

  if (isScaled()) {
    core::Rect r;

    r = scaledFramebufferRect();
    frameBuffer->drawScaled(r.tl.x, r.tl.y, r.width(), r.height(),
                            X, Y, W, H);
    return;
  }

  frameBuffer->draw(X - x() + viewArea.tl.x, Y - y() + viewArea.tl.y,
                    X, Y, W, H);
}


void Viewport::resize(int x, int y, int w, int h)
{
  core::Point vpSize, areaSize;

  // The size of the widget is independent of the size of the
  // framebuffer, see setFramebufferSize() and setViewArea()
  Fl_Widget::resize(x, y, w, h);

  // The cursor image is scaled like the picture, so it needs to be
  // redone when that scale changes. Changes to the framebuffer size
  // and the view area are also caught here, as the window always sizes
  // us after those.
  if (isScaled() && (w > 0) && (h > 0) && !viewArea.is_empty()) {
    vpSize = {w, h};
    areaSize = viewArea.dimensions();
  }

  if ((vpSize != cursorVpSize) || (areaSize != cursorAreaSize))
    setCursor();
}


void Viewport::setFramebufferSize(int w, int h)
{
  bool everything;

  if ((w == frameBuffer->width()) && (h == frameBuffer->height()))
    return;

  vlog.debug("Resizing framebuffer from %dx%d to %dx%d",
             frameBuffer->width(), frameBuffer->height(), w, h);

  everything = showsEverything();

  frameBuffer = new PlatformPixelBuffer(w, h);
  assert(frameBuffer);
  cc->setFramebuffer(frameBuffer);

  // Everything is still everything, and anything else has to stay
  // inside the framebuffer
  if (everything)
    viewArea.setXYWH(0, 0, w, h);
  else
    setViewArea(viewArea);
}


void Viewport::setViewArea(const core::Rect& area)
{
  core::Rect all;

  all.setXYWH(0, 0, frameBuffer->width(), frameBuffer->height());

  viewArea = area.intersect(all);
  if (viewArea.is_empty())
    viewArea = all;
}


core::Rect Viewport::getViewArea()
{
  return viewArea;
}


bool Viewport::showsEverything()
{
  return (viewArea.tl.x == 0) && (viewArea.tl.y == 0) &&
         (viewArea.width() == frameBuffer->width()) &&
         (viewArea.height() == frameBuffer->height());
}


core::Point Viewport::toWidget(const core::Point& fbPos)
{
  core::Point pos;

  pos = fbPos;
  if (pos.x < viewArea.tl.x)
    pos.x = viewArea.tl.x;
  if (pos.x > viewArea.br.x - 1)
    pos.x = viewArea.br.x - 1;
  if (pos.y < viewArea.tl.y)
    pos.y = viewArea.tl.y;
  if (pos.y > viewArea.br.y - 1)
    pos.y = viewArea.br.y - 1;

  return scaling::toViewport(pos.subtract(viewArea.tl),
                             {w(), h()}, viewArea.dimensions());
}


int Viewport::framebufferWidth()
{
  return frameBuffer->width();
}


int Viewport::framebufferHeight()
{
  return frameBuffer->height();
}


bool Viewport::isScaled()
{
  return (w() != viewArea.width()) || (h() != viewArea.height());
}


core::Rect Viewport::scaledFramebufferRect()
{
  int64_t areaW, areaH;
  int64_t dstX, dstY, dstW, dstH;
  core::Rect r;

  // drawScaled() always maps the whole framebuffer, so it is given a
  // rectangle that is larger than the widget by as much as the
  // framebuffer is larger than the view area, and placed so that the
  // view area ends up on the widget. Everything is rounded to the
  // nearest pixel.

  areaW = viewArea.width();
  areaH = viewArea.height();

  dstW = (frameBuffer->width() * (int64_t)w() + areaW / 2) / areaW;
  dstH = (frameBuffer->height() * (int64_t)h() + areaH / 2) / areaH;
  dstX = x() - (viewArea.tl.x * (int64_t)w() + areaW / 2) / areaW;
  dstY = y() - (viewArea.tl.y * (int64_t)h() + areaH / 2) / areaH;

  if (dstW < 1)
    dstW = 1;
  if (dstH < 1)
    dstH = 1;

  r.setXYWH((int)dstX, (int)dstY, (int)dstW, (int)dstH);

  return r;
}


int Viewport::handle(int event)
{
  std::string filtered;
  int buttonMask, wheelMask;

  switch (event) {
  case FL_PASTE:
    if (!core::isValidUTF8(Fl::event_text(), Fl::event_length())) {
      vlog.error(_("Invalid UTF-8 sequence in clipboard"));
      // Reset the state as if we don't have any clipboard data at all
      this->pendingClientClipboard = false;
      try {
        this->cc->announceClipboard(false);
      } catch (std::exception& e) {
        vlog.error("%s", e.what());
        abort_connection_unexpected(this->cc->getServerName(), e);
      }
      return 1;
    }

    filtered = core::convertLF(Fl::event_text(), Fl::event_length());

    vlog.debug("Sending clipboard data (%d bytes)", (int)filtered.size());

    try {
      cc->sendClipboardData(filtered.c_str());
    } catch (std::exception& e) {
      vlog.error("%s", e.what());
      abort_connection_unexpected(this->cc->getServerName(), e);
    }

    return 1;

  case FL_ENTER:
    showCursor();
    // Yes, we would like some pointer events please!
    return 1;

  case FL_LEAVE:
    window()->cursor(FL_CURSOR_DEFAULT);
    // We want a last move event to help trigger edge stuff
    handlePointerEvent({Fl::event_x() - x(), Fl::event_y() - y()}, 0);
    return 1;

  case FL_PUSH:
  case FL_RELEASE:
  case FL_DRAG:
  case FL_MOVE:
  case FL_MOUSEWHEEL:
    buttonMask = 0;
    if (Fl::event_button1())
      buttonMask |= 1 << 0;
    if (Fl::event_button2())
      buttonMask |= 1 << 1;
    if (Fl::event_button3())
      buttonMask |= 1 << 2;

  // The back/forward buttons are not supported by FTLK 1.3 and require
  // a patch which adds these buttons to the FLTK API. These buttons
  // will be part of the upcoming 1.4 API:
  //   * https://github.com/fltk/fltk/pull/1081
  //
  // A backport for branch-1.3 is available here:
  //   * https://github.com/fltk/fltk/pull/1083
#if defined(FL_BUTTON4) && defined(FL_BUTTON5)
    if (Fl::event_button4())
      buttonMask |= 1 << 7;
    if (Fl::event_button5())
      buttonMask |= 1 << 8;
#endif

    if (event == FL_MOUSEWHEEL) {
      wheelMask = 0;
      if (Fl::event_dy() < 0)
        wheelMask |= 1 << 3;
      if (Fl::event_dy() > 0)
        wheelMask |= 1 << 4;
      if (Fl::event_dx() < 0)
        wheelMask |= 1 << 5;
      if (Fl::event_dx() > 0)
        wheelMask |= 1 << 6;

      // A quick press of the wheel "button", followed by a immediate
      // release below
      handlePointerEvent({Fl::event_x() - x(), Fl::event_y() - y()},
                         buttonMask | wheelMask);
    } 

    handlePointerEvent({Fl::event_x() - x(), Fl::event_y() - y()}, buttonMask);
    return 1;

  case FL_FOCUS:
    flushPendingClipboard();

    // We may have gotten our lock keys out of sync with the server
    // whilst we didn't have focus. Try to sort this out.
    pushLEDState();

    // Resend Ctrl/Alt if needed
    if (menuCtrlKey)
      sendKeyPress(FAKE_CTRL_KEY_CODE, 0x1d, XK_Control_L);
    if (menuAltKey)
      sendKeyPress(FAKE_ALT_KEY_CODE, 0x38, XK_Alt_L);

    // Yes, we would like some focus please!
    return 1;

  case FL_UNFOCUS:
    // We won't get more key events, so reset our knowledge about keys
    resetKeyboard();
    return 1;

  case FL_KEYDOWN:
  case FL_KEYUP:
    // Just ignore these as keys were handled in the event handler
    return 1;
  }

  return Fl_Widget::handle(event);
}

void Viewport::sendPointerEvent(const core::Point& pos,
                                uint16_t buttonMask)
{
  if (viewOnly)
      return;

  if ((pointerEventInterval == 0) || (buttonMask != lastButtonMask)) {
    try {
      cc->sendPointerEvent(pos, buttonMask);
    } catch (std::exception& e) {
      vlog.error("%s", e.what());
      abort_connection_unexpected(cc->getServerName(), e);
    }
  } else {
    if (!Fl::has_timeout(handlePointerTimeout, this))
      Fl::add_timeout((double)pointerEventInterval/1000.0,
                      handlePointerTimeout, this);
  }
  lastPointerPos = pos;
  lastButtonMask = buttonMask;
}

bool Viewport::hasFocus()
{
  Fl_Widget* focus;

  focus = Fl::grab();
  if (!focus)
    focus = Fl::focus();

  return focus == this;
}

void Viewport::handleClipboardChange(int source, void *data)
{
  Viewport *self = (Viewport *)data;

  assert(self);

  if (viewOnly)
    return;

  if (!sendClipboard)
    return;

#if !defined(WIN32) && !defined(__APPLE__)
  if (!sendPrimary && (source == 0))
    return;
#endif

  if (!self->hasFocus()) {
    vlog.debug("Local clipboard changed whilst not focused, will notify server later");
    self->clipboardSource = source;
    self->pendingClientClipboard = true;
    // Clear any older client clipboard from the server
    try {
      self->cc->announceClipboard(false);
    } catch (std::exception& e) {
      vlog.error("%s", e.what());
      abort_connection_unexpected(self->cc->getServerName(), e);
    }
    return;
  }

  if (source != 0 &&
      !Fl::clipboard_contains(Fl::clipboard_plain_text)) {
    vlog.debug("Got non-plain text in local clipboard, ignoring.");
    // Reset the state as if we don't have any clipboard data at all
    self->pendingClientClipboard = false;
    try {
      self->cc->announceClipboard(false);
    } catch (std::exception& e) {
      vlog.error("%s", e.what());
      abort_connection_unexpected(self->cc->getServerName(), e);
    }
    return;
  }

  self->clipboardSource = source;

  vlog.debug("Local clipboard changed, notifying server");
  try {
    self->cc->announceClipboard(true);
  } catch (std::exception& e) {
    vlog.error("%s", e.what());
    abort_connection_unexpected(self->cc->getServerName(), e);
  }
}


void Viewport::flushPendingClipboard()
{
  if (pendingClientClipboard) {
    if (clipboardSource != 0 &&
        !Fl::clipboard_contains(Fl::clipboard_plain_text)) {
      vlog.debug("Pending local clipboard has no plain text, ignoring.");
      pendingClientClipboard = false;
      return;
    }

    vlog.debug("Focus regained after local clipboard change, notifying server");
    try {
      cc->announceClipboard(true);
    } catch (std::exception& e) {
      vlog.error("%s", e.what());
      abort_connection_unexpected(cc->getServerName(), e);
    }
  }

  pendingClientClipboard = false;
}


void Viewport::handlePointerEvent(const core::Point& pos,
                                  uint16_t buttonMask)
{
  core::Point areaPos;

  // pos is relative to the widget, but everything from here on
  // (button emulation, rate limiting, the server) wants framebuffer
  // coordinates. The widget shows the view area, which starts
  // somewhere inside the framebuffer.
  if (isScaled())
    areaPos = scaling::toFramebuffer(pos, {w(), h()},
                                     viewArea.dimensions());
  else
    areaPos = pos;

  // A position outside the widget (a drag that went too far) must not
  // end up on a part of the framebuffer that we aren't showing
  if (!showsEverything()) {
    if (areaPos.x < 0)
      areaPos.x = 0;
    if (areaPos.x > viewArea.width() - 1)
      areaPos.x = viewArea.width() - 1;
    if (areaPos.y < 0)
      areaPos.y = 0;
    if (areaPos.y > viewArea.height() - 1)
      areaPos.y = viewArea.height() - 1;
  }

  filterPointerEvent(areaPos.translate(viewArea.tl), buttonMask);
}


void Viewport::handlePointerTimeout(void *data)
{
  Viewport *self = (Viewport *)data;

  assert(self);

  try {
    self->cc->sendPointerEvent(self->lastPointerPos,
                               self->lastButtonMask);
  } catch (std::exception& e) {
    vlog.error("%s", e.what());
    abort_connection_unexpected(self->cc->getServerName(), e);
  }
}


void Viewport::resetKeyboard()
{
  try {
    cc->releaseAllKeys();
  } catch (std::exception& e) {
    vlog.error("%s", e.what());
    abort_connection_unexpected(cc->getServerName(), e);
  }

  keyboard->reset();

  shortcutHandler.reset();
  shortcutBypass = false;
  shortcutActive = false;
  pressedKeys.clear();
}


void Viewport::handleKeyPress(int systemKeyCode,
                              uint32_t keyCode, uint32_t keySym)
{
  pressedKeys.insert(systemKeyCode);

  // Possible keyboard shortcut?

  if (!shortcutBypass) {
    ShortcutHandler::KeyAction action;

    action = shortcutHandler.handleKeyPress(systemKeyCode, keySym);

    if (action == ShortcutHandler::KeyIgnore) {
      vlog.debug("Ignoring key press %d => 0x%02x / XK_%s (0x%04x)",
                 systemKeyCode, keyCode, KeySymName(keySym), keySym);
      return;
    }

    if (action == ShortcutHandler::KeyShortcut) {
      std::list<uint32_t> keySyms;
      std::list<uint32_t>::const_iterator iter;

      // Modifiers can change the KeySym that's been resolved, so we
      // need to check all possible KeySyms for this physical key, not
      // just the current one
      keySyms = keyboard->translateToKeySyms(systemKeyCode);

      // Then we pick the one that matches first
      keySym = NoSymbol;
      for (iter = keySyms.begin(); iter != keySyms.end(); iter++) {
        bool found;

        switch (*iter) {
        case XK_space:
        case XK_G:
        case XK_g:
        case XK_M:
        case XK_m:
        case XK_KP_Enter:
        case XK_Return:
          keySym = *iter;
          found = true;
          break;
        default:
          found = false;
          break;
        }

        if (found)
          break;
      }

      if (keySym != NoSymbol) {
        vlog.debug("Detected shortcut %d => 0x%02x / XK_%s (0x%04x)",
                  systemKeyCode, keyCode, KeySymName(keySym), keySym);
      } else {
        std::string names;

        for (iter = keySyms.begin(); iter != keySyms.end(); iter++) {
          if (!names.empty())
            names += ", ";
          names += core::format("XK_%s (0x%04x)",
                                KeySymName(*iter), *iter);
        }

        vlog.debug("Detected unknown shortcut %d => 0x%02x / %s",
                   systemKeyCode, keyCode, names.c_str());
      }

      // Special case which we need to handle first
      if (keySym == XK_space) {
        // If another shortcut has already fired, then we're too late as
        // we've already released the modifier keys
        if (!shortcutActive) {
          shortcutBypass = true;
          shortcutHandler.reset();
        }
        return;
      }

      shortcutActive = true;

      // The remote session won't see any more keys, so release the ones
      // currently down
      try {
        cc->releaseAllKeys();
      } catch (std::exception& e) {
        vlog.error("%s", e.what());
        abort_connection_unexpected(cc->getServerName(), e);
      }

      switch (keySym) {
      case XK_G:
      case XK_g:
        ((DesktopWindow*)window())->grabKeyboard();
        break;
      case XK_M:
      case XK_m:
        popupContextMenu();
        break;
      case XK_KP_Enter:
      case XK_Return:
        if (window()->fullscreen_active()) {
          fullScreen.setParam(false);
          window()->fullscreen_off();
        } else {
          fullScreen.setParam(true);
          ((DesktopWindow*)window())->fullscreen_on();
        }
        break;
      default:
        // Unknown/Unused keyboard shortcut
        break;
      }

      return;
    }
  }

  // Normal key, so send to server...

  sendKeyPress(systemKeyCode, keyCode, keySym);
}

void Viewport::sendKeyPress(int systemKeyCode,
                            uint32_t keyCode, uint32_t keySym)
{
  if (viewOnly)
    return;

  try {
    cc->sendKeyPress(systemKeyCode, keyCode, keySym);
  } catch (std::exception& e) {
    vlog.error("%s", e.what());
    abort_connection_unexpected(cc->getServerName(), e);
  }
}


void Viewport::handleKeyRelease(int systemKeyCode)
{
  pressedKeys.erase(systemKeyCode);

  if (pressedKeys.empty())
    shortcutActive = false;

  // Possible keyboard shortcut?

  if (!shortcutBypass) {
    ShortcutHandler::KeyAction action;

    action = shortcutHandler.handleKeyRelease(systemKeyCode);

    if (action == ShortcutHandler::KeyIgnore) {
      vlog.debug("Ignoring key release %d", systemKeyCode);
      return;
    }

    if (action == ShortcutHandler::KeyShortcut) {
      vlog.debug("Shortcut release %d", systemKeyCode);
      return;
    }

    if (action == ShortcutHandler::KeyUnarm) {
      DesktopWindow *win;

      vlog.debug("Detected shortcut to release grab");

      try {
        cc->releaseAllKeys();
      } catch (std::exception& e) {
        vlog.error("%s", e.what());
        abort_connection_unexpected(cc->getServerName(), e);
      }

      win = dynamic_cast<DesktopWindow*>(window());
      assert(win);
      win->ungrabKeyboard();

      return;
    }
  }

  if (pressedKeys.empty())
    shortcutBypass = false;

  // Normal key, so send to server...

  sendKeyRelease(systemKeyCode);
}

void Viewport::sendKeyRelease(int systemKeyCode)
{
  if (viewOnly)
    return;

  try {
    cc->sendKeyRelease(systemKeyCode);
  } catch (std::exception& e) {
    vlog.error("%s", e.what());
    abort_connection_unexpected(cc->getServerName(), e);
  }
}


int Viewport::handleSystemEvent(void *event, void *data)
{
  Viewport *self = (Viewport *)data;
  bool consumed;

  assert(self);

  if (!self->hasFocus())
    return 0;

  // Special event that means we temporarily lost some input
  if (self->keyboard->isKeyboardReset(event)) {
    self->resetKeyboard();
    return 1;
  }

  consumed = self->keyboard->handleEvent(event);
  if (consumed)
    return 1;

  return 0;
}

// FIXME: gcc confuses ID_DISCONNECT with NULL
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wzero-as-null-pointer-constant"
void Viewport::initContextMenu()
{
  contextMenu->clear();

  fltk_menu_add(contextMenu, C_("ContextMenu|", "Disconn&ect"),
                0, nullptr, (void*)ID_DISCONNECT, FL_MENU_DIVIDER);

  fltk_menu_add(contextMenu, C_("ContextMenu|", "&Full screen"),
                0, nullptr, (void*)ID_FULLSCREEN,
                FL_MENU_TOGGLE | (window()->fullscreen_active()?FL_MENU_VALUE:0));
  fltk_menu_add(contextMenu, C_("ContextMenu|", "Minimi&ze"),
                0, nullptr, (void*)ID_MINIMIZE, 0);
  fltk_menu_add(contextMenu, C_("ContextMenu|", "Resize &window to session"),
                0, nullptr, (void*)ID_RESIZE,
                (window()->fullscreen_active()?FL_MENU_INACTIVE:0));
  initDisplayMenu();
  fltk_menu_add(contextMenu, C_("ContextMenu|", "Scale to &fit window"),
                0, nullptr, (void*)ID_SCALE,
                FL_MENU_TOGGLE | (scaleToFit?FL_MENU_VALUE:0) |
                FL_MENU_DIVIDER);

  fltk_menu_add(contextMenu, C_("ContextMenu|", "&Ctrl"),
                0, nullptr, (void*)ID_CTRL,
                FL_MENU_TOGGLE | (menuCtrlKey?FL_MENU_VALUE:0));
  fltk_menu_add(contextMenu, C_("ContextMenu|", "&Alt"),
                0, nullptr, (void*)ID_ALT,
                FL_MENU_TOGGLE | (menuAltKey?FL_MENU_VALUE:0));

  fltk_menu_add(contextMenu, C_("ContextMenu|", "Send Ctrl-Alt-&Del"),
                0, nullptr, (void*)ID_CTRLALTDEL, FL_MENU_DIVIDER);

  fltk_menu_add(contextMenu, C_("ContextMenu|", "&Refresh screen"),
                0, nullptr, (void*)ID_REFRESH, FL_MENU_DIVIDER);

  fltk_menu_add(contextMenu, C_("ContextMenu|", "&Options..."),
                0, nullptr, (void*)ID_OPTIONS, 0);
  fltk_menu_add(contextMenu, C_("ContextMenu|", "Connection &info..."),
                0, nullptr, (void*)ID_INFO, 0);
  fltk_menu_add(contextMenu, C_("ContextMenu|", "About &TigerVNC..."),
                0, nullptr, (void*)ID_ABOUT, 0);
}

// The entries for choosing which of the server's displays to show.
// There is nothing to choose with a single display, but there has to
// be a way back to everything if something else is set anyway.
void Viewport::initDisplayMenu()
{
  const rfb::ScreenSet& layout = cc->server.screenLayout();
  const char* choice = remoteDisplay;
  std::string group;
  long current;
  char* end;
  int n;

  if ((layout.num_screens() <= 1) && (strcasecmp(choice, "all") == 0))
    return;

  // Which entry is the current choice? None of them for an area given
  // by hand, or a display that doesn't exist.
  if (strcasecmp(choice, "all") == 0) {
    current = 0;
  } else if (strcasecmp(choice, "primary") == 0) {
    // The display at the origin, or else the first one
    current = (layout.num_screens() > 0) ? 1 : -1;
    n = 1;
    for (const rfb::Screen& screen : layout) {
      if ((screen.dimensions.tl.x == 0) && (screen.dimensions.tl.y == 0)) {
        current = n;
        break;
      }
      n++;
    }
  } else {
    current = strtol(choice, &end, 10);
    if ((end == choice) || (*end != '\0') || (current < 1))
      current = -1;
  }

  group = fltk_menu_escape(C_("ContextMenu|", "Re&mote displays")) + "/";

  contextMenu->add((group + fltk_menu_escape(C_("ContextMenu|",
                                                "&All displays"))).c_str(),
                   0, nullptr, (void*)ID_DISPLAY_ALL,
                   FL_MENU_RADIO | ((current == 0)?FL_MENU_VALUE:0));

  if (layout.num_screens() > 1) {
    n = 1;
    for (const rfb::Screen& screen : layout) {
      std::string label;

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-nonliteral"

      label = core::format(C_("ContextMenu|", "Display %d (%dx%d)"), n,
                           screen.dimensions.width(),
                           screen.dimensions.height());

#pragma GCC diagnostic pop

      contextMenu->add((group + fltk_menu_escape(label)).c_str(),
                       0, nullptr, (void*)(intptr_t)(ID_DISPLAY_FIRST + n - 1),
                       FL_MENU_RADIO | ((current == n)?FL_MENU_VALUE:0));
      n++;
    }
  }
}
#pragma GCC diagnostic pop

void Viewport::popupContextMenu()
{
  const Fl_Menu_Item *m;
  int id;

  // Make sure the menu is reset to its initial state between goes or
  // it will start up highlighting the previously selected entry.
  contextMenu->value(-1);

  // initialize context menu before display
  initContextMenu();

  // Unfortunately FLTK doesn't reliably restore the mouse pointer for
  // menus, so we have to help it out.
  if (Fl::belowmouse() == this)
    window()->cursor(FL_CURSOR_DEFAULT);

  // FLTK also doesn't switch focus properly for menus
  Fl::handle(FL_UNFOCUS, window());

  m = contextMenu->popup();

  Fl::handle(FL_FOCUS, window());

  // Back to our proper mouse pointer.
  if (Fl::belowmouse() == this)
    showCursor();

  if (m == nullptr)
    return;

  // The title of a submenu is not a choice, and would otherwise be
  // mistaken for the first entry
  if (m->submenu())
    return;

  // One of the remote displays?
  id = (int)m->argument();
  if (id >= (int)ID_DISPLAY_FIRST) {
    remoteDisplay.setParam(core::format("%d", id - (int)ID_DISPLAY_FIRST +
                                              1).c_str());
    ((DesktopWindow*)window())->updateScaling();
    return;
  }

  switch (m->argument()) {
  case ID_DISCONNECT:
    disconnect();
    break;
  case ID_FULLSCREEN:
    if (window()->fullscreen_active())
      window()->fullscreen_off();
    else
      ((DesktopWindow*)window())->fullscreen_on();
    break;
  case ID_MINIMIZE:
#ifdef __APPLE__
    // FIXME: Workaround for not being able to minimize in fullscreen
    // https://github.com/TigerVNC/tigervnc/pull/1813
    if (window()->fullscreen_active())
      cocoa_enable_minimize(window());
#endif
    window()->iconize();
    break;
  case ID_RESIZE:
    if (window()->fullscreen_active())
      break;
    window()->size(viewArea.width(), viewArea.height());
    break;
  case ID_DISPLAY_ALL:
    remoteDisplay.setParam("all");
    ((DesktopWindow*)window())->updateScaling();
    break;
  case ID_SCALE:
    scaleToFit.setParam(!scaleToFit);
    ((DesktopWindow*)window())->updateScaling();
    break;
  case ID_CTRL:
    if (m->value())
      sendKeyPress(FAKE_CTRL_KEY_CODE, 0x1d, XK_Control_L);
    else
      sendKeyRelease(FAKE_CTRL_KEY_CODE);
    menuCtrlKey = !menuCtrlKey;
    break;
  case ID_ALT:
    if (m->value())
      sendKeyPress(FAKE_ALT_KEY_CODE, 0x38, XK_Alt_L);
    else
      sendKeyRelease(FAKE_ALT_KEY_CODE);
    menuAltKey = !menuAltKey;
    break;
  case ID_CTRLALTDEL:
    sendKeyPress(FAKE_CTRL_KEY_CODE, 0x1d, XK_Control_L);
    sendKeyPress(FAKE_ALT_KEY_CODE, 0x38, XK_Alt_L);
    sendKeyPress(FAKE_DEL_KEY_CODE, 0xd3, XK_Delete);

    sendKeyRelease(FAKE_DEL_KEY_CODE);
    sendKeyRelease(FAKE_ALT_KEY_CODE);
    sendKeyRelease(FAKE_CTRL_KEY_CODE);
    break;
  case ID_REFRESH:
    cc->refreshFramebuffer();
    break;
  case ID_OPTIONS:
    OptionsDialog::showDialog();
    break;
  case ID_INFO:
    fl_message_title(_("VNC connection info"));
    fl_message("%s", fltk_escape(cc->connectionInfo().c_str()).c_str());
    break;
  case ID_ABOUT:
    about_vncviewer();
    break;
  }
}

void Viewport::handleOptions(void *data)
{
  Viewport *self = (Viewport*)data;
  unsigned modifierMask;

  modifierMask = 0;
  for (core::EnumListEntry key : shortcutModifiers)
    modifierMask |= ShortcutHandler::parseModifier(key.getValueStr().c_str());

  self->shortcutHandler.setModifiers(modifierMask);

  if (Fl::belowmouse() == self)
    self->showCursor();
}
