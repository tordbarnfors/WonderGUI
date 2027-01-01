#include "testsuite.h"

#include <wax_edgemapfigure.h>

#include <cmath>
#include <functional>
#include <initializer_list>
#include <map>
#include <vector>

// Vector images made into edgemaps by EdgemapFigure: many shapes in many colors on top
// of each other and side by side, each image one edgemap.
//
// The figures are made the first time a test is drawn and kept, as a widget would keep them,
// so the tests time drawing. The tests named "generated each time" make the figure again for
// every run, and time that with it. ReferenceBackend draws the same edgemaps, so the tests
// tell if a backend draws what an edgemap holds, not if EdgemapFigure made it right, which
// the unit tests do.

class EdgemapFigureTests : public TestSuite
{
public:
	EdgemapFigureTests()
	{
		name = "EdgemapFigureTests";

		addTest("Shapes", &EdgemapFigureTests::shapes);
		addTest("Transparent shapes", &EdgemapFigureTests::transparentShapes);
		addTest("Landscape", &EdgemapFigureTests::landscape);
		addTest("Chart", &EdgemapFigureTests::chart);
		addTest("Icons", &EdgemapFigureTests::icons);
		addTest("Mosaic", &EdgemapFigureTests::mosaic);
		addTest("Chart, turned a quarter", &EdgemapFigureTests::chartTurned);
		addTest("Turned and mirrored in all twelve ways", &EdgemapFigureTests::allFlips);
		addTest("Axis::Y, turned and mirrored in all twelve ways", &EdgemapFigureTests::allFlipsAxisY);
		addTest("Axis::Y, tiled", &EdgemapFigureTests::tiledAxisY);
		addTest("Chart with Axis::Y", &EdgemapFigureTests::chartAxisY);
		addTest("Chart, tinted", &EdgemapFigureTests::chartTinted);
		addTest("Chart, tinted and tiled", &EdgemapFigureTests::chartTiled);
		addTest("Forty samples a row, changed in part", &EdgemapFigureTests::manySamples);
		addTest("Shapes, generated each time", &EdgemapFigureTests::shapesEachTime);
		addTest("Landscape, generated each time", &EdgemapFigureTests::landscapeEachTime);
		addTest("Mosaic, generated each time", &EdgemapFigureTests::mosaicEachTime);
	}

	// Figures make their edgemaps with the factory of the device the suite is for.

	bool init(GfxDevice * pDevice, const RectSPX& canvas, wapp::API * pAppAPI)
	{
		m_pFactory = pDevice->edgemapFactory();

		if (!m_pFactory)
			return false;						// The backend draws no edgemaps.

		return true;
	}

	bool exit(GfxDevice * pDevice, const RectSPX& canvas)
	{
		m_pFactory = nullptr;
		m_figures.clear();
		m_pManySamples = nullptr;
		return true;
	}

	bool shapes(GfxDevice * pDevice, const RectSPX& canvas)					{ return draw(pDevice, 0, [this](EdgemapFigure * p) { makeShapes(p, 4096); }); }
	bool landscape(GfxDevice * pDevice, const RectSPX& canvas)				{ return draw(pDevice, 2, [this](EdgemapFigure * p) { makeLandscape(p); }); }
	bool chart(GfxDevice * pDevice, const RectSPX& canvas)					{ return draw(pDevice, 3, [this](EdgemapFigure * p) { makeChart(p); }); }
	bool icons(GfxDevice * pDevice, const RectSPX& canvas)					{ return draw(pDevice, 4, [this](EdgemapFigure * p) { makeIcons(p); }); }
	bool mosaic(GfxDevice * pDevice, const RectSPX& canvas)					{ return draw(pDevice, 5, [this](EdgemapFigure * p) { makeMosaic(p); }); }

	bool shapesEachTime(GfxDevice * pDevice, const RectSPX& canvas)			{ return drawNew(pDevice, [this](EdgemapFigure * p) { makeShapes(p, 4096); }); }
	bool landscapeEachTime(GfxDevice * pDevice, const RectSPX& canvas)		{ return drawNew(pDevice, [this](EdgemapFigure * p) { makeLandscape(p); }); }
	bool mosaicEachTime(GfxDevice * pDevice, const RectSPX& canvas)			{ return drawNew(pDevice, [this](EdgemapFigure * p) { makeMosaic(p); }); }

	// Turned and mirrored, see GfxFlip. The figures are made as for the tests that draw them
	// as they are, so these draw the same edgemaps.

	bool chartTurned(GfxDevice * pDevice, const RectSPX& canvas)
	{
		EdgemapFigure_p& pFigure = m_figures[3];

		if (!pFigure)
		{
			pFigure = EdgemapFigure::create(WGBP(EdgemapFigure, _.factory = m_pFactory));
			makeChart(pFigure);
		}

		pFigure->generate();
		pDevice->flipDrawEdgemap({ 64 * 8, 64 * 8 }, pFigure->edgemap(), GfxFlip::Rot90);
		return true;
	}

	// A figure that looks different in each of the twelve ways, drawn in each of them, in the
	// order of GfxFlip from the top left.

	bool allFlips(GfxDevice * pDevice, const RectSPX& canvas)				{ return drawAllFlips(pDevice, flipFigure(6, Axis::X)); }

	// The same made by column, with a Tint on its back. What it looks like is not to differ.

	bool allFlipsAxisY(GfxDevice * pDevice, const RectSPX& canvas)			{ return drawAllFlips(pDevice, flipFigure(7, Axis::Y)); }

	bool tiledAxisY(GfxDevice * pDevice, const RectSPX& canvas)
	{
		pDevice->flipTileEdgemap(RectSPX(64 * 10, 64 * 12, 64 * 480, 64 * 240), flipFigure(7, Axis::Y), GfxFlip::None, CoordSPX(64 * 33, -64 * 21));
		pDevice->flipTileEdgemap(RectSPX(64 * 10, 64 * 262, 64 * 480, 64 * 240), flipFigure(7, Axis::Y), GfxFlip::Rot90, CoordSPX(-64 * 17, 64 * 50));
		return true;
	}

	bool chartAxisY(GfxDevice * pDevice, const RectSPX& canvas)
	{
		EdgemapFigure_p& pFigure = m_figures[8];

		if (!pFigure)
		{
			pFigure = EdgemapFigure::create(WGBP(EdgemapFigure, _.axis = Axis::Y, _.factory = m_pFactory));
			makeChart(pFigure);
		}

		pFigure->draw(pDevice, { 0, 0 });
		return true;
	}

	// Many edges in a row in colors that are Tints.

	bool chartTinted(GfxDevice * pDevice, const RectSPX& canvas)
	{
		pDevice->drawEdgemap({ 64 * 4, 64 * 4 }, tintedChart());
		return true;
	}

	bool chartTiled(GfxDevice * pDevice, const RectSPX& canvas)
	{
		pDevice->flipTileEdgemap(canvas, tintedChart(), GfxFlip::Rot270, CoordSPX(64 * 117, 64 * 205));
		return true;
	}

	// An edgemap of samples with 41 edges in each row, of which some are set again after all
	// have been, and the last of which are not drawn. Its edges lean and wander across it.

	bool manySamples(GfxDevice * pDevice, const RectSPX& canvas)
	{
		const int nEdges = 41;

		if (!m_pManySamples)
		{
			m_pManySamples = m_pFactory->createEdgemap(WGBP(Edgemap, _.size = { 500, 240 }, _.colors = nEdges, _.edges = nEdges, _.layout = Edgemap::Layout::Simple));

			std::vector<spx> samples(nEdges);

			auto set = [&](int begin, int end, double turn)
			{
				for (int y = begin; y < end; y++)
				{
					for (int e = 0; e < nEdges; e++)
						samples[e] = spx(64 * (8 + e * 11.3 + 40 * std::sin(y * 0.03 + turn)));

					m_pManySamples->importSamples(samples.data(), 0, nEdges, y, y + 1, 1, nEdges);
				}
			};

			for (int i = 0; i < nEdges; i++)
				m_pManySamples->setColor(i, rgb((i * 1000) % 4096, (i * 2300) % 4096, 4000 - (i * 700) % 4000));

			set(0, 241, 0);
			set(60, 131, 2);
			m_pManySamples->setRenderEdges(37);
		}

		pDevice->drawEdgemap({ 64 * 6, 64 * 6 }, m_pManySamples);
		pDevice->flipDrawEdgemap({ 64 * 6, 64 * 262 }, m_pManySamples, GfxFlip::Rot180);
		return true;
	}

	// The shapes in transparent colors, on stripes: a shape covers those under it, so the
	// stripes show through each shape but no shape shows through another.

	bool transparentShapes(GfxDevice * pDevice, const RectSPX& canvas)
	{
		for (int i = 0; i < 8; i++)
			pDevice->fill(RectSPX(0, i * 64 * 64, canvas.w, 32 * 64), Color(i * 500, 2000, 4096 - i * 500, 4096));

		return draw(pDevice, 1, [this](EdgemapFigure * p) { makeShapes(p, 2400); });
	}

private:

	static constexpr double c_pi = 3.14159265358979323846;

	using Maker = std::function<void(EdgemapFigure*)>;

	Edgemap * tintedChart()
	{
		EdgemapFigure_p& pFigure = m_figures[9];

		if (!pFigure)
		{
			pFigure = EdgemapFigure::create(WGBP(EdgemapFigure, _.axis = Axis::X, _.factory = m_pFactory));
			makeChart(pFigure);
			pFigure->generate();

			pFigure->edgemap()->setTint(1, Tint::create(rgb(4096, 4096, 3000), rgb(2000, 3000, 4096), { 0.f, 0.1f }, { 1.f, 0.8f }));
			pFigure->edgemap()->setTint(4, Tint::create(rgb(200, 300, 2000), rgb(300, 3600, 4096), { 0.f, 0.5f }, { 0.f, 0.1f }));
			pFigure->edgemap()->setTint(5, Tint::create(WGBP(Tint, _.shape = TintShape::Radial, _.stops = { { 0.f, rgb(4096, 3900, 300) }, { 1.f, rgb(3000, 200, 200, 2500) } })));
		}

		return pFigure->edgemap();
	}

	Edgemap * flipFigure(int id, Axis axis)
	{
		EdgemapFigure_p& pFigure = m_figures[id];

		if (!pFigure)
		{
			pFigure = EdgemapFigure::create(WGBP(EdgemapFigure, _.axis = axis, _.factory = m_pFactory));

			pFigure->addRect(box(0, 0, 100, 120), rgb(900, 1300, 2800));
			polygon(pFigure, { 16.3, 12.6,  84.5, 12.6,  84.5, 34.2,  40.7, 34.2,  40.7, 52.4,  70.2, 52.4,  70.2, 72.8,  40.7, 72.8,  40.7, 108.3,  16.3, 108.3 }, rgb(4096, 3600, 600));
			pFigure->addEllipse(box(60.4, 82.3, 26, 26), rgb(4096, 900, 700));
			polyline(pFigure, { 6.5, 114.5,  94.5, 6.5 }, 2.5, rgb(600, 3900, 1500, 2600));
			pFigure->generate();

			if (axis == Axis::Y)
				pFigure->edgemap()->setTint(0, Tint::create(rgb(600, 3000, 4096), rgb(3000, 300, 1500), { 0.1f, 0.f }, { 0.6f, 1.f }));
		}

		return pFigure->edgemap();
	}

	bool drawAllFlips(GfxDevice * pDevice, Edgemap * pEdgemap)
	{
		for (int flip = 0; flip < 12; flip++)
			pDevice->flipDrawEdgemap({ 64 * (4 + (flip % 4) * 127), 64 * (4 + (flip / 4) * 170) }, pEdgemap, GfxFlip(flip));

		return true;
	}

	bool draw(GfxDevice * pDevice, int id, const Maker& maker)
	{
		EdgemapFigure_p& pFigure = m_figures[id];

		if (!pFigure)
		{
			pFigure = EdgemapFigure::create(WGBP(EdgemapFigure, _.factory = m_pFactory));
			maker(pFigure);
		}

		pFigure->draw(pDevice, { 0, 0 });
		return true;
	}

	bool drawNew(GfxDevice * pDevice, const Maker& maker)
	{
		auto pFigure = EdgemapFigure::create(WGBP(EdgemapFigure, _.factory = m_pFactory));
		maker(pFigure);
		pFigure->draw(pDevice, { 0, 0 });
		return true;
	}

	//____ Helpers, positions in pixels _________________________________________

	static CoordSPX at(double x, double y)
	{
		return { spx(std::lround(x * 64)), spx(std::lround(y * 64)) };
	}

	static RectSPX box(double x, double y, double w, double h)
	{
		const CoordSPX pos = at(x, y), end = at(x + w, y + h);
		return { pos.x, pos.y, end.x - pos.x, end.y - pos.y };
	}

	static std::vector<CoordSPX> points(std::initializer_list<double> coords)
	{
		std::vector<CoordSPX> out;
		for (size_t i = 0; i + 1 < coords.size(); i += 2)
			out.push_back(at(coords.begin()[i], coords.begin()[i + 1]));
		return out;
	}

	static void polygon(EdgemapFigure * p, std::initializer_list<double> coords, Color color, bool bEvenOdd = false)
	{
		auto pts = points(coords);
		p->addPolygon(int(pts.size()), pts.data(), color, bEvenOdd);
	}

	static void polyline(EdgemapFigure * p, std::initializer_list<double> coords, double thickness, Color color, LineCaps caps = LineCap::Round)
	{
		auto pts = points(coords);
		p->addPolyline(int(pts.size()), pts.data(), spx(std::lround(thickness * 64)), color, caps);
	}

	static void ring(EdgemapFigure * p, const RectSPX& rect, double thickness, Color color)
	{
		p->addRing(rect, spx(std::lround(thickness * 64)), color);
	}

	// A star with nTips tips, every skip:th point of a circle joined, turned by turn degrees.

	static std::vector<CoordSPX> star(double cx, double cy, double radius, int nTips, int skip, double turn = 0)
	{
		std::vector<CoordSPX> out;
		for (int k = 0; k < nTips; k++)
		{
			const double angle = (k * skip * 360.0 / nTips + turn) * c_pi / 180;
			out.push_back(at(cx + std::sin(angle) * radius, cy - std::cos(angle) * radius));
		}
		return out;
	}

	// A polygon with n corners alternating between two radii, as a cogwheel or a pointed star.

	static std::vector<CoordSPX> cog(double cx, double cy, double outer, double inner, int n, double turn = 0)
	{
		std::vector<CoordSPX> out;
		for (int k = 0; k < n * 2; k++)
		{
			const double angle = (k * 180.0 / n + turn) * c_pi / 180;
			const double r = (k & 1) ? inner : outer;
			out.push_back(at(cx + std::sin(angle) * r, cy - std::cos(angle) * r));
		}
		return out;
	}

	// A slice of a pie, from one angle to another in degrees clockwise from 12 o'clock.

	static std::vector<CoordSPX> slice(double cx, double cy, double radius, double from, double to)
	{
		std::vector<CoordSPX> out = { at(cx, cy) };
		const int steps = std::max(2, int((to - from) / 3));

		for (int k = 0; k <= steps; k++)
		{
			const double angle = (from + (to - from) * k / steps) * c_pi / 180;
			out.push_back(at(cx + std::sin(angle) * radius, cy - std::cos(angle) * radius));
		}
		return out;
	}

	static Color rgb(int r, int g, int b, int alpha = 4096)
	{
		return Color(r, g, b, alpha);
	}

	//____ makeShapes() _________________________________________________________
	// Shapes of every kind over and under each other, between pixels.

	void makeShapes(EdgemapFigure * p, int alpha)
	{
		p->addRect(box(16.3, 20.6, 300.4, 180.2), rgb(900, 1400, 2600, alpha));
		p->addEllipse(box(40.7, 40.2, 220.5, 150.8), rgb(4096, 1200, 600, alpha));
		p->addEllipse(box(180.2, 10.4, 200.1, 200.6), rgb(600, 3400, 1200, alpha));
		ring(p, box(250.6, 60.3, 240.8, 240.8), 38.5, rgb(4096, 3600, 400, alpha));
		ring(p, box(300.1, 110.7, 140.3, 140.3), 14.2, rgb(3000, 600, 3600, alpha));

		polygon(p, { 30.5, 480.3,  140.2, 230.6,  260.9, 470.8 }, rgb(500, 2600, 4096, alpha));
		polygon(p, { 90.4, 500.2,  190.7, 290.3,  330.1, 440.6,  210.3, 505.9 }, rgb(4096, 600, 2200, alpha));

		auto five = star(380.3, 380.6, 110, 5, 2);
		p->addPolygon(int(five.size()), five.data(), rgb(4096, 4096, 3200, alpha));

		auto seven = star(130.6, 330.2, 80, 7, 3, 10);
		p->addPolygon(int(seven.size()), seven.data(), rgb(1800, 4096, 3000, alpha), true);

		auto wheel = cog(400.2, 130.5, 60, 44, 12);
		p->beginShape(rgb(2400, 2400, 2400, alpha));
		p->addOutline(int(wheel.size()), wheel.data());
		p->addEllipseOutline(box(380.2, 110.5, 40, 40), true);
		p->endShape();

		polyline(p, { 20.3, 250.6,  120.8, 210.2,  200.4, 260.9,  300.6, 215.3,  490.2, 300.7 }, 14.0, rgb(4096, 4096, 4096, alpha));
		polyline(p, { 480.4, 20.3,  300.2, 480.6,  440.7, 500.1 }, 6.5, rgb(200, 200, 200, alpha), LineCaps(LineCap::Square, LineCap::Spear(300)));
		polyline(p, { 30.2, 30.7,  490.3, 490.4 }, 2.2, rgb(4096, 800, 800, alpha));

		for (int i = 0; i < 9; i++)
			p->addEllipse(box(40.3 + i * 48.1, 440.6 - (i % 3) * 22.4, 40 + i * 2.5, 30 + (i % 4) * 9.2), rgb(400 + i * 430, 3900 - i * 380, 1000 + (i % 3) * 1400, alpha));
	}

	//____ makeLandscape() ______________________________________________________
	// A view: sky, sun, clouds, mountains, hills, a lake, trees, a house and birds.

	void makeLandscape(EdgemapFigure * p)
	{
		// Sky in bands, lightest at the horizon.

		for (int i = 0; i < 6; i++)
			p->addRect(box(0, i * 50, 512, 51), rgb(1000 + i * 320, 2200 + i * 260, 4000));

		// Sun with rays.

		const Color sun = rgb(4096, 3700, 900);

		for (int i = 0; i < 16; i++)
		{
			const double angle = i * c_pi / 8;
			polyline(p, { 392.4 + std::cos(angle) * 58, 92.6 + std::sin(angle) * 58,  392.4 + std::cos(angle) * (84 + (i % 2) * 18), 92.6 + std::sin(angle) * (84 + (i % 2) * 18) },
					 5.0, rgb(4096, 2900, 600));
		}

		p->addEllipse(box(342.4, 42.6, 100, 100), sun);

		// Clouds, each of ellipses in one color, which makes them one shape in the edgemap.

		const Color cloud = rgb(4000, 4000, 4096);

		for (int c = 0; c < 3; c++)
		{
			const double x = 40.3 + c * 150, y = 50.2 + (c % 2) * 46;

			p->addEllipse(box(x, y + 14, 70, 34), cloud);
			p->addEllipse(box(x + 30, y, 64, 44), cloud);
			p->addEllipse(box(x + 66, y + 16, 60, 30), cloud);
		}

		// Mountains with snow.

		const double peaks[5][3] = { { 60, 150, 190 }, { 190, 110, 230 }, { 330, 140, 200 }, { 450, 170, 160 }, { 250, 190, 150 } };

		for (int i = 0; i < 5; i++)
		{
			const double x = peaks[i][0], y = peaks[i][1], w = peaks[i][2];

			polygon(p, { x - w, 310.4,  x, y,  x + w, 310.4 }, rgb(1300 + i * 200, 1500 + i * 200, 2100 + i * 150));
			polygon(p, { x - w * 0.22, y + (310.4 - y) * 0.22,  x, y,  x + w * 0.22, y + (310.4 - y) * 0.22,  x + w * 0.08, y + (310.4 - y) * 0.16,  x - w * 0.05, y + (310.4 - y) * 0.27 },
					rgb(3900, 3900, 4096));
		}

		// Ground and hills.

		p->addRect(box(0, 300, 512, 212), rgb(700, 2500, 800));
		p->addEllipse(box(-80.3, 270.5, 330, 140), rgb(900, 2900, 900));
		p->addEllipse(box(230.6, 285.2, 360, 120), rgb(600, 2200, 700));

		// Lake with a shore, and a path to the house.

		p->addEllipse(box(250.4, 380.7, 230, 90), rgb(2600, 2200, 1200));
		p->addEllipse(box(258.4, 385.7, 214, 80), rgb(600, 1800, 3900));
		ring(p, box(300.2, 400.3, 120, 44), 2.5, rgb(1800, 2900, 4096));

		polyline(p, { 60.3, 512.4,  90.6, 460.2,  70.4, 420.8,  120.2, 396.5,  150.7, 372.3 }, 16.0, rgb(3200, 2700, 1600));

		// House.

		p->addRect(box(130.5, 330.5, 70, 50), rgb(3600, 1400, 900));
		polygon(p, { 122.2, 332.4,  165.5, 296.6,  208.8, 332.4 }, rgb(1600, 700, 500));
		p->addRect(box(158.5, 352.5, 14, 28), rgb(1200, 800, 500));
		p->addRect(box(138.5, 342.5, 12, 12), rgb(4096, 3800, 1800));
		p->addRect(box(180.5, 342.5, 12, 12), rgb(4096, 3800, 1800));

		// Trees: a trunk and three tiers.

		const double trees[8][2] = { { 30, 430 }, { 220, 440 }, { 250, 360 }, { 80, 350 }, { 480, 470 }, { 440, 350 }, { 380, 500 }, { 20, 330 } };

		for (int i = 0; i < 8; i++)
		{
			const double x = trees[i][0] + 0.3, y = trees[i][1] + 0.6, s = 0.7 + (i % 3) * 0.25;

			p->addRect(box(x - 4 * s, y - 14 * s, 8 * s, 16 * s), rgb(1500, 900, 500));

			for (int tier = 0; tier < 3; tier++)
				polygon(p, { x - (26 - tier * 6) * s, y - (12 + tier * 18) * s,  x, y - (46 + tier * 18) * s,  x + (26 - tier * 6) * s, y - (12 + tier * 18) * s },
						rgb(300, 1600 + tier * 300, 500));
		}

		// Birds.

		for (int i = 0; i < 7; i++)
		{
			const double x = 150.4 + i * 37.3, y = 190.6 - (i % 3) * 24.2 + i * 3;
			polyline(p, { x - 9, y - 5,  x, y,  x + 9, y - 6 }, 1.6, rgb(300, 300, 400));
		}
	}

	//____ makeChart() __________________________________________________________
	// A panel with bars, a pie, a line with dots, grid lines and a legend.

	void makeChart(EdgemapFigure * p)
	{
		p->addRect(box(8, 8, 496, 496), rgb(600, 700, 900));
		p->addRect(box(12.5, 12.5, 487, 487), rgb(3900, 3950, 4096));

		// Grid.

		for (int i = 0; i <= 8; i++)
			polyline(p, { 40.5, 260.5 - i * 25,  480.5, 260.5 - i * 25 }, i == 0 ? 2.0 : 1.0, rgb(2400, 2500, 2800), LineCap::Flat);

		for (int i = 0; i <= 11; i++)
			polyline(p, { 40.5 + i * 40, 60.5,  40.5 + i * 40, 260.5 }, i == 0 ? 2.0 : 1.0, rgb(2800, 2900, 3200), LineCap::Flat);

		// Bars, two side by side in each group, sharing an edge.

		const int values[10] = { 80, 140, 60, 190, 110, 170, 40, 150, 130, 95 };

		for (int i = 0; i < 10; i++)
		{
			const double x = 50.5 + i * 42;

			p->addRect(box(x, 260.5 - values[i], 15.5, values[i]), rgb(900, 1900, 4000));
			p->addRect(box(x + 15.5, 260.5 - values[(i + 3) % 10] * 0.8, 15.5, values[(i + 3) % 10] * 0.8), rgb(4000, 1500, 700));
		}

		// A line over the bars, with a dot at each point.

		std::vector<CoordSPX> line;

		for (int i = 0; i < 12; i++)
			line.push_back(at(46.3 + i * 39.2, 150.6 - std::sin(i * 0.9) * 60 - i * 3));

		p->addPolyline(int(line.size()), line.data(), 64 * 4, rgb(500, 2900, 1200));

		for (const CoordSPX& point : line)
		{
			p->addEllipse({ point.x - 64 * 6, point.y - 64 * 6, 64 * 12, 64 * 12 }, rgb(500, 2900, 1200));
			p->addEllipse({ point.x - 64 * 3, point.y - 64 * 3, 64 * 6, 64 * 6 }, rgb(4096, 4096, 4096));
		}

		// Pie of slices that share their edges, one pulled out, with a hub.

		const double sizes[6] = { 95, 70, 60, 55, 50, 30 };
		const Color colors[6] = { rgb(4000, 900, 900), rgb(4000, 2600, 500), rgb(900, 3400, 900), rgb(600, 2600, 3900), rgb(2200, 1000, 3900), rgb(1500, 1500, 1700) };

		double from = 20;

		for (int i = 0; i < 6; i++)
		{
			const double middle = (from + sizes[i] / 2) * c_pi / 180;
			const double out = i == 1 ? 14 : 0;

			auto wedge = slice(140.4 + std::sin(middle) * out, 385.6 - std::cos(middle) * out, 96, from, from + sizes[i]);
			p->addPolygon(int(wedge.size()), wedge.data(), colors[i]);

			from += sizes[i];
		}

		p->addEllipse(box(108.4, 353.6, 64, 64), rgb(3900, 3950, 4096));

		// A gauge of rings, and a legend.

		for (int i = 0; i < 5; i++)
			ring(p, box(280.5 + i * 13, 318.5 + i * 13, 150 - i * 26, 150 - i * 26), 8.0, colors[i]);

		for (int i = 0; i < 6; i++)
		{
			p->addRect(box(440.5, 290.5 + i * 22, 12, 12), colors[i]);
			polyline(p, { 458.5, 296.5 + i * 22,  486.5, 296.5 + i * 22 }, 3.0, rgb(2000, 2100, 2400), LineCap::Round);
		}
	}

	//____ makeIcons() __________________________________________________________
	// A grid of small icons, each of a few shapes on a tile.

	void makeIcons(EdgemapFigure * p)
	{
		for (int cell = 0; cell < 36; cell++)
		{
			const double cx = (cell % 6) * 84 + 46.3, cy = (cell / 6) * 84 + 46.6;

			const Color tile = rgb(700 + (cell % 6) * 500, 900 + (cell / 6) * 450, 3300 - (cell % 5) * 500);
			const Color ink = rgb(4096, 4096, 4000);
			const Color accent = rgb(4096, 3000 - (cell % 4) * 600, 500 + (cell % 3) * 700);

			polygon(p, { cx - 36, cy - 30,  cx - 30, cy - 36,  cx + 30, cy - 36,  cx + 36, cy - 30,  cx + 36, cy + 30,  cx + 30, cy + 36,  cx - 30, cy + 36,  cx - 36, cy + 30 }, tile);

			switch (cell % 9)
			{
				case 0:				// Cogwheel with a hole.
				{
					auto wheel = cog(cx, cy, 28, 20, 8, cell * 7);
					p->beginShape(ink);
					p->addOutline(int(wheel.size()), wheel.data());
					p->addEllipseOutline(box(cx - 9, cy - 9, 18, 18), true);
					p->endShape();
					break;
				}
				case 1:				// Play.
					ring(p, box(cx - 28, cy - 28, 56, 56), 5, ink);
					polygon(p, { cx - 9, cy - 15,  cx + 16, cy,  cx - 9, cy + 15 }, accent);
					break;
				case 2:				// Plus in a disc.
					p->addEllipse(box(cx - 27, cy - 27, 54, 54), accent);
					p->addRect(box(cx - 4, cy - 17, 8, 34), ink);
					p->addRect(box(cx - 17, cy - 4, 34, 8), ink);
					break;
				case 3:				// Star, its middle left out.
				{
					auto points = star(cx, cy + 2, 30, 5, 2, cell * 4);
					p->addPolygon(int(points.size()), points.data(), accent, true);
					break;
				}
				case 4:				// Target.
					for (int i = 0; i < 4; i++)
						ring(p, box(cx - 28 + i * 7, cy - 28 + i * 7, 56 - i * 14, 56 - i * 14), 3.5, (i & 1) ? accent : ink);
					break;
				case 5:				// Check mark.
					polyline(p, { cx - 20, cy + 2,  cx - 6, cy + 16,  cx + 22, cy - 16 }, 8, ink);
					break;
				case 6:				// Arrow.
					polyline(p, { cx - 24, cy + 18,  cx - 4, cy + 18,  cx - 4, cy - 6,  cx + 22, cy - 6 }, 7, ink, LineCaps(LineCap::Round, LineCap::Spear(250)));
					break;
				case 7:				// Heart, of two discs and a triangle in one color.
					p->addEllipse(box(cx - 24, cy - 22, 26, 26), accent);
					p->addEllipse(box(cx - 2, cy - 22, 26, 26), accent);
					polygon(p, { cx - 22.5, cy - 2,  cx + 22.5, cy - 2,  cx, cy + 26 }, accent);
					break;
				default:			// Bars.
					for (int i = 0; i < 4; i++)
						p->addRect(box(cx - 24 + i * 13, cy + 22 - (8 + ((cell + i * 5) % 6) * 8), 9, 8 + ((cell + i * 5) % 6) * 8), (i & 1) ? accent : ink);
					break;
			}
		}
	}

	//____ makeMosaic() _________________________________________________________
	// 300 triangles in 240 colors, each over those before it.

	void makeMosaic(EdgemapFigure * p)
	{
		uint32_t seed = 12345;

		auto random = [&seed](int range)
		{
			seed = seed * 1664525u + 1013904223u;
			return int((seed >> 8) % uint32_t(range));
		};

		for (int i = 0; i < 300; i++)
		{
			const double x = random(5120) / 10.0, y = random(5120) / 10.0;
			const double size = 20 + random(1000) / 10.0;

			CoordSPX corners[3];
			for (int k = 0; k < 3; k++)
				corners[k] = at(x + (random(2000) - 1000) / 1000.0 * size, y + (random(2000) - 1000) / 1000.0 * size);

			p->addPolygon(3, corners, rgb(600 + (i % 15) * 240, 500 + (i % 16) * 220, 700 + ((i * 7) % 15) * 240));
		}
	}

	EdgemapFactory_p					m_pFactory;
	std::map<int, EdgemapFigure_p>	m_figures;
	Edgemap_p			m_pManySamples;
};
