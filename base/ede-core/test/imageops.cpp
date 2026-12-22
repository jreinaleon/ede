#include <edelib/ImageOps.h>
#include <memory>
#include "UnitTest.h"

using namespace edelib;

/* a 3 x 2 image, depth 3, with a different value in every pixel:
 *   1 2 3
 *   4 5 6      (each pixel is {n, n+10, n+20}) */
static std::unique_ptr<Fl_RGB_Image> sample() {
	uchar *px = new uchar[3 * 2 * 3];
	for(int i = 0; i < 6; i++) { px[i * 3] = i + 1; px[i * 3 + 1] = i + 11; px[i * 3 + 2] = i + 21; }
	std::unique_ptr<Fl_RGB_Image> img(new Fl_RGB_Image(px, 3, 2, 3));
	img->alloc_array = 1;
	return img;
}

static int at(const Fl_RGB_Image *img, int x, int y) { return img->array[(y * img->data_w() + x) * img->d()]; }

UT_FUNC(ImageOpsTest, "Test image rotate, flip and crop")
{
	auto src = sample();

	std::unique_ptr<Fl_RGB_Image> cw(image_rotate90(src.get(), true));
	UT_VERIFY(cw && cw->data_w() == 2 && cw->data_h() == 3);
	UT_VERIFY(at(cw.get(), 0, 0) == 4 && at(cw.get(), 1, 0) == 1 && at(cw.get(), 0, 2) == 6 && at(cw.get(), 1, 2) == 3);

	std::unique_ptr<Fl_RGB_Image> ccw(image_rotate90(src.get(), false));
	UT_VERIFY(ccw && at(ccw.get(), 0, 0) == 3 && at(ccw.get(), 1, 0) == 6 && at(ccw.get(), 0, 2) == 1);

	std::unique_ptr<Fl_RGB_Image> half(image_rotate180(src.get()));
	UT_VERIFY(half && at(half.get(), 0, 0) == 6 && at(half.get(), 2, 1) == 1);

	std::unique_ptr<Fl_RGB_Image> h(image_flip(src.get(), true)), v(image_flip(src.get(), false));
	UT_VERIFY(h && at(h.get(), 0, 0) == 3 && at(h.get(), 2, 1) == 4);
	UT_VERIFY(v && at(v.get(), 0, 0) == 4 && at(v.get(), 2, 1) == 3);

	/* four turns give back the image, the other channels follow the first one */
	std::unique_ptr<Fl_RGB_Image> a(image_rotate90(src.get(), true)), b(image_rotate90(a.get(), true));
	std::unique_ptr<Fl_RGB_Image> c(image_rotate90(b.get(), true)), d(image_rotate90(c.get(), true));
	UT_VERIFY(d && d->data_w() == 3 && d->data_h() == 2);
	for(int i = 0; i < 18; i++) UT_VERIFY(d->array[i] == src->array[i]);

	/* a crop is cut to the image; nothing left is a null image */
	std::unique_ptr<Fl_RGB_Image> cut(image_crop(src.get(), 1, 0, 10, 10));
	UT_VERIFY(cut && cut->data_w() == 2 && cut->data_h() == 2 && at(cut.get(), 0, 0) == 2 && at(cut.get(), 1, 1) == 6);
	UT_VERIFY(image_crop(src.get(), 5, 5, 2, 2) == nullptr);
	UT_VERIFY(image_crop(src.get(), 0, 0, 0, 3) == nullptr);
	UT_VERIFY(image_rotate90(nullptr, true) == nullptr);
}
