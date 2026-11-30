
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
#include <wax_rastermapfigure.h>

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
	ADD_TEST(sharedListsTest);
	ADD_TEST(limitsTest);
	ADD_TEST(simpleTest);
	ADD_TEST(colorsTest);
	ADD_TEST(coverageTest);
	ADD_TEST(toleranceTest);
	ADD_TEST(referenceTest);
	ADD_TEST(blendedOnceTest);
	ADD_TEST(clipAndLinearTest);
	ADD_TEST(updateTest);
	ADD_TEST(figureTest);
	ADD_TEST(figureColorsTest);
	ADD_TEST(flipTest);
	ADD_TEST(blendModesTest);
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
	TEST_ASSERT(pMap->layout() == Rastermap::Layout::Complex && pMap->rowEdges() == 0 && pMap->rowBands(0) == 0 && pMap->rowBands(3) == 0);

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

	TEST_ASSERT(pMap->rowBands(0) == 2);

	Rastermap::Band band = pMap->band(0, 0);
	TEST_ASSERT(band.height == 20 && band.nEdges == 2);
	TEST_ASSERT(band.pTop[0] == 64 * 3 + 7 && band.pBottom[0] == 64 * 5 && band.pColors[0] == 1);
	TEST_ASSERT(band.pTop[1] == 64 * 9000 + 63 && band.pBottom[1] == 64 * 9999 + 1 && band.pColors[1] == 0);

	band = pMap->band(0, 1);
	TEST_ASSERT(band.height == 44 && band.nEdges == 1);
	TEST_ASSERT(band.pTop[0] == 0 && band.pBottom[0] == 64 * 10000 && band.pColors[0] == 3);

	TEST_ASSERT(pMap->rowBands(1) == 0 && pMap->rowBands(3) == 0);
	TEST_ASSERT(pMap->rowBands(2) == 1);

	band = pMap->band(2, 0);
	TEST_ASSERT(band.height == 64 && band.nEdges == 3);
	TEST_ASSERT(band.pTop[0] == 70000 && band.pBottom[0] == 70001 && band.pColors[0] == 2);
	TEST_ASSERT(band.pTop[1] == 640000 && band.pBottom[1] == 640000 && band.pColors[1] == 1);			// Kept within the rastermap.
	TEST_ASSERT(band.pTop[2] == 640000 && band.pBottom[2] == 640000 && band.pColors[2] == 0);

	// Nothing here goes on from one band into the next, so every position is kept.

	TEST_ASSERT(pMap->nbPositions() == 12);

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
	TEST_ASSERT(pMap->band(0, 0).pTop == pMap->band(2, 0).pTop && pMap->band(0, 0).pTop != pMap->band(3, 0).pTop);

	// The bottom list of a band is right after its top list, also where they are the same.
	// The last row begins where the others don't end, so it has two lists of its own.

	TEST_ASSERT(pMap->band(0, 0).pBottom == pMap->band(0, 0).pTop + 2 && pMap->band(3, 0).pBottom == pMap->band(3, 0).pTop + 2);
	TEST_ASSERT(pMap->nbPositions() == 8 && pMap->nbEdges() == 8 && pMap->nbColorEntries() == 2);
	TEST_ASSERT(pMap->contentBytes() == 8 * 4 + 2 + 2 * 8 + 4 * 4);

	pMap->beginContent();
	pMap->endContent();

	TEST_ASSERT(pMap->sameRows(0) == 4 && pMap->rowBands(0) == 0);

	return true;
}

//____ sharedListsTest() ______________________________________________________
// Where edges go on from one band or row into the next, the bottom of the one is the top of
// the other and kept once, also where two edges cross in between and where a row has bands.
// Colors are kept once for as long as they are the same.

bool RastermapTest::sharedListsTest(std::ostream& output)
{
	auto pMap = Rastermap::create(WGBP(Rastermap, _.size = { 100, 6 }, _.colors = 3));

	pMap->beginContent();

	// Rows 0-2: two edges leaning, going on from row to row.

	for (int row = 0; row < 3; row++)
	{
		pMap->beginRow();
		pMap->addBand(64);
		pMap->addEdge(640 + row * 100, 640 + (row + 1) * 100, 1);
		pMap->addEdge(3200 - row * 50, 3200 - (row + 1) * 50, 0);
	}

	// Row 3: two bands. The edges meet at the bottom of the first and have crossed in the
	// second, with another color between them.

	pMap->beginRow();
	pMap->addBand(32);
	pMap->addEdge(940, 2000, 1);
	pMap->addEdge(3050, 2000, 0);
	pMap->addBand(32);
	pMap->addEdge(2000, 1500, 2);
	pMap->addEdge(2000, 2500, 0);

	// Row 4: goes on, and a third edge begins, so nothing to share with.

	pMap->beginRow();
	pMap->addBand(64);
	pMap->addEdge(1500, 1400, 2);
	pMap->addEdge(2500, 2600, 0);
	pMap->addEdge(5000, 5100, 3);

	pMap->endContent();

	TEST_ASSERT(pMap->nbEdges() == 13);

	for (int row = 0; row < 2; row++)
		TEST_ASSERT(pMap->band(row, 0).pBottom == pMap->band(row + 1, 0).pTop);

	TEST_ASSERT(pMap->band(2, 0).pBottom == pMap->band(3, 0).pTop);
	TEST_ASSERT(pMap->band(3, 0).pBottom == pMap->band(3, 1).pTop);
	TEST_ASSERT(pMap->band(3, 1).pBottom != pMap->band(4, 0).pTop);

	// Four lists for rows 0-2, two more for row 3, and both of row 4, which has three edges.

	TEST_ASSERT(pMap->nbPositions() == 4 * 2 + 2 * 2 + 2 * 3);

	TEST_ASSERT(pMap->band(0, 0).pColors == pMap->band(2, 0).pColors && pMap->band(0, 0).pColors == pMap->band(3, 0).pColors);
	TEST_ASSERT(pMap->band(3, 1).pColors != pMap->band(3, 0).pColors);
	TEST_ASSERT(pMap->nbColorEntries() == 2 + 2 + 3);
	TEST_ASSERT(pMap->band(3, 1).pColors[0] == 2 && pMap->band(4, 0).pColors[2] == 3);

	// Read back as written.

	Rastermap::Band band = pMap->band(3, 1);
	TEST_ASSERT(band.height == 32 && band.nEdges == 2 && band.pTop[0] == 2000 && band.pTop[1] == 2000 && band.pBottom[0] == 1500 && band.pBottom[1] == 2500);

	band = pMap->band(1, 0);
	TEST_ASSERT(band.pTop[0] == 740 && band.pBottom[0] == 840 && band.pTop[1] == 3150 && band.pBottom[1] == 3100);

	// Rows of two bands that are the same are kept once, though their lists are not next to
	// those they are the same as when written.

	pMap->beginContent();

	for (int row = 0; row < 4; row++)
	{
		pMap->beginRow();
		pMap->addBand(40);
		pMap->addEdge(640, 700, 1);
		pMap->addEdge(1280, 1280, 0);
		pMap->addBand(24);
		pMap->addEdge(2000, 2100, 2);
	}

	pMap->endContent();

	TEST_ASSERT(pMap->sameRows(0) == 4 && pMap->nbPositions() == 2 * 2 + 2 * 1);

	return true;
}

//____ limitsTest() ___________________________________________________________
// A band takes maxBandEdges() edges and the lists of colors maxColorEntries() entries. Content
// beyond either is refused as a whole: endContent() returns false, reports an error and leaves
// the rastermap empty. It can be written again after that.

bool RastermapTest::limitsTest(std::ostream& output)
{
	const int c_edges = Rastermap::maxBandEdges();

	TEST_ASSERT(c_edges == 255 && Rastermap::maxColorEntries() == 262144 && Rastermap::maxKeptBands() == 16777216);

	auto pMap = Rastermap::create(WGBP(Rastermap, _.size = { 2000, 1100 }, _.colors = 2));

	int nErrors = 0;

	auto pOldHandler = wax::Base::errorHandler();
	wax::Base::setErrorHandler([&nErrors](wax::Error& error) { if (error.code == ErrorCode::ResourceExhausted) nErrors++; });

	auto write = [&](int nRows, int nEdges, bool bAlternate)
	{
		pMap->beginContent();

		for (int row = 0; row < nRows; row++)
		{
			pMap->beginRow();
			pMap->addBand(64);

			for (int i = 0; i < nEdges; i++)
				pMap->addEdge(i * 256 + row, i * 256 + row + 1, ((i + (bAlternate ? row : 0)) & 1) + 1);
		}

		return pMap->endContent();
	};

	// As many edges as a band takes, and one more.

	bool bFull = write(3, c_edges, false);
	const int fullEdges = pMap->nbEdges(), fullBand = pMap->band(2, 0).nEdges, fullColors = pMap->nbColorEntries();
	const spx lastTop = pMap->band(2, 0).pTop[c_edges - 1], lastBottom = pMap->band(2, 0).pBottom[c_edges - 1];

	bool bOver = write(3, c_edges + 1, false);
	const int overBands = pMap->rowBands(0) + pMap->rowBands(2), overBytes = pMap->contentBytes();

	// Colors in the same order in every row are kept once, however many rows. Colors that
	// differ from the row before are kept for each, which is too much after 1028 rows of 255.

	bool bSameColors = write(1100, c_edges, false);
	const int sameEntries = pMap->nbColorEntries();

	bool bWithin = write(1028, c_edges, true);
	const int withinEntries = pMap->nbColorEntries();

	bool bBeyond = write(1029, c_edges, true);
	const int beyondEntries = pMap->nbColorEntries();

	bool bAgain = write(3, 4, false);

	wax::Base::setErrorHandler(pOldHandler);

	TEST_ASSERT(bFull && fullEdges == 3 * c_edges && fullBand == c_edges && fullColors == c_edges);
	TEST_ASSERT(lastTop == 254 * 256 + 2 && lastBottom == 254 * 256 + 3);
	TEST_ASSERT(!bOver && overBands == 0 && overBytes == 1100 * 4);
	TEST_ASSERT(bSameColors && sameEntries == c_edges);
	TEST_ASSERT(bWithin && withinEntries == 1028 * c_edges);
	TEST_ASSERT(!bBeyond && beyondEntries == 0);
	TEST_ASSERT(bAgain && pMap->rowBands(2) == 1 && pMap->band(2, 0).nEdges == 4);
	TEST_ASSERT(nErrors == 2);

	return true;
}

//____ simpleTest() ___________________________________________________________
// A rastermap with Layout::Simple has samples for its edges between its rows, is empty until
// they are set, keeps them in order and within itself, and is drawn by SoftBackend,
// LinearBackend and ReferenceBackend alike. Samples can be set again, some of them at a time.
// It is laid out as it guarantees, which is also how the same edges end up when written row by
// row with Layout::Complex, to the byte.

bool RastermapTest::simpleTest(std::ostream& output)
{
	const int c_rows = 60, c_edges = 4;

	auto pSimple = Rastermap::create(WGBP(Rastermap, _.size = { 120, c_rows }, _.colors = 2, _.edges = c_edges, _.layout = Rastermap::Layout::Simple));
	auto pComplex = Rastermap::create(WGBP(Rastermap, _.size = { 120, c_rows }, _.colors = 2));

	TEST_ASSERT(pSimple->layout() == Rastermap::Layout::Simple && pSimple->rowEdges() == c_edges && pComplex->layout() == Rastermap::Layout::Complex);
	TEST_ASSERT(pSimple->contentBytes() == (c_rows + 1) * c_edges * 4 + c_edges + c_rows * (8 + 4));
	TEST_ASSERT(pSimple->sameRows(0) == 1 && pSimple->maxBands() == 1 && pSimple->maxEdges() == c_edges);

	// The guarantee: a band for each row, a whole row, its lists at the samples of the row and
	// of the next, one list of colors.

	for (int y = 0; y < c_rows; y++)
	{
		TEST_ASSERT(pSimple->rowBands(y) == 1);

		const Rastermap::Band band = pSimple->band(y, 0);
		TEST_ASSERT(band.height == 64 && band.nEdges == c_edges);
		TEST_ASSERT(band.pTop == pSimple->samples(y) && band.pBottom == pSimple->samples(y + 1) && band.pColors == pSimple->band(0, 0).pColors);
	}

	const Color colors[2] = { Color(4096, 800, 300, 4096), Color(300, 900, 4096, 2200) };
	pSimple->setColors(0, 2, colors);
	pComplex->setColors(0, 2, colors);

	// Neither kind takes what is for the other.

	spx one[c_edges] = { 0, 0, 0, 0 };

	TEST_ASSERT(!pComplex->setSamples(0, 1, one) && !pComplex->setEdgeColor(0, 1));

	// Edges are for Layout::Simple, which needs them: 1 to 255.

	{
		int nErrors = 0;
		auto pOldHandler = wax::Base::errorHandler();
		wax::Base::setErrorHandler([&nErrors](wax::Error& error) { nErrors++; });

		auto pNone = Rastermap::create(WGBP(Rastermap, _.size = { 10, 10 }, _.layout = Rastermap::Layout::Simple));
		auto pMany = Rastermap::create(WGBP(Rastermap, _.size = { 10, 10 }, _.edges = 256, _.layout = Rastermap::Layout::Simple));
		auto pStray = Rastermap::create(WGBP(Rastermap, _.size = { 10, 10 }, _.edges = 2));
		auto pMost = Rastermap::create(WGBP(Rastermap, _.size = { 10, 10 }, _.edges = 255, _.layout = Rastermap::Layout::Simple));

		wax::Base::setErrorHandler(pOldHandler);

		TEST_ASSERT(!pNone && !pMany && !pStray && pMost && nErrors == 3);
	}
	TEST_ASSERT(!pSimple->setSamples(0, c_rows + 2, one) && !pSimple->setSamples(-1, 1, one) && !pSimple->setEdgeColor(c_edges, 1));

	pSimple->beginContent();
	pSimple->beginRow();
	pSimple->addBand(64);
	pSimple->addEdge(0, 0, 1);
	pSimple->endContent();

	const Color background = Color(800, 1500, 2600, 4096);

	auto simpleScene = [&](GfxDevice* pDevice) { pDevice->drawRastermap({ 64 * 10, 64 * 8 }, pSimple); };
	auto complexScene = [&](GfxDevice* pDevice) { pDevice->drawRastermap({ 64 * 10, 64 * 8 }, pComplex); };

	// Empty until set.

	TEST_ASSERT(render(TestBackend::Soft, background, simpleScene) == render(TestBackend::Soft, background, [](GfxDevice*) {}));

	// Two bands of color with none between them, edges leaning and waving.

	const int edgeColors[c_edges] = { 1, 0, 2, 0 };

	for (int i = 0; i < c_edges; i++)
		TEST_ASSERT(pSimple->setEdgeColor(i, edgeColors[i]));

	std::vector<spx> samples((c_rows + 1) * c_edges);

	auto fill = [&](int phase)
	{
		for (int y = 0; y <= c_rows; y++)
		{
			const spx wave = spx(std::sin((y + phase) / 7.0) * 400);

			samples[y * c_edges] = 64 * 10 + y * 20 + wave;
			samples[y * c_edges + 1] = 64 * 30 + y * 20 + wave;
			samples[y * c_edges + 2] = 64 * 60 - wave / 2 + y * 37;
			samples[y * c_edges + 3] = 64 * 95 - wave / 2 + y * 9;
		}
	};

	auto writeComplex = [&]()
	{
		pComplex->beginContent();

		for (int y = 0; y < c_rows; y++)
		{
			pComplex->beginRow();
			pComplex->addBand(64);

			for (int i = 0; i < c_edges; i++)
				pComplex->addEdge(pSimple->samples(y)[i], pSimple->samples(y + 1)[i], edgeColors[i]);
		}

		pComplex->endContent();
	};

	fill(0);
	TEST_ASSERT(pSimple->setSamples(0, c_rows + 1, samples.data()));
	writeComplex();

	// The same edges written row by row end up laid out the same, and take the same room.

	TEST_ASSERT(pComplex->nbPositions() == pSimple->nbPositions() && pComplex->contentBytes() == pSimple->contentBytes());

	for (int y = 0; y < c_rows; y++)
		TEST_ASSERT(pComplex->rowBands(y) == 1 && pComplex->band(y, 0).pTop - pComplex->band(0, 0).pTop == y * c_edges && pComplex->band(y, 0).pColors == pComplex->band(0, 0).pColors);

	auto soft = render(TestBackend::Soft, background, simpleScene);

	TEST_ASSERT(soft != render(TestBackend::Soft, background, [](GfxDevice*) {}));

	if (!compare(output, "Simple", soft, "simple", render(TestBackend::Soft, background, complexScene), "complex", 0))
		return false;

	if (!compare(output, "Simple", soft, "SoftBackend", render(TestBackend::Reference, background, simpleScene), "ReferenceBackend", 2))
		return false;

	if (!compare(output, "Simple", render(TestBackend::Linear, background, simpleScene), "LinearBackend", soft, "SoftBackend", 0))
		return false;

	// Some of the samples set again.

	fill(11);
	TEST_ASSERT(pSimple->setSamples(20, 41, samples.data() + 20 * c_edges));
	TEST_ASSERT(pSimple->samples(19)[0] != samples[19 * c_edges] && pSimple->samples(20)[0] == samples[20 * c_edges] && pSimple->samples(41)[0] != samples[41 * c_edges]);

	writeComplex();

	auto changed = render(TestBackend::Soft, background, simpleScene);

	TEST_ASSERT(changed != soft);

	if (!compare(output, "Simple, changed", changed, "simple", render(TestBackend::Soft, background, complexScene), "complex", 0))
		return false;

	// Edges out of order and outside are moved: to the one before, and into the rastermap.

	const spx unruly[c_edges] = { 64 * 50, 64 * 20, -500, 64 * 500 };
	TEST_ASSERT(pSimple->setSamples(5, 6, unruly));
	TEST_ASSERT(pSimple->samples(5)[0] == 64 * 50 && pSimple->samples(5)[1] == 64 * 50 && pSimple->samples(5)[2] == 64 * 50 && pSimple->samples(5)[3] == 64 * 120);

	writeComplex();

	return compare(output, "Simple, moved", render(TestBackend::Soft, background, simpleScene), "simple", render(TestBackend::Soft, background, complexScene), "complex", 0);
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

//____ Figures ________________________________________________________________

namespace
{
	// A shape of a figure, as RastermapFigure gets it and as a test of points: coordinates
	// in pixels.

	struct TestShape
	{
		enum Kind { Polygon, EvenOddPolygon, Ellipse, Ring, Polyline };

		Kind				kind;
		std::vector<double>	coords;				// Points, or x, y, w, h of the rect of an ellipse or ring.
		double				thickness;			// Of ring or polyline.
		Color				color;

		bool contains(double px, double py) const
		{
			if (kind == Ellipse || kind == Ring)
			{
				auto inside = [&](double inset)
				{
					const double rx = coords[2] / 2 - inset, ry = coords[3] / 2 - inset;
					if (rx <= 0 || ry <= 0)
						return false;

					const double dx = (px - (coords[0] + coords[2] / 2)) / rx, dy = (py - (coords[1] + coords[3] / 2)) / ry;
					return dx * dx + dy * dy <= 1.0;
				};

				return inside(0) && !(kind == Ring && inside(thickness));
			}

			if (kind == Polyline)
			{
				for (size_t i = 0; i + 3 < coords.size(); i += 2)
				{
					const double ax = coords[i], ay = coords[i + 1], dx = coords[i + 2] - ax, dy = coords[i + 3] - ay;
					const double t = std::clamp(((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy), 0.0, 1.0);
					const double ex = px - (ax + dx * t), ey = py - (ay + dy * t);

					if (ex * ex + ey * ey <= thickness * thickness / 4)
						return true;
				}
				return false;
			}

			// Times the outline goes around the point.

			int winding = 0;
			const size_t n = coords.size() / 2;

			for (size_t i = 0; i < n; i++)
			{
				const double ax = coords[i * 2], ay = coords[i * 2 + 1];
				const double bx = coords[((i + 1) % n) * 2], by = coords[((i + 1) % n) * 2 + 1];

				if ((ay <= py) != (by <= py))
				{
					const double x = ax + (bx - ax) * (py - ay) / (by - ay);
					if (x > px)
						winding += by > ay ? 1 : -1;
				}
			}

			return kind == EvenOddPolygon ? (winding & 1) != 0 : winding != 0;
		}
	};

	CoordSPX toSpx(double x, double y)
	{
		return { spx(std::lround(x * 64)), spx(std::lround(y * 64)) };
	}

	RastermapFigure_p makeFigure(const std::vector<TestShape>& shapes, spx tolerance)
	{
		auto pFigure = RastermapFigure::create(WGBP(RastermapFigure, _.tolerance = tolerance));

		for (const TestShape& shape : shapes)
		{
			std::vector<CoordSPX> points;
			for (size_t i = 0; i + 1 < shape.coords.size(); i += 2)
				points.push_back(toSpx(shape.coords[i], shape.coords[i + 1]));

			const RectSPX rect = shape.coords.size() == 4 ? RectSPX(points[0].x, points[0].y, points[1].x, points[1].y) : RectSPX();
			const spx thickness = spx(std::lround(shape.thickness * 64));

			switch (shape.kind)
			{
				case TestShape::Polygon:			pFigure->addPolygon(int(points.size()), points.data(), shape.color); break;
				case TestShape::EvenOddPolygon:		pFigure->addPolygon(int(points.size()), points.data(), shape.color, true); break;
				case TestShape::Ellipse:			pFigure->addEllipse(rect, shape.color); break;
				case TestShape::Ring:				pFigure->addRing(rect, thickness, shape.color); break;
				case TestShape::Polyline:			pFigure->addPolyline(int(points.size()), points.data(), thickness, shape.color); break;
			}
		}

		return pFigure;
	}

	// Shapes of all kinds on top of each other and side by side, between pixels: a box under
	// everything, ellipses, a ring, a triangle, a star that goes around its middle twice, as
	// it is and with its middle left out, a polyline, and two boxes sharing an edge.

	std::vector<TestShape> testShapes()
	{
		std::vector<double> star;

		for (int k = 0; k < 5; k++)
		{
			star.push_back(84.3 + std::sin(k * 4 * 3.14159265358979323846 / 5) * 30);
			star.push_back(40.6 - std::cos(k * 4 * 3.14159265358979323846 / 5) * 30);
		}

		std::vector<double> lowStar = star;
		for (size_t i = 1; i < lowStar.size(); i += 2)
			lowStar[i] += 54.2;

		return {
			{ TestShape::Polygon, { 6.3, 4.6,  120.4, 9.2,  116.8, 100.1,  10.2, 96.7 }, 0, Color(1200, 1200, 1500, 4096) },
			{ TestShape::Ellipse, { 10.4, 12.2, 50.3, 34.6 }, 0, Color(4096, 800, 500, 4096) },
			{ TestShape::Ellipse, { 30.7, 20.1, 40.2, 40.9 }, 0, Color(500, 3600, 900, 4096) },
			{ TestShape::Ring, { 14.2, 50.3, 60.5, 60.5 }, 9.3, Color(4096, 3800, 400, 4096) },
			{ TestShape::Polygon, { 20.3, 118.2,  52.8, 58.4,  70.6, 110.9 }, 0, Color(600, 900, 4096, 4096) },
			{ TestShape::Polygon, star, 0, Color(3900, 500, 3900, 4096) },
			{ TestShape::EvenOddPolygon, lowStar, 0, Color(400, 3900, 3900, 4096) },
			{ TestShape::Polyline, { 8.4, 124.3,  60.2, 100.6,  76.9, 122.2,  122.3, 70.4 }, 5.0, Color(4096, 4096, 4096, 4096) },
			{ TestShape::Polygon, { 96.5, 96.5,  108.25, 96.5,  108.25, 120.5,  96.5, 120.5 }, 0, Color(4096, 2000, 400, 4096) },
			{ TestShape::Polygon, { 108.25, 96.5,  122.5, 96.5,  122.5, 120.5,  108.25, 120.5 }, 0, Color(400, 2000, 4096, 4096) },
		};
	}
}

//____ figureTest() ___________________________________________________________
// With no tolerance, what RastermapFigure makes of shapes in opaque colors is, in every pixel,
// the colors of the topmost shapes there by how much each covers, worked out here from points
// taken 24 x 24 to a pixel. On black, so what no shape covers adds nothing.

bool RastermapTest::figureTest(std::ostream& output)
{
	const auto shapes = testShapes();
	const int samples = 24;

	for (spx tolerance : { 0, 4 })
	{
		auto pFigure = makeFigure(shapes, tolerance);
		auto pixels = render(TestBackend::Soft, Color::Black, [&](GfxDevice* pDevice) { pFigure->draw(pDevice, { 0, 0 }); });

		TEST_ASSERT(pFigure->rastermap() && pFigure->rastermap()->nbColors() == int(shapes.size()));

		const int allowed = tolerance == 0 ? 7 : 22;

		for (int y = 0; y < c_canvasSize.h; y++)
		{
			for (int x = 0; x < c_canvasSize.w; x++)
			{
				int64_t sum[3] = { 0, 0, 0 };

				for (int sy = 0; sy < samples; sy++)
				{
					for (int sx = 0; sx < samples; sx++)
					{
						const double px = x + (sx + 0.5) / samples, py = y + (sy + 0.5) / samples;

						for (int i = int(shapes.size()) - 1; i >= 0; i--)
						{
							if (shapes[i].contains(px, py))
							{
								const Color linear = shapes[i].color.toLinear();
								sum[0] += linear.b;
								sum[1] += linear.g;
								sum[2] += linear.r;
								break;
							}
						}
					}
				}

				for (int ch = 0; ch < 3; ch++)
				{
					const int expected = Color::packLinearTab[std::clamp(int(sum[ch] / (samples * samples)), 0, 4096)];
					const int got = pixels[(y * c_canvasSize.w + x) * 4 + ch];

					if (std::abs(got - expected) > allowed)
					{
						output << "Tolerance " << tolerance << ": pixel " << x << "," << y << " channel " << ch << " (BGRA) is " << got << ", the shapes give " << expected << "." << std::endl;
						return false;
					}
				}
			}
		}
	}

	return true;
}

//____ figureColorsTest() _____________________________________________________
// Shapes of the same color share a color of the rastermap, shapes wholly under others leave
// nothing in it, transparent colors cover what is under them rather than blend with it, and
// SoftBackend, LinearBackend and ReferenceBackend draw a figure the same.

bool RastermapTest::figureColorsTest(std::ostream& output)
{
	const Color red = Color(4096, 500, 500, 4096), green = Color(500, 4096, 500, 4096), thin = Color(500, 500, 4096, 1000);

	auto pFigure = RastermapFigure::create();

	pFigure->addRect({ 64 * 10, 64 * 10, 64 * 40, 64 * 40 }, red);
	pFigure->addRect({ 64 * 60, 64 * 10, 64 * 40, 64 * 40 }, red);
	pFigure->addEllipse({ 64 * 20, 64 * 20, 64 * 10, 64 * 10 }, green);
	pFigure->addRect({ 64 * 15, 64 * 15, 64 * 20, 64 * 20 }, red);						// Covers the ellipse.
	pFigure->addRect({ 64 * 70, 64 * 20, 64 * 20, 64 * 20 }, thin);						// A window in the second box.
	pFigure->generate();

	Rastermap_p pMap = pFigure->rastermap();

	TEST_ASSERT(pMap && pMap->nbColors() == 3);
	TEST_ASSERT(pFigure->offset() == CoordSPX(64 * 10, 64 * 10) && pMap->pixelSize() == SizeI(90, 40));

	// Rows are two edges for each red box, and two more where the window is.

	TEST_ASSERT(pMap->rowBands(20) == 1 && pMap->band(20, 0).height == 64 && pMap->band(20, 0).nEdges == 6);
	TEST_ASSERT(pMap->band(5, 0).nEdges == 4);

	const Color background = Color(4096, 4096, 4096, 4096);

	auto scene = [&](GfxDevice* pDevice) { pFigure->draw(pDevice, { 64 * 3, 64 * 3 }); };
	auto soft = render(TestBackend::Soft, background, scene);

	// In the window: the thin color over the background, nothing of the red under it.

	auto window = render(TestBackend::Soft, background, [&](GfxDevice* pDevice) { pDevice->fill(RectSPX(64 * 73, 64 * 23, 64 * 20, 64 * 20), thin); });

	for (int ch = 0; ch < 4; ch++)
		TEST_ASSERT(std::abs(int(soft[(30 * c_canvasSize.w + 80) * 4 + ch]) - int(window[(30 * c_canvasSize.w + 80) * 4 + ch])) <= 1);

	// A figure of everything, in transparent colors too.

	auto shapes = testShapes();
	for (size_t i = 0; i < shapes.size(); i += 2)
		shapes[i].color.a = 2000;

	auto pAll = makeFigure(shapes, 4);
	auto all = [&](GfxDevice* pDevice) { pAll->draw(pDevice, { 0, 0 }); };

	const Color blue = Color(800, 1500, 2600, 4096);
	auto allSoft = render(TestBackend::Soft, blue, all);

	if (!compare(output, "Figure", allSoft, "SoftBackend", render(TestBackend::Reference, blue, all), "ReferenceBackend", 2))
		return false;

	return compare(output, "Figure", render(TestBackend::Linear, blue, all), "LinearBackend", allSoft, "SoftBackend", 0);
}

//____ flipTest() _____________________________________________________________
// A rastermap drawn turned and mirrored is what it is drawn as it is, then turned and
// mirrored the same way as a blit source, for each of GfxFlip. And SoftBackend, LinearBackend
// and ReferenceBackend draw it the same, through a clip list too.

bool RastermapTest::flipTest(std::ostream& output)
{
	auto shapes = testShapes();
	shapes.erase(shapes.begin());							// Without the box under it all, so that it has no color in places.

	auto pFigure = makeFigure(shapes, 4);
	pFigure->generate();

	Rastermap_p pMap = pFigure->rastermap();
	const SizeI size = pMap->pixelSize();

	TEST_ASSERT(size.w != size.h && size.w <= 120 && size.h <= 120);

	// The rastermap as it is, on a surface of its size.

	auto pSoft = SoftBackend::create();
	addDefaultSoftKernels(pSoft);
	auto pDevice = GfxDeviceGen2::create(pSoft);

	auto pSource = SoftSurface::create(WGBP(Surface, _.size = size, _.format = PixelFormat::ARGB_8, _.colorSpace = ColorSpace::Linear, _.canvas = true));

	pDevice->beginRender();
	pDevice->beginCanvasUpdate(pSource);
	pDevice->setBlendMode(BlendMode::Replace);
	pDevice->fill(Color::Black);
	pDevice->setBlendMode(BlendMode::Blend);
	pDevice->drawRastermap({ 0, 0 }, pMap);
	pDevice->endCanvasUpdate();
	pDevice->endRender();

	const CoordSPX dest = { 64 * 5, 64 * 3 };
	const RectSPX clip[2] = { { 64 * 2, 64 * 2, 64 * 70, 64 * 50 }, { 64 * 40, 64 * 60, 64 * 80, 64 * 60 } };

	const Color background = Color(800, 1500, 2600, 4096);

	for (int i = 0; i < GfxFlip_size; i++)
	{
		const GfxFlip flip = GfxFlip(i);

		auto drawn = render(TestBackend::Soft, Color::Black, [&](GfxDevice* pDevice) { pDevice->flipDrawRastermap(dest, pMap, flip); });

		auto blitted = render(TestBackend::Soft, Color::Black, [&](GfxDevice* pDevice)
		{
			pDevice->setBlitSource(pSource);
			pDevice->setBlendMode(BlendMode::Replace);
			pDevice->flipBlit(dest, flip);
			pDevice->setBlendMode(BlendMode::Blend);
		});

		std::string what = std::string("Flip ") + toString(flip);

		if (!compare(output, what.c_str(), drawn, "drawn flipped", blitted, "drawn and then flipped", 1))
			return false;

		// In transparent colors over a background, clipped.

		auto scene = [&](GfxDevice* pDevice)
		{
			pDevice->pushClipList(2, clip);
			pDevice->setTintColor(Color(4096, 4096, 4096, 2600));
			pDevice->flipDrawRastermap(dest, pMap, flip);
			pDevice->setTintColor(Color::White);
			pDevice->popClipList();
		};

		auto soft = render(TestBackend::Soft, background, scene);

		if (!compare(output, what.c_str(), soft, "SoftBackend", render(TestBackend::Reference, background, scene), "ReferenceBackend", 2))
			return false;

		if (!compare(output, what.c_str(), render(TestBackend::Linear, background, scene), "LinearBackend", soft, "SoftBackend", 0))
			return false;
	}

	return true;
}

//____ blendModesTest() _______________________________________________________
// A figure in opaque and transparent colors, with pixels shared by several of them and by
// none, is drawn by SoftBackend as by ReferenceBackend in every blend mode, as it is and turned.
// But for BlendFixedColor, which only is Blend on a canvas that is all the fixed color.

bool RastermapTest::blendModesTest(std::ostream& output)
{
	auto shapes = testShapes();
	shapes.erase(shapes.begin());

	for (size_t i = 0; i < shapes.size(); i += 2)
		shapes[i].color.a = 1800;

	auto pFigure = makeFigure(shapes, 4);
	pFigure->generate();

	Rastermap_p pMap = pFigure->rastermap();

	const Color background = Color(1200, 2600, 900, 4096);

	for (BlendMode mode : { BlendMode::Replace, BlendMode::Blend, BlendMode::Add, BlendMode::Subtract, BlendMode::Multiply,
							BlendMode::Invert, BlendMode::Min, BlendMode::Max, BlendMode::Morph })
	{
		for (GfxFlip flip : { GfxFlip::None, GfxFlip::Rot90 })
		{
			auto scene = [&](GfxDevice* pDevice)
			{
				pDevice->fill(RectSPX(64 * 30, 0, 64 * 40, 64 * 128), Color(3600, 800, 2800, 2000));

				pDevice->setMorphFactor(0.4f);
				pDevice->setBlendMode(mode);
				pDevice->flipDrawRastermap({ 64 * 4, 64 * 4 }, pMap, flip);
				pDevice->setBlendMode(BlendMode::Blend);
			};

			std::string what = std::string("BlendMode ") + toString(mode) + (flip == GfxFlip::None ? "" : ", turned");

			if (!compare(output, what.c_str(), render(TestBackend::Soft, background, scene), "SoftBackend", render(TestBackend::Reference, background, scene), "ReferenceBackend", 2))
				return false;
		}
	}

	return true;
}
