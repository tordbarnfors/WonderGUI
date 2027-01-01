#include "testsuite.h"

#include <wax_edgemap.h>
#include <wax_edgemapfigure.h>
#include <wax_circularwarp.h>
#include <wax_perspectivewarp.h>
#include <wax_tint.h>

#include <cmath>
#include <vector>

// Edgemaps drawn through Warpmaps. A wave, with a sample for each row, through a ring and
// a card in perspective, and a figure of shapes: in perspective, magnified, where the bands
// of its rows show, and in a ring with a Tint.

class EdgemapWarpTests : public TestSuite
{
public:
	EdgemapWarpTests()
	{
		name = "EdgemapWarpTests";

		addTest("Wave in a ring", &EdgemapWarpTests::ring);
		addTest("Wave in perspective", &EdgemapWarpTests::card);
		addTest("Figure in perspective", &EdgemapWarpTests::figureCard);
		addTest("Figure magnified", &EdgemapWarpTests::figureMagnified);
		addTest("Figure in a ring, tinted", &EdgemapWarpTests::figureRing);
		addTest("Wave with Axis::Y in a ring", &EdgemapWarpTests::ringY);
		addTest("Figure with Axis::Y magnified", &EdgemapWarpTests::figureMagnifiedY);
	}

	bool init(GfxDevice * pDevice, const RectSPX& canvas, wapp::API * pAppAPI)
	{
		auto pFactory = pDevice->edgemapFactory();

		if (!pFactory)
			return false;						// The backend draws no edgemaps.

		// The wave: three edges, a filled band between the first two and a line under it.

		std::vector<spx> samples(c_edges * c_samples);

		for (int i = 0; i < c_samples; i++)
		{
			const double a = 2 * 3.14159265 * i / c_length;

			samples[i] = spx(std::lround(c_across * (0.25 + 0.08 * std::sin(a * 3)) * 64));
			samples[c_samples + i] = spx(std::lround(c_across * (0.55 + 0.15 * std::sin(a * 2)) * 64));
			samples[2 * c_samples + i] = spx(std::lround(c_across * (0.82 + 0.05 * std::sin(a * 5)) * 64));
		}

		const Color colors[c_edges + 1] = { Color::Transparent, Color(700, 1900, 4096, 4096), Color(4096, 2600, 600, 3000), Color::Transparent };

		m_pMap = pFactory->createEdgemap(WGBP(Edgemap, _.size = { c_across, c_length }, _.colors = 2, _.edges = c_edges, _.layout = Edgemap::Layout::Simple));
		m_pMap->setColors(0, 2, colors + 1);
		m_pMap->setEdgeColor(2, 0);
		m_pMap->importSamples(samples.data(), 0, c_edges, 0, c_samples);

		// The same with Axis::Y, which is the wave lying down as it is.

		m_pMapY = pFactory->createEdgemap(WGBP(Edgemap, _.axis = Axis::Y, _.size = { c_length, c_across }, _.colors = 2, _.edges = c_edges, _.layout = Edgemap::Layout::Simple));
		m_pMapY->setColors(0, 2, colors + 1);
		m_pMapY->setEdgeColor(2, 0);
		m_pMapY->importSamples(samples.data(), 0, c_edges, 0, c_samples);

		const SizeSPX waveSize = { c_length * 64, c_across * 64 };

		m_pRing = CircularWarp::create(WGBP(CircularWarp, _.size = { 440, 440 }, _.sourceSize = waveSize, _.topRadius = 210 * 64, _.bottomRadius = 90 * 64,
											_.startAngle = 20.f, _.sweep = 300.f), pDevice->warpmapFactory())->generate();

		m_pCard = PerspectiveWarp::create(WGBP(PerspectiveWarp, _.size = { 480, 440 }, _.sourceSize = waveSize,
											   _.corners = PerspectiveWarp::rotated({ 64 * 40, 64 * 60, 64 * 400, 64 * 300 }, 35.f, 40.f, 5.f, 64 * 900)), pDevice->warpmapFactory())->generate();

		// The figure, 120 x 100, with parts that begin and end inside rows.

		m_pFigure = EdgemapFigure::create(WGBP(EdgemapFigure, _.factory = pFactory));

		const CoordSPX roof[5] = { at(4, 40.4), at(60.3, 3.6), at(116, 40.4), at(116, 80.7), at(4, 80.7) };
		m_pFigure->addPolygon(5, roof, Color(4096, 1200, 300, 4096));
		m_pFigure->addEllipse({ 64 * 20, 64 * 44, 64 * 30, 64 * 26 }, Color(300, 2000, 4096, 4096));
		m_pFigure->addRing({ 64 * 62, 64 * 40, 64 * 44, 64 * 34 }, 64 * 5, Color(4096, 4096, 600, 3200));
		m_pFigure->addRect({ 64 * 30 + 20, 64 * 86 + 30, 64 * 60, 64 * 9 + 10 }, Color(600, 4096, 900, 3000));
		m_pFigure->generate();

		m_pFigureY = EdgemapFigure::create(WGBP(EdgemapFigure, _.axis = Axis::Y, _.factory = pFactory));

		const CoordSPX roofY[5] = { at(4, 40.4), at(60.3, 3.6), at(116, 40.4), at(116, 80.7), at(4, 80.7) };
		m_pFigureY->addPolygon(5, roofY, Color(4096, 1200, 300, 4096));
		m_pFigureY->addEllipse({ 64 * 20, 64 * 44, 64 * 30, 64 * 26 }, Color(300, 2000, 4096, 4096));
		m_pFigureY->addRing({ 64 * 62, 64 * 40, 64 * 44, 64 * 34 }, 64 * 5, Color(4096, 4096, 600, 3200));
		m_pFigureY->addRect({ 64 * 30 + 20, 64 * 86 + 30, 64 * 60, 64 * 9 + 10 }, Color(600, 4096, 900, 3000));
		m_pFigureY->generate();

		if (!m_pFigure->edgemap())
			return false;

		const SizeI figureSize = m_pFigure->edgemap()->pixelSize();
		const SizeSPX figureSpx = { figureSize.w * 64, figureSize.h * 64 };

		m_pFigureCard = PerspectiveWarp::create(WGBP(PerspectiveWarp, _.size = { 480, 440 }, _.sourceSize = figureSpx,
													 _.corners = PerspectiveWarp::rotated({ 64 * 60, 64 * 60, 64 * 360, 64 * 300 }, -30.f, 35.f, -8.f, 64 * 900)), pDevice->warpmapFactory())->generate();

		const RectSPX large = { 0, 0, figureSpx.w * 4, figureSpx.h * 4 };

		m_pFigureMagnifier = PerspectiveWarp::create(WGBP(PerspectiveWarp, _.size = { figureSize.w * 4, figureSize.h * 4 }, _.sourceSize = figureSpx,
														  _.corners = { large.pos(), { large.w, 0 }, { large.w, large.h }, { 0, large.h } }), pDevice->warpmapFactory())->generate();

		m_pFigureRing = CircularWarp::create(WGBP(CircularWarp, _.size = { 440, 440 }, _.sourceSize = figureSpx, _.topRadius = 210 * 64, _.bottomRadius = 60 * 64,
												  _.startAngle = 0.f, _.sweep = 360.f), pDevice->warpmapFactory())->generate();

		m_pTint = Tint::create(Color(4096, 4096, 4096, 4096), Color(1500, 2500, 4096, 2000), { 0, 0 }, { 1, 1 });
		return true;
	}

	bool exit(GfxDevice * pDevice, const RectSPX& canvas)
	{
		m_pMap = nullptr;
		m_pMapY = nullptr;
		m_pFigureY = nullptr;
		m_pFigure = nullptr;
		m_pRing = nullptr;
		m_pCard = nullptr;
		m_pFigureCard = nullptr;
		m_pFigureMagnifier = nullptr;
		m_pFigureRing = nullptr;
		m_pTint = nullptr;
		return true;
	}

	// The Warpmaps are for the wave lying down, c_length wide, so the edgemap, which has a
	// row for each sample, is turned to be that.

	bool ring(GfxDevice * pDevice, const RectSPX& canvas)
	{
		pDevice->flipWarpDrawEdgemap({ 64 * 36, 64 * 36 }, m_pRing, m_pMap, GfxFlip::Rot90FlipX);
		return true;
	}

	bool card(GfxDevice * pDevice, const RectSPX& canvas)
	{
		pDevice->flipWarpDrawEdgemap({ 64 * 16, 64 * 36 }, m_pCard, m_pMap, GfxFlip::Rot90FlipX);
		return true;
	}

	bool ringY(GfxDevice * pDevice, const RectSPX& canvas)
	{
		pDevice->warpDrawEdgemap({ 64 * 36, 64 * 36 }, m_pRing, m_pMapY);
		return true;
	}

	bool figureMagnifiedY(GfxDevice * pDevice, const RectSPX& canvas)
	{
		pDevice->warpDrawEdgemap({ 64 * 20, 64 * 40 }, m_pFigureMagnifier, m_pFigureY->edgemap());
		return true;
	}

	bool figureCard(GfxDevice * pDevice, const RectSPX& canvas)
	{
		pDevice->warpDrawEdgemap({ 64 * 16, 64 * 36 }, m_pFigureCard, m_pFigure->edgemap());
		return true;
	}

	bool figureMagnified(GfxDevice * pDevice, const RectSPX& canvas)
	{
		pDevice->warpDrawEdgemap({ 64 * 20, 64 * 40 }, m_pFigureMagnifier, m_pFigure->edgemap());
		return true;
	}

	bool figureRing(GfxDevice * pDevice, const RectSPX& canvas)
	{
		pDevice->setTint(canvas, m_pTint);
		pDevice->warpDrawEdgemap({ 64 * 36, 64 * 36 }, m_pFigureRing, m_pFigure->edgemap());
		pDevice->clearTint();
		return true;
	}

private:

	static constexpr int c_length = 256;
	static constexpr int c_across = 96;
	static constexpr int c_edges = 3;
	static constexpr int c_samples = c_length + 1;

	static CoordSPX at(double x, double y) { return { spx(std::lround(x * 64)), spx(std::lround(y * 64)) }; }

	Edgemap_p			m_pMap;
	Edgemap_p			m_pMapY;
	EdgemapFigure_p	m_pFigure;
	EdgemapFigure_p	m_pFigureY;

	Warpmap_p			m_pRing;
	Warpmap_p			m_pCard;
	Warpmap_p			m_pFigureCard;
	Warpmap_p			m_pFigureMagnifier;
	Warpmap_p			m_pFigureRing;

	Tint_p				m_pTint;
};
