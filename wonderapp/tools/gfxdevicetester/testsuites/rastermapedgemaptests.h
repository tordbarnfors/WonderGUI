#include "testsuite.h"

#include <wax_rastermap.h>

#include <cmath>
#include <vector>

// Tests of EdgemapTests drawn by rastermaps with Layout::Simple, to be compared with them: the
// same samples, sizes and colors, and the flip that makes the rows of the rastermap the columns
// of the edgemap. So far those with flat colors that don't tile.
//
// A rastermap has no color left of its first edge, where the first segment of an edgemap is
// above its first edge. These edgemaps have a color there, so the rastermaps have an edge more,
// at their left side.

class RastermapEdgemapTests : public TestSuite
{
public:
	RastermapEdgemapTests()
	{
		name = "RastermapEdgemapTests";

		addTest("Edgemap SPX topdown, by rastermap", &RastermapEdgemapTests::spxTopDown);
		addTest("Edgemap SPX topdown rot90, by rastermap", &RastermapEdgemapTests::spxTopDown90);
		addTest("Edgemap global flat tint, by rastermap", &RastermapEdgemapTests::globalFlatTint);
	}

	bool init(GfxDevice * pDevice, const RectI& canvas, wapp::API * pAppAPI)
	{
		// The samples of EdgemapTests.

		std::vector<spx> samples(7 * c_samples);

		int ofs = 20;

		for (int wave = 0; wave < 7; wave++)
		{
			ofs += (wave + 1) * 12;

			for (int spl = 0; spl < c_samples; spl++)
				samples[wave * c_samples + spl] = (int)((ofs + sin(spl / 10.0) * (wave + 1) * 10) * 64);
		}

		const std::vector<spx> leftSide(c_samples, 0);

		const SizeI size = canvas.size() / 64;

		m_pMap = Rastermap::create(WGBP(Rastermap, _.size = { size.h, size.w }, _.colors = 8, _.edges = 8, _.layout = Rastermap::Layout::Simple));
		m_pMap->setColors(0, 8, m_rainbowColors);
		m_pMap->importSamples(leftSide.data(), 0, 1, 0, size.w + 1);
		m_pMap->importSamples(samples.data(), 1, 8, 0, size.w + 1, c_samples);

		m_pSmallMap = Rastermap::create(WGBP(Rastermap, _.size = { 50, 100 }, _.colors = 4, _.edges = 4, _.layout = Rastermap::Layout::Simple));
		m_pSmallMap->setColors(0, 4, m_rainbowColors);
		m_pSmallMap->importSamples(leftSide.data(), 0, 1, 0, 101);
		m_pSmallMap->importSamples(samples.data(), 1, 4, 0, 101, c_samples);

		return true;
	}

	bool exit(GfxDevice * pDevice, const RectI& canvas)
	{
		m_pMap = nullptr;
		m_pSmallMap = nullptr;
		return true;
	}

	// Drawn as it is by the edgemap test.

	bool spxTopDown(GfxDevice * pDevice, const RectI& canvas)
	{
		pDevice->flipDrawRastermap(canvas.pos(), m_pMap, GfxFlip::Rot90FlipX);
		return true;
	}

	// Drawn with GfxFlip::Rot90 by the edgemap test.

	bool spxTopDown90(GfxDevice * pDevice, const RectI& canvas)
	{
		pDevice->flipDrawRastermap(canvas.pos(), m_pMap, GfxFlip::FlipX);
		return true;
	}

	bool globalFlatTint(GfxDevice * pDevice, const RectI& canvas)
	{
		pDevice->setTintColor(Color{ 4096, 4096, 4096, 1024 });
		pDevice->flipDrawRastermap(CoordSPX(100, 50) * 64, m_pSmallMap, GfxFlip::Rot90FlipX);
		pDevice->clearTintColor();
		return true;
	}

private:

	static constexpr int c_samples = 512 + 1;

	Rastermap_p	m_pMap;
	Rastermap_p	m_pSmallMap;

	Color	m_rainbowColors[8] = { Color::Red, Color::Orange, Color::Yellow, Color::Green, Color::Blue, Color::Indigo, Color::Violet, Color8(255, 255, 255, 128) };
};
