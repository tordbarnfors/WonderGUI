#include "rastermapwave.h"

#include <wondergui.h>
#include <wax_device_gen2.h>
#include <wax_softbackend.h>
#include <wax_referencebackend.h>
#include <wax_softsurface.h>
#include <wax_softedgemapfactory.h>
#include <wax_softrastermapfactory.h>
#include <wax_softkernels_default.h>
#include <wax_edgemapwave.h>
#include <wax_rastermapwave.h>

#include <cmath>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

using namespace wg;
using namespace wax;

/*
	RastermapWave, which is to stand in for EdgemapWave.

	- It changes its rastermap only in generate(), and in place only when nothing else holds it,
	  since draws are rendered when the canvas update ends.
	- It draws what EdgemapWave draws from the same samples and settings: with and without
	  outlines, with lines that cross, with any flip, with tints, from any origo and with
	  samples set some at a time. To the level by ReferenceBackend. By SoftBackend, which
	  draws a rastermap and an edgemap with different kernels, within 1 level, and more
	  only where a Tint goes along the wave: there each is within 3 levels of
	  ReferenceBackend, on different sides of it.
*/

namespace
{
	const SizeI c_canvasSize = { 160, 140 };
	const SizeSPX c_waveSize = { 60 * 64, 40 * 64 };
	const int c_nbSamples = 61;

	using Pixels = std::vector<uint8_t>;

	Pixels render(const std::function<void(GfxDevice*)>& draw, bool bReference = false)
	{
		GfxBackend_p pBackend;

		if (bReference)
			pBackend = ReferenceBackend::create();
		else
		{
			auto pSoft = SoftBackend::create();
			addDefaultSoftKernels(pSoft);
			pBackend = pSoft;
		}

		auto pDevice = GfxDeviceGen2::create(pBackend);

		auto pCanvas = SoftSurface::create(WGBP(Surface, _.size = c_canvasSize, _.format = PixelFormat::ARGB_8, _.colorSpace = ColorSpace::Linear, _.canvas = true));

		pDevice->beginRender();
		pDevice->beginCanvasUpdate(pCanvas);
		pDevice->fill(Color(500, 900, 1400, 4096));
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

	bool isDrawn(const Pixels& pixels)
	{
		return pixels != render([](GfxDevice*) {});
	}

	// What both kinds of wave are made from.

	struct WaveSpec
	{
		SizeSPX			size = c_waveSize;
		Color			color = Color(4096, 800, 300, 4096);
		Color			outlineColor = Color(4096, 4096, 4096, 3000);
		spx				topOutline = 2 * 64;
		spx				bottomOutline = 64;
		SampleOrigo		origo = SampleOrigo::Top;
		Tint_p			tint;
		Tint_p			outlineTint;
		GfxFlip			flip = GfxFlip::None;
	};

	EdgemapWave_p makeEdgemapWave(const WaveSpec& spec)
	{
		return EdgemapWave::create(WGBP(EdgemapWave, _.size = spec.size, _.color = spec.color, _.outlineColor = spec.outlineColor,
										_.topOutlineThickness = spec.topOutline, _.bottomOutlineThickness = spec.bottomOutline,
										_.origo = spec.origo, _.tint = spec.tint, _.outlineTint = spec.outlineTint, _.flip = spec.flip,
										_.factory = SoftEdgemapFactory::create()));
	}

	RastermapWave_p makeWave(const WaveSpec& spec)
	{
		return RastermapWave::create(WGBP(RastermapWave, _.size = spec.size, _.color = spec.color, _.outlineColor = spec.outlineColor,
										  _.topOutlineThickness = spec.topOutline, _.bottomOutlineThickness = spec.bottomOutline,
										  _.origo = spec.origo, _.tint = spec.tint, _.outlineTint = spec.outlineTint,
										  _.factory = SoftRastermapFactory::create()));
	}

	RastermapWave_p makeWave(Color color)
	{
		WaveSpec spec;
		spec.color = color;
		return makeWave(spec);
	}

	// Top line a wave of the given frequency, bottom line flat near the bottom.

	template<class Wave>
	void setSamples(Wave* pWave, float frequency)
	{
		std::vector<spx> top(c_nbSamples), bottom(c_nbSamples);
		for (int i = 0; i < c_nbSamples; i++)
		{
			top[i] = spx((14 + 8 * std::sin(i * frequency)) * 64);
			bottom[i] = 34 * 64;
		}
		pWave->setSamples(0, c_nbSamples, top.data(), bottom.data());
	}

	// Lines that cross each other several times, and go outside the wave.

	template<class Wave>
	void setCrossingSamples(Wave* pWave)
	{
		std::vector<spx> top(c_nbSamples), bottom(c_nbSamples);
		for (int i = 0; i < c_nbSamples; i++)
		{
			top[i] = spx((20 + 17 * std::sin(i * 0.31)) * 64);
			bottom[i] = spx((22 - 24 * std::sin(i * 0.17)) * 64);
		}
		pWave->setSamples(0, c_nbSamples, top.data(), bottom.data());
	}

	int worstDifference(const Pixels& a, const Pixels& b)
	{
		int worst = 0;

		for (size_t i = 0; i < a.size(); i++)
			worst = std::max(worst, std::abs(int(a[i]) - int(b[i])));

		return worst;
	}

	// Draws both kinds of wave made from spec and set up by setup, and compares. By
	// ReferenceBackend the two are to be the same to the level, as they are the same figure
	// by definition. By SoftBackend they are drawn by different kernels: within softTolerance
	// of each other, and the rastermap no further from ReferenceBackend than the edgemap is.

	template<class Setup>
	bool same(std::ostream& output, const std::string& what, const WaveSpec& spec, const Setup& setup, int softTolerance = 1)
	{
		const CoordSPX pos = { 20 * 64, 15 * 64 };

		auto pEdgemapWave = makeEdgemapWave(spec);
		auto pWave = makeWave(spec);

		setup(pEdgemapWave.rawPtr());
		setup(pWave.rawPtr());

		auto drawEdgemap = [&](GfxDevice* pDevice) { pEdgemapWave->draw(pDevice, pos); };
		auto drawRastermap = [&](GfxDevice* pDevice) { pWave->draw(pDevice, pos, spec.flip); };

		auto referenceByEdgemap = render(drawEdgemap, true);
		auto referenceByRastermap = render(drawRastermap, true);

		if (!isDrawn(referenceByEdgemap))
		{
			output << what << ": nothing was drawn." << std::endl;
			return false;
		}

		if (!compare(output, what + ", ReferenceBackend", referenceByRastermap, "RastermapWave", referenceByEdgemap, "EdgemapWave", 0))
			return false;

		auto byEdgemap = render(drawEdgemap);
		auto byRastermap = render(drawRastermap);

		if (!compare(output, what + ", SoftBackend", byRastermap, "RastermapWave", byEdgemap, "EdgemapWave", softTolerance))
			return false;

		const int rastermapOff = worstDifference(byRastermap, referenceByRastermap);
		const int edgemapOff = worstDifference(byEdgemap, referenceByEdgemap);

		if (rastermapOff > edgemapOff)
		{
			output << what << ": SoftBackend is " << rastermapOff << " levels from ReferenceBackend with RastermapWave, " << edgemapOff << " with EdgemapWave." << std::endl;
			return false;
		}

		return true;
	}
}

//____ constructor ____________________________________________________________

RastermapWaveTest::RastermapWaveTest()
{
	ADD_TEST(heldRastermapTest);
	ADD_TEST(drawnTwiceTest);
	ADD_TEST(asEdgemapWaveTest);
	ADD_TEST(flipTest);
	ADD_TEST(tintTest);
	ADD_TEST(origoTest);
	ADD_TEST(updateTest);
	ADD_TEST(areaChartTest);
}

RastermapWaveTest::~RastermapWaveTest()
{
}

//____ heldRastermapTest() ____________________________________________________
// Settings reach the rastermap in generate(). It is updated in place when only the wave holds it
// and replaced when held elsewhere or when the size has changed.

bool RastermapWaveTest::heldRastermapTest(std::ostream& output)
{
	const Color red(4096, 0, 0, 4096), blue(0, 0, 4096, 4096), green(0, 4096, 0, 4096);

	auto pWave = makeWave(red);
	setSamples(pWave.rawPtr(), 0.2f);
	pWave->generate();

	// The wave is turned in its rastermap: a row for each column, four edges with outlines,
	// the fill as color 0 and the outline as color 1.

	Rastermap* pFirst = pWave->rastermap().rawPtr();

	TEST_ASSERT(pFirst && pFirst->pixelSize() == SizeI(40, 60) && pFirst->layout() == Rastermap::Layout::Simple);
	TEST_ASSERT(pFirst->rowEdges() == 4 && pFirst->nbSamples() == c_nbSamples && pFirst->nbColors() == 2);
	TEST_ASSERT(pFirst->colors()[0] == red && pFirst->colors()[1] == Color(4096, 4096, 4096, 3000));

	const Rastermap::Band band = pFirst->band(10, 0);
	TEST_ASSERT(band.pColors[0] == 2 && band.pColors[1] == 1 && band.pColors[2] == 2 && band.pColors[3] == 0);

	// In place.

	setSamples(pWave.rawPtr(), 0.3f);
	pWave->generate();
	TEST_ASSERT(pWave->rastermap().rawPtr() == pFirst);

	pWave->setColor(blue);
	TEST_ASSERT(pFirst->colors()[0] == red);								// Not until generate().
	pWave->generate();
	TEST_ASSERT(pWave->rastermap().rawPtr() == pFirst && pFirst->colors()[0] == blue);

	// Held elsewhere, by samples...

	Rastermap_p pHeld = pWave->rastermap();

	setSamples(pWave.rawPtr(), 0.4f);
	pWave->generate();
	TEST_ASSERT(pWave->rastermap() != pHeld);

	// ...and by colors, which the held rastermap keeps.

	pHeld = pWave->rastermap();
	pWave->setColor(green);
	TEST_ASSERT(pWave->rastermap() == pHeld);
	pWave->generate();
	TEST_ASSERT(pWave->rastermap() != pHeld);
	TEST_ASSERT(pHeld->colors()[0] == blue && pWave->rastermap()->colors()[0] == green);

	// Nothing changed, nothing replaced.

	pHeld = pWave->rastermap();
	pWave->generate();
	TEST_ASSERT(pWave->rastermap() == pHeld);
	pHeld = nullptr;

	// A new size takes a new rastermap, also when not held.

	Rastermap* pBefore = pWave->rastermap().rawPtr();
	TEST_ASSERT(pWave->setSize({ 50 * 64, 30 * 64 }));
	TEST_ASSERT(pWave->rastermap().rawPtr() == pBefore);
	pWave->generate();
	TEST_ASSERT(pWave->rastermap().rawPtr() != pBefore && pWave->rastermap()->pixelSize() == SizeI(30, 50) && pWave->size() == SizeSPX(50 * 64, 30 * 64));

	// Without outlines there are two edges and one color.

	WaveSpec plain;
	plain.topOutline = 0;
	plain.bottomOutline = 0;

	auto pPlain = makeWave(plain);
	TEST_ASSERT(pPlain->rastermap()->rowEdges() == 2 && pPlain->rastermap()->nbColors() == 1);
	TEST_ASSERT(pPlain->rastermap()->band(0, 0).pColors[0] == 1 && pPlain->rastermap()->band(0, 0).pColors[1] == 0);

	return true;
}

//____ drawnTwiceTest() _______________________________________________________
// One RastermapWave drawn several times within one canvas update, with other samples and colors
// in between, draws as separate waves. draw() generates, so a color set without generate() is drawn.

bool RastermapWaveTest::drawnTwiceTest(std::ostream& output)
{
	const Color red(4096, 0, 0, 4096), blue(0, 0, 4096, 4096), green(0, 4096, 0, 4096);

	auto one = render([&](GfxDevice* pDevice)
	{
		auto pWave = makeWave(red);
		setSamples(pWave.rawPtr(), 0.2f);
		pWave->generate();
		pWave->draw(pDevice, { 10 * 64, 10 * 64 });

		setSamples(pWave.rawPtr(), 0.45f);
		pWave->setColor(blue);
		pWave->generate();
		pWave->draw(pDevice, { 90 * 64, 10 * 64 });

		pWave->setColor(green);
		pWave->generate();
		pWave->draw(pDevice, { 10 * 64, 80 * 64 });

		pWave->setColor(red);
		pWave->draw(pDevice, { 90 * 64, 80 * 64 });
	});

	auto separate = render([&](GfxDevice* pDevice)
	{
		auto pFirst = makeWave(red);
		setSamples(pFirst.rawPtr(), 0.2f);
		pFirst->generate();
		pFirst->draw(pDevice, { 10 * 64, 10 * 64 });

		auto pSecond = makeWave(blue);
		setSamples(pSecond.rawPtr(), 0.45f);
		pSecond->generate();
		pSecond->draw(pDevice, { 90 * 64, 10 * 64 });

		auto pThird = makeWave(green);
		setSamples(pThird.rawPtr(), 0.45f);
		pThird->generate();
		pThird->draw(pDevice, { 10 * 64, 80 * 64 });

		auto pFourth = makeWave(red);
		setSamples(pFourth.rawPtr(), 0.45f);
		pFourth->draw(pDevice, { 90 * 64, 80 * 64 });
	});

	TEST_ASSERT(isDrawn(one));

	return compare(output, "Drawn several times", one, "one wave", separate, "separate waves", 0);
}

//____ asEdgemapWaveTest() ____________________________________________________
// With outlines of different thickness, with one outline only, without outlines, and with
// lines that cross and go outside the wave.

bool RastermapWaveTest::asEdgemapWaveTest(std::ostream& output)
{
	struct Outlines { spx top, bottom; const char* pName; };

	const Outlines outlines[5] = { { 2 * 64, 64, "outlines" }, { 0, 0, "no outlines" }, { 5 * 64 + 20, 0, "top outline only" }, { 0, 3 * 64, "bottom outline only" }, { 9 * 64, 12 * 64, "thick outlines" } };

	for (const Outlines& o : outlines)
	{
		WaveSpec spec;
		spec.topOutline = o.top;
		spec.bottomOutline = o.bottom;

		if (!same(output, std::string("Wave, ") + o.pName, spec, [](auto* pWave) { setSamples(pWave, 0.2f); }))
			return false;

		if (!same(output, std::string("Crossing lines, ") + o.pName, spec, [](auto* pWave) { setCrossingSamples(pWave); }))
			return false;

		// Flat lines, as fractions and as spx.

		auto flat = [](auto* pWave)
		{
			setSamples(pWave, 0.2f);
			pWave->setFlatTopLine(5, 30, 0.3f);
			pWave->setFlatBottomLine(20, 55, spx(64 * 31 + 20));
		};

		if (!same(output, std::string("Flat lines, ") + o.pName, spec, flat))
			return false;
	}

	// A wave that is not as many pixels as it has spx for.

	WaveSpec odd;
	odd.size = { 57 * 64 + 40, 33 * 64 + 10 };

	return same(output, "Size rounded", odd, [](auto* pWave) { setSamples(pWave, 0.25f); });
}

//____ flipTest() _____________________________________________________________
// Drawn with each flip it is the EdgemapWave made with that flip, with its top-left corner
// where it is drawn. A Tint follows the wave as it is flipped.

bool RastermapWaveTest::flipTest(std::ostream& output)
{
	TEST_ASSERT(RastermapWave::rastermapFlip() == GfxFlip::Rot90FlipX && RastermapWave::rastermapFlip(GfxFlip::Rot90FlipX) == GfxFlip::None);

	for (int tinted = 0; tinted < 2; tinted++)
	{
		for (int i = 0; i < GfxFlip_size; i++)
		{
			WaveSpec spec;
			spec.flip = GfxFlip(i);

			if (tinted)
				spec.tint = Tint::create(Color(4096, 4096, 0, 4096), Color(0, 4096, 4096, 2500), { 0.1f, 0.f }, { 0.9f, 0.6f });

			if (!same(output, std::string(tinted ? "Tinted, " : "") + toString(GfxFlip(i)), spec, [](auto* pWave) { setCrossingSamples(pWave); }))
				return false;
		}
	}

	return true;
}

//____ tintTest() _____________________________________________________________
// Tints of the fill and of the outlines, which are placed in the rectangle of the wave: along
// x, along y, slanted, radial following the rectangle and as a circle, and a mix of two.
// Set when made, set later and cleared.

bool RastermapWaveTest::tintTest(std::ostream& output)
{
	const Color yellow(4096, 4096, 0, 4096), cyan(0, 4096, 4096, 2500), pink(4096, 600, 3000, 4096);

	std::vector<std::pair<const char*, Tint_p>> tints;

	tints.push_back({ "along x", Tint::create(yellow, cyan, { 0.f, 0.f }, { 1.f, 0.f }) });
	tints.push_back({ "along y", Tint::create(yellow, cyan, { 0.f, 0.f }, { 0.f, 1.f }) });
	tints.push_back({ "slanted", Tint::create({ { 0.f, yellow }, { 0.4f, pink }, { 1.f, cyan } }, { 0.2f, 0.1f }, { 0.7f, 0.9f }) });
	tints.push_back({ "radial", Tint::create(WGBP(Tint, _.shape = TintShape::Radial, _.center = { 0.3f, 0.6f }, _.radius = { 0.5f, 0.25f }, _.stops = { { 0.f, yellow }, { 1.f, cyan } })) });
	tints.push_back({ "circle", Tint::create(WGBP(Tint, _.shape = TintShape::Radial, _.center = { 0.7f, 0.4f }, _.radius = { 0.6f, 0.2f }, _.radiusMode = TintRadius::Circle, _.stops = { { 0.f, pink }, { 1.f, cyan } })) });
	tints.push_back({ "mix", Tint::mix(tints[0].second, tints[3].second, 0.4f) });

	for (auto& tint : tints)
	{
		WaveSpec fill;
		fill.tint = tint.second;

		// Along the wave SoftBackend takes the colors of a Tint a little differently for a
		// rastermap and an edgemap, see the top of the file.

		const int tolerance = (tint.second == tints[0].second) ? 5 : 1;

		if (!same(output, std::string("Fill tint ") + tint.first, fill, [](auto* pWave) { setSamples(pWave, 0.2f); }, tolerance))
			return false;

		WaveSpec outline;
		outline.outlineTint = tint.second;
		outline.topOutline = 8 * 64;
		outline.bottomOutline = 6 * 64;

		if (!same(output, std::string("Outline tint ") + tint.first, outline, [](auto* pWave) { setSamples(pWave, 0.2f); }, tolerance))
			return false;
	}

	// Set after the wave was made and generated, then cleared, which gives the color back.

	const Tint_p pLater = tints[2].second;

	auto setLater = [&](auto* pWave)
	{
		setSamples(pWave, 0.2f);
		pWave->generate();
		pWave->setTint(pLater);
		pWave->setOutlineTint(pLater);
	};

	if (!same(output, "Tints set later", WaveSpec(), setLater))
		return false;

	WaveSpec both;
	both.tint = tints[0].second;
	both.outlineTint = tints[1].second;

	auto cleared = [&](auto* pWave)
	{
		setSamples(pWave, 0.2f);
		pWave->generate();
		pWave->clearTint();
		pWave->setOutlineColor(Color(300, 4096, 600, 4096));
	};

	if (!same(output, "Tint cleared", both, cleared))
		return false;

	// And that it is the color again: as a wave that never had the Tint.

	WaveSpec outlineOnly;
	outlineOnly.outlineTint = tints[1].second;

	auto pCleared = makeWave(both);
	cleared(pCleared.rawPtr());

	auto pNever = makeWave(outlineOnly);
	cleared(pNever.rawPtr());

	return compare(output, "Tint cleared, against one without", render([&](GfxDevice* pDevice) { pCleared->draw(pDevice, { 64 * 20, 64 * 15 }); }), "cleared",
				   render([&](GfxDevice* pDevice) { pNever->draw(pDevice, { 64 * 20, 64 * 15 }); }), "never set", 0);
}

//____ origoTest() ____________________________________________________________
// Samples from each origo, as spx and as fractions.

bool RastermapWaveTest::origoTest(std::ostream& output)
{
	const SampleOrigo origos[4] = { SampleOrigo::Top, SampleOrigo::MiddleUp, SampleOrigo::MiddleDown, SampleOrigo::Bottom };

	for (SampleOrigo origo : origos)
	{
		WaveSpec spec;
		spec.origo = origo;

		const bool bMiddle = (origo == SampleOrigo::MiddleUp || origo == SampleOrigo::MiddleDown);

		auto spxSamples = [&](auto* pWave)
		{
			std::vector<spx> top(c_nbSamples), bottom(c_nbSamples);
			for (int i = 0; i < c_nbSamples; i++)
			{
				top[i] = spx((bMiddle ? -6 : 9) * 64 + 5 * 64 * std::sin(i * 0.2));
				bottom[i] = spx((bMiddle ? 12 : 31) * 64 + i * 7);
			}
			pWave->setSamples(0, c_nbSamples, top.data(), bottom.data());
			pWave->setFlatBottomLine(40, 50, spx(bMiddle ? 64 * 15 : 64 * 35));
		};

		if (!same(output, std::string("Spx samples from ") + toString(origo), spec, spxSamples))
			return false;

		auto floatSamples = [&](auto* pWave)
		{
			std::vector<float> top(c_nbSamples), bottom(c_nbSamples);
			for (int i = 0; i < c_nbSamples; i++)
			{
				top[i] = (bMiddle ? -0.35f : 0.21f) + 0.13f * float(std::sin(i * 0.2));
				bottom[i] = (bMiddle ? 0.55f : 0.83f) - i * 0.0017f;
			}
			pWave->setSamples(0, c_nbSamples, top.data(), bottom.data());
			pWave->setFlatTopLine(8, 20, bMiddle ? -0.61f : 0.117f);
		};

		if (!same(output, std::string("Float samples from ") + toString(origo), spec, floatSamples))
			return false;
	}

	return true;
}

//____ updateTest() ___________________________________________________________
// Samples set some at a time, one line at a time, with a generate() in between, and so that
// the lines cross where they did not, come out as when all are set at once. With thick
// outlines, which reach samples that were not set.

bool RastermapWaveTest::updateTest(std::ostream& output)
{
	WaveSpec spec;
	spec.topOutline = 7 * 64;
	spec.bottomOutline = 5 * 64;

	std::vector<spx> top(c_nbSamples), bottom(c_nbSamples), newTop(c_nbSamples), newBottom(c_nbSamples);

	for (int i = 0; i < c_nbSamples; i++)
	{
		top[i] = spx((12 + 6 * std::sin(i * 0.2)) * 64);
		bottom[i] = spx((30 + 3 * std::sin(i * 0.5)) * 64);
		newTop[i] = spx((26 + 12 * std::sin(i * 0.4)) * 64);
		newBottom[i] = spx((14 + 10 * std::cos(i * 0.3)) * 64);
	}

	auto inPortions = [&](auto* pWave)
	{
		pWave->setSamples(0, c_nbSamples, top.data(), bottom.data());
		pWave->generate();

		pWave->setSamples(15, 32, newTop.data() + 15, nullptr);
		pWave->generate();

		pWave->setSamples(25, 50, nullptr, newBottom.data() + 25);
		pWave->generate();

		pWave->setSamples(0, 4, newTop.data(), newBottom.data());
		pWave->setSamples(57, c_nbSamples, newTop.data() + 57, nullptr);
	};

	if (!same(output, "Samples in portions", spec, inPortions))
		return false;

	// The same as a wave that got what those add up to at once.

	std::vector<spx> allTop = top, allBottom = bottom;

	for (int i = 15; i < 32; i++)
		allTop[i] = newTop[i];
	for (int i = 25; i < 50; i++)
		allBottom[i] = newBottom[i];
	for (int i = 0; i < 4; i++)
	{
		allTop[i] = newTop[i];
		allBottom[i] = newBottom[i];
	}
	for (int i = 57; i < c_nbSamples; i++)
		allTop[i] = newTop[i];

	auto pPortions = makeWave(spec);
	inPortions(pPortions.rawPtr());

	auto pAtOnce = makeWave(spec);
	pAtOnce->setSamples(0, c_nbSamples, allTop.data(), allBottom.data());

	if (!compare(output, "In portions, against at once", render([&](GfxDevice* pDevice) { pPortions->draw(pDevice, { 64 * 20, 64 * 15 }); }), "in portions",
				 render([&](GfxDevice* pDevice) { pAtOnce->draw(pDevice, { 64 * 20, 64 * 15 }); }), "at once", 0))
		return false;

	// Samples set to what they are leave nothing to update, and nothing replaced.

	Rastermap_p pHeld = pAtOnce->rastermap();
	pAtOnce->setSamples(0, c_nbSamples, allTop.data(), allBottom.data());
	pAtOnce->setFlatTopLine(3, 3, spx(0));
	pAtOnce->generate();
	TEST_ASSERT(pAtOnce->rastermap() == pHeld);

	return true;
}

//____ areaChartTest() ________________________________________________________
// An AreaChart draws its entries with RastermapWave, flipped as the chart is. It comes out as
// the wave of each entry drawn by an EdgemapWave made with that flip, where the chart has it:
// for each flip, with two entries over parts of the chart, one of them with a Tint.

bool RastermapWaveTest::areaChartTest(std::ostream& output)
{
	const Color background(500, 900, 1400, 4096);

	struct Entry
	{
		float	begin, end;
		Color	color, outlineColor;
		Tint_p	tint;
		pts		topOutline, bottomOutline;
		float	topBase, topSwing, bottomBase, bottomSwing;
	};

	const Entry entries[2] = { { 0.1f, 0.8f, Color(4096, 800, 300, 4096), Color(4096, 4096, 4096, 3000), nullptr, 3, 1, 0.3f, 0.15f, 0.8f, 0.05f },
							   { 0.45f, 1.f, Color(300, 4096, 800, 2500), Color(0, 0, 0, 4096), Tint::create(Color(4096, 4096, 0, 4096), Color(0, 4096, 4096, 2500), { 0.f, 0.f }, { 1.f, 0.6f }), 0, 2, 0.5f, 0.3f, 0.6f, 0.25f } };

	auto pRastermapFactory = SoftRastermapFactory::create();
	auto pEdgemapFactory = SoftEdgemapFactory::create();

	for (int i = 0; i < GfxFlip_size; i++)
	{
		const GfxFlip flip = GfxFlip(i);
		const bool bAxisSwapped = (flip == GfxFlip::Rot90 || flip == GfxFlip::Rot90FlipX || flip == GfxFlip::Rot90FlipY ||
								   flip == GfxFlip::Rot270 || flip == GfxFlip::Rot270FlipX || flip == GfxFlip::Rot270FlipY);

		// The chart is all of the canvas. Before the flip it is this large.

		const SizeSPX canvasSize = { c_canvasSize.w * 64, c_canvasSize.h * 64 };
		const SizeSPX chartSize = bAxisSwapped ? SizeSPX(canvasSize.h, canvasSize.w) : canvasSize;

		// What each entry is to be made from: its part of the chart and a sample for each
		// pixel along it, as many as its wave has, so that the chart has none to work out.

		struct Wave
		{
			RectSPX				rect;
			std::vector<float>	top, bottom;
		};

		Wave waves[2];

		for (int e = 0; e < 2; e++)
		{
			waves[e].rect = wax::Util::align(RectSPX(chartSize.w * entries[e].begin, 0, chartSize.w * (entries[e].end - entries[e].begin), chartSize.h));

			const int nSamples = waves[e].rect.w / 64 + 1;

			for (int s = 0; s < nSamples; s++)
			{
				waves[e].top.push_back(entries[e].topBase + entries[e].topSwing * float(std::sin(s * 0.13 + e)));
				waves[e].bottom.push_back(entries[e].bottomBase + entries[e].bottomSwing * float(std::cos(s * 0.09)));
			}
		}

		// By the chart.

		auto pChart = AreaChart::create(WGBP(AreaChart, _.displayCeiling = 0.f, _.displayFloor = 1.f, _.flip = flip, _.rastermapFactory = pRastermapFactory));

		for (int e = 0; e < 2; e++)
		{
			pChart->entries.pushBack(WGBP(AreaChartEntry, _.bottomOutlineThickness = entries[e].bottomOutline, _.color = entries[e].color, _.outlineColor = entries[e].outlineColor,
										  _.outlineTint = nullptr, _.rangeBegin = entries[e].begin, _.rangeEnd = entries[e].end, _.tint = entries[e].tint,
										  _.topOutlineThickness = entries[e].topOutline));

			pChart->entries.back().setTopSamples(int(waves[e].top.size()), waves[e].top.data());
			pChart->entries.back().setBottomSamples(int(waves[e].bottom.size()), waves[e].bottom.data());
		}

		Pixels byChart(c_canvasSize.w * c_canvasSize.h * 4);

		{
			auto pBackend = SoftBackend::create();
			addDefaultSoftKernels(pBackend);
			auto pDevice = GfxDeviceGen2::create(pBackend);

			auto pCanvas = SoftSurface::create(WGBP(Surface, _.size = c_canvasSize, _.format = PixelFormat::ARGB_8, _.colorSpace = ColorSpace::Linear, _.canvas = true));

			pDevice->beginRender();
			pDevice->beginCanvasUpdate(pCanvas);
			pDevice->fill(background);
			pDevice->endCanvasUpdate();
			pDevice->endRender();

			auto pRoot = RootPanel::create(pCanvas, pDevice);
			pRoot->slot = pChart;
			pRoot->render();
			pRoot->slot = nullptr;

			auto buffer = pCanvas->allocPixelBuffer();
			pCanvas->pushPixels(buffer);
			for (int y = 0; y < c_canvasSize.h; y++)
				std::memcpy(byChart.data() + y * c_canvasSize.w * 4, buffer.pixels + y * buffer.pitch, c_canvasSize.w * 4);
			pCanvas->freePixelBuffer(buffer);
		}

		// By edgemap waves, the last entry first as the chart draws them.

		auto byWaves = render([&](GfxDevice* pDevice)
		{
			for (int e = 1; e >= 0; e--)
			{
				auto pWave = EdgemapWave::create(WGBP(EdgemapWave, _.size = waves[e].rect.size(), _.color = entries[e].color, _.outlineColor = entries[e].outlineColor,
													  _.topOutlineThickness = entries[e].topOutline * 64, _.bottomOutlineThickness = entries[e].bottomOutline * 64,
													  _.tint = entries[e].tint, _.flip = flip, _.factory = pEdgemapFactory));

				const int nSamples = int(waves[e].top.size());

				std::vector<spx> top(nSamples), bottom(nSamples);

				for (int s = 0; s < nSamples; s++)
				{
					top[s] = int(waves[e].top[s] * chartSize.h);
					bottom[s] = int(waves[e].bottom[s] * chartSize.h);
				}

				pWave->setSamples(0, nSamples, top.data(), bottom.data());
				pWave->draw(pDevice, wax::Util::roundToPixels(wax::Util::flipRect(waves[e].rect, flip, chartSize).pos()) * 64);
			}
		});

		TEST_ASSERT(isDrawn(byWaves));

		// A Tint along the wave is taken a little differently for a rastermap, see the top of the file.

		if (!compare(output, std::string("AreaChart, ") + toString(flip), byChart, "the chart", byWaves, "edgemap waves", 5))
			return false;
	}

	return true;
}
