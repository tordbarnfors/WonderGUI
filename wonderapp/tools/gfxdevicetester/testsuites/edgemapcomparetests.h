#include "testsuite.h"

#include <wax_edgemap.h>
#include <wax_rastermap.h>
#include <wax_rastermapfigure.h>

#include <cmath>
#include <vector>

// The wave of a chart drawn as an edgemap and as rastermaps, to compare them: 480 pixels long
// and up to 300 high, filled, with an outline along its top and bottom. That is four edges,
// which all the tests get from the same samples.
//
// An edgemap has its edges as samples along x, so a rastermap with the same edges has them
// along its rows and shows the wave on its side, unless it is drawn turned. The tests that do
// that have the samples as the edges of the rows: written row by row into a complex rastermap,
// and set as the samples of one with Layout::Simple, which is what an edgemap is. The tests with
// RastermapFigure draw the wave the right way up without turning it, from the outlines of its
// three parts, as any figure.

class EdgemapCompareTests : public TestSuite
{
public:
	EdgemapCompareTests()
	{
		name = "EdgemapCompareTests";

		addTest("Wave by edgemap", &EdgemapCompareTests::byEdgemap);
		addTest("Wave by edgemap, turned", &EdgemapCompareTests::byEdgemapTurned);
		addTest("Wave by rastermap, on its side", &EdgemapCompareTests::byRastermap);
		addTest("Wave by rastermap, turned upright", &EdgemapCompareTests::byRastermapTurned);
		addTest("Wave by simple rastermap, on its side", &EdgemapCompareTests::bySimple);
		addTest("Wave by simple rastermap, turned upright", &EdgemapCompareTests::bySimpleTurned);
		addTest("Wave by RastermapFigure", &EdgemapCompareTests::byFigure);
		addTest("Wave by edgemap, new samples each time", &EdgemapCompareTests::byEdgemapNew);
		addTest("Wave by rastermap, turned upright, new samples each time", &EdgemapCompareTests::byRastermapNew);
		addTest("Wave by simple rastermap, turned upright, new samples each time", &EdgemapCompareTests::bySimpleNew);
		addTest("Wave by RastermapFigure, new samples each time", &EdgemapCompareTests::byFigureNew);
	}

	bool init(GfxDevice * pDevice, const RectSPX& canvas, wapp::API * pAppAPI)
	{
		const Color colors[c_edges + 1] = { Color::Transparent, c_outline, c_fill, c_outline, Color::Transparent };

		m_pEdgemap = pDevice->edgemapFactory()->createEdgemap( WGBP(Edgemap, _.colors = colors, _.segments = c_edges + 1, _.size = { c_width, c_height } ) );

		m_pFactory = pDevice->rastermapFactory();

		if (!m_pFactory)
			return false;						// The backend draws no rastermaps.

		m_pRastermap = m_pFactory->createRastermap(WGBP(Rastermap, _.size = { c_height, c_width }, _.colors = 2));
		m_pRastermap->setColor(0, c_outline);
		m_pRastermap->setColor(1, c_fill);

		m_pSimple = m_pFactory->createRastermap(WGBP(Rastermap, _.size = { c_height, c_width }, _.colors = 2, _.edges = c_edges, _.layout = Rastermap::Layout::Simple));
		m_pSimple->setColor(0, c_outline);
		m_pSimple->setColor(1, c_fill);

		for (int e = 0; e < c_edges; e++)
			m_pSimple->setEdgeColor(e, c_edgeColors[e]);

		m_pFigure = RastermapFigure::create(WGBP(RastermapFigure, _.factory = m_pFactory));

		m_phase = 0;
		makeSamples(0);
		writeEdgemap();
		writeRastermap();
		writeSimple();
		writeFigure(m_pFigure);
		return true;
	}

	bool exit(GfxDevice * pDevice, const RectSPX& canvas)
	{
		m_pEdgemap = nullptr;
		m_pRastermap = nullptr;
		m_pFactory = nullptr;
		m_pSimple = nullptr;
		m_pFigure = nullptr;
		return true;
	}

	bool byEdgemap(GfxDevice * pDevice, const RectSPX& canvas)
	{
		pDevice->drawEdgemap({ 64 * 16, 64 * 16 }, m_pEdgemap);
		return true;
	}

	bool byEdgemapTurned(GfxDevice * pDevice, const RectSPX& canvas)
	{
		pDevice->flipDrawEdgemap({ 64 * 16, 64 * 16 }, m_pEdgemap, GfxFlip::Rot90);
		return true;
	}

	bool byRastermap(GfxDevice * pDevice, const RectSPX& canvas)
	{
		pDevice->drawRastermap({ 64 * 16, 64 * 16 }, m_pRastermap);
		return true;
	}

	// Turned so that its rows go down the canvas, which is the wave as the edgemap has it.

	bool byRastermapTurned(GfxDevice * pDevice, const RectSPX& canvas)
	{
		pDevice->flipDrawRastermap({ 64 * 16, 64 * 16 }, m_pRastermap, GfxFlip::Rot90FlipX);
		return true;
	}

	bool bySimple(GfxDevice * pDevice, const RectSPX& canvas)
	{
		pDevice->drawRastermap({ 64 * 16, 64 * 16 }, m_pSimple);
		return true;
	}

	bool bySimpleTurned(GfxDevice * pDevice, const RectSPX& canvas)
	{
		pDevice->flipDrawRastermap({ 64 * 16, 64 * 16 }, m_pSimple, GfxFlip::Rot90FlipX);
		return true;
	}

	bool byFigure(GfxDevice * pDevice, const RectSPX& canvas)
	{
		m_pFigure->draw(pDevice, { 64 * 16, 64 * 16 });
		return true;
	}

	// The wave moves a step for every run, so all its samples are new.

	bool byEdgemapNew(GfxDevice * pDevice, const RectSPX& canvas)
	{
		makeSamples(++m_phase);
		writeEdgemap();
		pDevice->drawEdgemap({ 64 * 16, 64 * 16 }, m_pEdgemap);
		return true;
	}

	bool byRastermapNew(GfxDevice * pDevice, const RectSPX& canvas)
	{
		makeSamples(++m_phase);
		writeRastermap();
		pDevice->flipDrawRastermap({ 64 * 16, 64 * 16 }, m_pRastermap, GfxFlip::Rot90FlipX);
		return true;
	}

	bool bySimpleNew(GfxDevice * pDevice, const RectSPX& canvas)
	{
		makeSamples(++m_phase);
		writeSimple();
		pDevice->flipDrawRastermap({ 64 * 16, 64 * 16 }, m_pSimple, GfxFlip::Rot90FlipX);
		return true;
	}

	bool byFigureNew(GfxDevice * pDevice, const RectSPX& canvas)
	{
		makeSamples(++m_phase);

		auto pFigure = RastermapFigure::create(WGBP(RastermapFigure, _.factory = m_pFactory));
		writeFigure(pFigure);
		pFigure->draw(pDevice, { 64 * 16, 64 * 16 });
		return true;
	}

private:

	static constexpr int c_width = 480;
	static constexpr int c_height = 300;
	static constexpr int c_edges = 4;
	static constexpr int c_samples = c_width + 1;

	static inline const Color c_fill = Color(700, 1900, 4096, 4096);
	static inline const Color c_outline = Color(4096, 2600, 600, 4096);

	static constexpr int c_edgeColors[c_edges] = { 1, 2, 1, 0 };		// Under each edge: outline, fill, outline, none.

	// Edges from the top: above and below the top line of the wave, which is 3 pixels thick,
	// and above and below its bottom line, which is 1. Sample i of edge e is m_samples[e * c_samples + i].

	void makeSamples(int phase)
	{
		m_samples.resize(c_edges * c_samples);

		for (int i = 0; i < c_samples; i++)
		{
			const spx top = spx((110 + std::sin((i + phase * 3) / 23.0) * 70 + std::sin(i / 5.0 + phase) * 12) * 64);
			const spx bottom = spx((270 + std::sin((i + phase) / 40.0) * 20) * 64);

			m_samples[i] = top - 96;
			m_samples[c_samples + i] = top + 96;
			m_samples[c_samples * 2 + i] = bottom - 32;
			m_samples[c_samples * 3 + i] = bottom + 32;
		}
	}

	void writeEdgemap()
	{
		m_pEdgemap->importSamples(SampleOrigo::Top, m_samples.data(), 0, c_edges, 0, c_samples);
	}

	// The samples as the edges of the rows of a rastermap: row i has what the edgemap has
	// between samples i and i + 1, with the color under each edge.

	void writeRastermap()
	{
		m_pRastermap->beginContent();

		for (int row = 0; row < c_width; row++)
		{
			m_pRastermap->beginRow();
			m_pRastermap->addBand(64);

			for (int e = 0; e < c_edges; e++)
				m_pRastermap->addEdge(m_samples[e * c_samples + row], m_samples[e * c_samples + row + 1], c_edgeColors[e]);
		}

		m_pRastermap->endContent();
	}

	// The samples as those of a simple rastermap, imported as the edgemap gets them.

	void writeSimple()
	{
		m_pSimple->importSamples(m_samples.data(), 0, c_edges, 0, c_samples);
	}

	// The wave as three shapes, each what is between two of the edges.

	void writeFigure(RastermapFigure * pFigure)
	{
		const Color colors[3] = { c_outline, c_fill, c_outline };
		std::vector<CoordSPX> outline(c_samples * 2);

		pFigure->clear();

		for (int part = 0; part < 3; part++)
		{
			for (int i = 0; i < c_samples; i++)
			{
				outline[i] = { i * 64, m_samples[part * c_samples + i] };
				outline[c_samples * 2 - 1 - i] = { i * 64, m_samples[(part + 1) * c_samples + i] };
			}

			pFigure->addPolygon(int(outline.size()), outline.data(), colors[part]);
		}
	}

	Edgemap_p			m_pEdgemap;
	RastermapFactory_p	m_pFactory;				// That of the device the suite is for.
	Rastermap_p			m_pRastermap;
	Rastermap_p			m_pSimple;
	RastermapFigure_p	m_pFigure;

	std::vector<spx>	m_samples;
	int					m_phase = 0;
};
