#include "rastermapshape.h"

#include <wondergui.h>
#include <wax_device_gen2.h>
#include <wax_softbackend.h>
#include <wax_softsurface.h>
#include <wax_softrastermapfactory.h>
#include <wax_softkernels_default.h>
#include <wax_referencebackend.h>
#include <wax_rastermapring.h>
#include <wax_rastermapbox.h>

#include <algorithm>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

using namespace wg;
using namespace wax;

/*
	RastermapRing and RastermapBox: a ring or a rounded box written into one rastermap, to be
	drawn again and again. They are to draw what Device::drawRing() and
	Device::drawRoundedBox() draw of the same spec, but for what straight edges between pixel
	rows can't follow of a curve.

	Canvases are ARGB_8 in linear color space, so differences are in coverage.
*/

namespace
{
	const SizeI c_canvasSize = { 160, 160 };

	using Pixels = std::vector<uint8_t>;

	Pixels render(GfxDevice* pDevice, const std::function<void(GfxDevice*)>& draw, Color background = Color::Black)
	{
		auto pCanvas = SoftSurface::create(WGBP(Surface, _.size = c_canvasSize, _.format = PixelFormat::ARGB_8, _.colorSpace = ColorSpace::Linear, _.canvas = true));

		pDevice->beginRender();
		pDevice->beginCanvasUpdate(pCanvas);
		pDevice->setBlendMode(BlendMode::Replace);
		pDevice->fill(background);
		pDevice->setBlendMode(BlendMode::Blend);
		draw(pDevice);
		pDevice->endCanvasUpdate();
		pDevice->endRender();

		Pixels out(c_canvasSize.w * c_canvasSize.h * 4);
		auto buffer = pCanvas->allocPixelBuffer();
		pCanvas->pushPixels(buffer);
		for (int y = 0; y < c_canvasSize.h; y++)
			std::memcpy(out.data() + y * c_canvasSize.w * 4, buffer.pixels + y * buffer.pitch, c_canvasSize.w * 4);
		pCanvas->freePixelBuffer(buffer);
		return out;
	}

	GfxDeviceGen2_p createSoftDevice()
	{
		auto pBackend = SoftBackend::create();
		addDefaultSoftKernels(pBackend);
		return GfxDeviceGen2::create(pBackend);
	}

	// Whether two renderings are within tolerance levels of each other in every channel, with
	// the worst place told if not.

	bool compare(std::ostream& output, const std::string& what, const Pixels& a, const char* pNameA, const Pixels& b, const char* pNameB, int tolerance)
	{
		int nOver = 0, worst = 0;
		size_t worstAt = 0;

		for (size_t i = 0; i < a.size(); i++)
		{
			const int diff = std::abs(int(a[i]) - int(b[i]));

			if (diff > tolerance)
				nOver++;

			if (diff > worst)
			{
				worst = diff;
				worstAt = i;
			}
		}

		if (nOver == 0)
			return true;

		const int pixel = int(worstAt / 4);

		output << what << ": " << nOver << " values differ by more than " << tolerance << ", most at pixel " << pixel % c_canvasSize.w << "," << pixel / c_canvasSize.w
			   << " channel " << worstAt % 4 << " (BGRA): " << int(a[worstAt]) << " with " << pNameA << ", " << int(b[worstAt]) << " with " << pNameB << "." << std::endl;
		return false;
	}

	// How far two renderings are from each other: the most any pixel differs in a color, of
	// 4096, and how many pixels differ by more than 1/16.

	struct Off { int worst = -1, over16th = -1; };

	Off distance(const Pixels& a, const Pixels& b)
	{
		Off off = { 0, 0 };

		for (size_t i = 0; i < a.size(); i += 4)
		{
			int diff = 0;
			for (int ch = 0; ch < 3; ch++)
				diff = std::max(diff, std::abs(Color::unpackLinearTab[a[i + ch]] - Color::unpackLinearTab[b[i + ch]]));

			off.worst = std::max(off.worst, diff);
			if (diff > 4096 / 16)
				off.over16th++;
		}

		return off;
	}

	RectSPX pixels(double x, double y, double w, double h) { return { spx(x * 64), spx(y * 64), spx(w * 64), spx(h * 64) }; }
	BorderSPX border(double t, double r, double b, double l) { return { spx(t * 64), spx(r * 64), spx(b * 64), spx(l * 64) }; }
	CornersSPX corners(double tl, double tr, double br, double bl) { return { spx(tl * 64), spx(tr * 64), spx(br * 64), spx(bl * 64) }; }

	//____ Rings ______________________________________________________________

	struct RingCase
	{
		const char*				pName;
		RingSpec				spec;
		std::vector<RingSlice>	slices;
	};

	std::vector<RingCase> ringCases()
	{
		std::vector<RingSlice> seven = { { 0.1f, Color::Red }, { 0.2f, Color::Orange }, { 0.05f, Color::Yellow }, { 0.15f, Color::Green },
										 { 0.25f, Color::Cyan }, { 0.13f, Color::Blue }, { 0.12f, Color::Magenta } };

		std::vector<RingSlice> whole = { { 1.f, Color::White } };
		std::vector<RingSlice> three = { { 0.2f, Color::White }, { 0.3f, Color::Red }, { 0.5f, Color(300, 4096, 800, 2000) } };

		std::vector<RingCase> out;
		RingSpec s;

		// Plain ones.

		s = {}; s.rect = pixels(8, 8, 144, 144); s.outline = 2 * 64; s.outlineColor = Color::White;
		out.push_back({ "Disc", s, { { 1.f, Color::Red } } });

		s = {}; s.rect = pixels(8, 8, 144, 144);
		out.push_back({ "Pie, center on pixel corner", s, seven });

		s = {}; s.rect = pixels(8.3, 8.6, 143.25, 143.25); s.start = 0.1f;
		out.push_back({ "Pie, center between pixels", s, seven });

		s = {}; s.rect = pixels(8.3, 8.6, 143.25, 143.25); s.thickness = 40 * 64; s.outline = 2 * 64; s.outlineColor = Color::White; s.hubColor = Color::Gray;
		out.push_back({ "Donut", s, seven });

		s = {}; s.rect = pixels(20, 20, 120, 120); s.thickness = 12 * 64; s.start = 0.625f; s.backColor = Color(4096, 4096, 4096, 1024);
		out.push_back({ "Gauge", s, { { 0.45f, Color::Cyan }, { 0.3f, Color::Undefined } } });

		s = {}; s.rect = pixels(10.4, 40.2, 140.5, 80.7); s.thickness = 20 * 64; s.backColor = Color::DarkBlue; s.hubColor = Color::Gray;
		out.push_back({ "Back in wide rect", s, { { 0.3f, Color::Red }, { 0.3f, Color::Orange }, { 0.2f, Color::Yellow } } });

		s = {}; s.rect = pixels(20, 20, 120, 120); s.bSquare = true; s.outline = 3 * 64; s.outlineColor = Color::White; s.thickness = 30 * 64; s.hubColor = Color::Gray;
		out.push_back({ "Square", s, { { 0.25f, Color::Red }, { 0.25f, Color::Orange }, { 0.25f, Color::Yellow } } });

		// Circles that reach their top and bottom inside a row, where edges are moved outside
		// their pieces: the rows are divided there.

		s = {}; s.rect = pixels(8, 8, 144, 144); s.thickness = spx(9.8 * 64);
		out.push_back({ "Hole starting well into a row", s, whole });
		out.push_back({ "Hole starting well into a row, slices", s, three });

		s = {}; s.rect = pixels(8, 8, 144, 144); s.thickness = 12 * 64;
		out.push_back({ "Hole starting on a pixel line", s, whole });

		s = {}; s.rect = pixels(8.3, 8.6, 143.25, 143.25); s.thickness = spx(9.8 * 64);
		out.push_back({ "Nothing on a pixel line", s, whole });

		s = {}; s.rect = pixels(8.45, 8.8, 143.1, 143.1); s.outline = spx(1.3 * 64); s.outlineColor = Color::Yellow; s.thickness = spx(31.7 * 64); s.hubColor = Color(4096, 0, 0, 1500);
		out.push_back({ "Outlines and hub between pixels", s, three });

		// Small ones, which are built the general way.

		s = {}; s.rect = pixels(30.2, 40.7, 3.5, 3.5);
		out.push_back({ "Tiny disc", s, whole });

		s = {}; s.rect = pixels(60, 60, 9.25, 9.25); s.thickness = 2 * 64; s.outline = 32; s.outlineColor = Color::Red;
		out.push_back({ "Small ring", s, three });

		return out;
	}

	void setSlices(RingCase& c)
	{
		c.spec.nSlices = int(c.slices.size());
		c.spec.pSlices = c.slices.data();
	}

	//____ Boxes ______________________________________________________________

	struct BoxCase
	{
		const char*		pName;
		RoundedBoxSpec	spec;
	};

	std::vector<BoxCase> boxCases()
	{
		std::vector<BoxCase> out;
		RoundedBoxSpec s;

		// Plain ones.

		s = {}; s.rect = pixels(10, 10, 140, 140); s.radius = corners(20, 20, 20, 20); s.outline = border(2, 2, 2, 2); s.fillColor = Color::Red; s.outlineColor = Color::White;
		out.push_back({ "Box on pixels", s });

		s = {}; s.rect = pixels(10.3, 20.6, 130.25, 110.5); s.radius = corners(8, 30, 0, 18); s.outline = border(1.5, 3, 0.5, 6); s.fillColor = Color::Red; s.outlineColor = Color::White;
		out.push_back({ "Box between pixels", s });

		s = {}; s.rect = pixels(10.4, 10.7, 120.25, 90.5); s.outline = border(2.25, 2.25, 2.25, 2.25); s.fillColor = Color::Blue; s.outlineColor = Color::Yellow;
		out.push_back({ "Square corners", s });

		s = {}; s.rect = pixels(10, 60, 140, 40); s.radius = corners(100, 100, 100, 100); s.outline = border(3, 3, 3, 3); s.fillColor = Color::Green; s.outlineColor = Color::White;
		out.push_back({ "Pill", s });

		s = {}; s.rect = pixels(10.5, 10.5, 139, 139); s.radius = corners(15, 35, 15, 35); s.outline = border(20, 20, 20, 20); s.fillColor = Color::Gray; s.outlineColor = Color::Cyan;
		out.push_back({ "Thick outline", s });

		// And without an outline, without a fill, with colors that are not opaque, and small.

		s = {}; s.rect = pixels(12.2, 14.9, 120.6, 77.3); s.radius = corners(22.5, 9, 31, 4.5); s.fillColor = Color(4096, 2000, 0, 2500);
		out.push_back({ "No outline", s });

		s = {}; s.rect = pixels(20.7, 30.1, 100.4, 90.9); s.radius = corners(18, 18, 6, 40); s.outline = border(4.5, 2, 7.25, 3); s.outlineColor = Color(0, 4096, 4096, 3000);
		out.push_back({ "No fill", s });

		s = {}; s.rect = pixels(70.3, 70.6, 7.5, 5.25); s.radius = corners(2, 2, 2, 2); s.outline = border(1, 1, 1, 1); s.fillColor = Color::Red; s.outlineColor = Color::White;
		out.push_back({ "Small box", s });

		return out;
	}
}

//____ constructor ____________________________________________________________

RastermapShapeTest::RastermapShapeTest()
{
	ADD_TEST(ringAccuracyTest);
	ADD_TEST(ringApexTest);
	ADD_TEST(ringUpdateTest);
	ADD_TEST(ringNothingDrawnTest);
	ADD_TEST(ringSlicesTest);
	ADD_TEST(ringDrawnTwiceTest);
	ADD_TEST(boxAccuracyTest);
	ADD_TEST(boxUpdateTest);
	ADD_TEST(boxNothingDrawnTest);
	ADD_TEST(boxDrawnTwiceTest);
	ADD_TEST(replaceTest);
	ADD_TEST(skinsTest);
}

RastermapShapeTest::~RastermapShapeTest()
{
}

//____ ringAccuracyTest() _____________________________________________________
// Rings look like drawRing() draws them. Edges are straight through a row, so pixels along
// curves differ a little and more at the top and bottom of circles, and single pixels where
// a line between slices ends by up to three quarters. A ring is one rastermap
// that is not Layout::Simple, placed at its bounds, and is drawn on whole pixels.

bool RastermapShapeTest::ringAccuracyTest(std::ostream& output)
{
	auto pSoft = createSoftDevice();
	auto pRef = GfxDeviceGen2::create(ReferenceBackend::create());
	auto pFactory = SoftRastermapFactory::create();

	bool bOk = true;

	for (auto& c : ringCases())
	{
		setSlices(c);

		auto pRing = RastermapRing::create(WGBP(RastermapRing, _.factory = pFactory), c.spec);

		TEST_ASSERT(pRing != nullptr && pRing->rastermap() != nullptr);
		TEST_ASSERT(pRing->rastermap()->layout() == Rastermap::Layout::Complex);

		const RectSPX bounds = pRing->bounds();
		const RectSPX rect = c.spec.rect;

		TEST_ASSERT(pRing->offset() == bounds.pos() && !bounds.isEmpty());
		TEST_ASSERT(bounds.x > rect.x - 64 && bounds.y > rect.y - 64 && bounds.x + bounds.w < rect.x + rect.w + 64 && bounds.y + bounds.h < rect.y + rect.h + 64);

		const Off off = distance(render(pSoft, [&](GfxDevice* p) { pRing->draw(p); }), render(pRef, [&](GfxDevice* p) { p->drawRing(c.spec); }));

		if (off.worst > 4096 * 3 / 4 || off.over16th > 256)
		{
			output << c.pName << ": largest difference " << off.worst << " of 4096, " << off.over16th << " pixels differ by more than 1/16." << std::endl;
			bOk = false;
		}

		// Drawn at an offset between pixels it is where the nearest pixels are.

		const CoordSPX offset = { 2 * 64 + 20, 64 - 30 }, rounded = { 2 * 64, 64 };

		bOk = compare(output, std::string(c.pName) + ", at an offset", render(pSoft, [&](GfxDevice* p) { pRing->draw(p, offset); }), "between pixels",
					  render(pSoft, [&](GfxDevice* p) { pRing->draw(p, rounded); }), "on pixels", 0) && bOk;
	}

	return bOk;
}

//____ ringApexTest() _________________________________________________________
// Where a circle reaches its top or bottom within a row, the middle of the row is covered about
// as much as it should be. An edge following the circle from the center of the line outside the
// row would make a visible point there, covering the middle far too much.

bool RastermapShapeTest::ringApexTest(std::ostream& output)
{
	auto pSoft = createSoftDevice();
	auto pRef = GfxDeviceGen2::create(ReferenceBackend::create());
	auto pFactory = SoftRastermapFactory::create();

	std::vector<RingSlice> whole = { { 1.f, Color::White } };
	std::vector<RingSlice> slices = { { 0.2f, Color::White }, { 0.3f, Color::White }, { 0.5f, Color::White } };

	struct ApexCase { RectSPX rect; spx thickness; std::vector<RingSlice>* pSlices; };

	std::vector<ApexCase> apexCases = {
		{ pixels(8, 8, 144, 144), spx(9.8 * 64), &whole },			// Hole starts well into a row.
		{ pixels(8, 8, 144, 144), spx(9.8 * 64), &slices },
		{ pixels(8, 8, 144, 144), 12 * 64, &whole },				// Hole starts on a pixel line.
		{ pixels(8, 8, 144, 144), 0, &whole },						// Disc starts on a pixel line.
		{ pixels(8.3, 8.6, 143.25, 143.25), spx(9.8 * 64), &whole },	// Nothing on a pixel line.
	};

	bool bOk = true;

	for (size_t c = 0; c < apexCases.size(); c++)
	{
		RingSpec spec;
		spec.rect = apexCases[c].rect;
		spec.thickness = apexCases[c].thickness;
		spec.nSlices = int(apexCases[c].pSlices->size());
		spec.pSlices = apexCases[c].pSlices->data();

		auto pRing = RastermapRing::create(WGBP(RastermapRing, _.factory = pFactory), spec);
		TEST_ASSERT(pRing != nullptr);

		auto drawn = render(pSoft, [&](GfxDevice* p) { pRing->draw(p); });
		auto ref = render(pRef, [&](GfxDevice* p) { p->drawRing(spec); });

		int centerX = (spec.rect.x + spec.rect.w / 2) / 64;
		int worst = 0;

		for (int y = 0; y < c_canvasSize.h; y++)
		{
			for (int x = centerX - 2; x <= centerX + 2; x++)
			{
				size_t i = (y * c_canvasSize.w + x) * 4;
				worst = std::max(worst, std::abs(Color::unpackLinearTab[drawn[i]] - Color::unpackLinearTab[ref[i]]));
			}
		}

		if (worst > 4096 / 8)
		{
			output << "Case " << c << ": largest difference at the middle of the rows " << worst << " of 4096." << std::endl;
			bOk = false;
		}
	}

	return bOk;
}

//____ ringUpdateTest() _______________________________________________________
// An updated ring is drawn as if created with the new spec, and keeps its rastermap, with what
// it has written, when only colors change.

bool RastermapShapeTest::ringUpdateTest(std::ostream& output)
{
	auto pSoft = createSoftDevice();
	auto pFactory = SoftRastermapFactory::create();

	auto all = ringCases();
	RingCase& from = all[3];			// Donut.

	std::vector<RingSlice> moved = from.slices;
	moved[0].size = 0.3f;
	moved[2].size = 0.02f;
	moved[4].color = Color::White;

	std::vector<RingSlice> recolored = moved;
	for (size_t i = 0; i < recolored.size(); i++)
		recolored[i].color = Color(int(i) * 500, 4096 - int(i) * 300, 2000, 4096);

	RingSpec spec = from.spec;
	spec.nSlices = int(from.slices.size());
	spec.pSlices = from.slices.data();

	auto pRing = RastermapRing::create(WGBP(RastermapRing, _.factory = pFactory), spec);
	TEST_ASSERT(pRing != nullptr);

	for (auto* pSlices : { &moved, &recolored })
	{
		RingSpec newSpec = spec;
		newSpec.pSlices = pSlices->data();

		Rastermap* pBefore = pRing->rastermap();
		const int bandsBefore = pBefore->nbBands();

		TEST_ASSERT(pRing->update(newSpec));
		TEST_ASSERT(pRing->rastermap().rawPtr() == pBefore);				// Not until generated.

		auto pFresh = RastermapRing::create(WGBP(RastermapRing, _.factory = pFactory), newSpec);

		auto updated = render(pSoft, [&](GfxDevice* p) { pRing->draw(p); });
		auto fresh = render(pSoft, [&](GfxDevice* p) { pFresh->draw(p); });

		TEST_ASSERT(updated == fresh);
		TEST_ASSERT(pRing->spec().nSlices == newSpec.nSlices);
		TEST_ASSERT(pRing->spec().pSlices[0].color == (*pSlices)[0].color);

		// The same rastermap, as nothing else holds it.

		TEST_ASSERT(pRing->rastermap().rawPtr() == pBefore);

		if (pSlices == &recolored)
			TEST_ASSERT(pBefore->nbBands() == bandsBefore);
	}

	// Another size takes another rastermap.

	Rastermap_p pOld = pRing->rastermap();
	RingSpec larger = spec;
	larger.rect = pixels(4, 4, 150, 150);

	TEST_ASSERT(pRing->update(larger));
	pRing->generate();
	TEST_ASSERT(pRing->rastermap() != pOld && pRing->rastermap()->pixelSize() == SizeI(150, 150) && pRing->offset() == CoordSPX(4 * 64, 4 * 64));

	return true;
}

//____ ringNothingDrawnTest() _________________________________________________
// A ring with nothing to draw has no rastermap.

bool RastermapShapeTest::ringNothingDrawnTest(std::ostream& output)
{
	auto pFactory = SoftRastermapFactory::create();

	RingSlice slice = { 1.f, Color::Undefined };

	RingSpec spec;
	spec.rect = pixels(10, 10, 50, 50);
	spec.thickness = 10 * 64;
	spec.nSlices = 1;
	spec.pSlices = &slice;

	auto pRing = RastermapRing::create(WGBP(RastermapRing, _.factory = pFactory), spec);
	TEST_ASSERT(pRing != nullptr && pRing->rastermap() == nullptr && pRing->bounds().isEmpty());

	// Drawing it does nothing.

	auto pSoft = createSoftDevice();
	TEST_ASSERT(render(pSoft, [&](GfxDevice* p) { pRing->draw(p); }) == render(pSoft, [](GfxDevice*) {}));

	slice.color = Color::Red;
	TEST_ASSERT(pRing->update(spec));
	pRing->generate();
	TEST_ASSERT(pRing->rastermap() != nullptr && !pRing->bounds().isEmpty());

	spec.rect = {};
	TEST_ASSERT(pRing->update(spec));
	pRing->generate();
	TEST_ASSERT(pRing->rastermap() == nullptr);
	TEST_ASSERT(pRing->bounds().isEmpty());
	return true;
}

//____ ringSlicesTest() _______________________________________________________
// A ring can have many slices: 80 and 160 are as close to what drawRing() draws as 40 are, for
// the slices they have. More than 64 in a quarter can't be made a ring of, and updating a ring
// with them leaves it as it was.

bool RastermapShapeTest::ringSlicesTest(std::ostream& output)
{
	auto pSoft = createSoftDevice();
	auto pRef = GfxDeviceGen2::create(ReferenceBackend::create());
	auto pFactory = SoftRastermapFactory::create();

	// How far a ring of n slices is from drawRing().

	auto measure = [&](int n)
	{
		std::vector<RingSlice> slices(n);
		for (int i = 0; i < n; i++)
			slices[i] = { 1.f / n, i % 2 ? Color::Red : Color::Blue };

		RingSpec spec;
		spec.rect = pixels(8, 8, 144, 144);
		spec.thickness = 30 * 64;
		spec.nSlices = n;
		spec.pSlices = slices.data();

		auto pRing = RastermapRing::create(WGBP(RastermapRing, _.factory = pFactory), spec);
		if (!pRing || !pRing->rastermap())
			return Off();

		return distance(render(pSoft, [&](GfxDevice* p) { pRing->draw(p); }), render(pRef, [&](GfxDevice* p) { p->drawRing(spec); }));
	};

	// The lines between slices are where pixels differ, so twice the slices have twice the
	// pixels that do, and none differs more.

	const Off rastermap40 = measure(40), rastermap80 = measure(80), rastermap160 = measure(160);

	if (rastermap40.worst < 0 || rastermap40.worst > 4096 * 13 / 16 || rastermap40.over16th > 256 ||
		rastermap80.worst < 0 || rastermap80.worst > rastermap40.worst || rastermap80.over16th > rastermap40.over16th * 2 + 16 ||
		rastermap160.worst < 0 || rastermap160.worst > rastermap40.worst || rastermap160.over16th > rastermap40.over16th * 4 + 32)
	{
		output << "Pixels more than 1/16 from drawRing(), and the most any is off: 40 slices " << rastermap40.over16th << ", " << rastermap40.worst
			   << ", 80 slices " << rastermap80.over16th << ", " << rastermap80.worst << ", 160 slices " << rastermap160.over16th << ", " << rastermap160.worst << "." << std::endl;
		return false;
	}

	RingSpec spec;
	spec.rect = pixels(8, 8, 144, 144);
	spec.thickness = 30 * 64;

	std::vector<RingSlice> tooMany(300);
	for (int i = 0; i < 300; i++)
		tooMany[i] = { 1.f / 300, i % 2 ? Color::Red : Color::Blue };

	RingSpec tooManySpec = spec;
	tooManySpec.nSlices = int(tooMany.size());
	tooManySpec.pSlices = tooMany.data();

	TEST_ASSERT(RastermapRing::create(WGBP(RastermapRing, _.factory = pFactory), tooManySpec) == nullptr);

	std::vector<RingSlice> few = { { 0.3f, Color::Red }, { 0.3f, Color::Green }, { 0.4f, Color::Blue } };

	RingSpec fewSpec = spec;
	fewSpec.nSlices = int(few.size());
	fewSpec.pSlices = few.data();

	auto pRing = RastermapRing::create(WGBP(RastermapRing, _.factory = pFactory), fewSpec);
	TEST_ASSERT(pRing != nullptr);

	auto before = render(pSoft, [&](GfxDevice* p) { pRing->draw(p); });

	TEST_ASSERT(!pRing->update(tooManySpec));
	TEST_ASSERT(pRing->spec().nSlices == 3 && pRing->spec().pSlices[2].color == Color(Color::Blue));

	auto after = render(pSoft, [&](GfxDevice* p) { pRing->draw(p); });
	TEST_ASSERT(before == after);

	// Still updated as before.

	few[0].size = 0.2f;
	TEST_ASSERT(pRing->update(fewSpec));

	auto pFresh = RastermapRing::create(WGBP(RastermapRing, _.factory = pFactory), fewSpec);

	auto updated = render(pSoft, [&](GfxDevice* p) { pRing->draw(p); });
	auto fresh = render(pSoft, [&](GfxDevice* p) { pFresh->draw(p); });
	TEST_ASSERT(updated == fresh);
	return true;
}

//____ ringDrawnTwiceTest() ___________________________________________________
// Updates reach the rastermap only when generated, and a rastermap held elsewhere isn't
// changed, so one ring drawn twice within one canvas update with an update in between draws as
// two rings.

bool RastermapShapeTest::ringDrawnTwiceTest(std::ostream& output)
{
	auto pSoft = createSoftDevice();
	auto pFactory = SoftRastermapFactory::create();

	auto all = ringCases();
	RingCase& from = all[3];			// Donut.

	std::vector<RingSlice> recolored = from.slices;
	for (auto& slice : recolored)
		slice.color = Color::Blue;

	RingSpec first = from.spec;
	first.nSlices = int(from.slices.size());
	first.pSlices = from.slices.data();

	RingSpec second = first;
	second.pSlices = recolored.data();

	// Not until generated, and replaced when held.

	auto pRing = RastermapRing::create(WGBP(RastermapRing, _.factory = pFactory), first);

	Rastermap_p pHeld = pRing->rastermap();
	TEST_ASSERT(pRing->update(second));
	TEST_ASSERT(pRing->rastermap() == pHeld);
	pRing->generate();
	TEST_ASSERT(pRing->rastermap() != pHeld);
	pHeld = nullptr;

	// Drawn twice.

	auto one = render(pSoft, [&](GfxDevice* p)
	{
		pRing->update(first);
		pRing->draw(p);
		pRing->update(second);
		pRing->draw(p, { 0, 2 * 64 });
	});

	auto pFirst = RastermapRing::create(WGBP(RastermapRing, _.factory = pFactory), first);
	auto pSecond = RastermapRing::create(WGBP(RastermapRing, _.factory = pFactory), second);

	auto separate = render(pSoft, [&](GfxDevice* p)
	{
		pFirst->draw(p);
		pSecond->draw(p, { 0, 2 * 64 });
	});

	TEST_ASSERT(one == separate);
	return true;
}

//____ boxAccuracyTest() ______________________________________________________
// Boxes look like drawRoundedBox() draws them. Edges are straight through a row, so pixels
// along the corners differ a little. A box is drawn on whole pixels.

bool RastermapShapeTest::boxAccuracyTest(std::ostream& output)
{
	auto pSoft = createSoftDevice();
	auto pRef = GfxDeviceGen2::create(ReferenceBackend::create());
	auto pFactory = SoftRastermapFactory::create();

	bool bOk = true;

	for (auto& c : boxCases())
	{
		auto pBox = RastermapBox::create(WGBP(RastermapBox, _.factory = pFactory), c.spec);

		TEST_ASSERT(pBox != nullptr && pBox->rastermap() != nullptr);

		const RectSPX bounds = pBox->bounds();
		const RectSPX rect = c.spec.rect;

		TEST_ASSERT(bounds.x > rect.x - 64 && bounds.y > rect.y - 64 && bounds.x + bounds.w < rect.x + rect.w + 64 && bounds.y + bounds.h < rect.y + rect.h + 64);

		const Off off = distance(render(pSoft, [&](GfxDevice* p) { pBox->draw(p); }), render(pRef, [&](GfxDevice* p) { p->drawRoundedBox(c.spec); }));

		if (off.worst > 4096 * 9 / 16 || off.over16th > 600)
		{
			output << c.pName << ": largest difference " << off.worst << " of 4096, " << off.over16th << " pixels differ by more than 1/16." << std::endl;
			bOk = false;
		}

		const CoordSPX offset = { 3 * 64 - 20, 2 * 64 + 30 }, rounded = { 3 * 64, 2 * 64 };

		bOk = compare(output, std::string(c.pName) + ", at an offset", render(pSoft, [&](GfxDevice* p) { pBox->draw(p, offset); }), "between pixels",
					  render(pSoft, [&](GfxDevice* p) { pBox->draw(p, rounded); }), "on pixels", 0) && bOk;
	}

	return bOk;
}

//____ boxUpdateTest() ________________________________________________________
// An updated box is drawn as if created with the new spec, and keeps its rastermap, with what
// it has written, when only colors change.

bool RastermapShapeTest::boxUpdateTest(std::ostream& output)
{
	auto pSoft = createSoftDevice();
	auto pFactory = SoftRastermapFactory::create();

	auto all = boxCases();

	RoundedBoxSpec spec = all[1].spec;				// Box between pixels.

	RoundedBoxSpec reshaped = spec;
	reshaped.radius = corners(25, 4, 12, 0);
	reshaped.outline = border(3, 1, 4, 2);

	RoundedBoxSpec recolored = reshaped;
	recolored.fillColor = Color(300, 2000, 4096, 3000);
	recolored.outlineColor = Color::Yellow;

	auto pBox = RastermapBox::create(WGBP(RastermapBox, _.factory = pFactory), spec);
	TEST_ASSERT(pBox != nullptr);

	for (auto* pSpec : { &reshaped, &recolored })
	{
		Rastermap* pBefore = pBox->rastermap();
		const int bandsBefore = pBefore->nbBands();

		TEST_ASSERT(pBox->update(*pSpec));

		auto pFresh = RastermapBox::create(WGBP(RastermapBox, _.factory = pFactory), *pSpec);

		auto updated = render(pSoft, [&](GfxDevice* p) { pBox->draw(p); });
		auto fresh = render(pSoft, [&](GfxDevice* p) { pFresh->draw(p); });

		TEST_ASSERT(updated == fresh);
		TEST_ASSERT(pBox->spec().fillColor == pSpec->fillColor);
		TEST_ASSERT(pBox->rastermap().rawPtr() == pBefore);

		if (pSpec == &recolored)
			TEST_ASSERT(pBefore->nbBands() == bandsBefore);
	}

	return true;
}

//____ boxNothingDrawnTest() __________________________________________________
// A box with nothing to draw has no rastermap.

bool RastermapShapeTest::boxNothingDrawnTest(std::ostream& output)
{
	auto pFactory = SoftRastermapFactory::create();

	RoundedBoxSpec spec;
	spec.rect = pixels(10, 10, 50, 50);
	spec.radius = corners(5, 5, 5, 5);

	auto pBox = RastermapBox::create(WGBP(RastermapBox, _.factory = pFactory), spec);		// No colors.
	TEST_ASSERT(pBox != nullptr && pBox->rastermap() == nullptr && pBox->bounds().isEmpty());

	spec.fillColor = Color::Red;
	TEST_ASSERT(pBox->update(spec));
	pBox->generate();
	TEST_ASSERT(pBox->rastermap() != nullptr && pBox->bounds() == pixels(10, 10, 50, 50));

	spec.rect = {};
	TEST_ASSERT(pBox->update(spec));
	pBox->generate();
	TEST_ASSERT(pBox->rastermap() == nullptr);
	return true;
}

//____ boxDrawnTwiceTest() ____________________________________________________
// One box drawn twice within one canvas update with an update in between draws as two boxes.

bool RastermapShapeTest::boxDrawnTwiceTest(std::ostream& output)
{
	auto pSoft = createSoftDevice();
	auto pFactory = SoftRastermapFactory::create();

	auto all = boxCases();

	RoundedBoxSpec first = all[0].spec;
	RoundedBoxSpec second = first;
	second.fillColor = Color::Blue;
	second.radius = corners(40, 5, 40, 5);

	auto pBox = RastermapBox::create(WGBP(RastermapBox, _.factory = pFactory), first);

	Rastermap_p pHeld = pBox->rastermap();
	TEST_ASSERT(pBox->update(second));
	TEST_ASSERT(pBox->rastermap() == pHeld);
	pBox->generate();
	TEST_ASSERT(pBox->rastermap() != pHeld);
	pHeld = nullptr;

	auto one = render(pSoft, [&](GfxDevice* p)
	{
		pBox->update(first);
		pBox->draw(p);
		pBox->update(second);
		pBox->draw(p, { 6 * 64, 4 * 64 });
	});

	auto pFirst = RastermapBox::create(WGBP(RastermapBox, _.factory = pFactory), first);
	auto pSecond = RastermapBox::create(WGBP(RastermapBox, _.factory = pFactory), second);

	auto separate = render(pSoft, [&](GfxDevice* p)
	{
		pFirst->draw(p);
		pSecond->draw(p, { 6 * 64, 4 * 64 });
	});

	TEST_ASSERT(one == separate);
	return true;
}

//____ replaceTest() __________________________________________________________
// Where a shape has no color nothing is drawn, whatever the blend mode: with
// BlendMode::Replace the corners outside a ring and the hole of one without a hub are left as
// they were.

bool RastermapShapeTest::replaceTest(std::ostream& output)
{
	auto pSoft = createSoftDevice();
	auto pFactory = SoftRastermapFactory::create();

	const Color background(1000, 2000, 3000, 4096);

	RingSlice slices[2] = { { 0.6f, Color(4096, 0, 0, 2000) }, { 0.2f, Color::Undefined } };

	RingSpec spec;
	spec.rect = pixels(20, 20, 100, 100);
	spec.thickness = 20 * 64;
	spec.nSlices = 2;
	spec.pSlices = slices;

	auto pRing = RastermapRing::create(WGBP(RastermapRing, _.factory = pFactory), spec);
	TEST_ASSERT(pRing != nullptr && pRing->rastermap() != nullptr);

	auto drawn = render(pSoft, [&](GfxDevice* p) { p->setBlendMode(BlendMode::Replace); pRing->draw(p); }, background);
	auto empty = render(pSoft, [](GfxDevice*) {}, background);

	auto same = [&](int x, int y) { return std::memcmp(&drawn[(y * c_canvasSize.w + x) * 4], &empty[(y * c_canvasSize.w + x) * 4], 4) == 0; };

	TEST_ASSERT(same(22, 22) && same(117, 117));			// Corners of its rectangle.
	TEST_ASSERT(same(70, 70));								// The hole.
	TEST_ASSERT(same(60, 28));								// Where no slice is: the ring starts at the top and goes clockwise.
	TEST_ASSERT(!same(80, 28));								// A slice.

	// The slice has replaced what was there with its own color, alpha and all.

	const uint8_t* pSlice = &drawn[(28 * c_canvasSize.w + 80) * 4];
	TEST_ASSERT(pSlice[0] == 0 && pSlice[1] == 0 && pSlice[2] > 100 && pSlice[3] > 110 && pSlice[3] < 140);

	return true;
}

//____ skinsTest() ____________________________________________________________
// CircleSkin and PieMeterSkin given a rastermap factory draw their ring as a rastermap, kept
// between renders, which comes out as close to the ring they draw without one, with
// Device::drawRing(), as a ring made into a rastermap is: no pixel more than 9/16 off, few more
// than 1/16. And a value that changes reaches what is drawn.

bool RastermapShapeTest::skinsTest(std::ostream& output)
{
	auto pSoft = createSoftDevice();
	auto pFactory = SoftRastermapFactory::create();

	const RectSPX canvas = pixels(10.25, 12.5, 130, 130);
	const Color background(600, 900, 1500, 4096);

	auto close = [&](const char* pWhat, const Pixels& drawn, const Pixels& direct)
	{
		if (drawn == render(pSoft, [](GfxDevice*) {}, background))
		{
			output << pWhat << ": nothing was drawn." << std::endl;
			return false;
		}

		int worst = 0, over16th = 0;

		for (size_t i = 0; i < drawn.size(); i += 4)
		{
			int diff = 0;
			for (int ch = 0; ch < 3; ch++)
				diff = std::max(diff, std::abs(Color::unpackLinearTab[drawn[i + ch]] - Color::unpackLinearTab[direct[i + ch]]));

			worst = std::max(worst, diff);
			if (diff > 4096 / 16)
				over16th++;
		}

		if (worst > 4096 * 9 / 16 || over16th > 256)
		{
			output << pWhat << ": largest difference " << worst << " of 4096, " << over16th << " pixels differ by more than 1/16." << std::endl;
			return false;
		}

		return true;
	};

	// CircleSkin

	{
		auto make = [&](RastermapFactory* pRastermapFactory)
		{
			return CircleSkin::create(WGBP(CircleSkin, _.color = Color(4096, 1500, 300, 4096), _.outlineColor = Color::White, _.outlineThickness = 3,
										   _.rastermapFactory = pRastermapFactory, _.size = 0.9f, _.thickness = 20));
		};

		auto pByRastermap = make(pFactory);
		auto pDirect = make(nullptr);

		auto byRastermap = render(pSoft, [&](GfxDevice* p) { pByRastermap->_render(p, canvas, 64, State::Default); }, background);
		auto direct = render(pSoft, [&](GfxDevice* p) { pDirect->_render(p, canvas, 64, State::Default); }, background);

		if (!close("CircleSkin", byRastermap, direct))
			return false;

		// Rendered again it is the same, from the rastermap it kept.

		TEST_ASSERT(render(pSoft, [&](GfxDevice* p) { pByRastermap->_render(p, canvas, 64, State::Default); }, background) == byRastermap);
	}

	// PieMeterSkin

	{
		auto make = [&](RastermapFactory* pRastermapFactory)
		{
			PieMeterSkin::Blueprint bp;

			bp.backColor = Color(0, 0, 0, 1500);
			bp.emptyColor = Color(300, 300, 300, 4096);
			bp.hubColor = Color(2000, 2000, 2000, 4096);
			bp.hubSize = 0.6f;
			bp.length = 300;
			bp.rastermapFactory = pRastermapFactory;
			bp.rotation = 30.f;
			bp.slices[0] = { 0.4f, Color::Green, Color::Green };
			bp.slices[1] = { 0.35f, Color::Yellow, Color::Yellow };
			bp.slices[2] = { 0.25f, Color::Red, Color::Red };

			return PieMeterSkin::create(bp);
		};

		auto pByRastermap = make(pFactory);
		auto pDirect = make(nullptr);

		Pixels previous;

		for (float value : { 0.2f, 0.65f, 1.f })
		{
			auto byRastermap = render(pSoft, [&](GfxDevice* p) { pByRastermap->_render(p, canvas, 64, State::Default, value); }, background);
			auto direct = render(pSoft, [&](GfxDevice* p) { pDirect->_render(p, canvas, 64, State::Default, value); }, background);

			if (!close("PieMeterSkin", byRastermap, direct))
				return false;

			TEST_ASSERT(byRastermap != previous);
			previous = byRastermap;
		}
	}

	return true;
}
