
#include "rastermap.h"

#include <wondergui.h>
#include <wax_device_gen2.h>
#include <wax_softbackend.h>
#include <wax_linearbackend.h>
#include <wax_referencebackend.h>
#include <wax_softsurface.h>
#include <wax_softkernels_default.h>
#include <wax_rastermap.h>
#include <wax_rastermappolyline.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <vector>

using namespace wg;
using namespace wax;

/*
	Rastermaps, and polylines made into them by RastermapPolyline.

	- What RastermapPolyline makes is compared to what the polyline covers, worked out here by
	  taking many points of each pixel and seeing if they are within half the thickness of
	  the polyline. That is what a polyline with round caps covers, as long as no join is
	  closer to an end than half the thickness.
	- SoftBackend, LinearBackend and ReferenceBackend are compared to each other drawing the
	  same rastermaps.

	Canvases are ARGB_8 in linear color space, so a pixel of an opaque white figure on black
	is 255 times what the figure covers of it.
*/

namespace
{
	const SizeI c_canvasSize = { 128, 128 };

	enum class TestBackend
	{
		Soft,
		Linear,
		Reference
	};

	using Scene = std::function<void(GfxDevice* pDevice)>;
	using Pixels = std::vector<uint8_t>;

	//____ render() ___________________________________________________________
	// Renders a scene on a canvas filled with background. LinearBackend renders in two
	// update rectangles.

	Pixels render(TestBackend backend, Color background, const Scene& scene)
	{
		Pixels pixels(c_canvasSize.w * c_canvasSize.h * 4, 0);

		if (backend == TestBackend::Linear)
		{
			std::vector<uint8_t> buffer(c_canvasSize.w * c_canvasSize.h * 4 * 2);

			auto pBackend = LinearBackend::create(
				[&](CanvasRef ref, int bytes)
				{
					return (void*)buffer.data();
				},
				[&](CanvasRef ref, int nSegments, const LinearBackend::Segment* pSegments)
				{
					for (int i = 0; i < nSegments; i++)
					{
						auto& seg = pSegments[i];
						for (int y = 0; y < seg.rect.h; y++)
							std::memcpy(pixels.data() + ((seg.rect.y + y) * c_canvasSize.w + seg.rect.x) * 4, seg.pBuffer + y * seg.pitch, seg.rect.w * 4);
					}
				});

			addDefaultSoftKernels(pBackend);
			pBackend->defineCanvas(CanvasRef::Default, c_canvasSize * 64, PixelFormat::ARGB_8, 64, ColorSpace::Linear);

			auto pDevice = GfxDeviceGen2::create(pBackend);

			RectSPX updateRects[2] = { { 0, 0, c_canvasSize.w * 64, 64 * 51 }, { 0, 64 * 51, c_canvasSize.w * 64, (c_canvasSize.h - 51) * 64 } };

			pDevice->beginRender();
			pDevice->beginCanvasUpdate(CanvasRef::Default, 2, updateRects);
			pDevice->setBlendMode(BlendMode::Replace);
			pDevice->fill(background);
			pDevice->setBlendMode(BlendMode::Blend);
			scene(pDevice);
			pDevice->endCanvasUpdate();
			pDevice->endRender();
			return pixels;
		}

		GfxBackend_p pBackend;

		if (backend == TestBackend::Soft)
		{
			auto pSoft = SoftBackend::create();
			addDefaultSoftKernels(pSoft);
			pBackend = pSoft;
		}
		else
			pBackend = ReferenceBackend::create();

		auto pDevice = GfxDeviceGen2::create(pBackend);
		auto pCanvas = SoftSurface::create(WGBP(Surface, _.size = c_canvasSize, _.format = PixelFormat::ARGB_8, _.colorSpace = ColorSpace::Linear, _.canvas = true));

		pDevice->beginRender();
		pDevice->beginCanvasUpdate(pCanvas);
		pDevice->setBlendMode(BlendMode::Replace);
		pDevice->fill(background);
		pDevice->setBlendMode(BlendMode::Blend);
		scene(pDevice);
		pDevice->endCanvasUpdate();
		pDevice->endRender();

		auto buffer = pCanvas->allocPixelBuffer();
		pCanvas->pushPixels(buffer);

		for (int y = 0; y < c_canvasSize.h; y++)
			std::memcpy(pixels.data() + y * c_canvasSize.w * 4, buffer.pixels + y * buffer.pitch, c_canvasSize.w * 4);

		pCanvas->freePixelBuffer(buffer);
		return pixels;
	}

	//____ compare() __________________________________________________________
	// Largest difference in any channel must be within tolerance. Returns the largest found.

	bool compare(std::ostream& output, const char* pWhat, const Pixels& a, const char* pNameA, const Pixels& b, const char* pNameB, int tolerance)
	{
		for (size_t i = 0; i < a.size(); i++)
		{
			if (std::abs(int(a[i]) - int(b[i])) > tolerance)
			{
				int pixel = int(i / 4);
				output << pWhat << ": pixel " << pixel % c_canvasSize.w << "," << pixel / c_canvasSize.w << " channel " << i % 4 << " (BGRA) is "
					   << int(a[i]) << " with " << pNameA << ", " << int(b[i]) << " with " << pNameB << "." << std::endl;
				return false;
			}
		}
		return true;
	}

	//____ Polylines __________________________________________________________

	struct TestLine
	{
		std::vector<double>	coords;				// x, y in pixels.
		double				thickness;
	};

	std::vector<CoordSPX> pointsOf(const TestLine& line)
	{
		std::vector<CoordSPX> points;

		for (size_t i = 0; i + 1 < line.coords.size(); i += 2)
			points.push_back({ spx(std::lround(line.coords[i] * 64)), spx(std::lround(line.coords[i + 1] * 64)) });

		return points;
	}

	RastermapPolyline_p makePolyline(const TestLine& line, Color color, spx tolerance, LineCaps caps = LineCap::Round)
	{
		auto pPolyline = RastermapPolyline::create(WGBP(RastermapPolyline, _.caps = caps, _.color = color,
														_.thickness = spx(std::lround(line.thickness * 64)), _.tolerance = tolerance));

		auto points = pointsOf(line);
		pPolyline->setPoints(int(points.size()), points.data());
		return pPolyline;
	}

	// Wires along x and y between pixels, turns of all kinds, thin and thick, a polyline
	// crossing itself, one turning back on itself and a curve of short segments.

	std::vector<TestLine> testLines()
	{
		std::vector<TestLine> lines;

		lines.push_back({ { 6.3, 8.3,  40.3, 8.3,  40.3, 30.7,  70.6, 30.7 }, 3.0 });
		lines.push_back({ { 6.5, 16.5,  30.5, 16.5,  30.5, 40.5,  10.5, 40.5 }, 1.0 });
		lines.push_back({ { 80.2, 6.4,  120.7, 22.9,  84.1, 40.3 }, 7.0 });
		lines.push_back({ { 8.2, 60.4,  50.7, 52.1,  14.3, 66.8,  52.2, 70.3 }, 2.6 });
		lines.push_back({ { 64.3, 50.2,  118.6, 86.4,  64.3, 86.4,  118.6, 50.2,  92.1, 96.7 }, 5.0 });
		lines.push_back({ { 70.4, 100.2,  120.3, 104.6,  72.2, 108.3,  121.4, 113.7,  74.6, 118.2 }, 9.0 });

		TestLine curve;
		curve.thickness = 4.5;

		for (int k = 0; k <= 30; k++)
		{
			curve.coords.push_back(8.4 + k * 1.7);
			curve.coords.push_back(100.3 + std::sin(k * 0.3) * 14);
		}

		lines.push_back(curve);
		return lines;
	}

	//____ coveredBy() ________________________________________________________
	// What a polyline with round caps covers of each pixel, 0.0 -> 1.0, from samples x samples
	// points of each.

	std::vector<double> coveredBy(const TestLine& line, int samples)
	{
		auto points = pointsOf(line);
		const double r = std::lround(line.thickness * 64) / 128.0;

		std::vector<double> coverage(c_canvasSize.w * c_canvasSize.h, 0.0);

		for (int y = 0; y < c_canvasSize.h; y++)
		{
			for (int x = 0; x < c_canvasSize.w; x++)
			{
				// Skip pixels far from every point of the polyline.

				int inside = 0;

				for (int sy = 0; sy < samples; sy++)
				{
					for (int sx = 0; sx < samples; sx++)
					{
						const double px = x + (sx + 0.5) / samples, py = y + (sy + 0.5) / samples;

						for (size_t i = 0; i + 1 < points.size(); i++)
						{
							const double ax = points[i].x / 64.0, ay = points[i].y / 64.0;
							const double bx = points[i + 1].x / 64.0, by = points[i + 1].y / 64.0;
							const double dx = bx - ax, dy = by - ay;

							const double t = std::clamp(((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy), 0.0, 1.0);
							const double ex = px - (ax + dx * t), ey = py - (ay + dy * t);

							if (ex * ex + ey * ey <= r * r)
							{
								inside++;
								break;
							}
						}
					}
				}

				coverage[y * c_canvasSize.w + x] = inside / double(samples * samples);
			}
		}

		return coverage;
	}

	// Largest difference, in 8-bit levels, between an opaque white polyline drawn on black and
	// what it covers.

	int worstAgainstCovered(const Pixels& pixels, const std::vector<double>& coverage, int& worstX, int& worstY)
	{
		int worst = 0;

		for (int y = 0; y < c_canvasSize.h; y++)
		{
			for (int x = 0; x < c_canvasSize.w; x++)
			{
				const int off = std::abs(int(pixels[(y * c_canvasSize.w + x) * 4 + 1]) - int(std::lround(coverage[y * c_canvasSize.w + x] * 255)));

				if (off > worst)
				{
					worst = off;
					worstX = x;
					worstY = y;
				}
			}
		}

		return worst;
	}
}

//____ Constructor ____________________________________________________________

RastermapTest::RastermapTest()
{
	ADD_TEST(contentTest);
	ADD_TEST(colorsTest);
	ADD_TEST(coverageTest);
	ADD_TEST(toleranceTest);
	ADD_TEST(referenceTest);
	ADD_TEST(blendedOnceTest);
	ADD_TEST(clipAndLinearTest);
	ADD_TEST(updateTest);
}

RastermapTest::~RastermapTest()
{
}

//____ contentTest() __________________________________________________________
// Rows, bands and edges come back as they were written.

bool RastermapTest::contentTest(std::ostream& output)
{
	auto pMap = Rastermap::create(WGBP(Rastermap, _.size = { 10000, 4 }, _.colors = 3));

	TEST_ASSERT(pMap->pixelSize() == SizeI(10000, 4));
	TEST_ASSERT(pMap->nbColors() == 3);
	TEST_ASSERT(pMap->row(0)[0] == 0 && pMap->row(3)[0] == 0);

	pMap->beginContent();

	pMap->beginRow();							// Row 0: two bands.
	pMap->addBand(20);
	pMap->addEdge(64 * 3 + 7, 64 * 5, 1);
	pMap->addEdge(64 * 9000 + 63, 64 * 9999 + 1, 0);
	pMap->addBand(44);
	pMap->addEdge(0, 64 * 10000, 3);

	pMap->beginRow();							// Row 1: empty.

	pMap->beginRow();							// Row 2: one band.
	pMap->addBand(64);
	pMap->addEdge(70000, 70001, 2);
	pMap->addEdge(640000 + 5, 640000, 1);
	pMap->addEdge(640000 + 9, 640000 + 9, 0);

	pMap->endContent();							// Row 3 not begun.

	TEST_ASSERT(pMap->nbBands() == 3 && pMap->nbEdges() == 6 && pMap->maxBands() == 2 && pMap->maxEdges() == 3);

	const uint16_t* p = pMap->row(0);
	TEST_ASSERT(p[0] == 2 && p[1] == 20 && p[2] == 2);
	p += 3;

	Rastermap::Edge edge = Rastermap::readEdge(p);
	TEST_ASSERT(edge.xTop == 64 * 3 + 7 && edge.xBottom == 64 * 5 && edge.color == 1);
	edge = Rastermap::readEdge(p);
	TEST_ASSERT(edge.xTop == 64 * 9000 + 63 && edge.xBottom == 64 * 9999 + 1 && edge.color == 0);

	TEST_ASSERT(p[0] == 44 && p[1] == 1);
	p += 2;
	edge = Rastermap::readEdge(p);
	TEST_ASSERT(edge.xTop == 0 && edge.xBottom == 64 * 10000 && edge.color == 3);

	TEST_ASSERT(pMap->row(1)[0] == 0 && pMap->row(3)[0] == 0);

	p = pMap->row(2);
	TEST_ASSERT(p[0] == 1 && p[1] == 64 && p[2] == 3);
	p += 3;
	edge = Rastermap::readEdge(p);
	TEST_ASSERT(edge.xTop == 70000 && edge.xBottom == 70001 && edge.color == 2);

	// Colors

	Color colors[2] = { Color::Red, Color::Blue };
	TEST_ASSERT(pMap->setColors(1, 3, colors));
	TEST_ASSERT(pMap->colors()[1] == Color::Red && pMap->colors()[2] == Color::Blue);
	TEST_ASSERT(!pMap->setColors(2, 4, colors));

	// Rows written one after another with the same content are kept once.

	pMap->beginContent();

	for (int row = 0; row < 4; row++)
	{
		pMap->beginRow();
		pMap->addBand(64);
		pMap->addEdge(64 * 3, 64 * 3, 1);
		pMap->addEdge(64 * 5 + (row == 3 ? 1 : 0), 64 * 5, 0);
	}

	pMap->endContent();

	TEST_ASSERT(pMap->sameRows(0) == 3 && pMap->sameRows(1) == 2 && pMap->sameRows(2) == 1 && pMap->sameRows(3) == 1);
	TEST_ASSERT(pMap->row(0) == pMap->row(2) && pMap->row(0) != pMap->row(3));

	pMap->beginContent();
	pMap->endContent();

	TEST_ASSERT(pMap->sameRows(0) == 4 && pMap->row(0)[0] == 0);

	return true;
}

//____ colorsTest() ___________________________________________________________
// A rastermap written by hand is drawn the same by SoftBackend, LinearBackend and
// ReferenceBackend: three colors side by side, bands of different heights with different
// colors in the same pixels, an edge going 800 pixels along a row, rows that are the same and
// rows of thin bands only. It is wider than the canvas and drawn twice, to show all of it.

bool RastermapTest::colorsTest(std::ostream& output)
{
	auto pMap = Rastermap::create(WGBP(Rastermap, _.size = { 900, 40 }, _.colors = 3));

	const Color colors[3] = { Color(4096, 1000, 500, 4096), Color(500, 4096, 1000, 2600), Color(800, 900, 4096, 1500) };
	pMap->setColors(0, 3, colors);

	pMap->beginContent();

	for (int row = 0; row < 40; row++)
	{
		pMap->beginRow();

		if (row < 10)
		{
			pMap->addBand(40);
			pMap->addEdge(64 * 100 + row * 30, 64 * 100 + row * 30 + 30, 1);
			pMap->addEdge(64 * 130 + 17, 64 * 130 + 17, 2);
			pMap->addEdge(64 * 150 + row * 70, 64 * 150 + row * 70 + 70, 3);
			pMap->addEdge(64 * 200, 64 * 200, 0);

			pMap->addBand(24);
			pMap->addEdge(64 * 110 + 5, 64 * 112 + 40, 3);
			pMap->addEdge(64 * 190 + 9, 64 * 188, 1);
			pMap->addEdge(64 * 210 + 33, 64 * 210 + 33, 0);
		}
		else if (row < 20)
		{
			pMap->addBand(64);
			pMap->addEdge(64 * 50, 64 * 850, 2);
			pMap->addEdge(64 * 860, 64 * 870 + 11, 0);
		}
		else if (row < 30)
		{
			pMap->addBand(64);
			pMap->addEdge(64 * 100 + 20, 64 * 100 + 20, 1);
			pMap->addEdge(64 * 103 + 50, 64 * 103 + 50, 3);
			pMap->addEdge(64 * 120, 64 * 120, 0);
		}
		else
		{
			pMap->addBand(10);
			pMap->addEdge(64 * 90 + row, 64 * 91, 2);
			pMap->addEdge(64 * 160, 64 * 160 + row * 3, 0);

			pMap->addBand(5);
			pMap->addEdge(64 * 100, 64 * 100, 1);
			pMap->addEdge(64 * 100 + 30, 64 * 100 + 40, 0);
			pMap->addEdge(64 * 140, 64 * 141, 3);
			pMap->addEdge(64 * 220, 64 * 219, 0);
		}
	}

	pMap->endContent();

	TEST_ASSERT(pMap->sameRows(10) == 10 && pMap->sameRows(20) == 10 && pMap->sameRows(0) == 1);

	auto scene = [&](GfxDevice* pDevice)
	{
		pDevice->drawRastermap({ -64 * 40, 64 * 6 }, pMap);
		pDevice->drawRastermap({ -64 * 110, 64 * 50 }, pMap);
		pDevice->drawRastermap({ -64 * 760, 64 * 80 }, pMap);
	};

	const Color background = Color(800, 1500, 2600, 4096);

	auto soft = render(TestBackend::Soft, background, scene);

	TEST_ASSERT(soft != render(TestBackend::Soft, background, [](GfxDevice*) {}));

	if (!compare(output, "Colors", soft, "SoftBackend", render(TestBackend::Reference, background, scene), "ReferenceBackend", 2))
		return false;

	return compare(output, "Colors", render(TestBackend::Linear, background, scene), "LinearBackend", soft, "SoftBackend", 0);
}

//____ coverageTest() _________________________________________________________
// With no tolerance, what RastermapPolyline makes is what the polyline covers, on SoftBackend
// and ReferenceBackend alike.

bool RastermapTest::coverageTest(std::ostream& output)
{
	int line = 0;

	for (const TestLine& testLine : testLines())
	{
		auto pPolyline = makePolyline(testLine, Color::White, 0);
		auto covered = coveredBy(testLine, 24);

		for (TestBackend backend : { TestBackend::Soft, TestBackend::Reference })
		{
			auto pixels = render(backend, Color::Black, [&](GfxDevice* pDevice) { pPolyline->draw(pDevice, { 0, 0 }); });

			int x = 0, y = 0;
			const int worst = worstAgainstCovered(pixels, covered, x, y);

			if (worst > 6)
			{
				output << "Polyline " << line << " on " << (backend == TestBackend::Soft ? "SoftBackend" : "ReferenceBackend") << " is off by " << worst
					   << " at " << x << "," << y << "." << std::endl;
				return false;
			}
		}

		line++;
	}

	return true;
}

//____ toleranceTest() ________________________________________________________
// The default tolerance keeps within a sixteenth of a pixel of the polyline, which is 16
// levels for an edge along a whole pixel, and takes no more room than no tolerance does.

bool RastermapTest::toleranceTest(std::ostream& output)
{
	int line = 0;

	for (const TestLine& testLine : testLines())
	{
		auto pExact = makePolyline(testLine, Color::White, 0);
		auto pDefault = makePolyline(testLine, Color::White, 4);

		pExact->generate();
		pDefault->generate();

		TEST_ASSERT(pExact->rastermap() && pDefault->rastermap());
		TEST_ASSERT(pDefault->rastermap()->contentBytes() <= pExact->rastermap()->contentBytes());

		auto covered = coveredBy(testLine, 24);
		auto pixels = render(TestBackend::Soft, Color::Black, [&](GfxDevice* pDevice) { pDefault->draw(pDevice, { 0, 0 }); });

		int x = 0, y = 0;
		const int worst = worstAgainstCovered(pixels, covered, x, y);

		if (worst > 22)
		{
			output << "Polyline " << line << " with default tolerance is off by " << worst << " at " << x << "," << y << "." << std::endl;
			return false;
		}

		line++;
	}

	return true;
}

//____ referenceTest() ________________________________________________________
// SoftBackend draws rastermaps as ReferenceBackend does, in transparent colors too.

bool RastermapTest::referenceTest(std::ostream& output)
{
	std::vector<RastermapPolyline_p> polylines;

	int i = 0;
	for (const TestLine& testLine : testLines())
		polylines.push_back(makePolyline(testLine, Color(4096, 3000 - i * 300, 1200 + i++ * 400, 2600), 4));

	auto scene = [&](GfxDevice* pDevice)
	{
		for (auto& pPolyline : polylines)
			pPolyline->draw(pDevice, { 0, 0 });
	};

	const Color background = Color(800, 1500, 2600, 4096);

	return compare(output, "Rastermaps", render(TestBackend::Soft, background, scene), "SoftBackend", render(TestBackend::Reference, background, scene), "ReferenceBackend", 2);
}

//____ blendedOnceTest() ______________________________________________________
// A polyline in a transparent color gets no more of the color anywhere than in the middle
// of a segment: not at its joints and not where it crosses itself or turns back on itself.

bool RastermapTest::blendedOnceTest(std::ostream& output)
{
	const Color background = Color(800, 1500, 2600, 4096);
	const Color color = Color(4096, 3000, 1200, 2600);

	auto lines = testLines();

	for (TestBackend backend : { TestBackend::Soft, TestBackend::Reference })
	{
		for (int line : { 2, 4, 5 })
		{
			auto pPolyline = makePolyline(lines[line], color, 4);
			auto pixels = render(backend, background, [&](GfxDevice* pDevice) { pPolyline->draw(pDevice, { 0, 0 }); });

			// A fully covered pixel: on the first point of the polyline, which is thick enough.

			const int fullX = int(lines[line].coords[0]), fullY = int(lines[line].coords[1]);

			for (int ch = 0; ch < 3; ch++)
			{
				const int full = pixels[(fullY * c_canvasSize.w + fullX) * 4 + ch];
				const int none = pixels[ch];

				TEST_ASSERT(full != none);

				for (int i = 0; i < c_canvasSize.w * c_canvasSize.h; i++)
				{
					const int value = pixels[i * 4 + ch];

					if (value < std::min(full, none) - 1 || value > std::max(full, none) + 1)
					{
						output << "Polyline " << line << ": pixel " << i % c_canvasSize.w << "," << i / c_canvasSize.w << " channel " << ch << " is " << value
							   << ", outside what background (" << none << ") and a fully covered pixel (" << full << ") span." << std::endl;
						return false;
					}
				}
			}
		}
	}

	return true;
}

//____ clipAndLinearTest() ____________________________________________________
// Drawn through a clip list a rastermap is the same within it and leaves the rest alone,
// away from where it was made, and LinearBackend draws as SoftBackend.

bool RastermapTest::clipAndLinearTest(std::ostream& output)
{
	const Color background = Color(800, 1500, 2600, 4096);
	auto lines = testLines();

	std::vector<RastermapPolyline_p> polylines;
	for (const TestLine& testLine : lines)
		polylines.push_back(makePolyline(testLine, Color(4096, 3000, 1200, 2600), 4));

	const CoordSPX offset = { 64 * 3, -64 * 2 };

	auto whole = [&](GfxDevice* pDevice)
	{
		for (auto& pPolyline : polylines)
			pPolyline->draw(pDevice, offset);
	};

	const RectSPX clip[3] = { { 64 * 10, 64 * 4, 64 * 50, 64 * 30 }, { 64 * 70, 64 * 20, 64 * 40, 64 * 70 }, { 64 * 5, 64 * 80, 64 * 60, 64 * 44 } };

	auto clipped = [&](GfxDevice* pDevice)
	{
		pDevice->pushClipList(3, clip);
		whole(pDevice);
		pDevice->popClipList();
	};

	auto wholePixels = render(TestBackend::Soft, background, whole);
	auto clippedPixels = render(TestBackend::Soft, background, clipped);
	auto emptyPixels = render(TestBackend::Soft, background, [](GfxDevice*) {});

	for (int y = 0; y < c_canvasSize.h; y++)
	{
		for (int x = 0; x < c_canvasSize.w; x++)
		{
			bool bInside = false;
			for (const RectSPX& rect : clip)
				if (x >= rect.x / 64 && x < (rect.x + rect.w) / 64 && y >= rect.y / 64 && y < (rect.y + rect.h) / 64)
					bInside = true;

			const Pixels& expected = bInside ? wholePixels : emptyPixels;

			for (int ch = 0; ch < 4; ch++)
			{
				const int i = (y * c_canvasSize.w + x) * 4 + ch;

				if (clippedPixels[i] != expected[i])
				{
					output << "Clipped: pixel " << x << "," << y << " channel " << ch << " is " << int(clippedPixels[i]) << ", expected " << int(expected[i]) << "." << std::endl;
					return false;
				}
			}
		}
	}

	return compare(output, "LinearBackend", render(TestBackend::Linear, background, whole), "LinearBackend", wholePixels, "SoftBackend", 0);
}

//____ updateTest() ___________________________________________________________
// A rastermap is written again when the polyline changes within the same pixels, replaced
// when its size changes, and only gets its color set when that is all that changes.

bool RastermapTest::updateTest(std::ostream& output)
{
	CoordSPX points[3] = { { 64 * 10 + 20, 64 * 10 + 20 }, { 64 * 60, 64 * 40 }, { 64 * 20, 64 * 70 + 30 } };

	auto pPolyline = RastermapPolyline::create(WGBP(RastermapPolyline, _.caps = LineCap::Round, _.color = Color::White, _.thickness = 64 * 4));

	TEST_ASSERT(pPolyline->rastermap() == nullptr);

	pPolyline->setPoints(3, points);
	pPolyline->generate();

	Rastermap* pFirst = pPolyline->rastermap();
	TEST_ASSERT(pFirst != nullptr);
	TEST_ASSERT(pPolyline->offset() == CoordSPX(64 * 8, 64 * 8));
	TEST_ASSERT(pFirst->pixelSize() == SizeI(54, 65));

	const int bytes = pFirst->contentBytes();

	// Moved a little, within the same pixels.

	points[1].y += 64 * 3;
	pPolyline->setPoints(3, points);
	pPolyline->generate();

	TEST_ASSERT(pPolyline->rastermap() == pFirst);

	// Color alone.

	pPolyline->setColor(Color::Red);
	TEST_ASSERT(pFirst->colors()[0] == Color::Red);
	pPolyline->generate();
	TEST_ASSERT(pPolyline->rastermap() == pFirst);

	// Longer, so of another size.

	points[2].y += 64 * 20;
	pPolyline->setPoints(3, points);
	pPolyline->generate();

	TEST_ASSERT(pPolyline->rastermap() != nullptr && pPolyline->rastermap()->pixelSize() == SizeI(54, 85));
	TEST_ASSERT(pPolyline->rastermap()->contentBytes() > bytes);

	// Nothing to draw.

	pPolyline->setPoints(1, points);
	pPolyline->generate();
	TEST_ASSERT(pPolyline->rastermap() == nullptr);

	pPolyline->setPoints(3, points);
	pPolyline->setThickness(0);
	pPolyline->generate();
	TEST_ASSERT(pPolyline->rastermap() == nullptr);

	return true;
}
