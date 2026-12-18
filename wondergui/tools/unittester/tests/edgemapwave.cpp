#include "edgemapwave.h"

#include <wondergui.h>
#include <wax_device_gen2.h>
#include <wax_softbackend.h>
#include <wax_referencebackend.h>
#include <wax_softsurface.h>
#include <wax_softedgemapfactory.h>
#include <wax_softkernels_default.h>
#include <wax_edgemapfigure.h>
#include <wax_edgemapwave.h>

#include <cmath>
#include <cstring>
#include <functional>
#include <limits>
#include <string>
#include <vector>
#include <algorithm>

using namespace wg;
using namespace wax;

/*
	EdgemapWave.

	- It changes its edgemap only in generate(), and in place only when nothing else holds it,
	  since draws are rendered when the canvas update ends.
	- What it draws is checked by what is known of it without another kind of wave to compare
	  with: a wave without outlines whose lines don't cross is the polygon between its lines, within 2 levels,
	  and one whose lines cross has the upper of them as its first edge at every sample.
	  Flipped it is what it is without flip, turned and mirrored as a blit is. From another
	  origo it is the wave with the same lines given from the top. SoftBackend draws it
	  within 2 levels of ReferenceBackend without Tints. A Tint of the wave is as that Tint on
	  the device over the rectangle of the wave, to 1 level.

	Up to the tag edgemaps-checkpoint-3 there was another class of wave, on what had a column
	where an edgemap has a row, and
	this file had the two draw the same to the level by ReferenceBackend, in every case here.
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

	// What a wave is made from.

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

	EdgemapWave_p makeWave(const WaveSpec& spec)
	{
		return EdgemapWave::create(WGBP(EdgemapWave, _.size = spec.size, _.color = spec.color, _.outlineColor = spec.outlineColor,
										  _.topOutlineThickness = spec.topOutline, _.bottomOutlineThickness = spec.bottomOutline,
										  _.origo = spec.origo, _.tint = spec.tint, _.outlineTint = spec.outlineTint,
										  _.factory = SoftEdgemapFactory::create()));
	}

	EdgemapWave_p makeWave(Color color)
	{
		WaveSpec spec;
		spec.color = color;
		return makeWave(spec);
	}

	// Top line a wave of the given frequency, bottom line flat near the bottom.

	spx waveTop(int i, float frequency) { return spx((14 + 8 * std::sin(i * frequency)) * 64); }
	spx waveBottom(int i) { return 34 * 64; }

	void setSamples(EdgemapWave* pWave, float frequency)
	{
		std::vector<spx> top(c_nbSamples), bottom(c_nbSamples);
		for (int i = 0; i < c_nbSamples; i++)
		{
			top[i] = waveTop(i, frequency);
			bottom[i] = waveBottom(i);
		}
		pWave->setSamples(0, c_nbSamples, top.data(), bottom.data());
	}

	// Lines that cross each other several times, and go outside the wave.

	spx crossingTop(int i) { return spx((20 + 17 * std::sin(i * 0.31)) * 64); }
	spx crossingBottom(int i) { return spx((22 - 24 * std::sin(i * 0.17)) * 64); }

	void setCrossingSamples(EdgemapWave* pWave)
	{
		std::vector<spx> top(c_nbSamples), bottom(c_nbSamples);
		for (int i = 0; i < c_nbSamples; i++)
		{
			top[i] = crossingTop(i);
			bottom[i] = crossingBottom(i);
		}
		pWave->setSamples(0, c_nbSamples, top.data(), bottom.data());
	}

	// Draws the wave made from spec and set up by setup, with the flip of spec, and checks
	// what holds for every wave: that something is drawn, that SoftBackend draws it within
	// softTolerance of ReferenceBackend, and that flipped it is what it is without flip,
	// turned and mirrored as a blit of that is.

	template<class Setup>
	bool sound(std::ostream& output, const std::string& what, const WaveSpec& spec, const Setup& setup, int softTolerance = 2)
	{
		const CoordSPX pos = { 20 * 64, 15 * 64 };

		auto pWave = makeWave(spec);
		setup(pWave.rawPtr());

		auto draw = [&](GfxDevice* pDevice) { pWave->draw(pDevice, pos, spec.flip); };

		auto reference = render(draw, true);

		if (!isDrawn(reference))
		{
			output << what << ": nothing was drawn." << std::endl;
			return false;
		}

		if (!compare(output, what, render(draw), "SoftBackend", reference, "ReferenceBackend", softTolerance))
			return false;

		if (spec.flip == GfxFlip::None)
			return true;

		auto plain = render([&](GfxDevice* pDevice) { pWave->draw(pDevice, pos); }, true);

		const SizeI size = pWave->size() / 64;

		auto pSurface = SoftSurface::create(WGBP(Surface, _.size = size, _.format = PixelFormat::ARGB_8, _.colorSpace = ColorSpace::Linear),
											plain.data() + (pos.y / 64 * c_canvasSize.w + pos.x / 64) * 4, PixelFormat::ARGB_8, c_canvasSize.w * 4);

		auto blitted = render([&](GfxDevice* pDevice)
		{
			pDevice->setBlendMode(BlendMode::Replace);
			pDevice->setBlitSource(pSurface);
			pDevice->flipBlit(pos, spec.flip);
		}, true);

		return compare(output, what + ", ReferenceBackend", reference, "flipped", blitted, "a flipped blit of it without flip", 0);
	}

	// A Tint of a wave is placed in its rectangle, so the wave is what it is in white with that
	// Tint as the tint of the device, over its rectangle. Both by SoftBackend, which takes
	// the colors of a Tint the same way for both.

	bool asDeviceTint(std::ostream& output, const std::string& what, Tint* pTint, bool bOutline)
	{
		const CoordSPX pos = { 20 * 64, 15 * 64 };

		WaveSpec tinted, white;

		if (bOutline)
		{
			tinted.color = white.color = Color::Transparent;
			tinted.topOutline = white.topOutline = 8 * 64;
			tinted.bottomOutline = white.bottomOutline = 6 * 64;
			tinted.outlineTint = pTint;
			white.outlineColor = Color::White;
		}
		else
		{
			tinted.topOutline = white.topOutline = 0;
			tinted.bottomOutline = white.bottomOutline = 0;
			tinted.tint = pTint;
			white.color = Color::White;
		}

		auto pTinted = makeWave(tinted), pWhite = makeWave(white);

		setSamples(pTinted, 0.2f);
		setSamples(pWhite, 0.2f);

		auto byTint = render([&](GfxDevice* pDevice) { pTinted->draw(pDevice, pos); });

		auto byDeviceTint = render([&](GfxDevice* pDevice)
		{
			pDevice->setTint({ pos, c_waveSize }, pTint);
			pWhite->draw(pDevice, pos);
			pDevice->clearTint();
		});

		if (!isDrawn(byTint))
		{
			output << what << ": nothing was drawn." << std::endl;
			return false;
		}

		return compare(output, what, byTint, "its Tint", byDeviceTint, "the tint of the device", 1);
	}

	// Whether two waves draw the same, to the level.

	bool sameWaves(std::ostream& output, const std::string& what, EdgemapWave* pWave, const char* pName, EdgemapWave* pOther, const char* pOtherName)
	{
		const CoordSPX pos = { 20 * 64, 15 * 64 };

		auto drawn = render([&](GfxDevice* pDevice) { pWave->draw(pDevice, pos); });

		if (!isDrawn(drawn))
		{
			output << what << ": nothing was drawn." << std::endl;
			return false;
		}

		return compare(output, what, drawn, pName, render([&](GfxDevice* pDevice) { pOther->draw(pDevice, pos); }), pOtherName, 0);
	}
}

//____ constructor ____________________________________________________________

EdgemapWaveTest::EdgemapWaveTest()
{
	ADD_TEST(heldEdgemapTest);
	ADD_TEST(drawnTwiceTest);
	ADD_TEST(linesTest);
	ADD_TEST(flipTest);
	ADD_TEST(tintTest);
	ADD_TEST(origoTest);
	ADD_TEST(outsideTest);
	ADD_TEST(updateTest);
	ADD_TEST(areaChartTest);
}

EdgemapWaveTest::~EdgemapWaveTest()
{
}

//____ heldEdgemapTest() ____________________________________________________
// Settings reach the edgemap in generate(). It is updated in place when only the wave holds it
// and replaced when held elsewhere or when the size has changed.

bool EdgemapWaveTest::heldEdgemapTest(std::ostream& output)
{
	const Color red(4096, 0, 0, 4096), blue(0, 0, 4096, 4096), green(0, 4096, 0, 4096);

	auto pWave = makeWave(red);
	setSamples(pWave.rawPtr(), 0.2f);
	pWave->generate();

	// The wave is turned in its edgemap: a row for each column, four edges with outlines,
	// the fill as color 0 and the outline as color 1.

	Edgemap* pFirst = pWave->edgemap().rawPtr();

	TEST_ASSERT(pFirst && pFirst->pixelSize() == SizeI(40, 60) && pFirst->layout() == Edgemap::Layout::Simple);
	TEST_ASSERT(pFirst->rowEdges() == 4 && pFirst->nbSamples() == c_nbSamples && pFirst->nbColors() == 2);
	TEST_ASSERT(pFirst->colors()[0] == red && pFirst->colors()[1] == Color(4096, 4096, 4096, 3000));

	const Edgemap::Band band = pFirst->band(10, 0);
	TEST_ASSERT(band.pColors[0] == 2 && band.pColors[1] == 1 && band.pColors[2] == 2 && band.pColors[3] == 0);

	// In place.

	setSamples(pWave.rawPtr(), 0.3f);
	pWave->generate();
	TEST_ASSERT(pWave->edgemap().rawPtr() == pFirst);

	pWave->setColor(blue);
	TEST_ASSERT(pFirst->colors()[0] == red);								// Not until generate().
	pWave->generate();
	TEST_ASSERT(pWave->edgemap().rawPtr() == pFirst && pFirst->colors()[0] == blue);

	// Held elsewhere, by samples...

	Edgemap_p pHeld = pWave->edgemap();

	setSamples(pWave.rawPtr(), 0.4f);
	pWave->generate();
	TEST_ASSERT(pWave->edgemap() != pHeld);

	// ...and by colors, which the held edgemap keeps.

	pHeld = pWave->edgemap();
	pWave->setColor(green);
	TEST_ASSERT(pWave->edgemap() == pHeld);
	pWave->generate();
	TEST_ASSERT(pWave->edgemap() != pHeld);
	TEST_ASSERT(pHeld->colors()[0] == blue && pWave->edgemap()->colors()[0] == green);

	// Nothing changed, nothing replaced.

	pHeld = pWave->edgemap();
	pWave->generate();
	TEST_ASSERT(pWave->edgemap() == pHeld);
	pHeld = nullptr;

	// A new size takes a new edgemap, also when not held.

	Edgemap* pBefore = pWave->edgemap().rawPtr();
	TEST_ASSERT(pWave->setSize({ 50 * 64, 30 * 64 }));
	TEST_ASSERT(pWave->edgemap().rawPtr() == pBefore);
	pWave->generate();
	TEST_ASSERT(pWave->edgemap().rawPtr() != pBefore && pWave->edgemap()->pixelSize() == SizeI(30, 50) && pWave->size() == SizeSPX(50 * 64, 30 * 64));

	// Without outlines there are two edges and one color.

	WaveSpec plain;
	plain.topOutline = 0;
	plain.bottomOutline = 0;

	auto pPlain = makeWave(plain);
	TEST_ASSERT(pPlain->edgemap()->rowEdges() == 2 && pPlain->edgemap()->nbColors() == 1);
	TEST_ASSERT(pPlain->edgemap()->band(0, 0).pColors[0] == 1 && pPlain->edgemap()->band(0, 0).pColors[1] == 0);

	return true;
}

//____ drawnTwiceTest() _______________________________________________________
// One EdgemapWave drawn several times within one canvas update, with other samples and colors
// in between, draws as separate waves. draw() generates, so a color set without generate() is drawn.

bool EdgemapWaveTest::drawnTwiceTest(std::ostream& output)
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

//____ linesTest() ____________________________________________________________
// With outlines of different thickness, with one outline only, without outlines, and with
// lines that cross and go outside the wave. Without outlines the wave is the polygon between
// its lines, and where they cross the upper one is its first edge at every sample.

bool EdgemapWaveTest::linesTest(std::ostream& output)
{
	struct Outlines { spx top, bottom; const char* pName; };

	const Outlines outlines[5] = { { 2 * 64, 64, "outlines" }, { 0, 0, "no outlines" }, { 5 * 64 + 20, 0, "top outline only" }, { 0, 3 * 64, "bottom outline only" }, { 9 * 64, 12 * 64, "thick outlines" } };

	for (const Outlines& o : outlines)
	{
		WaveSpec spec;
		spec.topOutline = o.top;
		spec.bottomOutline = o.bottom;

		if (!sound(output, std::string("Wave, ") + o.pName, spec, [](EdgemapWave* pWave) { setSamples(pWave, 0.2f); }))
			return false;

		if (!sound(output, std::string("Crossing lines, ") + o.pName, spec, [](EdgemapWave* pWave) { setCrossingSamples(pWave); }))
			return false;

		// Flat lines, as fractions and as spx.

		auto flat = [](EdgemapWave* pWave)
		{
			setSamples(pWave, 0.2f);
			pWave->setFlatTopLine(5, 30, 0.3f);
			pWave->setFlatBottomLine(20, 55, spx(64 * 31 + 20));
		};

		if (!sound(output, std::string("Flat lines, ") + o.pName, spec, flat))
			return false;
	}

	// A wave that is not as many pixels as it has spx for.

	WaveSpec odd;
	odd.size = { 57 * 64 + 40, 33 * 64 + 10 };

	if (!sound(output, "Size rounded", odd, [](EdgemapWave* pWave) { setSamples(pWave, 0.25f); }))
		return false;

	WaveSpec bare;
	bare.topOutline = 0;
	bare.bottomOutline = 0;

	const CoordSPX pos = { 20 * 64, 15 * 64 };

	// The polygon between the lines, made into an edgemap by EdgemapFigure, which has
	// its edges go through rows where the wave has them go through columns.

	{
		auto pWave = makeWave(bare);
		setSamples(pWave, 0.2f);

		std::vector<CoordSPX> points;

		for (int i = 0; i < c_nbSamples; i++)
			points.push_back({ i * 64, waveTop(i, 0.2f) });

		for (int i = c_nbSamples - 1; i >= 0; i--)
			points.push_back({ i * 64, waveBottom(i) });

		auto pFigure = EdgemapFigure::create(WGBP(EdgemapFigure, _.factory = SoftEdgemapFactory::create(), _.tolerance = 1));
		pFigure->addPolygon(int(points.size()), points.data(), bare.color);

		auto byWave = render([&](GfxDevice* pDevice) { pWave->draw(pDevice, pos); }, true);
		auto byFigure = render([&](GfxDevice* pDevice) { pFigure->draw(pDevice, pos); }, true);

		TEST_ASSERT(isDrawn(byWave));

		if (!compare(output, "Wave without outlines", byWave, "the wave", byFigure, "the polygon between its lines", 2))
			return false;
	}

	// The edges of a wave whose lines cross.

	{
		auto pWave = makeWave(bare);
		setCrossingSamples(pWave);
		pWave->generate();

		auto pMap = pWave->edgemap();

		TEST_ASSERT(pMap != nullptr && pMap->layout() == Edgemap::Layout::Simple && pMap->rowEdges() == 2 && pMap->nbSamples() == c_nbSamples);

		for (int i = 0; i < c_nbSamples; i++)
		{
			const spx top = crossingTop(i), bottom = crossingBottom(i);

			if (pMap->samples(i)[0] != std::min(top, bottom) || pMap->samples(i)[1] != std::max(top, bottom))
			{
				output << "Crossing lines: the edges at sample " << i << " are at " << pMap->samples(i)[0] << " and " << pMap->samples(i)[1]
					   << ", where the lines are at " << top << " and " << bottom << "." << std::endl;
				return false;
			}
		}
	}

	return true;
}

//____ flipTest() _____________________________________________________________
// Drawn with each flip it is what it is without flip, turned and mirrored as a blit is, with
// its top-left corner where it is drawn. A Tint follows the wave as it is flipped.

bool EdgemapWaveTest::flipTest(std::ostream& output)
{
	TEST_ASSERT(EdgemapWave::edgemapFlip() == GfxFlip::Rot90FlipX && EdgemapWave::edgemapFlip(GfxFlip::Rot90FlipX) == GfxFlip::None);

	for (int tinted = 0; tinted < 2; tinted++)
	{
		for (int i = 0; i < GfxFlip_size; i++)
		{
			WaveSpec spec;
			spec.flip = GfxFlip(i);

			if (tinted)
				spec.tint = Tint::create(Color(4096, 4096, 0, 4096), Color(0, 4096, 4096, 2500), { 0.1f, 0.f }, { 0.9f, 0.6f });

			if (!sound(output, std::string(tinted ? "Tinted, " : "") + toString(GfxFlip(i)), spec, [](EdgemapWave* pWave) { setCrossingSamples(pWave); }, tinted ? 3 : 2))
				return false;
		}
	}

	return true;
}

//____ tintTest() _____________________________________________________________
// Tints of the fill and of the outlines, which are placed in the rectangle of the wave: along
// x, along y, slanted, radial following the rectangle and as a circle, and a mix of two. Each
// is as the wave in white drawn with that Tint on the device, over its rectangle.
// Set when made, set later and cleared.

bool EdgemapWaveTest::tintTest(std::ostream& output)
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

		// SoftBackend takes the colors of a Tint from a table, which has it up to 8 levels
		// from ReferenceBackend where a radial one changes fast.

		const int tolerance = 8;

		if (!sound(output, std::string("Fill tint ") + tint.first, fill, [](EdgemapWave* pWave) { setSamples(pWave, 0.2f); }, tolerance))
			return false;

		WaveSpec outline;
		outline.outlineTint = tint.second;
		outline.topOutline = 8 * 64;
		outline.bottomOutline = 6 * 64;

		if (!sound(output, std::string("Outline tint ") + tint.first, outline, [](EdgemapWave* pWave) { setSamples(pWave, 0.2f); }, tolerance))
			return false;

		if (!asDeviceTint(output, std::string("Fill tint ") + tint.first + ", as a tint of the device", tint.second, false))
			return false;

		if (!asDeviceTint(output, std::string("Outline tint ") + tint.first + ", as a tint of the device", tint.second, true))
			return false;
	}

	// Set after the wave was made and generated, then cleared, which gives the color back.

	const Tint_p pLater = tints[2].second;

	auto setLater = [&](EdgemapWave* pWave)
	{
		setSamples(pWave, 0.2f);
		pWave->generate();
		pWave->setTint(pLater);
		pWave->setOutlineTint(pLater);
	};

	if (!sound(output, "Tints set later", WaveSpec(), setLater, 4))
		return false;

	WaveSpec both;
	both.tint = tints[0].second;
	both.outlineTint = tints[1].second;

	auto cleared = [&](EdgemapWave* pWave)
	{
		setSamples(pWave, 0.2f);
		pWave->generate();
		pWave->clearTint();
		pWave->setOutlineColor(Color(300, 4096, 600, 4096));
	};

	if (!sound(output, "Tint cleared", both, cleared, 4))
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
// Samples from each origo, as spx and as fractions: the wave is the one with the same lines
// given from the top.

bool EdgemapWaveTest::origoTest(std::ostream& output)
{
	const SampleOrigo origos[4] = { SampleOrigo::Top, SampleOrigo::MiddleUp, SampleOrigo::MiddleDown, SampleOrigo::Bottom };

	const spx height = c_waveSize.h;

	for (SampleOrigo origo : origos)
	{
		WaveSpec spec;
		spec.origo = origo;

		const bool bMiddle = (origo == SampleOrigo::MiddleUp || origo == SampleOrigo::MiddleDown);

		// Where a sample from this origo is from the top. A fraction is of the height, or of
		// half of it from the middle.

		auto fromTop = [&](spx sample) -> spx
		{
			switch (origo)
			{
				case SampleOrigo::MiddleUp:		return height / 2 - sample;
				case SampleOrigo::MiddleDown:	return height / 2 + sample;
				case SampleOrigo::Bottom:		return height - sample;
				default:						return sample;
			}
		};

		auto fractionFromTop = [&](float sample) -> spx
		{
			switch (origo)
			{
				case SampleOrigo::MiddleUp:		return spx(sample * -(height / 2) + height / 2);
				case SampleOrigo::MiddleDown:	return spx(sample * (height / 2) + height / 2);
				case SampleOrigo::Bottom:		return spx(sample * -height + height);
				default:						return spx(sample * height);
			}
		};

		{
			std::vector<spx> top(c_nbSamples), bottom(c_nbSamples), topFromTop(c_nbSamples), bottomFromTop(c_nbSamples);
			for (int i = 0; i < c_nbSamples; i++)
			{
				top[i] = spx((bMiddle ? -6 : 9) * 64 + 5 * 64 * std::sin(i * 0.2));
				bottom[i] = spx((bMiddle ? 12 : 31) * 64 + i * 7);
				topFromTop[i] = fromTop(top[i]);
				bottomFromTop[i] = fromTop(bottom[i]);
			}

			const spx flat = spx(bMiddle ? 64 * 15 : 64 * 35);

			auto pWave = makeWave(spec);
			pWave->setSamples(0, c_nbSamples, top.data(), bottom.data());
			pWave->setFlatBottomLine(40, 50, flat);

			auto pFromTop = makeWave(WaveSpec());
			pFromTop->setSamples(0, c_nbSamples, topFromTop.data(), bottomFromTop.data());
			pFromTop->setFlatBottomLine(40, 50, fromTop(flat));

			if (!sameWaves(output, std::string("Spx samples from ") + toString(origo), pWave, "from that origo", pFromTop, "from the top"))
				return false;
		}

		{
			std::vector<float> top(c_nbSamples), bottom(c_nbSamples);
			std::vector<spx> topFromTop(c_nbSamples), bottomFromTop(c_nbSamples);
			for (int i = 0; i < c_nbSamples; i++)
			{
				top[i] = (bMiddle ? -0.35f : 0.21f) + 0.13f * float(std::sin(i * 0.2));
				bottom[i] = (bMiddle ? 0.55f : 0.83f) - i * 0.0017f;
				topFromTop[i] = fractionFromTop(top[i]);
				bottomFromTop[i] = fractionFromTop(bottom[i]);
			}

			const float flat = bMiddle ? -0.61f : 0.117f;

			auto pWave = makeWave(spec);
			pWave->setSamples(0, c_nbSamples, top.data(), bottom.data());
			pWave->setFlatTopLine(8, 20, flat);

			auto pFromTop = makeWave(WaveSpec());
			pFromTop->setSamples(0, c_nbSamples, topFromTop.data(), bottomFromTop.data());
			pFromTop->setFlatTopLine(8, 20, fractionFromTop(flat));

			if (!sameWaves(output, std::string("Float samples from ") + toString(origo), pWave, "from that origo", pFromTop, "from the top"))
				return false;
		}
	}

	return true;
}

//____ outsideTest() __________________________________________________________
// Samples can be any distance outside the wave: all of those, and those that are infinite,
// look the same as samples far outside do. NaN is 0.

bool EdgemapWaveTest::outsideTest(std::ostream& output)
{
	const float inf = std::numeric_limits<float>::infinity();
	const float nan = std::numeric_limits<float>::quiet_NaN();
	const spx intMax = std::numeric_limits<spx>::max();
	const spx intMin = std::numeric_limits<spx>::min();

	// Far enough for a line from there to pass the wave within a fraction of a pixel.

	const float far = float(Edgemap::maxSamplePosition()) / c_waveSize.h;

	for (SampleOrigo origo : { SampleOrigo::Top, SampleOrigo::MiddleUp, SampleOrigo::MiddleDown, SampleOrigo::Bottom })
	{
		for (spx outline : { 0, 64, 10 * 64 })
		{
			WaveSpec spec;
			spec.origo = origo;
			spec.topOutline = outline;
			spec.bottomOutline = outline;

			std::vector<float>	given(c_nbSamples), expected(c_nbSamples);
			std::vector<spx>	givenSpx(c_nbSamples), expectedSpx(c_nbSamples);

			for (int i = 0; i < c_nbSamples; i++)
			{
				const float sample = 0.3f + 0.1f * float(std::sin(i * 0.2));
				const int kind = (i / 5) % 5;

				given[i] = kind == 1 ? inf : kind == 2 ? -inf : kind == 3 ? nan : sample;
				expected[i] = kind == 1 ? far : kind == 2 ? -far : kind == 3 ? 0.f : sample;

				givenSpx[i] = kind == 1 ? intMax : kind == 2 ? intMin : spx(sample * 64 * 20);
				expectedSpx[i] = kind == 1 ? Edgemap::maxSamplePosition() : kind == 2 ? -Edgemap::maxSamplePosition() : spx(sample * 64 * 20);
			}

			const std::string what = "Origo " + std::to_string(int(origo)) + ", outline " + std::to_string(outline / 64);

			auto pGiven = makeWave(spec);
			pGiven->setSamples(0, c_nbSamples, given.data(), nullptr);
			pGiven->setFlatBottomLine(0, c_nbSamples, inf);

			auto pExpected = makeWave(spec);
			pExpected->setSamples(0, c_nbSamples, expected.data(), nullptr);
			pExpected->setFlatBottomLine(0, c_nbSamples, far);

			if (!sameWaves(output, what + ", fractions", pGiven, "infinite", pExpected, "far outside"))
				return false;

			auto pGivenSpx = makeWave(spec);
			pGivenSpx->setSamples(0, c_nbSamples, givenSpx.data(), nullptr);
			pGivenSpx->setFlatBottomLine(0, c_nbSamples, intMax);

			auto pExpectedSpx = makeWave(spec);
			pExpectedSpx->setSamples(0, c_nbSamples, expectedSpx.data(), nullptr);
			pExpectedSpx->setFlatBottomLine(0, c_nbSamples, Edgemap::maxSamplePosition());

			if (!sameWaves(output, what + ", spx", pGivenSpx, "as far as it gets", pExpectedSpx, "far outside"))
				return false;
		}
	}

	return true;
}

//____ updateTest() ___________________________________________________________
// Samples set some at a time, one line at a time, with a generate() in between, and so that
// the lines cross where they did not, come out as when all are set at once. With thick
// outlines, which reach samples that were not set.

bool EdgemapWaveTest::updateTest(std::ostream& output)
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

	auto inPortions = [&](EdgemapWave* pWave)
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

	if (!sound(output, "Samples in portions", spec, inPortions))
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

	Edgemap_p pHeld = pAtOnce->edgemap();
	pAtOnce->setSamples(0, c_nbSamples, allTop.data(), allBottom.data());
	pAtOnce->setFlatTopLine(3, 3, spx(0));
	pAtOnce->generate();
	TEST_ASSERT(pAtOnce->edgemap() == pHeld);

	return true;
}

//____ areaChartTest() ________________________________________________________
// An AreaChart draws its entries with EdgemapWave, flipped as the chart is. It comes out as
// the wave of each entry drawn by an EdgemapWave of the test with that flip, where the chart has it:
// for each flip, with two entries over parts of the chart, one of them with a Tint.

bool EdgemapWaveTest::areaChartTest(std::ostream& output)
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

		auto pChart = AreaChart::create(WGBP(AreaChart, _.displayCeiling = 0.f, _.displayFloor = 1.f, _.flip = flip, _.edgemapFactory = pEdgemapFactory));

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

		// By waves, the last entry first as the chart draws them.

		auto byWaves = render([&](GfxDevice* pDevice)
		{
			for (int e = 1; e >= 0; e--)
			{
				auto pWave = EdgemapWave::create(WGBP(EdgemapWave, _.size = waves[e].rect.size(), _.color = entries[e].color, _.outlineColor = entries[e].outlineColor,
														_.topOutlineThickness = entries[e].topOutline * 64, _.bottomOutlineThickness = entries[e].bottomOutline * 64,
														_.tint = entries[e].tint, _.factory = pEdgemapFactory));

				const int nSamples = int(waves[e].top.size());

				std::vector<spx> top(nSamples), bottom(nSamples);

				for (int s = 0; s < nSamples; s++)
				{
					top[s] = int(waves[e].top[s] * chartSize.h);
					bottom[s] = int(waves[e].bottom[s] * chartSize.h);
				}

				pWave->setSamples(0, nSamples, top.data(), bottom.data());
				pWave->draw(pDevice, wax::Util::roundToPixels(wax::Util::flipRect(waves[e].rect, flip, chartSize).pos()) * 64, flip);
			}
		});

		TEST_ASSERT(isDrawn(byWaves));

		if (!compare(output, std::string("AreaChart, ") + toString(flip), byChart, "the chart", byWaves, "waves", 0))
			return false;
	}

	return true;
}
