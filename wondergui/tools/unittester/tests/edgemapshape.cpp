#include "edgemapshape.h"

#include <wondergui.h>
#include <wax_device_gen2.h>
#include <wax_softbackend.h>
#include <wax_softsurface.h>
#include <wax_softedgemapfactory.h>
#include <wax_softkernels_default.h>
#include <wax_referencebackend.h>
#include <wax_edgemapring.h>
#include <wax_edgemapbox.h>

#include <algorithm>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

using namespace wg;
using namespace wax;

/*
	EdgemapRing and EdgemapBox: a ring or a rounded box written into one edgemap, to be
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

// The most a pixel may differ at the default tolerance, a 16th of a pixel: that, and what
// rounding to eight bits adds.

static const int c_within16th = 4096 / 16 + 32;

//____ constructor ____________________________________________________________

EdgemapShapeTest::EdgemapShapeTest()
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
	ADD_TEST(toleranceTest);
	ADD_TEST(tintsTest);
	ADD_TEST(replaceTest);
	ADD_TEST(skinsTest);
}

EdgemapShapeTest::~EdgemapShapeTest()
{
}

//____ ringAccuracyTest() _____________________________________________________
// Rings look like drawRing() draws them. Edges are straight through a band of a row and
// within a 16th of a pixel of the ring, the tolerance of the Blueprint, so no pixel differs
// by more than that. A ring is one edgemap that is not Layout::Simple, placed at its bounds,
// and is drawn on whole pixels.

bool EdgemapShapeTest::ringAccuracyTest(std::ostream& output)
{
	auto pSoft = createSoftDevice();
	auto pRef = GfxDeviceGen2::create(ReferenceBackend::create());
	auto pFactory = SoftEdgemapFactory::create();

	bool bOk = true;

	for (auto& c : ringCases())
	{
		setSlices(c);

		auto pRing = EdgemapRing::create(WGBP(EdgemapRing, _.factory = pFactory), c.spec);

		TEST_ASSERT(pRing != nullptr && pRing->edgemap() != nullptr);
		TEST_ASSERT(pRing->edgemap()->layout() == Edgemap::Layout::Complex);

		const RectSPX bounds = pRing->bounds();
		const RectSPX rect = c.spec.rect;

		TEST_ASSERT(pRing->offset() == bounds.pos() && !bounds.isEmpty());
		TEST_ASSERT(bounds.x > rect.x - 64 && bounds.y > rect.y - 64 && bounds.x + bounds.w < rect.x + rect.w + 64 && bounds.y + bounds.h < rect.y + rect.h + 64);

		const Off off = distance(render(pSoft, [&](GfxDevice* p) { pRing->draw(p); }), render(pRef, [&](GfxDevice* p) { p->drawRing(c.spec); }));

		if (off.worst > c_within16th)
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
// Where a circle reaches its top or bottom within a row, the middle of the row is covered as
// much as it should be, as the row is divided there. An edge straight through the row would
// make a visible point, covering the middle far too much.

bool EdgemapShapeTest::ringApexTest(std::ostream& output)
{
	auto pSoft = createSoftDevice();
	auto pRef = GfxDeviceGen2::create(ReferenceBackend::create());
	auto pFactory = SoftEdgemapFactory::create();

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

		auto pRing = EdgemapRing::create(WGBP(EdgemapRing, _.factory = pFactory), spec);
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

		if (worst > c_within16th)
		{
			output << "Case " << c << ": largest difference at the middle of the rows " << worst << " of 4096." << std::endl;
			bOk = false;
		}
	}

	return bOk;
}

//____ ringUpdateTest() _______________________________________________________
// An updated ring is drawn as if created with the new spec, and keeps its edgemap, with what
// it has written, when only colors change.

bool EdgemapShapeTest::ringUpdateTest(std::ostream& output)
{
	auto pSoft = createSoftDevice();
	auto pFactory = SoftEdgemapFactory::create();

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

	auto pRing = EdgemapRing::create(WGBP(EdgemapRing, _.factory = pFactory), spec);
	TEST_ASSERT(pRing != nullptr);

	for (auto* pSlices : { &moved, &recolored })
	{
		RingSpec newSpec = spec;
		newSpec.pSlices = pSlices->data();

		Edgemap* pBefore = pRing->edgemap();
		const int bandsBefore = pBefore->nbBands();

		TEST_ASSERT(pRing->update(newSpec));
		TEST_ASSERT(pRing->edgemap().rawPtr() == pBefore);				// Not until generated.

		auto pFresh = EdgemapRing::create(WGBP(EdgemapRing, _.factory = pFactory), newSpec);

		auto updated = render(pSoft, [&](GfxDevice* p) { pRing->draw(p); });
		auto fresh = render(pSoft, [&](GfxDevice* p) { pFresh->draw(p); });

		TEST_ASSERT(updated == fresh);
		TEST_ASSERT(pRing->spec().nSlices == newSpec.nSlices);
		TEST_ASSERT(pRing->spec().pSlices[0].color == (*pSlices)[0].color);

		// The same edgemap, as nothing else holds it.

		TEST_ASSERT(pRing->edgemap().rawPtr() == pBefore);

		if (pSlices == &recolored)
			TEST_ASSERT(pBefore->nbBands() == bandsBefore);
	}

	// Another size takes another edgemap.

	Edgemap_p pOld = pRing->edgemap();
	RingSpec larger = spec;
	larger.rect = pixels(4, 4, 150, 150);

	TEST_ASSERT(pRing->update(larger));
	pRing->generate();
	TEST_ASSERT(pRing->edgemap() != pOld && pRing->edgemap()->pixelSize() == SizeI(150, 150) && pRing->offset() == CoordSPX(4 * 64, 4 * 64));

	return true;
}

//____ ringNothingDrawnTest() _________________________________________________
// A ring with nothing to draw has no edgemap.

bool EdgemapShapeTest::ringNothingDrawnTest(std::ostream& output)
{
	auto pFactory = SoftEdgemapFactory::create();

	RingSlice slice = { 1.f, Color::Undefined };

	RingSpec spec;
	spec.rect = pixels(10, 10, 50, 50);
	spec.thickness = 10 * 64;
	spec.nSlices = 1;
	spec.pSlices = &slice;

	auto pRing = EdgemapRing::create(WGBP(EdgemapRing, _.factory = pFactory), spec);
	TEST_ASSERT(pRing != nullptr && pRing->edgemap() == nullptr && pRing->bounds().isEmpty());

	// Drawing it does nothing.

	auto pSoft = createSoftDevice();
	TEST_ASSERT(render(pSoft, [&](GfxDevice* p) { pRing->draw(p); }) == render(pSoft, [](GfxDevice*) {}));

	slice.color = Color::Red;
	TEST_ASSERT(pRing->update(spec));
	pRing->generate();
	TEST_ASSERT(pRing->edgemap() != nullptr && !pRing->bounds().isEmpty());

	spec.rect = {};
	TEST_ASSERT(pRing->update(spec));
	pRing->generate();
	TEST_ASSERT(pRing->edgemap() == nullptr);
	TEST_ASSERT(pRing->bounds().isEmpty());
	return true;
}

//____ ringSlicesTest() _______________________________________________________
// A ring can have many slices: 80, 160 and the most there can be are as close to what
// drawRing() draws as 40 are. More can't be made a ring of, and updating a ring with them
// leaves it as it was.

bool EdgemapShapeTest::ringSlicesTest(std::ostream& output)
{
	auto pSoft = createSoftDevice();
	auto pRef = GfxDeviceGen2::create(ReferenceBackend::create());
	auto pFactory = SoftEdgemapFactory::create();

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

		auto pRing = EdgemapRing::create(WGBP(EdgemapRing, _.factory = pFactory), spec);
		if (!pRing || !pRing->edgemap())
		{
			Off failed;
			failed.worst = -1;
			return failed;
		}

		return distance(render(pSoft, [&](GfxDevice* p) { pRing->draw(p); }), render(pRef, [&](GfxDevice* p) { p->drawRing(spec); }));
	};

	for (int n : { 40, 80, 160, EdgemapRing::c_maxSlices })
	{
		const Off off = measure(n);

		if (off.worst < 0 || off.worst > c_within16th)
		{
			output << n << " slices: largest difference from drawRing() " << off.worst << " of 4096." << std::endl;
			return false;
		}
	}

	RingSpec spec;
	spec.rect = pixels(8, 8, 144, 144);
	spec.thickness = 30 * 64;

	std::vector<RingSlice> tooMany(EdgemapRing::c_maxSlices + 1);
	for (size_t i = 0; i < tooMany.size(); i++)
		tooMany[i] = { 1.f / tooMany.size(), i % 2 ? Color::Red : Color::Blue };

	RingSpec tooManySpec = spec;
	tooManySpec.nSlices = int(tooMany.size());
	tooManySpec.pSlices = tooMany.data();

	TEST_ASSERT(EdgemapRing::create(WGBP(EdgemapRing, _.factory = pFactory), tooManySpec) == nullptr);

	std::vector<RingSlice> few = { { 0.3f, Color::Red }, { 0.3f, Color::Green }, { 0.4f, Color::Blue } };

	RingSpec fewSpec = spec;
	fewSpec.nSlices = int(few.size());
	fewSpec.pSlices = few.data();

	auto pRing = EdgemapRing::create(WGBP(EdgemapRing, _.factory = pFactory), fewSpec);
	TEST_ASSERT(pRing != nullptr);

	auto before = render(pSoft, [&](GfxDevice* p) { pRing->draw(p); });

	TEST_ASSERT(!pRing->update(tooManySpec));
	TEST_ASSERT(pRing->spec().nSlices == 3 && pRing->spec().pSlices[2].color == Color(Color::Blue));

	auto after = render(pSoft, [&](GfxDevice* p) { pRing->draw(p); });
	TEST_ASSERT(before == after);

	// Still updated as before.

	few[0].size = 0.2f;
	TEST_ASSERT(pRing->update(fewSpec));

	auto pFresh = EdgemapRing::create(WGBP(EdgemapRing, _.factory = pFactory), fewSpec);

	auto updated = render(pSoft, [&](GfxDevice* p) { pRing->draw(p); });
	auto fresh = render(pSoft, [&](GfxDevice* p) { pFresh->draw(p); });
	TEST_ASSERT(updated == fresh);
	return true;
}

//____ ringDrawnTwiceTest() ___________________________________________________
// Updates reach the edgemap only when generated, and an edgemap held elsewhere isn't
// changed, so one ring drawn twice within one canvas update with an update in between draws as
// two rings.

bool EdgemapShapeTest::ringDrawnTwiceTest(std::ostream& output)
{
	auto pSoft = createSoftDevice();
	auto pFactory = SoftEdgemapFactory::create();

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

	auto pRing = EdgemapRing::create(WGBP(EdgemapRing, _.factory = pFactory), first);

	Edgemap_p pHeld = pRing->edgemap();
	TEST_ASSERT(pRing->update(second));
	TEST_ASSERT(pRing->edgemap() == pHeld);
	pRing->generate();
	TEST_ASSERT(pRing->edgemap() != pHeld);
	pHeld = nullptr;

	// Drawn twice.

	auto one = render(pSoft, [&](GfxDevice* p)
	{
		pRing->update(first);
		pRing->draw(p);
		pRing->update(second);
		pRing->draw(p, { 0, 2 * 64 });
	});

	auto pFirst = EdgemapRing::create(WGBP(EdgemapRing, _.factory = pFactory), first);
	auto pSecond = EdgemapRing::create(WGBP(EdgemapRing, _.factory = pFactory), second);

	auto separate = render(pSoft, [&](GfxDevice* p)
	{
		pFirst->draw(p);
		pSecond->draw(p, { 0, 2 * 64 });
	});

	TEST_ASSERT(one == separate);
	return true;
}

//____ boxAccuracyTest() ______________________________________________________
// Boxes look like drawRoundedBox() draws them. Edges are straight through a band of a row and
// within a 16th of a pixel of the box, the tolerance of the Blueprint, so no pixel differs by
// more than that. A box is drawn on whole pixels.

bool EdgemapShapeTest::boxAccuracyTest(std::ostream& output)
{
	auto pSoft = createSoftDevice();
	auto pRef = GfxDeviceGen2::create(ReferenceBackend::create());
	auto pFactory = SoftEdgemapFactory::create();

	bool bOk = true;

	for (auto& c : boxCases())
	{
		auto pBox = EdgemapBox::create(WGBP(EdgemapBox, _.factory = pFactory), c.spec);

		TEST_ASSERT(pBox != nullptr && pBox->edgemap() != nullptr);

		const RectSPX bounds = pBox->bounds();
		const RectSPX rect = c.spec.rect;

		TEST_ASSERT(bounds.x > rect.x - 64 && bounds.y > rect.y - 64 && bounds.x + bounds.w < rect.x + rect.w + 64 && bounds.y + bounds.h < rect.y + rect.h + 64);

		const Off off = distance(render(pSoft, [&](GfxDevice* p) { pBox->draw(p); }), render(pRef, [&](GfxDevice* p) { p->drawRoundedBox(c.spec); }));

		if (off.worst > c_within16th)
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

//____ toleranceTest() ________________________________________________________
// The tolerance of the Blueprint is how far the edges of the edgemap may be from the shape:
// a smaller one gives a shape closer to what the device draws, of more bands.

bool EdgemapShapeTest::toleranceTest(std::ostream& output)
{
	auto pSoft = createSoftDevice();
	auto pRef = GfxDeviceGen2::create(ReferenceBackend::create());
	auto pFactory = SoftEdgemapFactory::create();

	RingSlice slices[3] = { { 0.3f, Color::Red }, { 0.3f, Color::Green }, { 0.4f, Color::Blue } };

	RingSpec ring;
	ring.rect = pixels(8.3, 8.6, 143.25, 143.25);
	ring.thickness = 30 * 64;
	ring.outline = 2 * 64;
	ring.outlineColor = Color::White;
	ring.nSlices = 3;
	ring.pSlices = slices;

	RoundedBoxSpec box;
	box.rect = pixels(10.3, 20.6, 130.5, 100.25);
	box.radius = corners(24, 24, 24, 24);
	box.outline = border(3, 3, 3, 3);
	box.fillColor = Color::Red;
	box.outlineColor = Color::White;

	auto ringRef = render(pRef, [&](GfxDevice* p) { p->drawRing(ring); });
	auto boxRef = render(pRef, [&](GfxDevice* p) { p->drawRoundedBox(box); });

	int ringBands = 0, boxBands = 0;

	for (spx tolerance : { 16, 4, 1 })
	{
		auto pRing = EdgemapRing::create(WGBP(EdgemapRing, _.factory = pFactory, _.tolerance = tolerance), ring);
		auto pBox = EdgemapBox::create(WGBP(EdgemapBox, _.factory = pFactory, _.tolerance = tolerance), box);

		TEST_ASSERT(pRing != nullptr && pRing->edgemap() != nullptr && pBox != nullptr && pBox->edgemap() != nullptr);

		const Off ringOff = distance(render(pSoft, [&](GfxDevice* p) { pRing->draw(p); }), ringRef);
		const Off boxOff = distance(render(pSoft, [&](GfxDevice* p) { pBox->draw(p); }), boxRef);

		const int allowed = 4096 * tolerance / 64 + 32;

		if (ringOff.worst > allowed || boxOff.worst > allowed)
		{
			output << "Tolerance " << tolerance << ": largest difference " << ringOff.worst << " for the ring and " << boxOff.worst << " for the box, of 4096." << std::endl;
			return false;
		}

		TEST_ASSERT(pRing->edgemap()->nbBands() > ringBands && pBox->edgemap()->nbBands() > boxBands);

		ringBands = pRing->edgemap()->nbBands();
		boxBands = pBox->edgemap()->nbBands();
	}

	return true;
}

//____ tintsTest() ____________________________________________________________
// The Tints of a spec are in the edgemap: each color multiplied by its own, placed in the rect
// of the spec although the edgemap covers whole pixels and, for a ring, may cover less than
// the rect. Drawn by ReferenceBackend the shape is what the same backend draws with
// drawRing() and drawRoundedBox(), to the tolerance of the shape. A Tint that is set, changed
// or taken away is a change of colors, which keeps the edgemap.

bool EdgemapShapeTest::tintsTest(std::ostream& output)
{
	auto pSoft = createSoftDevice();
	auto pRef = GfxDeviceGen2::create(ReferenceBackend::create());
	auto pFactory = SoftEdgemapFactory::create();

	const Color yellow(4096, 4096, 0, 4096), cyan(0, 4096, 4096, 4096), pink(4096, 1200, 2600, 4096);

	auto pAlongX = Tint::create(yellow, cyan, { 0.f, 0.f }, { 1.f, 0.f });
	auto pSlanted = Tint::create({ { 0.f, yellow }, { 0.4f, pink }, { 1.f, cyan } }, { 0.2f, 0.1f }, { 0.7f, 0.9f });
	auto pHardEdge = Tint::create({ { 0.f, Color::White }, { 0.47f, Color::White }, { 0.47f, Color(1000, 1000, 1000, 4096) }, { 1.f, Color(1000, 1000, 1000, 4096) } }, { 0.f, 0.f }, { 1.f, 1.f });
	auto pFading = Tint::create(Color::White, Color(4096, 4096, 4096, 800), { 0.f, 0.f }, { 0.f, 1.f });

	auto pRadial = Tint::create(WGBP(Tint, _.shape = TintShape::Radial, _.center = { 0.4f, 0.6f }, _.radius = { 0.5f, 0.3f },
									 _.stops = { { 0.f, Color::White }, { 0.6f, pink }, { 1.f, cyan } }));
	auto pCircle = Tint::create(WGBP(Tint, _.shape = TintShape::Radial, _.radius = { 0.4f, 0.4f }, _.radiusMode = TintRadius::Circle, _.spread = TintSpread::Reflect,
									 _.stops = { { 0.f, yellow }, { 1.f, Color(1500, 1500, 4096, 4096) } }));

	Tint* mixed[2] = { pAlongX, pRadial };
	float weights[2] = { 0.3f, 0.7f };
	auto pMix = Tint::createMix(2, mixed, weights);

	TEST_ASSERT(pAlongX && pSlanted && pHardEdge && pFading && pRadial && pCircle && pMix && pMix->isMix());

	bool bOk = true;

	auto check = [&](const char* pWhat, const Pixels& drawn, const Pixels& direct)
	{
		const Off off = distance(drawn, direct);

		if (off.worst > c_within16th)
		{
			output << pWhat << ": largest difference " << off.worst << " of 4096, " << off.over16th << " pixels differ by more than 1/16." << std::endl;
			bOk = false;
		}
	};

	// Rings: on whole pixels, between pixels, and in a rect wider than the ring, with and
	// without a back color, so the edgemap is of the rect in one and of the circle in the other.

	RingSlice slices[4] = { { 0.2f, Color::White, pSlanted }, { 0.3f, Color(4096, 2000, 1000, 3000), pAlongX }, { 0.15f, Color::Green }, { 0.2f, Color::White, pMix } };

	struct RingRect { const char* pName; RectSPX rect; bool bBack; };

	const RingRect ringRects[4] = { { "Ring on pixels", pixels(10, 10, 140, 140), true }, { "Ring between pixels", pixels(8.3, 9.6, 141.25, 141.25), true },
									{ "Ring in a wide rect", pixels(4.7, 30.2, 150.5, 100.25), false }, { "Ring in a wide rect with a back", pixels(4.7, 30.2, 150.5, 100.25), true } };

	for (auto& r : ringRects)
	{
		RingSpec spec;
		spec.rect = r.rect;
		spec.thickness = 30 * 64;
		spec.outline = 3 * 64;
		spec.start = 0.1f;
		spec.nSlices = 4;
		spec.pSlices = slices;
		spec.outlineColor = Color(4096, 4096, 4096, 3500);
		spec.pOutlineTint = pHardEdge;
		spec.hubColor = Color::White;
		spec.pHubTint = pCircle;

		if (r.bBack)
		{
			spec.backColor = Color(2000, 2000, 2000, 4096);
			spec.pBackTint = pRadial;
		}

		auto pRing = EdgemapRing::create(WGBP(EdgemapRing, _.factory = pFactory), spec);
		TEST_ASSERT(pRing != nullptr && pRing->edgemap() != nullptr && pRing->edgemap()->hasTints());
		TEST_ASSERT(pRing->spec().pHubTint == pCircle && pRing->spec().pSlices[1].pTint == pAlongX);

		check(r.pName, render(pRef, [&](GfxDevice* p) { pRing->draw(p); }), render(pRef, [&](GfxDevice* p) { p->drawRing(spec); }));

		// And by SoftBackend. The hard edge of the outline's Tint is kept off the centers of
		// pixels, where the two backends may put a pixel on either side of it.

		const Off soft = distance(render(pSoft, [&](GfxDevice* p) { pRing->draw(p); }), render(pRef, [&](GfxDevice* p) { p->drawRing(spec); }));

		if (soft.worst > c_within16th)
		{
			output << r.pName << ", by SoftBackend: largest difference " << soft.worst << " of 4096." << std::endl;
			bOk = false;
		}
	}

	// A ring given other Tints, and none, keeps its edgemap and is as one made with them.

	{
		RingSpec spec;
		spec.rect = pixels(8.3, 9.6, 141.25, 141.25);
		spec.thickness = 30 * 64;
		spec.nSlices = 4;
		spec.pSlices = slices;

		auto pRing = EdgemapRing::create(WGBP(EdgemapRing, _.factory = pFactory), spec);
		TEST_ASSERT(pRing != nullptr && pRing->edgemap() != nullptr);

		Edgemap* pBefore = pRing->edgemap().rawPtr();

		RingSlice changed[4] = { slices[0], slices[1], slices[2], slices[3] };
		changed[0].pTint = nullptr;
		changed[2].pTint = pFading;
		changed[3].pTint = pCircle;

		RingSpec second = spec;
		second.pSlices = changed;

		TEST_ASSERT(pRing->update(second));
		pRing->generate();
		TEST_ASSERT(pRing->edgemap().rawPtr() == pBefore);

		auto pFresh = EdgemapRing::create(WGBP(EdgemapRing, _.factory = pFactory), second);
		TEST_ASSERT(pFresh != nullptr);

		bOk = compare(output, "Ring with other Tints", render(pSoft, [&](GfxDevice* p) { pRing->draw(p); }), "updated",
					  render(pSoft, [&](GfxDevice* p) { pFresh->draw(p); }), "created", 0) && bOk;

		check("Ring with other Tints", render(pRef, [&](GfxDevice* p) { pRing->draw(p); }), render(pRef, [&](GfxDevice* p) { p->drawRing(second); }));

		for (auto& slice : changed)
			slice.pTint = nullptr;

		TEST_ASSERT(pRing->update(second));
		pRing->generate();
		TEST_ASSERT(pRing->edgemap().rawPtr() == pBefore && !pRing->edgemap()->hasTints());

		check("Ring without its Tints", render(pRef, [&](GfxDevice* p) { pRing->draw(p); }), render(pRef, [&](GfxDevice* p) { p->drawRing(second); }));
	}

	// A shape without Tints drawn after one whose Tint varies down its rows only, which
	// SoftBackend took for having that Tint too, and crashed (fixed 2026-12-02).

	{
		RingSlice tinted[1] = { { 1.f, Color::White, pFading } };

		RingSpec ring;
		ring.rect = pixels(10, 10, 100, 100);
		ring.nSlices = 1;
		ring.pSlices = tinted;

		RoundedBoxSpec box;
		box.rect = pixels(60, 70, 90, 80);
		box.radius = corners(20, 20, 20, 20);
		box.fillColor = Color(1000, 3000, 4096, 4096);

		auto pRing = EdgemapRing::create(WGBP(EdgemapRing, _.factory = pFactory), ring);
		auto pBox = EdgemapBox::create(WGBP(EdgemapBox, _.factory = pFactory), box);
		TEST_ASSERT(pRing != nullptr && pBox != nullptr);

		auto both = [&](GfxDevice* p) { pRing->draw(p); pBox->draw(p); };

		check("A shape without Tints after one with", render(pSoft, both), render(pRef, both));
	}

	// Boxes.

	struct BoxRect { const char* pName; RectSPX rect; };

	const BoxRect boxRects[2] = { { "Box on pixels", pixels(10, 20, 140, 100) }, { "Box between pixels", pixels(10.3, 20.6, 130.5, 100.25) } };

	for (auto& r : boxRects)
	{
		RoundedBoxSpec spec;
		spec.rect = r.rect;
		spec.radius = corners(24, 10, 30, 0);
		spec.outline = border(3, 5.5, 3, 2);
		spec.fillColor = Color(4096, 3000, 2000, 3500);
		spec.pFillTint = pSlanted;
		spec.outlineColor = Color::White;
		spec.pOutlineTint = pHardEdge;

		auto pBox = EdgemapBox::create(WGBP(EdgemapBox, _.factory = pFactory), spec);
		TEST_ASSERT(pBox != nullptr && pBox->edgemap() != nullptr && pBox->edgemap()->hasTints());
		TEST_ASSERT(pBox->spec().pFillTint == pSlanted && pBox->spec().pOutlineTint == pHardEdge);

		check(r.pName, render(pRef, [&](GfxDevice* p) { pBox->draw(p); }), render(pRef, [&](GfxDevice* p) { p->drawRoundedBox(spec); }));

		Edgemap* pBefore = pBox->edgemap().rawPtr();

		spec.pFillTint = pMix;
		spec.pOutlineTint = nullptr;

		TEST_ASSERT(pBox->update(spec));
		pBox->generate();
		TEST_ASSERT(pBox->edgemap().rawPtr() == pBefore);

		check(r.pName, render(pRef, [&](GfxDevice* p) { pBox->draw(p); }), render(pRef, [&](GfxDevice* p) { p->drawRoundedBox(spec); }));
	}

	return bOk;
}

//____ boxUpdateTest() ________________________________________________________
// An updated box is drawn as if created with the new spec, and keeps its edgemap, with what
// it has written, when only colors change.

bool EdgemapShapeTest::boxUpdateTest(std::ostream& output)
{
	auto pSoft = createSoftDevice();
	auto pFactory = SoftEdgemapFactory::create();

	auto all = boxCases();

	RoundedBoxSpec spec = all[1].spec;				// Box between pixels.

	RoundedBoxSpec reshaped = spec;
	reshaped.radius = corners(25, 4, 12, 0);
	reshaped.outline = border(3, 1, 4, 2);

	RoundedBoxSpec recolored = reshaped;
	recolored.fillColor = Color(300, 2000, 4096, 3000);
	recolored.outlineColor = Color::Yellow;

	auto pBox = EdgemapBox::create(WGBP(EdgemapBox, _.factory = pFactory), spec);
	TEST_ASSERT(pBox != nullptr);

	for (auto* pSpec : { &reshaped, &recolored })
	{
		Edgemap* pBefore = pBox->edgemap();
		const int bandsBefore = pBefore->nbBands();

		TEST_ASSERT(pBox->update(*pSpec));

		auto pFresh = EdgemapBox::create(WGBP(EdgemapBox, _.factory = pFactory), *pSpec);

		auto updated = render(pSoft, [&](GfxDevice* p) { pBox->draw(p); });
		auto fresh = render(pSoft, [&](GfxDevice* p) { pFresh->draw(p); });

		TEST_ASSERT(updated == fresh);
		TEST_ASSERT(pBox->spec().fillColor == pSpec->fillColor);
		TEST_ASSERT(pBox->edgemap().rawPtr() == pBefore);

		if (pSpec == &recolored)
			TEST_ASSERT(pBefore->nbBands() == bandsBefore);
	}

	return true;
}

//____ boxNothingDrawnTest() __________________________________________________
// A box with nothing to draw has no edgemap.

bool EdgemapShapeTest::boxNothingDrawnTest(std::ostream& output)
{
	auto pFactory = SoftEdgemapFactory::create();

	RoundedBoxSpec spec;
	spec.rect = pixels(10, 10, 50, 50);
	spec.radius = corners(5, 5, 5, 5);

	auto pBox = EdgemapBox::create(WGBP(EdgemapBox, _.factory = pFactory), spec);		// No colors.
	TEST_ASSERT(pBox != nullptr && pBox->edgemap() == nullptr && pBox->bounds().isEmpty());

	spec.fillColor = Color::Red;
	TEST_ASSERT(pBox->update(spec));
	pBox->generate();
	TEST_ASSERT(pBox->edgemap() != nullptr && pBox->bounds() == pixels(10, 10, 50, 50));

	spec.rect = {};
	TEST_ASSERT(pBox->update(spec));
	pBox->generate();
	TEST_ASSERT(pBox->edgemap() == nullptr);
	return true;
}

//____ boxDrawnTwiceTest() ____________________________________________________
// One box drawn twice within one canvas update with an update in between draws as two boxes.

bool EdgemapShapeTest::boxDrawnTwiceTest(std::ostream& output)
{
	auto pSoft = createSoftDevice();
	auto pFactory = SoftEdgemapFactory::create();

	auto all = boxCases();

	RoundedBoxSpec first = all[0].spec;
	RoundedBoxSpec second = first;
	second.fillColor = Color::Blue;
	second.radius = corners(40, 5, 40, 5);

	auto pBox = EdgemapBox::create(WGBP(EdgemapBox, _.factory = pFactory), first);

	Edgemap_p pHeld = pBox->edgemap();
	TEST_ASSERT(pBox->update(second));
	TEST_ASSERT(pBox->edgemap() == pHeld);
	pBox->generate();
	TEST_ASSERT(pBox->edgemap() != pHeld);
	pHeld = nullptr;

	auto one = render(pSoft, [&](GfxDevice* p)
	{
		pBox->update(first);
		pBox->draw(p);
		pBox->update(second);
		pBox->draw(p, { 6 * 64, 4 * 64 });
	});

	auto pFirst = EdgemapBox::create(WGBP(EdgemapBox, _.factory = pFactory), first);
	auto pSecond = EdgemapBox::create(WGBP(EdgemapBox, _.factory = pFactory), second);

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

bool EdgemapShapeTest::replaceTest(std::ostream& output)
{
	auto pSoft = createSoftDevice();
	auto pFactory = SoftEdgemapFactory::create();

	const Color background(1000, 2000, 3000, 4096);

	RingSlice slices[2] = { { 0.6f, Color(4096, 0, 0, 2000) }, { 0.2f, Color::Undefined } };

	RingSpec spec;
	spec.rect = pixels(20, 20, 100, 100);
	spec.thickness = 20 * 64;
	spec.nSlices = 2;
	spec.pSlices = slices;

	auto pRing = EdgemapRing::create(WGBP(EdgemapRing, _.factory = pFactory), spec);
	TEST_ASSERT(pRing != nullptr && pRing->edgemap() != nullptr);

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
// CircleSkin and PieMeterSkin given an edgemap factory draw their ring as an edgemap, kept
// between renders, which comes out as close to the ring they draw without one, with
// Device::drawRing(), as a ring made into an edgemap is: no pixel more than 9/16 off, few more
// than 1/16. And a value that changes reaches what is drawn.

bool EdgemapShapeTest::skinsTest(std::ostream& output)
{
	auto pSoft = createSoftDevice();
	auto pFactory = SoftEdgemapFactory::create();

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
		auto make = [&](EdgemapFactory* pEdgemapFactory)
		{
			return CircleSkin::create(WGBP(CircleSkin, _.color = Color(4096, 1500, 300, 4096), _.outlineColor = Color::White, _.outlineThickness = 3,
										   _.edgemapFactory = pEdgemapFactory, _.size = 0.9f, _.thickness = 20));
		};

		auto pByEdgemap = make(pFactory);
		auto pDirect = make(nullptr);

		auto byEdgemap = render(pSoft, [&](GfxDevice* p) { pByEdgemap->_render(p, canvas, 64, State::Default); }, background);
		auto direct = render(pSoft, [&](GfxDevice* p) { pDirect->_render(p, canvas, 64, State::Default); }, background);

		if (!close("CircleSkin", byEdgemap, direct))
			return false;

		// Rendered again it is the same, from the edgemap it kept.

		TEST_ASSERT(render(pSoft, [&](GfxDevice* p) { pByEdgemap->_render(p, canvas, 64, State::Default); }, background) == byEdgemap);
	}

	// PieMeterSkin

	{
		auto make = [&](EdgemapFactory* pEdgemapFactory)
		{
			PieMeterSkin::Blueprint bp;

			bp.backColor = Color(0, 0, 0, 1500);
			bp.emptyColor = Color(300, 300, 300, 4096);
			bp.hubColor = Color(2000, 2000, 2000, 4096);
			bp.hubSize = 0.6f;
			bp.length = 300;
			bp.edgemapFactory = pEdgemapFactory;
			bp.rotation = 30.f;
			bp.slices[0] = { 0.4f, Color::Green, Color::Green };
			bp.slices[1] = { 0.35f, Color::Yellow, Color::Yellow };
			bp.slices[2] = { 0.25f, Color::Red, Color::Red };

			return PieMeterSkin::create(bp);
		};

		auto pByEdgemap = make(pFactory);
		auto pDirect = make(nullptr);

		Pixels previous;

		for (float value : { 0.2f, 0.65f, 1.f })
		{
			auto byEdgemap = render(pSoft, [&](GfxDevice* p) { pByEdgemap->_render(p, canvas, 64, State::Default, value); }, background);
			auto direct = render(pSoft, [&](GfxDevice* p) { pDirect->_render(p, canvas, 64, State::Default, value); }, background);

			if (!close("PieMeterSkin", byEdgemap, direct))
				return false;

			TEST_ASSERT(byEdgemap != previous);
			previous = byEdgemap;
		}
	}

	return true;
}
