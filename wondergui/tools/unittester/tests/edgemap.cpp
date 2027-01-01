
#include "edgemap.h"

#include <wondergui.h>
#include <wax_device_gen2.h>
#include <wax_softbackend.h>
#include <wax_linearbackend.h>
#include <wax_referencebackend.h>
#include <wax_softsurface.h>
#include <wax_softedgemap.h>
#include <wax_softedgemapfactory.h>
#include <wax_circularwarp.h>
#include <wax_perspectivewarp.h>
#include <wax_softkernels_default.h>
#include <wax_edgemap.h>
#include <wax_edgemappolyline.h>
#include <wax_edgemapfigure.h>
#include <wax_c.h>
#include <wax_c_object.h>
#include <wax_edgemapwave.h>
#include <wax_edgemapring.h>
#include <wg_plugininterface.h>
#include <wg_plugincalls.h>
#include <wg_plugingfxdevice.h>
#include <wg_pluginedgemap.h>
#include <wg_pluginedgemapfactory.h>
#include <wax_softsurfacefactory.h>
#include <wax_streambackend.h>
#include <wax_streamplayer.h>
#include <wax_streamencoder.h>
#include <wax_streamedgemap.h>
#include <wax_gfxstream.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <vector>

using namespace wg;
using namespace wax;

/*
	Edgemaps, and polylines made into them by EdgemapPolyline.

	- What EdgemapPolyline makes is compared to what the polyline covers, worked out here by
	  taking many points of each pixel and seeing if they are within half the thickness of
	  the polyline. That is what a polyline with round caps covers, as long as no join is
	  closer to an end than half the thickness.
	- SoftBackend, LinearBackend and ReferenceBackend are compared to each other drawing the
	  same edgemaps.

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

	//____ compareSpecks() ____________________________________________________
	// As compare(), but for single pixels: at most maxOver values may differ by more than
	// tolerance.

	bool compareSpecks(std::ostream& output, const char* pWhat, const Pixels& a, const char* pNameA, const Pixels& b, const char* pNameB, int tolerance, int maxOver)
	{
		int nOver = 0, worst = 0;

		for (size_t i = 0; i < a.size(); i++)
		{
			const int diff = std::abs(int(a[i]) - int(b[i]));

			worst = std::max(worst, diff);
			if (diff > tolerance)
				nOver++;
		}

		if (nOver <= maxOver)
			return true;

		output << pWhat << ": " << nOver << " values differ by more than " << tolerance << " between " << pNameA << " and " << pNameB << ", the most by " << worst << "." << std::endl;
		return false;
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

	EdgemapPolyline_p makePolyline(const TestLine& line, Color color, spx tolerance, LineCaps caps = LineCap::Round)
	{
		auto pPolyline = EdgemapPolyline::create(WGBP(EdgemapPolyline, _.caps = caps, _.color = color,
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

EdgemapTest::EdgemapTest()
{
	// What makes edgemaps of its own, as EdgemapPolyline and EdgemapFigure, makes those the
	// software backends draw, unless given another factory.

	wax::Base::setDefaultEdgemapFactory(SoftEdgemapFactory::create());

	ADD_TEST(contentTest);
	ADD_TEST(sharedListsTest);
	ADD_TEST(limitsTest);
	ADD_TEST(simpleTest);
	ADD_TEST(importSamplesTest);
	ADD_TEST(importOrderTest);
	ADD_TEST(boundsTest);
	ADD_TEST(samplesDrawTest);
	ADD_TEST(tintsTest);
	ADD_TEST(samplesTintsTest);
	ADD_TEST(tileTest);
	ADD_TEST(renderEdgesTest);
	ADD_TEST(axisTest);
	ADD_TEST(warpTest);
	ADD_TEST(cApiTest);
	ADD_TEST(contentTransferTest);
	ADD_TEST(pluginTest);
	ADD_TEST(streamTest);
	ADD_TEST(streamErrorsTest);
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

EdgemapTest::~EdgemapTest()
{
}

//____ contentTest() __________________________________________________________
// Rows, bands and edges come back as they were written.

bool EdgemapTest::contentTest(std::ostream& output)
{
	auto pMap = SoftEdgemap::create(WGBP(Edgemap, _.size = { 10000, 4 }, _.colors = 3));

	TEST_ASSERT(pMap->pixelSize() == SizeI(10000, 4));
	TEST_ASSERT(pMap->nbColors() == 3);
	TEST_ASSERT(pMap->layout() == Edgemap::Layout::Complex && pMap->rowEdges() == 0 && pMap->rowBands(0) == 0 && pMap->rowBands(3) == 0);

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

	Edgemap::Band band = pMap->band(0, 0);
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
	TEST_ASSERT(band.pTop[1] == 640000 && band.pBottom[1] == 640000 && band.pColors[1] == 1);			// Kept within the edgemap.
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

bool EdgemapTest::sharedListsTest(std::ostream& output)
{
	auto pMap = SoftEdgemap::create(WGBP(Edgemap, _.size = { 100, 6 }, _.colors = 3));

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

	Edgemap::Band band = pMap->band(3, 1);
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
// the edgemap empty. It can be written again after that.

bool EdgemapTest::limitsTest(std::ostream& output)
{
	const int c_edges = Edgemap::maxBandEdges();

	TEST_ASSERT(c_edges == 255 && Edgemap::maxColorEntries() == 262144 && Edgemap::maxKeptBands() == 16777216);

	auto pMap = SoftEdgemap::create(WGBP(Edgemap, _.size = { 2000, 1100 }, _.colors = 2));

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
// An edgemap with Layout::Simple has samples for its edges between its rows, is empty until
// they are set, keeps them in order and within itself, and is drawn by SoftBackend,
// LinearBackend and ReferenceBackend alike. Samples can be set again, some of them at a time.
// It is laid out as it guarantees, which is also how the same edges end up when written row by
// row with Layout::Complex, to the byte.

bool EdgemapTest::simpleTest(std::ostream& output)
{
	const int c_rows = 60, c_edges = 4;

	auto pSimple = SoftEdgemap::create(WGBP(Edgemap, _.size = { 120, c_rows }, _.colors = 2, _.edges = c_edges, _.layout = Edgemap::Layout::Simple));
	auto pComplex = SoftEdgemap::create(WGBP(Edgemap, _.size = { 120, c_rows }, _.colors = 2));

	TEST_ASSERT(pSimple->layout() == Edgemap::Layout::Simple && pSimple->rowEdges() == c_edges && pComplex->layout() == Edgemap::Layout::Complex);
	TEST_ASSERT(pSimple->contentBytes() == (c_rows + 1) * c_edges * 4 + c_edges + c_rows * (8 + 4));
	TEST_ASSERT(pSimple->sameRows(0) == 1 && pSimple->maxBands() == 1 && pSimple->maxEdges() == c_edges);

	// The guarantee: a band for each row, a whole row, its lists at the samples of the row and
	// of the next, one list of colors.

	for (int y = 0; y < c_rows; y++)
	{
		TEST_ASSERT(pSimple->rowBands(y) == 1);

		const Edgemap::Band band = pSimple->band(y, 0);
		TEST_ASSERT(band.height == 64 && band.nEdges == c_edges);
		TEST_ASSERT(band.pTop == pSimple->samples(y) && band.pBottom == pSimple->samples(y + 1) && band.pColors == pSimple->band(0, 0).pColors);
	}

	const Color colors[2] = { Color(4096, 800, 300, 4096), Color(300, 900, 4096, 2200) };
	pSimple->setColors(0, 2, colors);
	pComplex->setColors(0, 2, colors);

	// Neither kind takes what is for the other.

	spx one[c_edges] = { 0, 0, 0, 0 };

	TEST_ASSERT(!pComplex->importSamples(one, 0, 1, 0, 1) && !pComplex->setEdgeColor(0, 1) && pComplex->nbSamples() == 0 && pSimple->nbSamples() == c_rows + 1);

	// Edges are for Layout::Simple, which needs them: 1 to 255.

	{
		int nErrors = 0;
		auto pOldHandler = wax::Base::errorHandler();
		wax::Base::setErrorHandler([&nErrors](wax::Error& error) { nErrors++; });

		auto pNone = SoftEdgemap::create(WGBP(Edgemap, _.size = { 10, 10 }, _.layout = Edgemap::Layout::Simple));
		auto pMany = SoftEdgemap::create(WGBP(Edgemap, _.size = { 10, 10 }, _.edges = 256, _.layout = Edgemap::Layout::Simple));
		auto pStray = SoftEdgemap::create(WGBP(Edgemap, _.size = { 10, 10 }, _.edges = 2));
		auto pMost = SoftEdgemap::create(WGBP(Edgemap, _.size = { 10, 10 }, _.edges = 255, _.layout = Edgemap::Layout::Simple));

		wax::Base::setErrorHandler(pOldHandler);

		TEST_ASSERT(!pNone && !pMany && !pStray && pMost && nErrors == 3);
	}
	TEST_ASSERT(!pSimple->importSamples(one, 0, c_edges, 0, c_rows + 2, 1, c_edges) && !pSimple->importSamples(one, 0, c_edges, -1, 1, 1, c_edges) && !pSimple->importSamples(one, 0, c_edges + 1, 0, 1, 1, c_edges) && !pSimple->setEdgeColor(c_edges, 1));

	pSimple->beginContent();
	pSimple->beginRow();
	pSimple->addBand(64);
	pSimple->addEdge(0, 0, 1);
	pSimple->endContent();

	const Color background = Color(800, 1500, 2600, 4096);

	auto simpleScene = [&](GfxDevice* pDevice) { pDevice->drawEdgemap({ 64 * 10, 64 * 8 }, pSimple); };
	auto complexScene = [&](GfxDevice* pDevice) { pDevice->drawEdgemap({ 64 * 10, 64 * 8 }, pComplex); };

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
	TEST_ASSERT(pSimple->importSamples(samples.data(), 0, c_edges, 0, c_rows + 1, 1, c_edges));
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
	TEST_ASSERT(pSimple->importSamples(samples.data() + 20 * c_edges, 0, c_edges, 20, 41, 1, c_edges));
	TEST_ASSERT(pSimple->samples(19)[0] != samples[19 * c_edges] && pSimple->samples(20)[0] == samples[20 * c_edges] && pSimple->samples(41)[0] != samples[41 * c_edges]);

	writeComplex();

	auto changed = render(TestBackend::Soft, background, simpleScene);

	TEST_ASSERT(changed != soft);

	if (!compare(output, "Simple, changed", changed, "simple", render(TestBackend::Soft, background, complexScene), "complex", 0))
		return false;

	// Edges out of order are moved to the one before.

	const spx unruly[c_edges] = { 64 * 50, 64 * 20, -500, 64 * 110 };
	TEST_ASSERT(pSimple->importSamples(unruly, 0, c_edges, 5, 6, 1, c_edges));
	TEST_ASSERT(pSimple->samples(5)[0] == 64 * 50 && pSimple->samples(5)[1] == 64 * 50 && pSimple->samples(5)[2] == 64 * 50 && pSimple->samples(5)[3] == 64 * 110);

	writeComplex();

	return compare(output, "Simple, moved", render(TestBackend::Soft, background, simpleScene), "simple", render(TestBackend::Soft, background, complexScene), "complex", 0);
}

//____ importSamplesTest() ____________________________________________________
// Part of the edges and samples, the source starting
// with sample sampleBegin of edge edgeBegin, as spx and as float, with and without pitches.
// Samples outside the range are left as they were, but for edges that have to give way.

namespace
{
	const SizeI c_importSize = { 40, 9 };			// 10 samples.
	const int c_importEdges = 5;

	spx importValue(int edge, int sample) { return 64 * 4 + edge * 320 + sample * 17; }

	Edgemap_p importMap()
	{
		return SoftEdgemap::create(WGBP(Edgemap, _.size = c_importSize, _.colors = 3, _.edges = c_importEdges, _.layout = Edgemap::Layout::Simple));
	}
}

bool EdgemapTest::importSamplesTest(std::ostream& output)
{
	const int edgeBegin = 1, edgeEnd = 3, sampleBegin = 2, sampleEnd = 5;
	const spx width = c_importSize.w * 64;

	std::vector<spx> spxSource;
	std::vector<float> floatSource;

	for (int edge = edgeBegin; edge < edgeEnd; edge++)
		for (int sample = sampleBegin; sample < sampleEnd; sample++)
		{
			spxSource.push_back(importValue(edge, sample));
			floatSource.push_back(importValue(edge, sample) / float(width));
		}

	auto pSpx = importMap(), pFloat = importMap();

	TEST_ASSERT(pSpx->nbSamples() == 10 && pSpx->rowEdges() == c_importEdges);
	TEST_ASSERT(pSpx->importSamples(spxSource.data(), edgeBegin, edgeEnd, sampleBegin, sampleEnd));
	TEST_ASSERT(pFloat->importSamples(floatSource.data(), edgeBegin, edgeEnd, sampleBegin, sampleEnd));

	for (int edge = 0; edge < c_importEdges; edge++)
		for (int sample = 0; sample < pSpx->nbSamples(); sample++)
		{
			const bool bSample = sample >= sampleBegin && sample < sampleEnd;

			// Edges start at the right side. Edge 0 was right of those imported and comes
			// before them, so it is moved to the first of them. Those after stay.

			spx expected = width;

			if (bSample && edge >= edgeBegin && edge < edgeEnd)
				expected = importValue(edge, sample);
			else if (bSample && edge < edgeBegin)
				expected = importValue(edgeBegin, sample);

			TEST_ASSERT(pSpx->samples(sample)[edge] == expected);
			TEST_ASSERT(std::abs(pFloat->samples(sample)[edge] - expected) <= 1);
		}

	// Interleaved, all edges of a sample before the next sample: an edge pitch of 1 and a
	// sample pitch of the number of edges in the source.

	const int nEdges = edgeEnd - edgeBegin;

	std::vector<spx> interleaved;
	std::vector<float> interleavedFloat;

	for (int sample = sampleBegin; sample < sampleEnd; sample++)
		for (int edge = edgeBegin; edge < edgeEnd; edge++)
		{
			interleaved.push_back(importValue(edge, sample));
			interleavedFloat.push_back(importValue(edge, sample) / float(width));
		}

	auto pPitch = importMap(), pPitchFloat = importMap();

	TEST_ASSERT(pPitch->importSamples(interleaved.data(), edgeBegin, edgeEnd, sampleBegin, sampleEnd, 1, nEdges));
	TEST_ASSERT(pPitchFloat->importSamples(interleavedFloat.data(), edgeBegin, edgeEnd, sampleBegin, sampleEnd, 1, nEdges));

	for (int sample = 0; sample < pSpx->nbSamples(); sample++)
		for (int edge = 0; edge < c_importEdges; edge++)
		{
			TEST_ASSERT(pPitch->samples(sample)[edge] == pSpx->samples(sample)[edge]);
			TEST_ASSERT(pPitchFloat->samples(sample)[edge] == pFloat->samples(sample)[edge]);
		}

	// Nothing imported is fine, outside the edges and samples there are is not.

	TEST_ASSERT(pSpx->importSamples(spxSource.data(), 2, 2, 0, 10) && pSpx->importSamples(spxSource.data(), 0, 2, 4, 4));
	TEST_ASSERT(!pSpx->importSamples(spxSource.data(), 0, 6, 0, 1) && !pSpx->importSamples(spxSource.data(), 3, 2, 0, 1));
	TEST_ASSERT(!pSpx->importSamples(spxSource.data(), 0, 1, 0, 11) && !pSpx->importSamples((const spx*)nullptr, 0, 1, 0, 1));

	return true;
}

//____ importOrderTest() ______________________________________________________
// Edges are kept in order at every sample. Edges that are in order when all of them are in
// end up as given, whichever order and portions they are imported in, as those not imported
// give way to those that are. Among edges imported together an edge left of the one before it
// is moved to it, and all are kept within the edgemap.

bool EdgemapTest::importOrderTest(std::ostream& output)
{
	const int nSamples = c_importSize.h + 1;
	const spx width = c_importSize.w * 64;

	// Two sets of edges, each in order, the second mostly left of the first so that every
	// edge passes where others were.

	auto first = [](int edge, int sample) { return spx(900 + edge * 300 + sample * 23); };
	auto second = [](int edge, int sample) { return spx(100 + edge * 110 + ((sample * 37) % 90)); };

	auto source = [&](int edge, bool bSecond)
	{
		std::vector<spx> v(nSamples);
		for (int i = 0; i < nSamples; i++)
			v[i] = bSecond ? second(edge, i) : first(edge, i);
		return v;
	};

	auto check = [&](Edgemap* pMap, bool bSecond)
	{
		for (int sample = 0; sample < nSamples; sample++)
			for (int edge = 0; edge < c_importEdges; edge++)
				if (pMap->samples(sample)[edge] != (bSecond ? second(edge, sample) : first(edge, sample)))
					return false;
		return true;
	};

	const int orders[4][c_importEdges] = { { 0, 1, 2, 3, 4 }, { 4, 3, 2, 1, 0 }, { 2, 0, 4, 1, 3 }, { 3, 4, 0, 2, 1 } };

	for (int order = 0; order < 4; order++)
	{
		auto pMap = importMap();

		// From empty, an edge at a time.

		for (int i = 0; i < c_importEdges; i++)
		{
			const int edge = orders[order][i];
			TEST_ASSERT(pMap->importSamples(source(edge, false).data(), edge, edge + 1, 0, nSamples));

			for (int sample = 0; sample < nSamples; sample++)
				for (int e = 1; e < c_importEdges; e++)
					TEST_ASSERT(pMap->samples(sample)[e] >= pMap->samples(sample)[e - 1]);
		}

		TEST_ASSERT(check(pMap, false));

		// To the second set, an edge at a time and in two portions of samples each, the later
		// samples first.

		for (int i = 0; i < c_importEdges; i++)
		{
			const int edge = orders[order][i];
			const std::vector<spx> v = source(edge, true);

			TEST_ASSERT(pMap->importSamples(v.data() + 6, edge, edge + 1, 6, nSamples));
			TEST_ASSERT(pMap->importSamples(v.data(), edge, edge + 1, 0, 6));
		}

		TEST_ASSERT(check(pMap, true));

		// And back, two edges at a time.

		for (int i = 0; i < c_importEdges; i++)
		{
			const int edge = std::min(orders[order][i], c_importEdges - 2);
			std::vector<spx> v = source(edge, false), w = source(edge + 1, false);
			v.insert(v.end(), w.begin(), w.end());

			TEST_ASSERT(pMap->importSamples(v.data(), edge, edge + 2, 0, nSamples));
		}

		TEST_ASSERT(check(pMap, false));
	}

	// Out of order among those imported together: moved to the one before. Samples may be
	// outside the edgemap, up to maxSamplePosition() from its left side. Then one edge in
	// the middle, which the others give way to.

	auto pMap = importMap();

	const spx unruly[c_importEdges] = { 800, 500, -70, width + 300, 1200 };
	TEST_ASSERT(pMap->importSamples(unruly, 0, c_importEdges, 3, 4, 1, c_importEdges));

	const spx* p = pMap->samples(3);
	TEST_ASSERT(p[0] == 800 && p[1] == 800 && p[2] == 800 && p[3] == width + 300 && p[4] == width + 300);

	const spx outside[c_importEdges] = { -2000000000, -900, -900, 5000, 2000000000 };
	const float outsideFloat[c_importEdges] = { -1e12f, -0.25f, -0.25f, 1.5f, 1e12f };
	const spx most = Edgemap::maxSamplePosition();

	TEST_ASSERT(most == 64 * 1048576);
	TEST_ASSERT(pMap->importSamples(outside, 0, c_importEdges, 3, 4, 1, c_importEdges));
	TEST_ASSERT(p[0] == -most && p[1] == -900 && p[2] == -900 && p[3] == 5000 && p[4] == most);

	TEST_ASSERT(pMap->importSamples(outsideFloat, 0, c_importEdges, 3, 4, 1, c_importEdges));
	TEST_ASSERT(p[0] == -most && p[1] == -width / 4 && p[2] == -width / 4 && p[3] == width * 3 / 2 && p[4] == most);

	const spx ordered[c_importEdges] = { 100, 300, 500, 700, 900 };
	const spx middle = 400, further = 800;

	TEST_ASSERT(pMap->importSamples(ordered, 0, c_importEdges, 3, 4, 1, c_importEdges));
	TEST_ASSERT(pMap->importSamples(&middle, 1, 2, 3, 4));
	TEST_ASSERT(p[0] == 100 && p[1] == 400 && p[2] == 500 && p[3] == 700 && p[4] == 900);

	TEST_ASSERT(pMap->importSamples(&further, 1, 2, 3, 4));
	TEST_ASSERT(p[0] == 100 && p[1] == 800 && p[2] == 800 && p[3] == 800 && p[4] == 900);

	const spx back = 50;
	TEST_ASSERT(pMap->importSamples(&back, 3, 4, 3, 4));
	TEST_ASSERT(p[0] == 50 && p[1] == 50 && p[2] == 50 && p[3] == 50 && p[4] == 900);

	// Other samples were not touched.

	TEST_ASSERT(pMap->samples(2)[0] == width && pMap->samples(4)[4] == width);

	return true;
}

//____ boundsTest() ___________________________________________________________
// Edgemap::exportBounds(): for each section the least position of one edge and the greatest
// of another, among the samples from that at its first row to that at the end of its last.
// A section before the first sample or beginning at the last has none.

bool EdgemapTest::boundsTest(std::ostream& output)
{
	const int c_length = 57, c_across = 30, c_edges = 4;
	const int nSamples = c_length + 1;

	std::vector<spx> samples(c_edges * nSamples);

	for (int e = 0; e < c_edges; e++)
		for (int i = 0; i < nSamples; i++)
			samples[e * nSamples + i] = spx(64 * 3 + e * 64 * 6 + std::sin(i * 0.37 + e) * 150 + ((i * 53) % 61));

	auto pMap = SoftEdgemap::create(WGBP(Edgemap, _.size = { c_across, c_length }, _.colors = 3, _.edges = c_edges, _.layout = Edgemap::Layout::Simple));

	TEST_ASSERT(pMap->importSamples(samples.data(), 0, c_edges, 0, nSamples));

	const int sections[6] = { 1, 3, 4, 7, 12, 20 };
	const int widths[5] = { 1, 4, 5, 16, 80 };
	const int offsets[7] = { 0, 3, 16, -1, -9, 60, -100 };

	for (int nSections : sections)
		for (int width : widths)
			for (int offset : offsets)
				for (int first = 0; first < c_edges; first++)
				{
					const int last = (first * 3 + 1) % c_edges;

					std::vector<spx> expected(nSections * 3, 12345), got(nSections * 3, 12345);

					for (int section = 0; section < nSections; section++)
					{
						const int begin = section * width - offset;

						spx least = INT_MAX, greatest = INT_MIN;

						if (begin < c_length)
						{
							for (int i = std::max(begin, 0); i <= std::min(begin + width, c_length); i++)
							{
								least = std::min(least, pMap->samples(i)[first]);
								greatest = std::max(greatest, pMap->samples(i)[last]);
							}
						}

						expected[section * 3] = least;
						expected[section * 3 + 1] = greatest;
					}

					pMap->exportBounds(got.data(), nSections, width, first, last, offset, 3);

					if (got != expected)
					{
						output << "exportBounds() of " << nSections << " sections " << width << " wide, offset " << offset << ", edges " << first << " and " << last << " is not what the samples have." << std::endl;
						return false;
					}
				}

	// Not for other layouts, and not for edges there are not.

	auto pComplex = SoftEdgemap::create(WGBP(Edgemap, _.size = { c_across, c_length }));

	spx untouched[2] = { 7, 7 };
	pComplex->exportBounds(untouched, 1, 4, 0, 0);
	pMap->exportBounds(untouched, 1, 4, 0, c_edges);
	TEST_ASSERT(untouched[0] == 7 && untouched[1] == 7);

	return true;
}

//____ samplesDrawTest() ______________________________________________________
// An edgemap with Layout::Simple given samples is drawn by SoftBackend within 2 levels of
// ReferenceBackend, with each of the twelve flips. Also after new samples for some of the
// edges and rows, imported in portions, with edges that cross, with edges that leave the
// edgemap, where LinearBackend draws as SoftBackend, and with an edge at its left side.

bool EdgemapTest::samplesDrawTest(std::ostream& output)
{
	const int c_length = 70, c_across = 50, c_edges = 4;
	const int nSamples = c_length + 1;

	const Color colors[c_edges + 1] = { Color::Transparent, Color(4096, 1500, 300, 4096), Color(300, 1900, 4096, 2500), Color(600, 4096, 900, 4096), Color::Transparent };

	auto makeSamples = [&](int phase, int edge)
	{
		std::vector<spx> v(nSamples);

		for (int i = 0; i < nSamples; i++)
		{
			const double top = 14 + std::sin((i + phase * 3) / 9.0) * 9 + std::sin(i / 2.3 + phase) * 2;
			const double bottom = 36 + std::sin((i + phase) / 14.0) * 8;
			const double at[c_edges] = { top - 2.3, top + 1.1, bottom - 0.6, bottom + 3.7 };

			v[i] = spx(at[edge] * 64);
		}

		return v;
	};

	auto pMap = SoftEdgemap::create(WGBP(Edgemap, _.size = { c_across, c_length }, _.colors = c_edges, _.edges = c_edges, _.layout = Edgemap::Layout::Simple));

	pMap->setColors(0, c_edges, colors + 1);

	for (int e = 0; e < c_edges; e++)
	{
		const std::vector<spx> v = makeSamples(0, e);
		TEST_ASSERT(pMap->importSamples(v.data(), e, e + 1, 0, nSamples));
	}

	const Color background = Color(800, 1500, 2600, 4096);
	const CoordSPX dest = { 64 * 20, 64 * 30 };

	// With a flip it is drawn as without it.

	auto softAsReference = [&](const char* pWhat, Edgemap* p, GfxFlip flip)
	{
		auto draw = [&](GfxDevice* pDevice) { pDevice->flipDrawEdgemap(dest, p, flip); };

		return compare(output, pWhat, render(TestBackend::Soft, background, draw), "SoftBackend", render(TestBackend::Reference, background, draw), "ReferenceBackend", 2);
	};

	for (int i = 0; i < GfxFlip_size; i++)
	{
		if (!softAsReference(toString(GfxFlip(i)), pMap, GfxFlip(i)))
			return false;
	}

	// New samples for some edges and rows, in the portions a chart imports them in.

	auto drawBoth = [&](const char* pWhat) { return softAsReference(pWhat, pMap, GfxFlip::Rot90FlipX); };

	auto before = render(TestBackend::Soft, background, [&](GfxDevice* pDevice) { pDevice->flipDrawEdgemap(dest, pMap, GfxFlip::Rot90FlipX); });

	{
		std::vector<spx> top = makeSamples(5, 0), topInner = makeSamples(5, 1);
		top.insert(top.end(), topInner.begin(), topInner.end());

		// Edges 0 and 1, samples 20 to 50, interleaved source with pitches.

		std::vector<spx> part;
		for (int i = 20; i < 50; i++)
		{
			part.push_back(top[i]);
			part.push_back(top[nSamples + i]);
		}

		TEST_ASSERT(pMap->importSamples(part.data(), 0, 2, 20, 50, 1, 2));

		// Edge 3, the last samples.

		const std::vector<spx> bottom = makeSamples(1, 3);
		TEST_ASSERT(pMap->importSamples(bottom.data() + 40, 3, 4, 40, nSamples));
	}

	TEST_ASSERT(before != render(TestBackend::Soft, background, [&](GfxDevice* pDevice) { pDevice->flipDrawEdgemap(dest, pMap, GfxFlip::Rot90FlipX); }));

	if (!drawBoth("New samples"))
		return false;

	// Edges that cross. An edge left of the one before it is moved to it when the edges are
	// imported, among those that come together.

	{
		std::vector<spx> all;

		for (int e = 0; e < c_edges; e++)
		{
			std::vector<spx> v = makeSamples(3, e);

			if (e == 2)
				for (int i = 25; i < 45; i++)
					v[i] -= spx(64 * 26 * std::sin((i - 25) * 3.14159 / 20));			// Dips above edges 0 and 1.

			all.insert(all.end(), v.begin(), v.end());
		}

		TEST_ASSERT(pMap->importSamples(all.data(), 0, c_edges, 0, nSamples));

		if (!drawBoth("Crossing edges"))
			return false;
	}

	// Edges that leave the edgemap, left and right, between two samples and for a stretch.

	{
		std::vector<spx> all;

		for (int e = 0; e < c_edges; e++)
		{
			std::vector<spx> v = makeSamples(4, e);

			for (int i = 0; i < nSamples; i++)
				v[i] = spx((v[i] - 64 * 25) * 2.3 + 64 * 25 + (e - 1.5) * 300);			// Spread out from the middle.

			all.insert(all.end(), v.begin(), v.end());
		}

		TEST_ASSERT(*std::min_element(all.begin(), all.end()) < -64 * 5 && *std::max_element(all.begin(), all.end()) > 64 * (c_across + 5));
		TEST_ASSERT(pMap->importSamples(all.data(), 0, c_edges, 0, nSamples));

		if (!drawBoth("Edges leaving"))
			return false;

		auto byMap = render(TestBackend::Soft, background, [&](GfxDevice* pDevice) { pDevice->flipDrawEdgemap(dest, pMap, GfxFlip::Rot90FlipX); });

		if (!compare(output, "Edges leaving", render(TestBackend::Linear, background, [&](GfxDevice* pDevice) { pDevice->flipDrawEdgemap(dest, pMap, GfxFlip::Rot90FlipX); }), "LinearBackend", byMap, "SoftBackend", 0))
			return false;
	}

	// A color from the left side: an edge more, at the left side of the edgemap.

	const Color allColors[c_edges + 1] = { Color(2000, 2000, 300, 3000), colors[1], colors[2], colors[3], Color::Transparent };

	auto pMap2 = SoftEdgemap::create(WGBP(Edgemap, _.size = { c_across, c_length }, _.colors = c_edges, _.edges = c_edges + 1, _.layout = Edgemap::Layout::Simple));

	pMap2->setColors(0, c_edges, allColors);

	const std::vector<spx> zeros(nSamples, 0);
	TEST_ASSERT(pMap2->importSamples(zeros.data(), 0, 1, 0, nSamples));

	for (int e = 0; e < c_edges; e++)
	{
		const std::vector<spx> v = makeSamples(2, e);
		TEST_ASSERT(pMap2->importSamples(v.data(), e + 1, e + 2, 0, nSamples));
	}

	return softAsReference("Edge at the left side", pMap2, GfxFlip::Rot90FlipX);
}

//____ tintsTest() ___________________________________________________________
// Colors that are Tints, over the edgemap, and the tint of the device, over the canvas:
// gradients along x, along y, both ways and radial, flat ones among them, in all twelve flips
// and with a device tint that is none, one color, a gradient either way and both. SoftBackend
// draws them within 3 levels of ReferenceBackend, and LinearBackend within 2 of SoftBackend.

bool EdgemapTest::tintsTest(std::ostream& output)
{
	// A map with bands, edges that lean and runs in every color, 5 colors.

	auto pMap = SoftEdgemap::create(WGBP(Edgemap, _.size = { 70, 44 }, _.colors = 5));

	pMap->beginContent();

	for (int row = 0; row < 44; row++)
	{
		pMap->beginRow();

		if (row < 3 || row >= 41)
			continue;

		if (row == 3)
		{
			pMap->addBand(40);						// Begins inside the row.
			pMap->addEdge(64 * 4, 64 * 4, 1);
			pMap->addEdge(64 * 66, 64 * 66, 0);
			continue;
		}

		pMap->addBand(64);
		pMap->addEdge(64 * 4, 64 * 4, 1);
		pMap->addEdge(64 * 14 + row * 20, 64 * 14 + row * 20 + 20, 2);
		pMap->addEdge(64 * 30 + 13, 64 * 30 + 13, row >= 20 && row < 30 ? 5 : 3);
		pMap->addEdge(64 * 44 - row * 9, 64 * 44 - row * 9 - 9, 4);
		pMap->addEdge(64 * 58 + 40, 64 * 58 + 40, 1);
		pMap->addEdge(64 * 66, 64 * 66, 0);
	}

	TEST_ASSERT(pMap->endContent());

	const Color flat[5] = { Color(4096, 900, 400, 4096), Color(400, 4096, 900, 3000), Color(900, 400, 4096, 4096), Color(4096, 4096, 500, 2000), Color(300, 300, 300, 4096) };

	const Tint_p alongX = Tint::create(Color(4096, 600, 600, 4096), Color(600, 600, 4096, 4096), { 0, 0 }, { 1, 0 });
	const Tint_p alongY = Tint::create(Color(4096, 4096, 300, 4096), Color(300, 2000, 300, 1200), { 0, 0 }, { 0, 1 });
	const Tint_p both = Tint::create({ { 0.f, Color(4096, 4096, 4096, 4096) }, { 0.5f, Color(4096, 500, 3000, 2500) }, { 1.f, Color(200, 200, 1500, 4096) } }, { 0, 0 }, { 1, 1 });
	const Tint_p radial = Tint::create(WGBP(Tint, _.shape = TintShape::Radial, _.stops = { { 0.f, Color(4096, 4096, 4096, 4096) }, { 1.f, Color(4096, 1000, 200, 800) } }));
	const Tint_p oneStop = Tint::create(Color(1000, 3000, 2000, 3500));

	TEST_ASSERT(!pMap->hasTints() && pMap->tints()[0] == nullptr);

	// Sets of colors: which of the five are tints, and of which kind.

	struct ColorSet { const char* pName; Tint_p tints[5]; };

	const ColorSet sets[6] = {
		{ "flat",				{ nullptr, nullptr, nullptr, nullptr, nullptr } },
		{ "along x",			{ alongX, nullptr, alongX, nullptr, nullptr } },
		{ "along y",			{ nullptr, alongY, nullptr, alongY, nullptr } },
		{ "along x and y",		{ alongX, alongY, nullptr, nullptr, oneStop } },
		{ "both ways",			{ both, nullptr, alongY, both, nullptr } },
		{ "radial and others",	{ radial, alongX, both, oneStop, alongY } } };

	// Tints of the device.

	const Tint_p deviceX = Tint::create(Color(4096, 4096, 4096, 4096), Color(1500, 4096, 2500, 1500), { 0, 0 }, { 1, 0 });
	const Tint_p deviceY = Tint::create(Color(4096, 2000, 2000, 4096), Color(4096, 4096, 4096, 800), { 0, 0 }, { 0, 1 });
	const Tint_p deviceBoth = Tint::create(Color(4096, 4096, 4096, 4096), Color(2000, 2000, 4096, 2000), { 0, 0 }, { 1, 1 });

	struct DeviceTint { const char* pName; Tint_p pTint; Color color; };

	const DeviceTint deviceTints[5] = {
		{ "no device tint",		nullptr,	Color::White },
		{ "device color",		nullptr,	Color(3000, 4096, 3500, 2800) },
		{ "device tint x",		deviceX,	Color::White },
		{ "device tint y",		deviceY,	Color(4096, 4096, 4096, 3600) },
		{ "device tint both",	deviceBoth,	Color::White } };

	const Color background = Color(800, 1500, 2600, 4096);
	const CoordSPX dest = { 64 * 20, 64 * 24 };

	for (const ColorSet& set : sets)
	{
		pMap->setColors(0, 5, flat);
		TEST_ASSERT(pMap->setTints(0, 5, set.tints));

		int nTints = 0;
		for (int i = 0; i < 5; i++)
		{
			TEST_ASSERT(pMap->tints()[i] == set.tints[i]);
			nTints += set.tints[i] ? 1 : 0;
		}

		TEST_ASSERT(pMap->hasTints() == (nTints > 0));

		for (const DeviceTint& deviceTint : deviceTints)
		{
			for (int i = 0; i < GfxFlip_size; i++)
			{
				auto scene = [&](GfxDevice* pDevice)
				{
					if (deviceTint.pTint)
						pDevice->setTint({ 64 * 10, 64 * 10, 64 * 100, 64 * 100 }, deviceTint.pTint);

					pDevice->setTintColor(deviceTint.color);
					pDevice->flipDrawEdgemap(dest, pMap, GfxFlip(i));
					pDevice->setTintColor(Color::White);

					if (deviceTint.pTint)
						pDevice->clearTint();
				};

				char what[200];
				snprintf(what, 200, "Tints %s, %s, %s", set.pName, deviceTint.pName, toString(GfxFlip(i)));

				auto soft = render(TestBackend::Soft, background, scene);

				if (!compare(output, what, soft, "SoftBackend", render(TestBackend::Reference, background, scene), "ReferenceBackend", 3))
					return false;

				// LinearBackend draws in two parts. Colors of a tint are taken from a table, the
				// nearest entry to a position that is stepped along from where the part being
				// drawn begins, so the same pixel can get the entry next to the one it gets when
				// stepped from elsewhere: 2 levels apart at most for these gradients.

				if (i % 5 == 0 && !compare(output, what, render(TestBackend::Linear, background, scene), "LinearBackend", soft, "SoftBackend", 2))
					return false;
			}
		}
	}

	// A flat color set over a tint takes its place, and a null among tints leaves what was.

	pMap->setTints(0, 5, sets[5].tints);
	TEST_ASSERT(pMap->setColor(1, Color::Red) && pMap->tints()[1] == nullptr && pMap->tints()[0] == radial && pMap->hasTints());

	const Tint_p some[2] = { nullptr, alongY };
	TEST_ASSERT(pMap->setTints(0, 2, some) && pMap->tints()[0] == radial && pMap->tints()[1] == alongY);
	TEST_ASSERT(!pMap->setTints(4, 6, some) && !pMap->setTints(0, 1, nullptr));

	pMap->setColors(0, 5, flat);
	TEST_ASSERT(!pMap->hasTints());

	return true;
}

//____ samplesTintsTest() _____________________________________________________
// An edgemap with Layout::Simple whose colors are Tints is drawn by SoftBackend within 2
// levels of ReferenceBackend, with Tints along its rows, across them and both ways, a flat
// color among them, in four flips and with a tint on the device.

bool EdgemapTest::samplesTintsTest(std::ostream& output)
{
	const int c_length = 70, c_across = 50, c_edges = 4;
	const int nSamples = c_length + 1;

	std::vector<spx> samples;

	for (int e = 0; e < c_edges; e++)
		for (int i = 0; i < nSamples; i++)
		{
			const double top = 14 + std::sin(i / 9.0) * 9 + std::sin(i / 2.3) * 2;
			const double bottom = 36 + std::sin(i / 14.0) * 8;
			const double at[c_edges] = { top - 2.3, top + 1.1, bottom - 0.6, bottom + 3.7 };

			samples.push_back(spx(at[e] * 64));
		}

	auto tints = [&](CoordF begin, CoordF end, Tint_p* pForMap)
	{
		const Color from[3] = { Color(4096, 1500, 300, 4096), Color(300, 1900, 4096, 4096), Color(600, 4096, 900, 4096) };
		const Color to[3] = { Color(1000, 200, 200, 1000), Color(4096, 4096, 4096, 2500), Color(100, 100, 100, 4096) };

		for (int i = 0; i < 3; i++)
		{
			pForMap[i] = (i == 1) ? nullptr : Tint::create(from[i], to[i], begin, end);
		}
	};

	const Color colors[c_edges + 1] = { Color::Transparent, Color::Black, Color(300, 1900, 4096, 2500), Color::Black, Color::Transparent };

	const CoordF directions[3][2] = { { { 0, 0 }, { 1, 0 } }, { { 0, 0 }, { 0, 1 } }, { { 0.1f, 0 }, { 0.8f, 1 } } };
	const char* names[3] = { "along the rows", "across the rows", "both ways" };

	const GfxFlip mapFlips[4] = { GfxFlip::Rot90FlipX, GfxFlip::FlipX, GfxFlip::Rot270, GfxFlip::Rot180 };

	const Tint_p deviceTint = Tint::create(Color(4096, 4096, 4096, 4096), Color(2000, 3000, 4096, 1500), { 0, 0 }, { 1, 1 });

	const Color background = Color(800, 1500, 2600, 4096);
	const CoordSPX dest = { 64 * 20, 64 * 30 };

	for (int d = 0; d < 3; d++)
	{
		Tint_p forMap[3];
		tints(directions[d][0], directions[d][1], forMap);

		auto pMap = SoftEdgemap::create(WGBP(Edgemap, _.size = { c_across, c_length }, _.colors = 3, _.edges = c_edges, _.layout = Edgemap::Layout::Simple));

		pMap->setColors(0, 3, colors + 1);
		pMap->setTints(0, 3, forMap);
		pMap->importSamples(samples.data(), 0, c_edges, 0, nSamples);

		for (int f = 0; f < 4; f++)
			for (int withDeviceTint = 0; withDeviceTint < 2; withDeviceTint++)
			{
				auto scene = [&](GfxDevice* pDevice)
				{
					if (withDeviceTint)
						pDevice->setTint({ 64 * 10, 64 * 10, 64 * 100, 64 * 100 }, deviceTint);

					pDevice->flipDrawEdgemap(dest, pMap, mapFlips[f]);

					if (withDeviceTint)
						pDevice->clearTint();
				};

				char what[200];
				snprintf(what, 200, "Tints %s, %s%s", names[d], toString(mapFlips[f]), withDeviceTint ? ", device tint" : "");

				auto byMap = render(TestBackend::Soft, background, scene);

				TEST_ASSERT(byMap != render(TestBackend::Soft, background, [](GfxDevice*) {}));

				if (!compare(output, what, byMap, "SoftBackend", render(TestBackend::Reference, background, scene), "ReferenceBackend", 2))
					return false;
			}
	}

	return true;
}

//____ tileTest() ____________________________________________________________
// An edgemap repeated over a rectangle: any edgemap, with flips and shifts either way,
// drawn by SoftBackend within 2 levels of ReferenceBackend and by LinearBackend as SoftBackend.
// An edgemap with Layout::Simple made as tiling has a sample for each row, its edges going on
// from the last row into the first.

bool EdgemapTest::tileTest(std::ostream& output)
{
	const Color background = Color(800, 1500, 2600, 4096);

	// A complex one: a slanted bar and a dot, with nothing around them.

	auto pFigure = EdgemapFigure::create();

	const CoordSPX bar[4] = { { 64 * 2, 64 * 3 }, { 64 * 9, 64 * 1 }, { 64 * 30, 64 * 19 }, { 64 * 24, 64 * 22 } };
	pFigure->addPolygon(4, bar, Color(4096, 1200, 300, 4096));
	pFigure->addEllipse({ 64 * 4, 64 * 14, 64 * 9, 64 * 7 }, Color(300, 2000, 4096, 2600));
	pFigure->generate();

	Edgemap_p pMap = pFigure->edgemap();
	TEST_ASSERT(pMap && !pMap->isTiling());

	const RectSPX area = { 64 * 9, 64 * 12, 64 * 101, 64 * 97 };
	const CoordSPX shifts[4] = { { 0, 0 }, { 64 * 13, -64 * 7 }, { -64 * 40, 64 * 55 }, { 64 * 300, 64 * 200 } };

	for (int i = 0; i < GfxFlip_size; i += 1)
	{
		const CoordSPX shift = shifts[i % 4];

		auto scene = [&](GfxDevice* pDevice) { pDevice->flipTileEdgemap(area, pMap, GfxFlip(i), shift); };

		auto soft = render(TestBackend::Soft, background, scene);

		TEST_ASSERT(soft != render(TestBackend::Soft, background, [](GfxDevice*) {}));

		if (!compare(output, toString(GfxFlip(i)), soft, "SoftBackend", render(TestBackend::Reference, background, scene), "ReferenceBackend", 2))
			return false;

		if (!compare(output, toString(GfxFlip(i)), render(TestBackend::Linear, background, scene), "LinearBackend", soft, "SoftBackend", 0))
			return false;
	}

	// Nothing is drawn outside the rectangle, and one copy at its corner is the edgemap there.

	{
		auto tiled = render(TestBackend::Soft, background, [&](GfxDevice* pDevice) { pDevice->tileEdgemap({ 64 * 20, 64 * 20, pMap->pixelSize().w * 64, pMap->pixelSize().h * 64 }, pMap); });
		auto drawn = render(TestBackend::Soft, background, [&](GfxDevice* pDevice) { pDevice->drawEdgemap({ 64 * 20, 64 * 20 }, pMap); });

		if (!compare(output, "One copy", tiled, "tiled", drawn, "drawn", 0))
			return false;
	}

	// A tiling simple edgemap.

	const int c_length = 32, c_across = 20, c_edges = 3;

	std::vector<spx> samples;

	for (int e = 0; e < c_edges; e++)
		for (int i = 0; i < c_length; i++)
		{
			const double a = i * 2 * 3.14159265 / c_length;
			const double at[c_edges] = { 3 + std::sin(a) * 2, 9 + std::sin(a * 2) * 3.5, 16 + std::cos(a * 3) * 2.5 };		// They don't cross.

			samples.push_back(spx(at[e] * 64));
		}

	const Color colors[c_edges + 1] = { Color::Transparent, Color(4096, 1500, 300, 4096), Color(300, 1900, 4096, 2500), Color::Transparent };

	auto pSimple = SoftEdgemap::create(WGBP(Edgemap, _.size = { c_across, c_length }, _.colors = 2, _.edges = c_edges, _.layout = Edgemap::Layout::Simple, _.tiling = true));

	TEST_ASSERT(pSimple->isTiling() && pSimple->nbSamples() == c_length);

	pSimple->setColors(0, 2, colors + 1);
	pSimple->setEdgeColor(2, 0);

	TEST_ASSERT(!pSimple->importSamples(samples.data(), 0, c_edges, 0, c_length + 1));
	TEST_ASSERT(pSimple->importSamples(samples.data(), 0, c_edges, 0, c_length));

	// The bottom of the last row is the first sample, also when that is imported again alone.

	for (int e = 0; e < c_edges; e++)
		TEST_ASSERT(pSimple->band(c_length - 1, 0).pBottom[e] == pSimple->samples(0)[e] && pSimple->samples(0)[e] == samples[e * c_length]);

	const spx moved = samples[0] + 30;
	TEST_ASSERT(pSimple->importSamples(&moved, 0, 1, 0, 1));
	TEST_ASSERT(pSimple->band(c_length - 1, 0).pBottom[0] == moved);

	const GfxFlip mapFlips[3] = { GfxFlip::Rot90FlipX, GfxFlip::FlipX, GfxFlip::Rot270 };

	for (int i = 0; i < 3; i++)
	{
		const CoordSPX shift = shifts[i + 1];

		auto tile = [&](GfxDevice* pDevice) { pDevice->flipTileEdgemap(area, pSimple, mapFlips[i], shift); };

		auto byMap = render(TestBackend::Soft, background, tile);

		TEST_ASSERT(byMap != render(TestBackend::Soft, background, [](GfxDevice*) {}));

		if (!compare(output, "Tiling", byMap, "SoftBackend", render(TestBackend::Reference, background, tile), "ReferenceBackend", 2))
			return false;
	}

	// Not for other layouts.

	auto pNot = SoftEdgemap::create(WGBP(Edgemap, _.size = { 10, 10 }, _.tiling = true));
	TEST_ASSERT(pNot && !pNot->isTiling());

	return true;
}

//____ renderEdgesTest() _____________________________________________________
// With fewer edges to draw than a band has, its first ones are drawn and the color right of
// the last of them goes on to the right side: it is the edgemap made with those edges only.
// The edges not drawn are kept and come back, and can be imported meanwhile.

bool EdgemapTest::renderEdgesTest(std::ostream& output)
{
	const int c_length = 60, c_across = 50, c_edges = 6;
	const int nSamples = c_length + 1;

	std::vector<spx> samples;

	for (int e = 0; e < c_edges; e++)
		for (int i = 0; i < nSamples; i++)
			samples.push_back(spx((4 + e * 7 + std::sin(i / 6.0 + e) * 2.5) * 64));

	const Color colors[c_edges + 1] = { Color::Transparent, Color(4096, 1500, 300, 4096), Color(300, 1900, 4096, 2500), Color(600, 4096, 900, 4096),
										Color(4096, 4096, 300, 3000), Color(2000, 300, 4096, 4096), Color::Transparent };

	auto pMap = SoftEdgemap::create(WGBP(Edgemap, _.size = { c_across, c_length }, _.colors = c_edges - 1, _.edges = c_edges, _.layout = Edgemap::Layout::Simple));

	pMap->setColors(0, c_edges - 1, colors + 1);
	pMap->importSamples(samples.data(), 0, c_edges, 0, nSamples);

	TEST_ASSERT(pMap->renderEdges() == Edgemap::maxBandEdges() && pMap->band(0, 0).nEdges == c_edges);
	TEST_ASSERT(!pMap->setRenderEdges(-1));

	const Color background = Color(800, 1500, 2600, 4096);
	const CoordSPX dest = { 64 * 20, 64 * 30 };

	auto drawMap = [&](TestBackend backend) { return render(backend, background, [&](GfxDevice* pDevice) { pDevice->flipDrawEdgemap(dest, pMap, GfxFlip::Rot90FlipX); }); };

	const auto all = drawMap(TestBackend::Soft);

	for (int n : { 3, 1, 5, 6, 2 })
	{
		TEST_ASSERT(pMap->setRenderEdges(n));
		TEST_ASSERT(pMap->renderEdges() == n && pMap->band(7, 0).nEdges == n);

		// The lists are as they were: the bottom of a row is the top of the next, all edges.

		TEST_ASSERT(pMap->band(7, 0).pBottom == pMap->band(8, 0).pTop && pMap->band(7, 0).pBottom == pMap->band(7, 0).pTop + c_edges);

		const auto soft = drawMap(TestBackend::Soft);

		TEST_ASSERT((soft == all) == (n == c_edges));

		char what[40];
		snprintf(what, 40, "%d edges", n);

		// One with those edges only, its last color the one right of the last of them.

		auto pFewer = SoftEdgemap::create(WGBP(Edgemap, _.size = { c_across, c_length }, _.colors = c_edges - 1, _.edges = n, _.layout = Edgemap::Layout::Simple));

		pFewer->setColors(0, c_edges - 1, colors + 1);
		pFewer->importSamples(samples.data(), 0, n, 0, nSamples, nSamples);

		if (!compare(output, what, soft, "edges left out", render(TestBackend::Soft, background, [&](GfxDevice* pDevice) { pDevice->flipDrawEdgemap(dest, pFewer, GfxFlip::Rot90FlipX); }), "made without them", 0))
			return false;

		if (!compare(output, what, soft, "SoftBackend", drawMap(TestBackend::Reference), "ReferenceBackend", 2))
			return false;

		if (!compare(output, what, drawMap(TestBackend::Linear), "LinearBackend", soft, "SoftBackend", 0))
			return false;
	}

	// None of them: nothing is drawn. Samples of edges not drawn are imported as any.

	TEST_ASSERT(pMap->setRenderEdges(0));
	TEST_ASSERT(drawMap(TestBackend::Soft) == render(TestBackend::Soft, background, [](GfxDevice*) {}));

	const std::vector<spx> moved(nSamples, 64 * 45);
	TEST_ASSERT(pMap->importSamples(moved.data(), 5, 6, 0, nSamples) && pMap->samples(3)[5] == 64 * 45);

	// More than there are is all of them.

	TEST_ASSERT(pMap->setRenderEdges(1000) && pMap->renderEdges() == Edgemap::maxBandEdges() && pMap->band(0, 0).nEdges == c_edges);
	TEST_ASSERT(drawMap(TestBackend::Soft) != all);

	return true;
}

//____ axisTest() _____________________________________________________________
//
// With Axis::Y an edgemap is what the same content with Axis::X is with x and y having changed
// places: drawn in each of the twelve ways, tiled and through a Warpmap it is, to the level, the
// one with Axis::X drawn turned with Tints turned by hand. Its size is as seen.
//
// And figures and polylines look the same with either axis, and choose the better one.

bool EdgemapTest::axisTest(std::ostream& output)
{
	const Color background = Color(800, 1500, 2600, 4096);
	const Color yellow(4096, 4096, 0, 4096), cyan(0, 4096, 4096, 2500), red(4096, 300, 200, 4096);

	// Tints, and the same with x and y having changed places.

	auto radial = [&](CoordF center, SizeF radius, TintRadius mode) { return Tint::create(WGBP(Tint, _.shape = TintShape::Radial, _.center = center, _.radius = radius, _.radiusMode = mode, _.stops = { { 0.f, yellow }, { 1.f, cyan } })); };

	const Tint_p slanted = Tint::create(yellow, cyan, { 0.1f, 0.2f }, { 0.5f, 0.9f }), slantedTurned = Tint::create(yellow, cyan, { 0.2f, 0.1f }, { 0.9f, 0.5f });
	const Tint_p oval = radial({ 0.3f, 0.6f }, { 0.5f, 0.25f }, TintRadius::Fit), ovalTurned = radial({ 0.6f, 0.3f }, { 0.25f, 0.5f }, TintRadius::Fit);
	const Tint_p circle = radial({ 0.7f, 0.4f }, { 0.6f, 0.2f }, TintRadius::Circle), circleTurned = radial({ 0.4f, 0.7f }, { 0.6f, 0.2f }, TintRadius::Circle);

	const std::pair<Tint_p, Tint_p> tints[] = { { nullptr, nullptr }, { slanted, slantedTurned }, { oval, ovalTurned }, { circle, circleTurned }, { Tint::mix(slanted, oval, 0.4f), Tint::mix(slantedTurned, ovalTurned, 0.4f) } };

	// The flip that is a change of places of x and y and then the other.

	const GfxFlip turned[GfxFlip_size] = { GfxFlip::Rot90FlipX, GfxFlip::Rot90, GfxFlip::Rot270, GfxFlip::FlipX, GfxFlip::None, GfxFlip::Rot180, GfxFlip::Rot90FlipY, GfxFlip::Rot270, GfxFlip::Rot90, GfxFlip::FlipY, GfxFlip::Rot180, GfxFlip::None };

	// Content of 40 by 27, without symmetry.

	const SizeI content = { 40, 27 };

	auto pFigure = EdgemapFigure::create(WGBP(EdgemapFigure, _.axis = Axis::X));
	const CoordSPX shape[5] = { { 0, 64 * 2 }, { 64 * 40, 0 }, { 64 * 33, 64 * 20 + 11 }, { 64 * 12 + 30, 64 * 27 }, { 64 * 9, 64 * 12 } };
	pFigure->addPolygon(5, shape, red);
	pFigure->addEllipse({ 64 * 14 + 7, 64 * 5, 64 * 11, 64 * 8 }, yellow);
	pFigure->generate();
	TEST_ASSERT(pFigure->edgemap()->pixelSize() == content);

	for (int kind = 0; kind < 3; kind++)						// Complex, simple, and simple and tiling.
	{
		auto make = [&](Axis axis, Tint* pTint)
		{
			auto p = SoftEdgemap::create(WGBP(Edgemap, _.axis = axis, _.colors = 2, _.edges = kind == 0 ? 0 : 3, _.layout = kind == 0 ? Edgemap::Layout::Complex : Edgemap::Layout::Simple,
											  _.size = axis == Axis::Y ? SizeI(content.h, content.w) : content, _.tiling = kind == 2));

			p->setColor(0, red);
			p->setColor(1, cyan);

			if (pTint)
				p->setTint(0, pTint);

			if (kind == 0)
				p->importContent(pFigure->edgemap()->content());
			else
			{
				std::vector<spx> samples;
				for (int i = 0; i < p->nbSamples(); i++)
				{
					const double a = i * 2 * 3.14159265 / content.h;
					samples.push_back(spx(64 * (8 + 5 * std::sin(a))));
					samples.push_back(spx(64 * (20 + 6 * std::cos(a * 2))));
					samples.push_back(spx(64 * (33 + 4 * std::sin(a * 3))));
				}
				p->importSamples(samples.data(), 0, 3, 0, p->nbSamples(), 1, 3);
				p->setEdgeColor(2, 0);
			}
			return p;
		};

		for (auto& tint : tints)
		{
			auto pY = make(Axis::Y, tint.first);
			auto pX = make(Axis::X, tint.second);

			TEST_ASSERT(pY->axis() == Axis::Y && pY->pixelSize() == SizeI(content.h, content.w) && pY->contentSize() == content && pX->contentSize() == content);
			TEST_ASSERT(pY->nbSamples() == pX->nbSamples() && (!tint.first || pY->tints()[0] == tint.first));

			for (int i = 0; i < GfxFlip_size; i++)
			{
				const GfxFlip flip = GfxFlip(i);
				TEST_ASSERT(pY->contentFlip(flip) == turned[i] && pX->contentFlip(flip) == flip);

				auto scene = [&](Edgemap* pEdgemap, GfxFlip by)
				{
					return [=](GfxDevice* pDevice)
					{
						const bool bSideways = (flip >= GfxFlip::Rot90 && flip <= GfxFlip::Rot90FlipY) || flip >= GfxFlip::Rot270;			// w and h have changed places.
						const SizeI seen = bSideways ? SizeI(content.w, content.h) : SizeI(content.h, content.w);

						auto pCard = PerspectiveWarp::create(WGBP(PerspectiveWarp, _.size = { 60, 60 }, _.sourceSize = seen * 64,
																  _.corners = PerspectiveWarp::rotated({ 64 * 6, 64 * 8, 64 * 46, 64 * 40 }, 30.f, 40.f, 0.f, 64 * 120)), pDevice->warpmapFactory())->generate();

						pDevice->flipDrawEdgemap({ 64 * 3, 64 * 5 }, pEdgemap, by);
						pDevice->flipTileEdgemap({ 64 * 50, 64 * 2, 64 * 75, 64 * 60 }, pEdgemap, by, { 64 * 11, -64 * 6 });
						pDevice->flipWarpDrawEdgemap({ 64 * 2, 64 * 66 }, pCard, pEdgemap, by, { 64 * 2, -64 });
					};
				};

				for (TestBackend backend : { TestBackend::Soft, TestBackend::Linear, TestBackend::Reference })
				{
					auto byY = render(backend, background, scene(pY, flip));
					TEST_ASSERT(byY != render(backend, background, [](GfxDevice*) {}));

					if (!compare(output, toString(flip), byY, "Axis::Y", render(backend, background, scene(pX, turned[i])), "Axis::X turned", 0))
						return false;
				}
			}
		}
	}

	// Figures of all kinds of parts with each axis, against the same with a fine tolerance.

	auto figure = [&](Axis axis, int tolerance)
	{
		auto p = EdgemapFigure::create(WGBP(EdgemapFigure, _.axis = axis, _.tolerance = tolerance));
		const CoordSPX star[5] = { { 64 * 60, 64 * 4 }, { 64 * 88 + 9, 64 * 90 }, { 64 * 8, 64 * 36 }, { 64 * 110, 64 * 33 }, { 64 * 31, 64 * 93 + 40 } };
		const CoordSPX line[4] = { { 64 * 10, 64 * 110 }, { 64 * 50, 64 * 80 + 20 }, { 64 * 70, 64 * 118 }, { 64 * 120, 64 * 70 } };

		p->addRect({ 64 * 4 + 20, 64 * 6 + 31, 64 * 50, 64 * 70 }, cyan);
		p->addPolygon(5, star, red, true);
		p->addEllipse({ 64 * 30, 64 * 50 + 13, 64 * 60, 64 * 22 }, yellow);
		p->addRing({ 64 * 70, 64 * 8, 64 * 40, 64 * 64 }, 64 * 7, Color(300, 300, 4096, 4096));
		p->addPolyline(4, line, 64 * 5, Color(600, 4000, 900, 4096), LineCaps(LineCap::Square, LineCap::Flat));
		return p;
	};

	auto fine = render(TestBackend::Reference, background, [&](GfxDevice* pDevice) { figure(Axis::X, 1)->draw(pDevice, { 64, 128 }); });

	for (Axis axis : { Axis::X, Axis::Y })
	{
		auto p = figure(axis, 4);
		auto drawn = render(TestBackend::Soft, background, [&](GfxDevice* pDevice) { p->draw(pDevice, { 64, 128 }); });
		TEST_ASSERT(p->edgemap()->axis() == axis);

		if (!compareSpecks(output, "Figure", drawn, toString(axis), fine, "a fine tolerance", 24, 0))
			return false;
	}

	// Which axis they choose: bars next to each other are best by column, bars on top of each other
	// by row, also as a figure changes. What is asked for is what they get.

	auto bars = [](EdgemapFigure* p, bool bStanding)
	{
		p->clear();
		for (int i = 0; i < 40; i++)
			p->addRect(bStanding ? RectSPX(i * 64 * 3, (i % 7) * 64, 64 * 2, 64 * 60) : RectSPX((i % 7) * 64, i * 64 * 3, 64 * 60, 64 * 2), Color::White);
		p->generate();
		return p->edgemap()->axis();
	};

	auto pBars = EdgemapFigure::create();
	TEST_ASSERT(bars(pBars, true) == Axis::Y && pBars->edgemap()->maxEdges() <= 4);
	TEST_ASSERT(bars(pBars, false) == Axis::X && pBars->edgemap()->maxEdges() <= 4);
	TEST_ASSERT(bars(pBars, true) == Axis::Y);
	TEST_ASSERT(bars(EdgemapFigure::create(WGBP(EdgemapFigure, _.axis = Axis::X)), true) == Axis::X);
	TEST_ASSERT(bars(EdgemapFigure::create(WGBP(EdgemapFigure, _.axis = Axis::Y)), false) == Axis::Y);

	// More bars than a band has edges for, which took no edgemap before.

	pBars->clear();
	for (int i = 0; i < 400; i++)
		pBars->addRect({ i * 64 * 3, (i % 5) * 64, 64 * 2, 64 * 30 }, Color::White);
	pBars->generate();
	TEST_ASSERT(pBars->edgemap() && pBars->edgemap()->nbBands() > 0);

	// A wave as a polyline, and a figure too wide for rows.

	std::vector<CoordSPX> wave;
	for (int i = 0; i < 100; i++)
		wave.push_back({ i * 128, spx(64 * (50 + 45 * std::sin(i * 0.9))) });

	auto pPolyline = EdgemapPolyline::create(WGBP(EdgemapPolyline, _.thickness = 96));
	pPolyline->setPoints(100, wave.data());
	pPolyline->generate();
	TEST_ASSERT(pPolyline->edgemap()->axis() == Axis::Y);

	auto pWide = EdgemapFigure::create();
	pWide->addRect({ 0, 0, 64 * 20000, 64 * 10 }, Color::White);
	pWide->generate();
	TEST_ASSERT(pWide->edgemap() && pWide->edgemap()->axis() == Axis::Y && pWide->edgemap()->pixelSize() == SizeI(20000, 10));

	// An edgemap needs to be told.

	{
		int nErrors = 0;
		auto pOldHandler = wax::Base::errorHandler();
		wax::Base::setErrorHandler([&nErrors](wax::Error&) { nErrors++; });
		auto pNone = SoftEdgemap::create(WGBP(Edgemap, _.axis = Axis::Undefined, _.size = { 10, 10 }));
		wax::Base::setErrorHandler(pOldHandler);
		TEST_ASSERT(!pNone && nErrors == 1);
	}

	return true;
}

//____ warpTest() ____________________________________________________________
// An edgemap drawn through a Warpmap. With Layout::Simple, through a ring and a card in
// perspective, SoftBackend draws it as ReferenceBackend does but for specks (at most 40
// values more than 8 levels off), with and without tints. And the bands of a row are where they are stacked: a figure that begins and ends inside rows, magnified
// four times through a Warpmap, is the same figure made four times as large. LinearBackend
// draws all of it as SoftBackend.

bool EdgemapTest::warpTest(std::ostream& output)
{
	const int c_length = 48, c_across = 24, c_edges = 3;
	const int nSamples = c_length + 1;

	std::vector<spx> samples(c_edges * nSamples);

	for (int i = 0; i < nSamples; i++)
	{
		const double a = 2 * 3.14159265 * i / c_length;

		samples[i] = spx(std::lround(c_across * 0.2 * 64));
		samples[nSamples + i] = spx(std::lround(c_across * (0.5 + 0.15 * std::sin(a * 2)) * 64));
		samples[2 * nSamples + i] = spx(std::lround(c_across * (0.8 + 0.08 * std::sin(a * 4)) * 64));
	}

	const Color colors[c_edges + 1] = { Color::Transparent, Color(400, 1800, 4000, 3500), Color(4000, 2000, 300, 4096), Color::Transparent };

	const Tint_p mapTint = Tint::create(Color(4096, 4096, 0, 4096), Color(0, 4096, 4096, 2500), { 0.f, 0.f }, { 0.3f, 1.f });

	const SizeSPX sourceSize = { c_length * 64, c_across * 64 };
	const Color background = Color(800, 1500, 2600, 4096);

	for (int tinted = 0; tinted < 2; tinted++)
	{
		auto pMap = SoftEdgemap::create(WGBP(Edgemap, _.size = { c_across, c_length }, _.colors = 2, _.edges = c_edges, _.layout = Edgemap::Layout::Simple));

		pMap->setColors(0, 2, colors + 1);
		pMap->setEdgeColor(2, 0);

		if (tinted)
			pMap->setTint(0, mapTint);

		pMap->importSamples(samples.data(), 0, c_edges, 0, nSamples);

		auto scene = [&](GfxDevice* pDevice)
		{
			auto pRing = CircularWarp::create(WGBP(CircularWarp, _.size = { 60, 60 }, _.sourceSize = sourceSize, _.topRadius = 28 * 64, _.bottomRadius = 12 * 64,
												   _.startAngle = 20.f, _.sweep = 300.f), pDevice->warpmapFactory())->generate();

			auto pCard = PerspectiveWarp::create(WGBP(PerspectiveWarp, _.size = { 64, 60 }, _.sourceSize = sourceSize,
													  _.corners = PerspectiveWarp::rotated({ 64 * 6, 64 * 8, 64 * 50, 64 * 40 }, 30.f, 40.f, 0.f, 64 * 120)), pDevice->warpmapFactory())->generate();

			pDevice->flipWarpDrawEdgemap({ 64 * 2, 64 * 2 }, pRing, pMap, GfxFlip::Rot90FlipX);
			pDevice->flipWarpDrawEdgemap({ 64 * 62, 64 * 4 }, pCard, pMap, GfxFlip::Rot90FlipX, { 64 * 5, 64 * 2 });
		};

		auto byMap = render(TestBackend::Reference, background, scene);

		TEST_ASSERT(byMap != render(TestBackend::Reference, background, [](GfxDevice*) {}));

		// SoftBackend works out what a pixel has of each color from the position of its
		// center and how fast that changes, where ReferenceBackend samples the pixel, and
		// LinearBackend draws as SoftBackend.

		auto softByMap = render(TestBackend::Soft, background, scene);

		if (!compareSpecks(output, tinted ? "Warp by SoftBackend, tinted" : "Warp by SoftBackend", softByMap, "SoftBackend", byMap, "ReferenceBackend", 8, 40))
			return false;

		if (!compare(output, tinted ? "Warp by LinearBackend, tinted" : "Warp by LinearBackend", render(TestBackend::Linear, background, scene), "LinearBackend", softByMap, "SoftBackend", 0))
			return false;
	}

	// Bands where they are stacked. A figure with a top, a bottom and a notch inside rows, made
	// at one size and at four times that, the first drawn four times as large through a Warpmap.

	auto makeFigure = [&](int scale)
	{
		auto pFigure = EdgemapFigure::create(WGBP(EdgemapFigure, _.axis = Axis::X, _.tolerance = 0));			// Exact, as what is left out would be magnified too.

		const CoordSPX roof[5] = { { 64 * 2 * scale, 30 * scale + 64 * 9 * scale }, { 64 * 11 * scale + 20 * scale, 40 * scale + 64 * 2 * scale }, { 64 * 20 * scale, 64 * 9 * scale + 30 * scale },
								   { 64 * 20 * scale, 64 * 17 * scale + 50 * scale }, { 64 * 2 * scale, 64 * 17 * scale + 50 * scale } };

		pFigure->addPolygon(5, roof, Color(4096, 1200, 300, 4096));
		pFigure->addRect({ 64 * 6 * scale, 64 * 11 * scale + 20 * scale, 64 * 5 * scale, 64 * 2 * scale + 30 * scale }, Color(300, 2000, 4096, 4096));
		pFigure->addRect({ 64 * 14 * scale, 64 * 19 * scale + 40 * scale, 64 * 5 * scale, 64 * 1 * scale + 10 * scale }, Color(600, 4096, 900, 3000));		// Below the others, a gap between.
		pFigure->generate();

		return pFigure;
	};

	auto pSmall = makeFigure(1);
	auto pLarge = makeFigure(4);

	TEST_ASSERT(pSmall->edgemap() && pLarge->edgemap() && pLarge->edgemap()->pixelSize().w >= pSmall->edgemap()->pixelSize().w * 4 - 3);

	// Where the small figure has nothing above a band in a row there is a band without edges.

	{
		Edgemap_p pMap = pSmall->edgemap();

		bool bEmptyFirst = false;

		for (int y = 0; y < pMap->pixelSize().h; y++)
		{
			int height = 0;

			for (int b = 0; b < pMap->rowBands(y); b++)
			{
				height += pMap->band(y, b).height;

				if (b == 0 && pMap->rowBands(y) > 1 && pMap->band(y, 0).nEdges == 0)
					bEmptyFirst = true;
			}

			TEST_ASSERT(height <= 64);
		}

		TEST_ASSERT(bEmptyFirst);
		TEST_ASSERT(pMap->band(0, 0).nEdges == 0 && pMap->band(0, 0).height == 40);			// The roof begins 40 spx into its first row.
	}

	const SizeI smallSize = pSmall->edgemap()->pixelSize();

	auto drawMagnified = [&](GfxDevice* pDevice)
	{
		const RectSPX rect = { 0, 0, smallSize.w * 4 * 64, smallSize.h * 4 * 64 };

		auto pWarpmap = PerspectiveWarp::create(WGBP(PerspectiveWarp, _.size = { smallSize.w * 4, smallSize.h * 4 }, _.sourceSize = { smallSize.w * 64, smallSize.h * 64 },
													 _.corners = { rect.pos(), { rect.w, 0 }, { rect.w, rect.h }, { 0, rect.h } }), pDevice->warpmapFactory())->generate();

		// Where the figure itself is, four times as far out.

		pDevice->warpDrawEdgemap({ pSmall->offset().x * 4, pSmall->offset().y * 4 }, pWarpmap, pSmall->edgemap());
	};

	auto magnified = render(TestBackend::Reference, background, drawMagnified);
	auto large = render(TestBackend::Reference, background, [&](GfxDevice* pDevice) { pLarge->draw(pDevice, { 0, 0 }); });

	TEST_ASSERT(large != render(TestBackend::Reference, background, [](GfxDevice*) {}));

	// Not to the level: positions are whole spx in both, which are four times as large in the
	// small one when magnified. A band in the wrong place would be off by most of a pixel.

	if (!compare(output, "Magnified", magnified, "small through a Warpmap", large, "large", 8))
		return false;

	// SoftBackend has the bands in the same places, and LinearBackend draws as SoftBackend.

	auto softMagnified = render(TestBackend::Soft, background, drawMagnified);

	if (!compare(output, "Magnified by SoftBackend", softMagnified, "small through a Warpmap", large, "large", 8))
		return false;

	return compare(output, "Magnified by LinearBackend", render(TestBackend::Linear, background, drawMagnified), "LinearBackend", softMagnified, "SoftBackend", 0);
}

//____ cApiTest() ____________________________________________________________
// An edgemap made, written and drawn through the C API is the one made, written and drawn
// through the C++ one: with bands written, with samples imported, tinted, tiled, flipped and
// through a Warpmap.

bool EdgemapTest::cApiTest(std::ostream& output)
{
	auto handle = [](Object* pObject) { return (wax_obj) pObject; };

	auto pFactory = SoftEdgemapFactory::create();

	const Color colors[2] = { Color(4096, 1000, 500, 4096), Color(500, 4096, 1000, 2600) };
	const Tint_p pTint = Tint::create(Color(4096, 4096, 0, 4096), Color(0, 4096, 4096, 2500), { 0.f, 0.f }, { 1.f, 0.4f });

	// Bands as written.

	wax_edgemapBP complexBP = {};
	complexBP.axis = WAX_AXIS_X;
	complexBP.colors = 2;
	complexBP.layout = WAX_EDGEMAPLAYOUT_COMPLEX;
	complexBP.size = { 40, 30 };

	wax_obj cComplex = wax_createEdgemap(handle(pFactory), &complexBP);
	auto pComplex = SoftEdgemap::create(WGBP(Edgemap, _.size = { 40, 30 }, _.colors = 2));

	TEST_ASSERT(cComplex != nullptr && wax_refcount(cComplex) == 1);
	TEST_ASSERT(wax_edgemapPixelSize(cComplex).w == 40 && wax_edgemapPixelSize(cComplex).h == 30 && wax_edgemapNbColors(cComplex) == 2);
	TEST_ASSERT(wax_edgemapGetLayout(cComplex) == WAX_EDGEMAPLAYOUT_COMPLEX && wax_edgemapRowEdges(cComplex) == 0 && !wax_edgemapIsTiling(cComplex));

	TEST_ASSERT(wax_setEdgemapColors(cComplex, 0, 2, (const wax_color*) colors));
	pComplex->setColors(0, 2, colors);

	wax_beginEdgemapContent(cComplex);
	pComplex->beginContent();

	for (int row = 0; row < 30; row++)
	{
		wax_beginEdgemapRow(cComplex);
		pComplex->beginRow();

		if (row < 3 || row == 14)
			continue;

		const int heights[2] = { row % 5 == 0 ? 24 : 64, 30 };

		for (int b = 0; b < (row % 5 == 0 ? 2 : 1); b++)
		{
			const spx left = 64 * 3 + row * 20 + b * 300, right = 64 * 30 - row * 9;

			wax_addEdgemapBand(cComplex, heights[b]);
			wax_addEdgemapEdge(cComplex, left, left + 20, 1 + b);
			wax_addEdgemapEdge(cComplex, left + 400, left + 380, 2);
			wax_addEdgemapEdge(cComplex, right, right - 9, 0);

			pComplex->addBand(heights[b]);
			pComplex->addEdge(left, left + 20, 1 + b);
			pComplex->addEdge(left + 400, left + 380, 2);
			pComplex->addEdge(right, right - 9, 0);
		}
	}

	TEST_ASSERT(wax_endEdgemapContent(cComplex));
	TEST_ASSERT(pComplex->endContent());

	TEST_ASSERT(wax_edgemapNbBands(cComplex) == pComplex->nbBands() && wax_edgemapNbEdges(cComplex) == pComplex->nbEdges());
	TEST_ASSERT(wax_edgemapMaxBands(cComplex) == 2 && wax_edgemapMaxEdges(cComplex) == 3 && wax_edgemapContentBytes(cComplex) == pComplex->contentBytes());

	for (int row = 0; row < 30; row++)
	{
		TEST_ASSERT(wax_edgemapRowBands(cComplex, row) == pComplex->rowBands(row) && wax_edgemapSameRows(cComplex, row) == pComplex->sameRows(row));

		for (int b = 0; b < pComplex->rowBands(row); b++)
		{
			const wax_edgemapBand cBand = wax_edgemapGetBand(cComplex, row, b);
			const Edgemap::Band band = pComplex->band(row, b);

			TEST_ASSERT(cBand.height == band.height && cBand.nEdges == band.nEdges);

			for (int e = 0; e < band.nEdges; e++)
				TEST_ASSERT(cBand.pTop[e] == band.pTop[e] && cBand.pBottom[e] == band.pBottom[e] && cBand.pColors[e] == band.pColors[e]);
		}
	}

	TEST_ASSERT(wax_edgemapRowBands(cComplex, -1) == 0 && wax_edgemapRowBands(cComplex, 30) == 0 && wax_edgemapGetBand(cComplex, 5, 7).pTop == nullptr);

	// Samples imported.

	const int c_rows = 36, c_edges = 3;

	std::vector<spx> samples(c_edges * (c_rows + 1));

	for (int i = 0; i <= c_rows; i++)
	{
		samples[i] = 64 * 2 + i * 11;
		samples[(c_rows + 1) + i] = spx(std::lround(64 * (14 + 5 * std::sin(i * 0.4))));
		samples[2 * (c_rows + 1) + i] = 64 * 22 + i * 7;
	}

	wax_edgemapBP simpleBP = {};
	simpleBP.axis = WAX_AXIS_X;
	simpleBP.colors = 2;
	simpleBP.edges = c_edges;
	simpleBP.layout = WAX_EDGEMAPLAYOUT_SIMPLE;
	simpleBP.size = { 28, c_rows };

	wax_obj cSimple = wax_createEdgemap(handle(pFactory), &simpleBP);
	auto pSimple = SoftEdgemap::create(WGBP(Edgemap, _.size = { 28, c_rows }, _.colors = 2, _.edges = c_edges, _.layout = Edgemap::Layout::Simple));

	TEST_ASSERT(cSimple != nullptr && wax_edgemapGetLayout(cSimple) == WAX_EDGEMAPLAYOUT_SIMPLE && wax_edgemapRowEdges(cSimple) == c_edges && wax_edgemapNbSamples(cSimple) == c_rows + 1);

	const wax_obj cTints[2] = { nullptr, handle(pTint) };
	const Tint_p tints[2] = { nullptr, pTint };

	TEST_ASSERT(wax_setEdgemapColors(cSimple, 0, 2, (const wax_color*) colors) && wax_setEdgemapTints(cSimple, 0, 2, cTints));
	pSimple->setColors(0, 2, colors);
	pSimple->setTints(0, 2, tints);

	TEST_ASSERT(wax_edgemapTint(cSimple, 0) == nullptr && wax_edgemapTint(cSimple, 1) == handle(pTint) && wax_edgemapTint(cSimple, 2) == nullptr);
	TEST_ASSERT(std::memcmp(wax_edgemapColors(cSimple), colors, sizeof(Color)) == 0);

	TEST_ASSERT(wax_importEdgemapSpxSamples(cSimple, (const wax_spx*) samples.data(), 0, c_edges, 0, c_rows + 1, 0, 0));
	TEST_ASSERT(wax_setEdgemapEdgeColor(cSimple, 2, 0));
	pSimple->importSamples(samples.data(), 0, c_edges, 0, c_rows + 1);
	pSimple->setEdgeColor(2, 0);

	for (int i = 0; i <= c_rows; i++)
		TEST_ASSERT(std::memcmp(wax_edgemapSamples(cSimple, i), pSimple->samples(i), c_edges * sizeof(spx)) == 0);

	TEST_ASSERT(wax_edgemapSamples(cSimple, c_rows + 1) == nullptr);

	// Fractions of the width for one edge, some samples of it.

	const float fractions[4] = { 0.5f, 0.55f, 0.6f, 0.5f };

	TEST_ASSERT(wax_importEdgemapFloatSamples(cSimple, fractions, 1, 2, 10, 14, 0, 0));
	pSimple->importSamples(fractions, 1, 2, 10, 14);

	spx cBounds[6], bounds[6];

	wax_exportEdgemapBounds(cSimple, (wax_spx*) cBounds, 3, 12, 0, 2, 0, 2);
	pSimple->exportBounds(bounds, 3, 12, 0, 2, 0, 2);

	TEST_ASSERT(std::memcmp(cBounds, bounds, sizeof(bounds)) == 0 && bounds[0] == 64 * 2 && bounds[1] > 64 * 22);

	TEST_ASSERT(wax_getRenderEdges(cSimple) == Edgemap::maxBandEdges() && wax_setRenderEdges(cSimple, 2) && wax_getRenderEdges(cSimple) == 2 && !wax_setRenderEdges(cSimple, -1));
	TEST_ASSERT(wax_edgemapGetBand(cSimple, 0, 0).nEdges == 2);
	TEST_ASSERT(wax_setRenderEdges(cSimple, c_edges) && wax_edgemapGetBand(cSimple, 0, 0).nEdges == c_edges);

	// Drawn.

	const Color background = Color(800, 1500, 2600, 4096);
	const SizeSPX simpleSource = { 28 * 64, c_rows * 64 };

	auto scene = [&](GfxDevice* pDevice, bool bC)
	{
		auto pRing = CircularWarp::create(WGBP(CircularWarp, _.size = { 50, 50 }, _.sourceSize = simpleSource, _.topRadius = 24 * 64, _.bottomRadius = 8 * 64), pDevice->warpmapFactory())->generate();
		auto pTurned = CircularWarp::create(WGBP(CircularWarp, _.size = { 50, 50 }, _.sourceSize = { simpleSource.h, simpleSource.w }, _.topRadius = 24 * 64, _.bottomRadius = 8 * 64), pDevice->warpmapFactory())->generate();

		const RectSPX tiled = { 64 * 70, 64 * 60, 64 * 50, 64 * 60 };

		if (bC)
		{
			const wax_obj device = handle(pDevice);
			const wax_rectSPX cTiled = { tiled.x, tiled.y, tiled.w, tiled.h };

			wax_drawEdgemap(device, { 64 * 2, 64 * 2 }, cComplex);
			wax_flipDrawEdgemap(device, { 64 * 46, 64 * 2 }, cComplex, WAX_GFXFLIP_ROT90);
			wax_drawEdgemap(device, { 64 * 82, 64 * 2 }, cSimple);
			wax_tileEdgemap(device, &cTiled, cSimple, { 64 * 5, 64 * 3 });
			wax_flipTileEdgemap(device, &cTiled, cComplex, WAX_GFXFLIP_X, { 0, 64 * 9 });
			wax_warpDrawEdgemap(device, { 64 * 2, 64 * 44 }, handle(pRing), cSimple, { 64 * 3, 0 });
			wax_flipWarpDrawEdgemap(device, { 64 * 10, 64 * 76 }, handle(pTurned), cSimple, WAX_GFXFLIP_ROT90_FLIP_X, { 0, 64 * 2 });
		}
		else
		{
			pDevice->drawEdgemap({ 64 * 2, 64 * 2 }, pComplex);
			pDevice->flipDrawEdgemap({ 64 * 46, 64 * 2 }, pComplex, GfxFlip::Rot90);
			pDevice->drawEdgemap({ 64 * 82, 64 * 2 }, pSimple);
			pDevice->tileEdgemap(tiled, pSimple, { 64 * 5, 64 * 3 });
			pDevice->flipTileEdgemap(tiled, pComplex, GfxFlip::FlipX, { 0, 64 * 9 });
			pDevice->warpDrawEdgemap({ 64 * 2, 64 * 44 }, pRing, pSimple, { 64 * 3, 0 });
			pDevice->flipWarpDrawEdgemap({ 64 * 10, 64 * 76 }, pTurned, pSimple, GfxFlip::Rot90FlipX, { 0, 64 * 2 });
		}
	};

	auto byCpp = render(TestBackend::Soft, background, [&](GfxDevice* pDevice) { scene(pDevice, false); });
	auto byC = render(TestBackend::Soft, background, [&](GfxDevice* pDevice) { scene(pDevice, true); });

	TEST_ASSERT(byCpp != render(TestBackend::Soft, background, [](GfxDevice*) {}));

	const bool bSame = compare(output, "C API", byC, "C", byCpp, "C++", 0);

	// The device and the base have the factory.

	{
		auto pBackend = SoftBackend::create();
		auto pDevice = GfxDeviceGen2::create(pBackend);

		TEST_ASSERT(wax_edgemapFactory(handle(pDevice)) == handle(pDevice->edgemapFactory()) && wax_edgemapFactory(handle(pDevice)) != nullptr);
		TEST_ASSERT(wax_backendEdgemapFactory(handle(pBackend)) == handle(pBackend->edgemapFactory()));
	}

	const EdgemapFactory_p pWasDefault = wax::Base::defaultEdgemapFactory();		// Kept alive while another is the default.

	TEST_ASSERT(wax_defaultEdgemapFactory() == handle(pWasDefault));

	wax_setDefaultEdgemapFactory(handle(pFactory));
	TEST_ASSERT(wax_defaultEdgemapFactory() == handle(pFactory));
	wax_setDefaultEdgemapFactory(handle(pWasDefault));

	wax_release(cComplex);
	wax_release(cSimple);

	return bSame;
}

//____ contentTransferTest() __________________________________________________
// The content of an edgemap as it is kept, taken out and put into another one of the same
// size, is that edgemap: the same rows, bands and edges, the same that are shared, the same
// pixels. Also through the C API. Content that points outside itself or is more than a
// edgemap keeps is refused and leaves the edgemap empty.

bool EdgemapTest::contentTransferTest(std::ostream& output)
{
	const Color background = Color(800, 1500, 2600, 4096);

	// A figure with rows that are the same, lists that are shared and bands inside rows.

	auto pFigure = EdgemapFigure::create();

	const CoordSPX roof[5] = { { 64 * 2, 64 * 9 + 30 }, { 64 * 21 + 20, 64 * 2 + 40 }, { 64 * 40, 64 * 9 + 30 }, { 64 * 40, 64 * 37 + 50 }, { 64 * 2, 64 * 37 + 50 } };

	pFigure->addPolygon(5, roof, Color(4096, 1200, 300, 4096));
	pFigure->addEllipse({ 64 * 8, 64 * 14, 64 * 20, 64 * 15 + 20 }, Color(300, 2000, 4096, 3000));
	pFigure->addRect({ 64 * 26, 64 * 20 + 20, 64 * 9, 64 * 12 + 30 }, Color(600, 4096, 900, 4096));
	pFigure->generate();

	Edgemap_p pSource = pFigure->edgemap();
	TEST_ASSERT(pSource != nullptr);

	const SizeI size = pSource->pixelSize();
	const Edgemap::Content content = pSource->content();

	TEST_ASSERT(content.nRows == size.h && content.nBands > 0 && content.nPositions == pSource->nbPositions() && content.nEdgeColors == pSource->nbColorEntries());
	TEST_ASSERT(content.nRows * 4 + content.nBands * 8 + content.nPositions * 4 + content.nEdgeColors == pSource->contentBytes());

	auto sameAsSource = [&](Edgemap* pMap)
	{
		if (pMap->nbBands() != pSource->nbBands() || pMap->nbEdges() != pSource->nbEdges() || pMap->maxBands() != pSource->maxBands() || pMap->maxEdges() != pSource->maxEdges() ||
			pMap->nbPositions() != pSource->nbPositions() || pMap->nbColorEntries() != pSource->nbColorEntries())
			return false;

		for (int y = 0; y < size.h; y++)
		{
			if (pMap->rowBands(y) != pSource->rowBands(y) || pMap->sameRows(y) != pSource->sameRows(y))
				return false;

			for (int b = 0; b < pSource->rowBands(y); b++)
			{
				const Edgemap::Band mine = pMap->band(y, b), theirs = pSource->band(y, b);

				if (mine.height != theirs.height || mine.nEdges != theirs.nEdges)
					return false;

				for (int e = 0; e < mine.nEdges; e++)
				{
					if (mine.pTop[e] != theirs.pTop[e] || mine.pBottom[e] != theirs.pBottom[e] || mine.pColors[e] != theirs.pColors[e])
						return false;
				}
			}
		}

		return true;
	};

	auto draw = [&](Edgemap* pMap) { return render(TestBackend::Soft, background, [&](GfxDevice* pDevice) { pDevice->drawEdgemap({ 64 * 10, 64 * 8 }, pMap); }); };

	const Pixels sourcePixels = draw(pSource);
	TEST_ASSERT(sourcePixels != render(TestBackend::Soft, background, [](GfxDevice*) {}));

	// Into another edgemap, which has something else first.

	auto pCopy = SoftEdgemap::create(WGBP(Edgemap, _.size = size, _.colors = pSource->nbColors()));
	pCopy->setColors(0, pSource->nbColors(), pSource->colors());

	pCopy->beginContent();
	pCopy->beginRow();
	pCopy->addBand(64);
	pCopy->addEdge(0, 64, 1);
	pCopy->endContent();

	TEST_ASSERT(pCopy->importContent(content));
	TEST_ASSERT(sameAsSource(pCopy));
	TEST_ASSERT(pCopy->content().pPositions != content.pPositions);				// Copied.

	if (!compare(output, "Content imported", draw(pCopy), "copy", sourcePixels, "source", 0))
		return false;

	// It can be written anew afterwards, and take the content again.

	pCopy->beginContent();
	TEST_ASSERT(pCopy->endContent() && pCopy->nbBands() == 0 && draw(pCopy) != sourcePixels);
	TEST_ASSERT(pCopy->importContent(content) && draw(pCopy) == sourcePixels);

	// Through the C API.

	{
		auto pFactory = SoftEdgemapFactory::create();

		wax_edgemapBP bp = {};
		bp.axis = (wax_axis) pSource->axis();
		bp.colors = pSource->nbColors();
		bp.layout = WAX_EDGEMAPLAYOUT_COMPLEX;
		bp.size = { size.w, size.h };

		const wax_obj cCopy = wax_createEdgemap((wax_obj) static_cast<Object*>(pFactory.rawPtr()), &bp);
		TEST_ASSERT(cCopy != nullptr);

		wax_setEdgemapColors(cCopy, 0, pSource->nbColors(), (const wax_color*) pSource->colors());

		const wax_edgemapContent cContent = wax_edgemapGetContent((wax_obj) static_cast<Object*>(pSource.rawPtr()));

		TEST_ASSERT(cContent.pRows == content.pRows && cContent.nBands == content.nBands && cContent.pEdgeColors == content.pEdgeColors);
		TEST_ASSERT(wax_importEdgemapContent(cCopy, &cContent) && !wax_importEdgemapContent(cCopy, nullptr));

		Edgemap* pCCopy = static_cast<Edgemap*>(reinterpret_cast<Object*>(cCopy));

		const bool bSame = sameAsSource(pCCopy) && draw(pCCopy) == sourcePixels;
		wax_release(cCopy);
		TEST_ASSERT(bSame);
	}

	// Content that does not hold. Each is refused, with an error, and leaves nothing.

	std::vector<uint32_t> rows(content.pRows, content.pRows + content.nRows);
	std::vector<uint32_t> bands(content.pBands, content.pBands + content.nBands * 2);
	std::vector<spx> positions(content.pPositions, content.pPositions + content.nPositions);

	int firstRow = 0;
	while (rows[firstRow] == 0)
		firstRow++;

	int edgedBand = 0;
	while (((bands[edgedBand * 2 + 1] >> 18) & 0xFF) == 0)
		edgedBand++;

	auto refused = [&](const char* pWhat, const Edgemap::Content& bad)
	{
		pCopy->importContent(content);

		int nErrors = 0;
		auto pOldHandler = wax::Base::errorHandler();
		wax::Base::setErrorHandler([&nErrors](wax::Error&) { nErrors++; });

		const bool bTaken = pCopy->importContent(bad);

		wax::Base::setErrorHandler(pOldHandler);

		if (bTaken || nErrors != 1 || pCopy->nbBands() != 0 || pCopy->nbPositions() != 0 || pCopy->rowBands(firstRow) != 0 || draw(pCopy) == sourcePixels)
		{
			output << pWhat << ": taken " << bTaken << ", errors " << nErrors << ", bands left " << pCopy->nbBands() << "." << std::endl;
			return false;
		}

		return true;
	};

	Edgemap::Content bad;

	bad = content; bad.nRows = content.nRows - 1;
	TEST_ASSERT(refused("A row too few", bad));

	bad = content; bad.pBands = nullptr;
	TEST_ASSERT(refused("No bands", bad));

	bad = content; bad.nBands = (rows[firstRow] >> 8);
	TEST_ASSERT(refused("A row with bands beyond the bands", bad));

	{
		std::vector<uint32_t> badRows = rows;
		badRows[firstRow] = (uint32_t(content.nBands) << 8) | 1;
		bad = content; bad.pRows = badRows.data();
		TEST_ASSERT(refused("A row pointing after the bands", bad));

		badRows = rows;
		badRows[0] = 5 << 8;
		bad = content; bad.pRows = badRows.data();
		TEST_ASSERT(refused("An empty row that is not 0", bad));
	}

	{
		std::vector<uint32_t> badBands = bands;
		badBands[edgedBand * 2] = uint32_t(content.nPositions) - 1;
		bad = content; bad.pBands = badBands.data();
		TEST_ASSERT(refused("A band with positions beyond the positions", bad));

		badBands = bands;
		badBands[edgedBand * 2 + 1] |= 0x3FFFF;
		bad = content; bad.pBands = badBands.data();
		TEST_ASSERT(refused("A band with colors beyond the colors", bad));

		badBands = bands;
		badBands[edgedBand * 2] = 0xFFFFFFF0;
		bad = content; bad.pBands = badBands.data();
		TEST_ASSERT(refused("A band with positions far beyond", bad));
	}

	bad = content; bad.nPositions = content.nPositions - 1;
	TEST_ASSERT(refused("A position too few", bad));

	bad = content; bad.nEdgeColors = Edgemap::maxColorEntries() + 1;
	TEST_ASSERT(refused("More entries of color than can be kept", bad));

	// Positions outside the edgemap are kept within it, as when written.

	{
		std::vector<spx> wide = positions;
		wide[bands[edgedBand * 2]] = -5000;
		wide[bands[edgedBand * 2] + 1] = 64 * 100000;

		bad = content; bad.pPositions = wide.data();
		TEST_ASSERT(pCopy->importContent(bad));

		const spx* pKept = pCopy->content().pPositions + bands[edgedBand * 2];
		TEST_ASSERT(pKept[0] == 0 && pKept[1] == size.w * 64);
	}

	// An edgemap with Layout::Simple has its content by samples, and takes none this way.

	{
		auto pSimple = SoftEdgemap::create(WGBP(Edgemap, _.size = size, _.colors = 1, _.edges = 2, _.layout = Edgemap::Layout::Simple));

		int nErrors = 0;
		auto pOldHandler = wax::Base::errorHandler();
		wax::Base::setErrorHandler([&nErrors](wax::Error&) { nErrors++; });

		const bool bTaken = pSimple->importContent(content);

		wax::Base::setErrorHandler(pOldHandler);

		TEST_ASSERT(!bTaken && nErrors == 1);

		// What it has can be taken out all the same: a band for each row.

		TEST_ASSERT(pSimple->content().nRows == size.h && pSimple->content().nBands == size.h && pSimple->content().nPositions == (size.h + 1) * 2);
	}

	return true;
}

//____ pluginTest() ___________________________________________________________
// What a plugin has: a device that passes its draws on to that of the host, and edgemaps
// that are the host's, made by the factory of that device and told what is set and written
// here. Run in one process, through the interface a plugin gets: figures, waves and rings made
// with the plugin's factory and drawn with its device come out as those made with the host's
// factory and drawn by the host itself.

bool EdgemapTest::pluginTest(std::ostream& output)
{
	auto handle = [](Object* pObject) { return (wax_obj) pObject; };

	static wg_plugin_interface pluginInterface;
	wg_populatePluginInterface(&pluginInterface);

	TEST_ASSERT(PluginCalls::_init(&pluginInterface));

	const Color background = Color(800, 1500, 2600, 4096);

	// The factory, from a device of the plugin that wraps one of the host.

	auto pHostBackend = SoftBackend::create();
	addDefaultSoftKernels(pHostBackend);
	auto pHostDevice = GfxDeviceGen2::create(pHostBackend);

	auto pPluginDevice = PluginGfxDevice::create(handle(pHostDevice), nullptr, nullptr);

	EdgemapFactory_p pPluginFactory = pPluginDevice->edgemapFactory();
	EdgemapFactory_p pHostFactory = SoftEdgemapFactory::create();

	TEST_ASSERT(pPluginFactory != nullptr && pPluginFactory->isInstanceOf(PluginEdgemapFactory::TYPEINFO) && pPluginDevice->edgemapFactory() == pPluginFactory);

	// A scene made with a factory and drawn with a device, which is that of the host itself
	// or one of the plugin wrapped around it.

	const Tint_p pTint = Tint::create(Color(4096, 4096, 0, 4096), Color(0, 4096, 4096, 2500), { 0.f, 0.f }, { 1.f, 0.6f });

	struct Made
	{
		EdgemapFigure_p	pFigure;
		EdgemapWave_p		pWave;
		EdgemapRing_p		pRing;
		Edgemap_p			pTiled;
	};

	std::vector<RingSlice> slices = { { 0.3f, Color::Red }, { 0.25f, Color::Green }, { 0.2f, Color(600, 800, 4096, 2500) } };

	auto make = [&](EdgemapFactory* pFactory)
	{
		Made made;

		made.pFigure = EdgemapFigure::create(WGBP(EdgemapFigure, _.factory = pFactory));

		const CoordSPX roof[5] = { { 64 * 2, 64 * 9 + 30 }, { 64 * 16 + 20, 64 * 2 + 40 }, { 64 * 30, 64 * 9 + 30 }, { 64 * 30, 64 * 27 + 50 }, { 64 * 2, 64 * 27 + 50 } };

		made.pFigure->addPolygon(5, roof, Color(4096, 1200, 300, 4096));
		made.pFigure->addEllipse({ 64 * 6, 64 * 12, 64 * 16, 64 * 12 + 20 }, Color(300, 2000, 4096, 3000));
		made.pFigure->generate();

		made.pWave = EdgemapWave::create(WGBP(EdgemapWave, _.size = { 64 * 50, 64 * 30 }, _.tint = pTint, _.outlineColor = Color::White,
												_.topOutlineThickness = 3 * 64, _.bottomOutlineThickness = 64, _.factory = pFactory));

		std::vector<spx> top(51), bottom(51);

		for (int i = 0; i <= 50; i++)
		{
			top[i] = spx((10 + 6 * std::sin(i * 0.3)) * 64);
			bottom[i] = spx((22 - 9 * std::sin(i * 0.2)) * 64);
		}

		made.pWave->setSamples(0, 51, top.data(), bottom.data());
		made.pWave->generate();

		// Changed after it was made: some samples, a color, and no Tint.

		made.pWave->setSamples(20, 35, bottom.data() + 5, nullptr);
		made.pWave->setOutlineColor(Color(4096, 0, 4096, 4096));
		made.pWave->generate();

		RingSpec spec;
		spec.rect = { 64 * 2, 64 * 2 + 20, 64 * 36, 64 * 36 };
		spec.thickness = 9 * 64;
		spec.outline = 64;
		spec.outlineColor = Color::White;
		spec.nSlices = int(slices.size());
		spec.pSlices = slices.data();

		made.pRing = EdgemapRing::create(WGBP(EdgemapRing, _.factory = pFactory), spec);

		// Updated, so that the host gets its content anew.

		spec.start = 0.2f;
		made.pRing->update(spec);
		made.pRing->generate();

		// One written by hand, tiling, with fewer edges drawn than it has and a color set
		// right of one of them.

		made.pTiled = pFactory->createEdgemap(WGBP(Edgemap, _.size = { 16, 12 }, _.colors = 2, _.edges = 3, _.layout = Edgemap::Layout::Simple, _.tiling = true));

		const Color colors[2] = { Color(4096, 4096, 0, 3000), Color(0, 4096, 4096, 4096) };
		made.pTiled->setColors(0, 2, colors);

		std::vector<spx> samples(3 * 12);

		for (int i = 0; i < 12; i++)
		{
			samples[i] = spx(64 * 2 + 30 * std::abs(i - 6));
			samples[12 + i] = 64 * 9 + i * 6;
			samples[24 + i] = 64 * 14;
		}

		made.pTiled->importSamples(samples.data(), 0, 3, 0, 12);
		made.pTiled->setEdgeColor(1, 0);
		made.pTiled->setEdgeColor(2, 2);
		made.pTiled->setRenderEdges(2);

		return made;
	};

	auto draw = [&](const Made& made, bool bPlugin)
	{
		return render(TestBackend::Soft, background, [&](GfxDevice* pHost)
		{
			GfxDevice_p pDevice = pHost;

			if (bPlugin)
				pDevice = PluginGfxDevice::create(handle(pHost), nullptr, nullptr);

			made.pFigure->draw(pDevice, { 64 * 4, 64 * 2 });
			pDevice->flipDrawEdgemap({ 64 * 44, 64 * 2 }, made.pFigure->edgemap(), GfxFlip::Rot90);
			made.pWave->draw(pDevice, { 64 * 74, 64 * 4 });
			made.pWave->draw(pDevice, { 64 * 2, 64 * 40 }, GfxFlip::Rot90);
			made.pRing->draw(pDevice, { 64 * 36, 64 * 34 });
			pDevice->tileEdgemap({ 64 * 80, 64 * 42, 64 * 44, 64 * 40 }, made.pTiled, { 64 * 3, 64 * 5 });
			pDevice->flipTileEdgemap({ 64 * 36, 64 * 76, 64 * 40, 64 * 30 }, made.pTiled, GfxFlip::FlipX);

			auto pWarpmap = CircularWarp::create(WGBP(CircularWarp, _.size = { 40, 40 }, _.sourceSize = { 64 * 30, 64 * 50 }, _.topRadius = 19 * 64, _.bottomRadius = 5 * 64), pDevice->warpmapFactory())->generate();

			pDevice->warpDrawEdgemap({ 64 * 2, 64 * 86 }, pWarpmap, made.pWave->edgemap());
			pDevice->flipWarpDrawEdgemap({ 64 * 84, 64 * 86 }, pWarpmap, made.pFigure->edgemap(), GfxFlip::FlipY, { 64 * 2, 0 });
		});
	};

	const Made byHost = make(pHostFactory);
	const Made byPlugin = make(pPluginFactory);

	TEST_ASSERT(byPlugin.pFigure->edgemap() && byPlugin.pFigure->edgemap()->isInstanceOf(PluginEdgemap::TYPEINFO));
	TEST_ASSERT(byPlugin.pWave->edgemap()->isInstanceOf(PluginEdgemap::TYPEINFO) && byPlugin.pRing->edgemap()->isInstanceOf(PluginEdgemap::TYPEINFO));

	// The plugin has the content itself as well, as the host has it.

	{
		Edgemap* pMine = byPlugin.pFigure->edgemap();
		Edgemap* pTheirs = static_cast<Edgemap*>(reinterpret_cast<Object*>(static_cast<PluginEdgemap*>(pMine)->cObject()));

		TEST_ASSERT(pTheirs != pMine && pTheirs->isInstanceOf(SoftEdgemap::TYPEINFO));
		TEST_ASSERT(pTheirs->nbBands() == pMine->nbBands() && pTheirs->nbEdges() == pMine->nbEdges() && pTheirs->nbPositions() == pMine->nbPositions() && pMine->nbBands() > 0);
		TEST_ASSERT(pTheirs->colors()[0] == pMine->colors()[0] && pTheirs->colors()[1] == pMine->colors()[1]);

		Edgemap* pWave = byPlugin.pWave->edgemap();
		Edgemap* pHostWave = static_cast<Edgemap*>(reinterpret_cast<Object*>(static_cast<PluginEdgemap*>(pWave)->cObject()));

		for (int i = 0; i < pWave->nbSamples(); i++)
			TEST_ASSERT(std::memcmp(pWave->samples(i), pHostWave->samples(i), pWave->rowEdges() * sizeof(spx)) == 0);

		TEST_ASSERT(pHostWave->tints()[0] != nullptr && pHostWave->tints()[0] != pTint && pHostWave->tints()[1] == nullptr);

		Edgemap* pHostTiled = static_cast<Edgemap*>(reinterpret_cast<Object*>(static_cast<PluginEdgemap*>(byPlugin.pTiled.rawPtr())->cObject()));

		TEST_ASSERT(pHostTiled->renderEdges() == 2 && pHostTiled->isTiling() && pHostTiled->band(0, 0).pColors[1] == 0);
	}

	const Pixels hostPixels = draw(byHost, false);

	TEST_ASSERT(hostPixels != render(TestBackend::Soft, background, [](GfxDevice*) {}));

	if (!compare(output, "Plugin", draw(byPlugin, true), "the plugin", hostPixels, "the host", 0))
		return false;

	// An edgemap that is not the host's is not drawn, with an error.

	{
		int nErrors = 0;
		auto pOldHandler = wax::Base::errorHandler();
		wax::Base::setErrorHandler([&nErrors](wax::Error&) { nErrors++; });

		auto drawn = render(TestBackend::Soft, background, [&](GfxDevice* pHost)
		{
			auto pDevice = PluginGfxDevice::create(handle(pHost), nullptr, nullptr);
			pDevice->drawEdgemap({ 64 * 4, 64 * 2 }, byHost.pFigure->edgemap());
		});

		wax::Base::setErrorHandler(pOldHandler);

		TEST_ASSERT(nErrors == 1 && drawn == render(TestBackend::Soft, background, [](GfxDevice*) {}));
	}

	return true;
}

//____ streamTest() ___________________________________________________________
// Edgemaps made with the factory of a StreamBackend and drawn through the stream come out
// at the receiving end as when made and drawn there: figures, whose content is sent as it is
// kept, also when written anew, a wave, whose samples are sent as they are imported, colors
// more than a chunk holds, Tints, edge colors, render edges, tiling and Warpmaps.

namespace
{
	// What plays a stream onto a canvas of its own.

	struct StreamReceiver
	{
		StreamReceiver()
		{
			pCanvas = SoftSurface::create(WGBP(Surface, _.size = c_canvasSize, _.format = PixelFormat::ARGB_8, _.colorSpace = ColorSpace::Linear, _.canvas = true));

			auto pBackend = SoftBackend::create();
			addDefaultSoftKernels(pBackend);
			pBackend->defineCanvas(CanvasRef::Default, pCanvas);

			pPlayer = StreamPlayer::create(pBackend, SoftSurfaceFactory::create(), SoftEdgemapFactory::create());
			pEncoder = StreamEncoder::create({ pPlayer, pPlayer->input });

			auto pStreamBackend = StreamBackend::create(pEncoder);
			pStreamBackend->defineCanvas(CanvasRef::Default, c_canvasSize, PixelFormat::ARGB_8, 64, ColorSpace::Linear);

			pDevice = GfxDeviceGen2::create(pStreamBackend);
		}

		Pixels render(Color background, const Scene& scene)
		{
			pDevice->beginRender();
			pDevice->beginCanvasUpdate(CanvasRef::Default);
			pDevice->setBlendMode(BlendMode::Replace);
			pDevice->fill(background);
			pDevice->setBlendMode(BlendMode::Blend);
			scene(pDevice);
			pDevice->endCanvasUpdate();
			pDevice->endRender();

			Pixels pixels(c_canvasSize.w * c_canvasSize.h * 4, 0);

			auto buffer = pCanvas->allocPixelBuffer();
			pCanvas->pushPixels(buffer);
			for (int y = 0; y < c_canvasSize.h; y++)
				std::memcpy(pixels.data() + y * c_canvasSize.w * 4, buffer.pixels + y * buffer.pitch, c_canvasSize.w * 4);
			pCanvas->freePixelBuffer(buffer);

			return pixels;
		}

		SoftSurface_p		pCanvas;
		StreamPlayer_p		pPlayer;
		StreamEncoder_p		pEncoder;
		GfxDeviceGen2_p		pDevice;
	};
}

bool EdgemapTest::streamTest(std::ostream& output)
{
	const Color background = Color(800, 1500, 2600, 4096);
	const Tint_p pTint = Tint::create(Color(4096, 4096, 0, 4096), Color(0, 4096, 4096, 2500), { 0.f, 0.f }, { 1.f, 0.6f });

	auto scene = [&](GfxDevice* pDevice)
	{
		EdgemapFactory_p pFactory = pDevice->edgemapFactory();

		// A figure, drawn, then changed and drawn again: the first one is held by its draw, so
		// the second is a new edgemap with content of its own.

		auto pFigure = EdgemapFigure::create(WGBP(EdgemapFigure, _.factory = pFactory));

		const CoordSPX roof[5] = { { 64 * 2, 64 * 9 + 30 }, { 64 * 16 + 20, 64 * 2 + 40 }, { 64 * 30, 64 * 9 + 30 }, { 64 * 30, 64 * 27 + 50 }, { 64 * 2, 64 * 27 + 50 } };

		pFigure->addPolygon(5, roof, Color(4096, 1200, 300, 4096));
		pFigure->addEllipse({ 64 * 6, 64 * 12, 64 * 16, 64 * 12 + 20 }, Color(300, 2000, 4096, 3000));
		pFigure->draw(pDevice, { 64 * 4, 64 * 2 });

		pFigure->addRect({ 64 * 20, 64 * 4, 64 * 14, 64 * 9 + 20 }, Color(600, 4096, 900, 3500));
		pFigure->draw(pDevice, { 64 * 40, 64 * 2 });
		pDevice->flipDrawEdgemap({ 64 * 80, 64 * 2 }, pFigure->edgemap(), GfxFlip::Rot90);

		// One written anew in place, which nothing else holds: content sent twice to the same one.

		{
			auto pMap = pFactory->createEdgemap(WGBP(Edgemap, _.size = { 30, 8 }, _.colors = 2));

			const Color colors[2] = { Color::White, Color(4096, 0, 0, 3000) };
			pMap->setColors(0, 2, colors);

			for (int pass = 0; pass < 2; pass++)
			{
				pMap->beginContent();

				for (int y = 0; y < 8; y++)
				{
					pMap->beginRow();
					pMap->addBand(pass == 0 ? 64 : 30);
					pMap->addEdge(64 * 2 + y * 40, 64 * 2 + y * 40 + 40, 1 + pass);
					pMap->addEdge(64 * 20 - y * 30, 64 * 20 - y * 30 - 30, 0);
				}

				pMap->endContent();
			}

			pDevice->drawEdgemap({ 64 * 4, 64 * 32 }, pMap);
		}

		// A wave: samples, then some of them again, a Tint, a color changed and the Tint taken off.

		auto pWave = EdgemapWave::create(WGBP(EdgemapWave, _.size = { 64 * 50, 64 * 30 }, _.tint = pTint, _.outlineColor = Color::White,
												_.topOutlineThickness = 3 * 64, _.bottomOutlineThickness = 64, _.factory = pFactory));

		std::vector<spx> top(51), bottom(51);

		for (int i = 0; i <= 50; i++)
		{
			top[i] = spx((10 + 6 * std::sin(i * 0.3)) * 64);
			bottom[i] = spx((22 - 9 * std::sin(i * 0.2)) * 64);
		}

		pWave->setSamples(0, 51, top.data(), bottom.data());
		pWave->generate();
		pWave->setSamples(20, 35, bottom.data() + 5, nullptr);
		pWave->setOutlineColor(Color(4096, 0, 4096, 4096));
		pWave->draw(pDevice, { 64 * 74, 64 * 34 });

		pWave->clearTint();
		pWave->setColor(Color(300, 4096, 300, 3000));
		pWave->draw(pDevice, { 64 * 2, 64 * 42 }, GfxFlip::Rot90);

		// A ring.

		std::vector<RingSlice> slices = { { 0.3f, Color::Red }, { 0.25f, Color::Green }, { 0.2f, Color(600, 800, 4096, 2500) } };

		RingSpec spec;
		spec.rect = { 64 * 2, 64 * 2 + 20, 64 * 36, 64 * 36 };
		spec.thickness = 9 * 64;
		spec.outline = 64;
		spec.outlineColor = Color::White;
		spec.nSlices = int(slices.size());
		spec.pSlices = slices.data();

		auto pRing = EdgemapRing::create(WGBP(EdgemapRing, _.factory = pFactory), spec);
		pRing->draw(pDevice, { 64 * 36, 64 * 36 });

		// More colors than a chunk holds, some with a Tint, in stripes.

		{
			const int c_stripes = 200;

			auto pStripes = pFactory->createEdgemap(WGBP(Edgemap, _.size = { 100, 6 }, _.colors = c_stripes));

			std::vector<Color> colors(c_stripes);
			for (int i = 0; i < c_stripes; i++)
				colors[i] = Color((i * 97) % 4097, (i * 31) % 4097, (i * 173) % 4097, 4096);

			pStripes->setColors(0, c_stripes, colors.data());
			pStripes->setTint(3, pTint);
			pStripes->setTint(150, pTint);

			pStripes->beginContent();
			pStripes->beginRow();
			pStripes->addBand(64);

			for (int i = 0; i < c_stripes; i++)
				pStripes->addEdge(i * 32, i * 32, i + 1);

			pStripes->endContent();

			pDevice->tileEdgemap({ 64 * 4, 64 * 76, 64 * 30, 64 * 12 }, pStripes);
			pDevice->drawEdgemap({ 64 * 20, 64 * 120 }, pStripes);
		}

		// Tiling, with a color and render edges set.

		{
			auto pTiled = pFactory->createEdgemap(WGBP(Edgemap, _.size = { 16, 12 }, _.colors = 2, _.edges = 3, _.layout = Edgemap::Layout::Simple, _.tiling = true));

			const Color colors[2] = { Color(4096, 4096, 0, 3000), Color(0, 4096, 4096, 4096) };
			pTiled->setColors(0, 2, colors);

			std::vector<spx> samples(3 * 12);

			for (int i = 0; i < 12; i++)
			{
				samples[i] = spx(64 * 2 + 30 * std::abs(i - 6));
				samples[12 + i] = 64 * 9 + i * 6;
				samples[24 + i] = 64 * 14;
			}

			pTiled->importSamples(samples.data(), 0, 3, 0, 12);
			pTiled->setEdgeColor(1, 0);
			pTiled->setEdgeColor(2, 2);
			pTiled->setRenderEdges(2);

			pDevice->tileEdgemap({ 64 * 80, 64 * 70, 64 * 44, 64 * 30 }, pTiled, { 64 * 3, 64 * 5 });
		}

		// Through a Warpmap.

		auto pWarpmap = CircularWarp::create(WGBP(CircularWarp, _.size = { 40, 40 }, _.sourceSize = { 64 * 30, 64 * 50 }, _.topRadius = 19 * 64, _.bottomRadius = 5 * 64), pDevice->warpmapFactory())->generate();

		pDevice->warpDrawEdgemap({ 64 * 40, 64 * 84 }, pWarpmap, pWave->edgemap());
		pDevice->flipWarpDrawEdgemap({ 64 * 84, 64 * 86 }, pWarpmap, pFigure->edgemap(), GfxFlip::FlipY, { 64 * 2, 0 });
	};

	const Pixels direct = render(TestBackend::Soft, background, scene);

	TEST_ASSERT(direct != render(TestBackend::Soft, background, [](GfxDevice*) {}));

	StreamReceiver receiver;

	TEST_ASSERT(receiver.pDevice->edgemapFactory() != nullptr);

	{
		auto pMap = receiver.pDevice->edgemapFactory()->createEdgemap(WGBP(Edgemap, _.size = { 4, 4 }));
		TEST_ASSERT(pMap && pMap->isInstanceOf(StreamEdgemap::TYPEINFO));
	}

	if (!compare(output, "Streamed", receiver.render(background, scene), "streamed", direct, "direct", 0))
		return false;

	// And once more through the same stream, where the ids of the first round are free again.

	return compare(output, "Streamed again", receiver.render(background, scene), "streamed", direct, "direct", 0);
}

//____ streamErrorsTest() _____________________________________________________
// What a stream says about an edgemap is not trusted. Chunks that do not hold are reported
// and dropped, and the player goes on: data without an update before it, an update for what
// is not an edgemap, content of another size than its update said, content that points
// outside itself, samples outside those there are, colors and Tints outside those it has.

bool EdgemapTest::streamErrorsTest(std::ostream& output)
{
	const Color background = Color(800, 1500, 2600, 4096);

	StreamReceiver receiver;
	StreamEncoder& encoder = *receiver.pEncoder;

	// An edgemap of each layout, drawn, to know what they look like before anything is wrong.

	Edgemap_p pComplex = receiver.pDevice->edgemapFactory()->createEdgemap(WGBP(Edgemap, _.size = { 20, 10 }, _.colors = 2));
	Edgemap_p pSimple = receiver.pDevice->edgemapFactory()->createEdgemap(WGBP(Edgemap, _.size = { 20, 10 }, _.colors = 2, _.edges = 2, _.layout = Edgemap::Layout::Simple));

	const uint16_t complexId = static_cast<StreamEdgemap*>(pComplex.rawPtr())->inStreamId();
	const uint16_t simpleId = static_cast<StreamEdgemap*>(pSimple.rawPtr())->inStreamId();

	const Color colors[2] = { Color::White, Color(4096, 0, 0, 3000) };

	pComplex->setColors(0, 2, colors);
	pSimple->setColors(0, 2, colors);

	pComplex->beginContent();

	for (int y = 0; y < 10; y++)
	{
		pComplex->beginRow();
		pComplex->addBand(64);
		pComplex->addEdge(64 * 2 + y * 20, 64 * 2 + y * 20 + 20, 1);
		pComplex->addEdge(64 * 15, 64 * 15, 2);
		pComplex->addEdge(64 * 18, 64 * 18, 0);
	}

	pComplex->endContent();

	std::vector<spx> samples(2 * 11);

	for (int i = 0; i <= 10; i++)
	{
		samples[i] = 64 * 3 + i * 25;
		samples[11 + i] = 64 * 16 - i * 10;
	}

	pSimple->importSamples(samples.data(), 0, 2, 0, 11);

	auto scene = [&](GfxDevice* pDevice)
	{
		pDevice->drawEdgemap({ 64 * 4, 64 * 4 }, pComplex);
		pDevice->drawEdgemap({ 64 * 40, 64 * 4 }, pSimple);
	};

	const Pixels good = receiver.render(background, scene);

	TEST_ASSERT(good != render(TestBackend::Soft, background, [](GfxDevice*) {}));

	// What is wrong is written to the stream by hand, and the errors counted.

	int nErrors = 0;
	auto pOldHandler = wax::Base::errorHandler();
	wax::Base::setErrorHandler([&nErrors](wax::Error&) { nErrors++; });

	auto update = [&](uint16_t id, uint16_t kind, int a, int b, int c, int d)
	{
		encoder << GfxStream::Header{ GfxStream::ChunkId::EdgemapUpdate, 0, 20 };
		encoder << id;
		encoder << kind;
		encoder << (int32_t) a;
		encoder << (int32_t) b;
		encoder << (int32_t) c;
		encoder << (int32_t) d;
	};

	auto data = [&](uint16_t id, const std::vector<uint32_t>& words)
	{
		const uint16_t bytes = uint16_t(words.size() * 4);

		encoder << GfxStream::Header{ GfxStream::ChunkId::EdgemapData, 0, uint16_t(bytes + GfxStream::DataInfoSize) };

		GfxStream::DataInfo info;
		info.objectId = int16_t(id);
		info.bufferSize = bytes;
		info.chunkOffset = 0;
		info.compression = wax::Util::makeEndianSpecificToken('N', 'O', 'N', 'E');
		info.dataStart = 0;
		info.bFirstChunk = true;
		info.bLastChunk = true;
		info.bPadded = false;

		encoder << info;
		encoder << GfxStream::WriteBytes{ bytes, words.data() };
	};

	auto expectErrors = [&](const char* pWhat, int n)
	{
		encoder.flush();

		const int got = nErrors;
		nErrors = 0;

		if (got != n)
		{
			output << pWhat << ": " << got << " errors reported, " << n << " expected." << std::endl;
			return false;
		}

		return true;
	};

	bool bOk = true;

	const uint16_t c_content = GfxStream::EdgemapUpdateKind::Content, c_samples = GfxStream::EdgemapUpdateKind::Samples;

	// Nothing of these changes any edgemap.

	data(complexId, { 0, 0, 0, 0 });
	bOk = expectErrors("Data without an update", 1) && bOk;

	update(999, c_content, 10, 0, 0, 0);
	bOk = expectErrors("Update of an id that is nothing", 1) && bOk;

	update(complexId, 7, 10, 0, 0, 0);
	bOk = expectErrors("Update of a kind that is not known", 1) && bOk;

	update(complexId, c_content, 10, -1, 0, 0);
	bOk = expectErrors("Update with a negative number", 1) && bOk;

	update(complexId, c_content, 10, 0x7FFFFFFF, 0x7FFFFFFF, 0);
	bOk = expectErrors("Update of more than can be", 1) && bOk;

	update(simpleId, c_samples, 5, 12, 0, 0);
	bOk = expectErrors("Samples beyond those there are", 1) && bOk;

	update(simpleId, c_samples, 6, 6, 0, 0);
	bOk = expectErrors("No samples", 1) && bOk;

	update(complexId, c_content, 10, 1, 4, 2);			// 10 rows, a band, 4 positions, 2 colors: 23 words.
	data(complexId, { 0, 0, 0, 0 });
	bOk = expectErrors("Data of another size than its update said", 1) && bOk;

	encoder << GfxStream::Header{ GfxStream::ChunkId::SetEdgemapColors, 0, 8 + 8 };
	encoder << uint16_t(999) << uint16_t(0) << uint16_t(1) << uint16_t(0) << Color::Red;
	bOk = expectErrors("Colors of an id that is nothing", 1) && bOk;

	encoder << GfxStream::Header{ GfxStream::ChunkId::SetEdgemapColors, 0, 8 + 8 };
	encoder << complexId << uint16_t(0) << uint16_t(2) << uint16_t(0) << Color::Red;
	bOk = expectErrors("Colors that are not as many as said", 1) && bOk;

	encoder << GfxStream::Header{ GfxStream::ChunkId::SetEdgemapRenderEdges, 0, 4 };
	encoder << uint16_t(999) << uint16_t(1);
	bOk = expectErrors("Render edges of an id that is nothing", 1) && bOk;

	encoder << GfxStream::Header{ GfxStream::ChunkId::SetEdgemapEdgeColors, 0, 4 + 2 };
	encoder << complexId << uint16_t(300) << uint16_t(0);
	bOk = expectErrors("More edge colors than a band has edges", 1) && bOk;

	encoder << GfxStream::Header{ GfxStream::ChunkId::CreateEdgemap, 0, 16 };
	encoder << uint16_t(500) << SizeI(10, 10) << uint16_t(1) << uint16_t(0) << uint8_t(9) << uint8_t(0);
	bOk = expectErrors("An edgemap of a layout that is not known", 1) && bOk;

	encoder << GfxStream::Header{ GfxStream::ChunkId::CreateEdgemap, 0, 16 };
	encoder << uint16_t(500) << SizeI(10, 0) << uint16_t(1) << uint16_t(0) << uint8_t(0) << uint8_t(0);
	bOk = expectErrors("An edgemap without a size", 1) && bOk;

	wax::Base::setErrorHandler(pOldHandler);

	if (!bOk)
		return false;

	if (!compare(output, "After what was dropped", receiver.render(background, scene), "after", good, "before", 0))
		return false;

	// Content that is as much as said but points outside itself is refused by the edgemap,
	// which is left empty: only the simple one is drawn after it.

	nErrors = 0;
	wax::Base::setErrorHandler([&nErrors](wax::Error&) { nErrors++; });

	{
		std::vector<uint32_t> words;

		for (int y = 0; y < 10; y++)
			words.push_back((0u << 8) | 1);								// Every row has band 0.

		words.push_back(100);											// Its lists are at 100, of 4 positions.
		words.push_back((2u << 18) | (63u << 26));
		words.insert(words.end(), { 64 * 2, 64 * 9, 64 * 3, 64 * 9 });
		words.push_back(0x00000001);									// Two entries of color, as a word.

		update(complexId, c_content, 10, 1, 4, 2);
		data(complexId, words);
	}

	bOk = expectErrors("Content that points outside itself", 1);

	wax::Base::setErrorHandler(pOldHandler);

	if (!bOk)
		return false;

	const Pixels onlySimple = receiver.render(background, scene);
	const Pixels expected = render(TestBackend::Soft, background, [&](GfxDevice* pDevice)
	{
		auto pMap = SoftEdgemap::create(WGBP(Edgemap, _.size = { 20, 10 }, _.colors = 2, _.edges = 2, _.layout = Edgemap::Layout::Simple));
		pMap->setColors(0, 2, colors);
		pMap->importSamples(samples.data(), 0, 2, 0, 11);
		pDevice->drawEdgemap({ 64 * 40, 64 * 4 }, pMap);
	});

	if (!compare(output, "After content was refused", onlySimple, "streamed", expected, "the simple one alone", 0))
		return false;

	// Content that holds, by hand, is taken: the same band with its lists where they are.

	{
		std::vector<uint32_t> words;

		for (int y = 0; y < 10; y++)
			words.push_back((0u << 8) | 1);

		words.push_back(0);
		words.push_back((2u << 18) | (63u << 26));
		words.insert(words.end(), { 64 * 2, 64 * 9, 64 * 3, 64 * 9 });
		words.push_back(0x00000001);

		update(complexId, c_content, 10, 1, 4, 2);
		data(complexId, words);
		encoder.flush();
	}

	const Pixels byHand = receiver.render(background, scene);
	const Pixels byHandExpected = render(TestBackend::Soft, background, [&](GfxDevice* pDevice)
	{
		auto pMap = SoftEdgemap::create(WGBP(Edgemap, _.size = { 20, 10 }, _.colors = 2));
		pMap->setColors(0, 2, colors);
		pMap->beginContent();

		for (int y = 0; y < 10; y++)
		{
			pMap->beginRow();
			pMap->addBand(64);
			pMap->addEdge(64 * 2, 64 * 3, 1);
			pMap->addEdge(64 * 9, 64 * 9, 0);
		}

		pMap->endContent();
		pDevice->drawEdgemap({ 64 * 4, 64 * 4 }, pMap);

		auto pSimpleMap = SoftEdgemap::create(WGBP(Edgemap, _.size = { 20, 10 }, _.colors = 2, _.edges = 2, _.layout = Edgemap::Layout::Simple));
		pSimpleMap->setColors(0, 2, colors);
		pSimpleMap->importSamples(samples.data(), 0, 2, 0, 11);
		pDevice->drawEdgemap({ 64 * 40, 64 * 4 }, pSimpleMap);
	});

	return compare(output, "Content written by hand", byHand, "streamed", byHandExpected, "made at the receiving end", 0);
}

//____ colorsTest() ___________________________________________________________
// An edgemap written by hand is drawn the same by SoftBackend, LinearBackend and
// ReferenceBackend: three colors side by side, bands of different heights with different
// colors in the same pixels, an edge going 800 pixels along a row, rows that are the same and
// rows of thin bands only. It is wider than the canvas and drawn twice, to show all of it.

bool EdgemapTest::colorsTest(std::ostream& output)
{
	auto pMap = SoftEdgemap::create(WGBP(Edgemap, _.size = { 900, 40 }, _.colors = 3));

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
		pDevice->drawEdgemap({ -64 * 40, 64 * 6 }, pMap);
		pDevice->drawEdgemap({ -64 * 110, 64 * 50 }, pMap);
		pDevice->drawEdgemap({ -64 * 760, 64 * 80 }, pMap);
	};

	const Color background = Color(800, 1500, 2600, 4096);

	auto soft = render(TestBackend::Soft, background, scene);

	TEST_ASSERT(soft != render(TestBackend::Soft, background, [](GfxDevice*) {}));

	if (!compare(output, "Colors", soft, "SoftBackend", render(TestBackend::Reference, background, scene), "ReferenceBackend", 2))
		return false;

	return compare(output, "Colors", render(TestBackend::Linear, background, scene), "LinearBackend", soft, "SoftBackend", 0);
}

//____ coverageTest() _________________________________________________________
// With no tolerance, what EdgemapPolyline makes is what the polyline covers, on SoftBackend
// and ReferenceBackend alike.

bool EdgemapTest::coverageTest(std::ostream& output)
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

bool EdgemapTest::toleranceTest(std::ostream& output)
{
	int line = 0;

	for (const TestLine& testLine : testLines())
	{
		auto pExact = makePolyline(testLine, Color::White, 0);
		auto pDefault = makePolyline(testLine, Color::White, 4);

		pExact->generate();
		pDefault->generate();

		TEST_ASSERT(pExact->edgemap() && pDefault->edgemap());
		TEST_ASSERT(pDefault->edgemap()->contentBytes() <= pExact->edgemap()->contentBytes());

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
// SoftBackend draws edgemaps as ReferenceBackend does, in transparent colors too.

bool EdgemapTest::referenceTest(std::ostream& output)
{
	std::vector<EdgemapPolyline_p> polylines;

	int i = 0;
	for (const TestLine& testLine : testLines())
		polylines.push_back(makePolyline(testLine, Color(4096, 3000 - i * 300, 1200 + i++ * 400, 2600), 4));

	auto scene = [&](GfxDevice* pDevice)
	{
		for (auto& pPolyline : polylines)
			pPolyline->draw(pDevice, { 0, 0 });
	};

	const Color background = Color(800, 1500, 2600, 4096);

	return compare(output, "Edgemaps", render(TestBackend::Soft, background, scene), "SoftBackend", render(TestBackend::Reference, background, scene), "ReferenceBackend", 2);
}

//____ blendedOnceTest() ______________________________________________________
// A polyline in a transparent color gets no more of the color anywhere than in the middle
// of a segment: not at its joints and not where it crosses itself or turns back on itself.

bool EdgemapTest::blendedOnceTest(std::ostream& output)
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
// Drawn through a clip list an edgemap is the same within it and leaves the rest alone,
// away from where it was made, and LinearBackend draws as SoftBackend.

bool EdgemapTest::clipAndLinearTest(std::ostream& output)
{
	const Color background = Color(800, 1500, 2600, 4096);
	auto lines = testLines();

	std::vector<EdgemapPolyline_p> polylines;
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
// An edgemap is written again when the polyline changes within the same pixels, replaced
// when its size changes, and only gets its color set when that is all that changes.

bool EdgemapTest::updateTest(std::ostream& output)
{
	CoordSPX points[3] = { { 64 * 10 + 20, 64 * 10 + 20 }, { 64 * 60, 64 * 40 }, { 64 * 20, 64 * 70 + 30 } };

	auto pPolyline = EdgemapPolyline::create(WGBP(EdgemapPolyline, _.caps = LineCap::Round, _.color = Color::White, _.thickness = 64 * 4));

	TEST_ASSERT(pPolyline->edgemap() == nullptr);

	pPolyline->setPoints(3, points);
	pPolyline->generate();

	Edgemap* pFirst = pPolyline->edgemap();
	TEST_ASSERT(pFirst != nullptr);
	TEST_ASSERT(pPolyline->offset() == CoordSPX(64 * 8, 64 * 8));
	TEST_ASSERT(pFirst->pixelSize() == SizeI(54, 65));

	const int bytes = pFirst->contentBytes();

	// Moved a little, within the same pixels.

	points[1].y += 64 * 3;
	pPolyline->setPoints(3, points);
	pPolyline->generate();

	TEST_ASSERT(pPolyline->edgemap() == pFirst);

	// Color alone.

	pPolyline->setColor(Color::Red);
	TEST_ASSERT(pFirst->colors()[0] == Color::Red);
	pPolyline->generate();
	TEST_ASSERT(pPolyline->edgemap() == pFirst);

	// Longer, so of another size.

	points[2].y += 64 * 20;
	pPolyline->setPoints(3, points);
	pPolyline->generate();

	TEST_ASSERT(pPolyline->edgemap() != nullptr && pPolyline->edgemap()->pixelSize() == SizeI(54, 85));
	TEST_ASSERT(pPolyline->edgemap()->contentBytes() > bytes);

	// Nothing to draw.

	pPolyline->setPoints(1, points);
	pPolyline->generate();
	TEST_ASSERT(pPolyline->edgemap() == nullptr);

	pPolyline->setPoints(3, points);
	pPolyline->setThickness(0);
	pPolyline->generate();
	TEST_ASSERT(pPolyline->edgemap() == nullptr);

	return true;
}

//____ Figures ________________________________________________________________

namespace
{
	// A shape of a figure, as EdgemapFigure gets it and as a test of points: coordinates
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

	EdgemapFigure_p makeFigure(const std::vector<TestShape>& shapes, spx tolerance)
	{
		auto pFigure = EdgemapFigure::create(WGBP(EdgemapFigure, _.tolerance = tolerance));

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
// With no tolerance, what EdgemapFigure makes of shapes in opaque colors is, in every pixel,
// the colors of the topmost shapes there by how much each covers, worked out here from points
// taken 24 x 24 to a pixel. On black, so what no shape covers adds nothing.

bool EdgemapTest::figureTest(std::ostream& output)
{
	const auto shapes = testShapes();
	const int samples = 24;

	for (spx tolerance : { 0, 4 })
	{
		auto pFigure = makeFigure(shapes, tolerance);
		auto pixels = render(TestBackend::Soft, Color::Black, [&](GfxDevice* pDevice) { pFigure->draw(pDevice, { 0, 0 }); });

		TEST_ASSERT(pFigure->edgemap() && pFigure->edgemap()->nbColors() == int(shapes.size()));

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
// Shapes of the same color share a color of the edgemap, shapes wholly under others leave
// nothing in it, transparent colors cover what is under them rather than blend with it, and
// SoftBackend, LinearBackend and ReferenceBackend draw a figure the same.

bool EdgemapTest::figureColorsTest(std::ostream& output)
{
	const Color red = Color(4096, 500, 500, 4096), green = Color(500, 4096, 500, 4096), thin = Color(500, 500, 4096, 1000);

	auto pFigure = EdgemapFigure::create();

	pFigure->addRect({ 64 * 10, 64 * 10, 64 * 40, 64 * 40 }, red);
	pFigure->addRect({ 64 * 60, 64 * 10, 64 * 40, 64 * 40 }, red);
	pFigure->addEllipse({ 64 * 20, 64 * 20, 64 * 10, 64 * 10 }, green);
	pFigure->addRect({ 64 * 15, 64 * 15, 64 * 20, 64 * 20 }, red);						// Covers the ellipse.
	pFigure->addRect({ 64 * 70, 64 * 20, 64 * 20, 64 * 20 }, thin);						// A window in the second box.
	pFigure->generate();

	Edgemap_p pMap = pFigure->edgemap();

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
// An edgemap drawn turned and mirrored is what it is drawn as it is, then turned and
// mirrored the same way as a blit source, for each of GfxFlip. And SoftBackend, LinearBackend
// and ReferenceBackend draw it the same, through a clip list too.

bool EdgemapTest::flipTest(std::ostream& output)
{
	auto shapes = testShapes();
	shapes.erase(shapes.begin());							// Without the box under it all, so that it has no color in places.

	auto pFigure = makeFigure(shapes, 4);
	pFigure->generate();

	Edgemap_p pMap = pFigure->edgemap();
	const SizeI size = pMap->pixelSize();

	TEST_ASSERT(size.w != size.h && size.w <= 120 && size.h <= 120);

	// The edgemap as it is, on a surface of its size.

	auto pSoft = SoftBackend::create();
	addDefaultSoftKernels(pSoft);
	auto pDevice = GfxDeviceGen2::create(pSoft);

	auto pSource = SoftSurface::create(WGBP(Surface, _.size = size, _.format = PixelFormat::ARGB_8, _.colorSpace = ColorSpace::Linear, _.canvas = true));

	pDevice->beginRender();
	pDevice->beginCanvasUpdate(pSource);
	pDevice->setBlendMode(BlendMode::Replace);
	pDevice->fill(Color::Black);
	pDevice->setBlendMode(BlendMode::Blend);
	pDevice->drawEdgemap({ 0, 0 }, pMap);
	pDevice->endCanvasUpdate();
	pDevice->endRender();

	const CoordSPX dest = { 64 * 5, 64 * 3 };
	const RectSPX clip[2] = { { 64 * 2, 64 * 2, 64 * 70, 64 * 50 }, { 64 * 40, 64 * 60, 64 * 80, 64 * 60 } };

	const Color background = Color(800, 1500, 2600, 4096);

	for (int i = 0; i < GfxFlip_size; i++)
	{
		const GfxFlip flip = GfxFlip(i);

		auto drawn = render(TestBackend::Soft, Color::Black, [&](GfxDevice* pDevice) { pDevice->flipDrawEdgemap(dest, pMap, flip); });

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
			pDevice->flipDrawEdgemap(dest, pMap, flip);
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

bool EdgemapTest::blendModesTest(std::ostream& output)
{
	auto shapes = testShapes();
	shapes.erase(shapes.begin());

	for (size_t i = 0; i < shapes.size(); i += 2)
		shapes[i].color.a = 1800;

	auto pFigure = makeFigure(shapes, 4);
	pFigure->generate();

	Edgemap_p pMap = pFigure->edgemap();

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
				pDevice->flipDrawEdgemap({ 64 * 4, 64 * 4 }, pMap, flip);
				pDevice->setBlendMode(BlendMode::Blend);
			};

			std::string what = std::string("BlendMode ") + toString(mode) + (flip == GfxFlip::None ? "" : ", turned");

			if (!compare(output, what.c_str(), render(TestBackend::Soft, background, scene), "SoftBackend", render(TestBackend::Reference, background, scene), "ReferenceBackend", 2))
				return false;
		}
	}

	return true;
}
