#include "testsuite.h"

#include <wax_rastermapfigure.h>

#include <cmath>
#include <functional>
#include <map>
#include <vector>

// Large shapes in one color made into rastermaps by RastermapFigure, which are mostly fill:
// rows of a few edges with long runs of covered pixels between them.
//
// The figures are made the first time a test is drawn and kept. The tests named "generated
// each time" make the figure again for every run. Two tests draw the same thing without a
// rastermap, a donut with drawRing() and a box with fill(), to compare times with.

class RastermapShapeTests : public TestSuite
{
public:
	RastermapShapeTests()
	{
		name = "RastermapShapeTests";

		addTest("Donut", &RastermapShapeTests::donut);
		addTest("Donut, transparent", &RastermapShapeTests::transparentDonut);
		addTest("Donut by drawRing()", &RastermapShapeTests::donutByDrawRing);
		addTest("Disc", &RastermapShapeTests::disc);
		addTest("Triangle", &RastermapShapeTests::triangle);
		addTest("Triangle, transparent", &RastermapShapeTests::transparentTriangle);
		addTest("Diamond", &RastermapShapeTests::diamond);
		addTest("Star", &RastermapShapeTests::starShape);
		addTest("Box", &RastermapShapeTests::boxShape);
		addTest("Box by fill()", &RastermapShapeTests::boxByFill);
		addTest("Donut, generated each time", &RastermapShapeTests::donutEachTime);
		addTest("Triangle, generated each time", &RastermapShapeTests::triangleEachTime);
	}

	// Figures make their rastermaps with the factory of the device the suite is for.

	bool init(GfxDevice * pDevice, const RectSPX& canvas, wapp::API * pAppAPI)
	{
		m_pFactory = pDevice->rastermapFactory();

		if (!m_pFactory)
			return false;						// The backend draws no rastermaps.

		return true;
	}

	bool exit(GfxDevice * pDevice, const RectSPX& canvas)
	{
		m_pFactory = nullptr;
		m_figures.clear();
		return true;
	}

	bool donut(GfxDevice * pDevice, const RectSPX& canvas)					{ return draw(pDevice, 0, [](RastermapFigure * p) { makeDonut(p, c_orange); }); }
	bool transparentDonut(GfxDevice * pDevice, const RectSPX& canvas)		{ return draw(pDevice, 1, [](RastermapFigure * p) { makeDonut(p, withAlpha(c_orange, 2000)); }); }
	bool disc(GfxDevice * pDevice, const RectSPX& canvas)					{ return draw(pDevice, 2, [](RastermapFigure * p) { p->addEllipse(c_big, c_blue); }); }
	bool triangle(GfxDevice * pDevice, const RectSPX& canvas)				{ return draw(pDevice, 3, [](RastermapFigure * p) { makeTriangle(p, c_green); }); }
	bool transparentTriangle(GfxDevice * pDevice, const RectSPX& canvas)	{ return draw(pDevice, 4, [](RastermapFigure * p) { makeTriangle(p, withAlpha(c_green, 2000)); }); }
	bool boxShape(GfxDevice * pDevice, const RectSPX& canvas)				{ return draw(pDevice, 7, [](RastermapFigure * p) { p->addRect(c_big, c_blue); }); }

	bool donutEachTime(GfxDevice * pDevice, const RectSPX& canvas)			{ return drawNew(pDevice, [](RastermapFigure * p) { makeDonut(p, c_orange); }); }
	bool triangleEachTime(GfxDevice * pDevice, const RectSPX& canvas)		{ return drawNew(pDevice, [](RastermapFigure * p) { makeTriangle(p, c_green); }); }

	// A square standing on a corner.

	bool diamond(GfxDevice * pDevice, const RectSPX& canvas)
	{
		return draw(pDevice, 5, [](RastermapFigure * p)
		{
			const CoordSPX corners[4] = { at(256.3, 16.6), at(496.3, 256.6), at(256.3, 496.6), at(16.3, 256.6) };
			p->addPolygon(4, corners, c_purple);
		});
	}

	// A star of nine tips, filled all through.

	bool starShape(GfxDevice * pDevice, const RectSPX& canvas)
	{
		return draw(pDevice, 6, [](RastermapFigure * p)
		{
			std::vector<CoordSPX> points;

			for (int k = 0; k < 18; k++)
			{
				const double angle = k * c_pi / 9;
				const double r = (k & 1) ? 110 : 240;
				points.push_back(at(256.3 + std::sin(angle) * r, 256.6 - std::cos(angle) * r));
			}

			p->addPolygon(int(points.size()), points.data(), c_orange);
		});
	}

	// The donut as a ring of one slice, and the box as a fill.

	bool donutByDrawRing(GfxDevice * pDevice, const RectSPX& canvas)
	{
		RingSlice slice = { 1.f, c_orange };

		RingSpec ring;
		ring.rect = c_big;
		ring.thickness = c_donutThickness;
		ring.nSlices = 1;
		ring.pSlices = &slice;

		pDevice->drawRing(ring);
		return true;
	}

	bool boxByFill(GfxDevice * pDevice, const RectSPX& canvas)
	{
		pDevice->fill(c_big, c_blue);
		return true;
	}

private:

	static constexpr double c_pi = 3.14159265358979323846;

	// Most of the canvas, between pixels.

	static inline const RectSPX	c_big = { 64 * 16 + 20, 64 * 16 + 40, 64 * 480, 64 * 480 };
	static constexpr spx		c_donutThickness = 64 * 120;

	static inline const Color	c_orange = Color(4096, 2400, 500, 4096);
	static inline const Color	c_blue = Color(600, 1800, 4096, 4096);
	static inline const Color	c_green = Color(700, 3400, 1000, 4096);
	static inline const Color	c_purple = Color(2600, 900, 3800, 4096);

	using Maker = std::function<void(RastermapFigure*)>;

	static CoordSPX at(double x, double y)
	{
		return { spx(std::lround(x * 64)), spx(std::lround(y * 64)) };
	}

	static Color withAlpha(Color color, int alpha)
	{
		color.a = alpha;
		return color;
	}

	static void makeDonut(RastermapFigure * p, Color color)
	{
		p->addRing(c_big, c_donutThickness, color);
	}

	static void makeTriangle(RastermapFigure * p, Color color)
	{
		const CoordSPX corners[3] = { at(40.3, 480.6), at(300.7, 24.2), at(492.4, 440.9) };
		p->addPolygon(3, corners, color);
	}

	bool draw(GfxDevice * pDevice, int id, const Maker& maker)
	{
		RastermapFigure_p& pFigure = m_figures[id];

		if (!pFigure)
		{
			pFigure = RastermapFigure::create(WGBP(RastermapFigure, _.factory = m_pFactory));
			maker(pFigure);
		}

		pFigure->draw(pDevice, { 0, 0 });
		return true;
	}

	bool drawNew(GfxDevice * pDevice, const Maker& maker)
	{
		auto pFigure = RastermapFigure::create(WGBP(RastermapFigure, _.factory = m_pFactory));
		maker(pFigure);
		pFigure->draw(pDevice, { 0, 0 });
		return true;
	}

	RastermapFactory_p					m_pFactory;
	std::map<int, RastermapFigure_p>	m_figures;
};
