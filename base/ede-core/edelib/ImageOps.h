// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: LGPL-2.0-or-later

/*
 * Whole-image operations on Fl_RGB_Image: rotate by a right angle, flip and crop. Each one
 * returns a new image (the caller owns it) and leaves the original alone; a null image, an
 * empty rectangle or a failed allocation return nullptr. Any depth from 1 to 4 and any line
 * padding (ld) is accepted. The program that wants undo keeps the old image.
 */

#ifndef __EDELIB_IMAGEOPS_H__
#define __EDELIB_IMAGEOPS_H__

#include <FL/Fl_Image_Surface.H>
#include <FL/Fl_RGB_Image.H>
#include <FL/Fl_Shared_Image.H>
#include <FL/fl_draw.H>

#include <algorithm>
#include <cstddef>
#include <memory>
#include <new>

namespace edelib {

namespace imageops_detail {

/* a new image of w x h with the depth of src, its pixels filled by copy(dx, dy, &sx, &sy) */
template <typename Map>
inline Fl_RGB_Image *make(const Fl_RGB_Image *src, int w, int h, Map map) {
  if (!src || !src->array || w <= 0 || h <= 0) return nullptr;
  const int d = src->d();
  if (d < 1 || d > 4) return nullptr;
  const std::size_t sld = src->ld() ? static_cast<std::size_t>(src->ld())
                                    : static_cast<std::size_t>(src->data_w()) * d;
  std::unique_ptr<uchar[]> out(new (std::nothrow) uchar[static_cast<std::size_t>(w) * h * d]);
  if (!out) return nullptr;
  for (int y = 0; y < h; y++) {
    for (int x = 0; x < w; x++) {
      int sx = 0, sy = 0;
      map(x, y, sx, sy);
      const uchar *from = src->array + sy * sld + static_cast<std::size_t>(sx) * d;
      std::copy(from, from + d, out.get() + (static_cast<std::size_t>(y) * w + x) * d);
    }
  }
  Fl_RGB_Image *img = new (std::nothrow) Fl_RGB_Image(out.get(), w, h, d);
  if (!img) return nullptr;
  out.release();
  img->alloc_array = 1;  // the image frees the array
  return img;
}

}  // namespace imageops_detail

/* The pixels of any image (also a bitmap, a pixmap or a shared image) as a new RGB image the
 * caller owns, or nullptr. An image that is already RGB keeps its depth and alpha; the others
 * are drawn on a white background. Needs a display (the drawing goes through an offscreen). */
inline Fl_RGB_Image *image_to_rgb(Fl_Image *src) {
  if (!src || src->w() <= 0 || src->h() <= 0) return nullptr;
  const Fl_Image *inner = src;
  if (Fl_Shared_Image *shared = src->as_shared_image()) inner = shared->image();
  const Fl_RGB_Image *rgb = dynamic_cast<const Fl_RGB_Image *>(inner);
  if (rgb && rgb->array && rgb->w() == rgb->data_w() && rgb->h() == rgb->data_h())
    return static_cast<Fl_RGB_Image *>(rgb->copy());
  Fl_Image_Surface surf(src->w(), src->h());
  Fl_Surface_Device::push_current(&surf);
  fl_color(FL_WHITE);
  fl_rectf(0, 0, src->w(), src->h());
  src->draw(0, 0);
  Fl_Surface_Device::pop_current();
  return surf.image();
}

/* 90 degrees, clockwise or counter-clockwise */
inline Fl_RGB_Image *image_rotate90(const Fl_RGB_Image *src, bool clockwise) {
  if (!src) return nullptr;
  const int sw = src->data_w(), sh = src->data_h();
  return imageops_detail::make(src, sh, sw, [=](int x, int y, int &sx, int &sy) {
    if (clockwise) { sx = y; sy = sh - 1 - x; }
    else           { sx = sw - 1 - y; sy = x; }
  });
}

inline Fl_RGB_Image *image_rotate180(const Fl_RGB_Image *src) {
  if (!src) return nullptr;
  const int sw = src->data_w(), sh = src->data_h();
  return imageops_detail::make(src, sw, sh, [=](int x, int y, int &sx, int &sy) {
    sx = sw - 1 - x; sy = sh - 1 - y;
  });
}

/* mirror: horizontal swaps left and right, otherwise top and bottom */
inline Fl_RGB_Image *image_flip(const Fl_RGB_Image *src, bool horizontal) {
  if (!src) return nullptr;
  const int sw = src->data_w(), sh = src->data_h();
  return imageops_detail::make(src, sw, sh, [=](int x, int y, int &sx, int &sy) {
    sx = horizontal ? sw - 1 - x : x;
    sy = horizontal ? y : sh - 1 - y;
  });
}

/* the rectangle x, y, w, h cut to the image (nullptr if nothing is left) */
inline Fl_RGB_Image *image_crop(const Fl_RGB_Image *src, int x, int y, int w, int h) {
  if (!src) return nullptr;
  const int sw = src->data_w(), sh = src->data_h();
  const int x0 = std::max(x, 0), y0 = std::max(y, 0);
  const int x1 = std::min(x + w, sw), y1 = std::min(y + h, sh);
  if (x1 <= x0 || y1 <= y0) return nullptr;
  return imageops_detail::make(src, x1 - x0, y1 - y0, [=](int dx, int dy, int &sx, int &sy) {
    sx = x0 + dx; sy = y0 + dy;
  });
}

}  // namespace edelib

#endif
