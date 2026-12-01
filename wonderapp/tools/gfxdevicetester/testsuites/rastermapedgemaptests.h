#include "testsuite.h"

#include <wax_rastermap.h>
#include <wax_tint.h>

#include <cmath>
#include <vector>

// Tests of EdgemapTests drawn by rastermaps with Layout::Simple, to be compared with them: the
// same samples, sizes, colors and tints, and the flip that makes the rows of the rastermap the
// columns of the edgemap.
//
// A Tint of a segment is over the edgemap, so for the rastermap it is turned over as the
// rastermap is: x and y of where its gradient begins and ends change places.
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

		addTest("Edgemap SPX gradients X, by rastermap", &RastermapEdgemapTests::gradientsX);
		addTest("Edgemap SPX gradients Y, by rastermap", &RastermapEdgemapTests::gradientsY);
		addTest("Edgemap SPX gradients XY, by rastermap", &RastermapEdgemapTests::gradientsXY);

		addTest("Edgemap grad X rot90, by rastermap", &RastermapEdgemapTests::gradientsX90);
		addTest("Edgemap grad Y rot90, by rastermap", &RastermapEdgemapTests::gradientsY90);
		addTest("Edgemap grad XY rot90, by rastermap", &RastermapEdgemapTests::gradientsXY90);

		addTest("Edgemap grad XY flipX, by rastermap", &RastermapEdgemapTests::gradientsXYFlipX);
		addTest("Edgemap grad XY flipY, by rastermap", &RastermapEdgemapTests::gradientsXYFlipY);

		addTest("Edgemap grad XY rot90 flipX, by rastermap", &RastermapEdgemapTests::gradientsXYRot90FlipX);
		addTest("Edgemap grad XY rot90 flipY, by rastermap", &RastermapEdgemapTests::gradientsXYRot90FlipY);

		addTest("Edgemap global tint, by rastermap", &RastermapEdgemapTests::globalTint);
		addTest("Edgemap global flat tint, by rastermap", &RastermapEdgemapTests::globalFlatTint);

		addTest("Edgemap tile, by rastermap", &RastermapEdgemapTests::tile);
		addTest("Edgemap tile rot90 shifted, by rastermap", &RastermapEdgemapTests::tileRot90Shifted);
		addTest("Edgemap tile gradients XY, by rastermap", &RastermapEdgemapTests::tileGradientsXY);
		addTest("Edgemap tile global tint, by rastermap", &RastermapEdgemapTests::tileGlobalTint);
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

		auto pFactory = pDevice->rastermapFactory();

		if (!pFactory)
			return false;						// The backend draws no rastermaps.

		m_pMap = pFactory->createRastermap(WGBP(Rastermap, _.size = { size.h, size.w }, _.colors = 8, _.edges = 8, _.layout = Rastermap::Layout::Simple));
		m_pMap->setColors(0, 8, m_rainbowColors);
		m_pMap->importSamples(leftSide.data(), 0, 1, 0, size.w + 1);
		m_pMap->importSamples(samples.data(), 1, 8, 0, size.w + 1, c_samples);

		// The tints of the segments: from each color to black, along the edgemap, across it and
		// both ways.

		const CoordF ends[3] = { { 0, 1 }, { 1, 0 }, { 1, 1 } };

		for (int i = 0; i < 3; i++)
		{
			Tint_p tints[8];

			for (int k = 0; k < 8; k++)
				tints[k] = Tint::create(m_rainbowColors[k], Color::Black, { 0, 0 }, ends[i]);

			m_pGradientMaps[i] = pFactory->createRastermap(WGBP(Rastermap, _.size = { size.h, size.w }, _.colors = 8, _.edges = 8, _.layout = Rastermap::Layout::Simple));
			m_pGradientMaps[i]->setTints(0, 8, tints);
			m_pGradientMaps[i]->importSamples(leftSide.data(), 0, 1, 0, size.w + 1);
			m_pGradientMaps[i]->importSamples(samples.data(), 1, 8, 0, size.w + 1, c_samples);
		}

		m_pGlobalTint = Tint::create(Color::TransparentWhite, Color::White, { 0, 0 }, { 0, 1 });

		// The tiling edgemaps: a sample for each of their 64 columns.

		const int tileW = 64;
		const int tileH = 40;

		std::vector<spx> tileSamples(3 * tileW);

		for (int spl = 0; spl < tileW; spl++)
		{
			double a = spl * 2 * 3.14159265 / tileW;
			tileSamples[spl] = (int)((6 + sin(a) * 4) * 64);
			tileSamples[tileW + spl] = (int)((20 + sin(a * 2) * 8) * 64);
			tileSamples[tileW * 2 + spl] = (int)((32 + cos(a * 3) * 5) * 64);
		}

		Tint_p tileTints[4];

		for (int k = 0; k < 4; k++)
			tileTints[k] = Tint::create(m_rainbowColors[k], Color::Black, { 0, 0 }, { 1, 1 });

		for (int i = 0; i < 2; i++)
		{
			auto pMap = pFactory->createRastermap(WGBP(Rastermap, _.size = { tileH, tileW }, _.colors = 4, _.edges = 4, _.layout = Rastermap::Layout::Simple, _.tiling = true));

			if (i == 0)
				pMap->setColors(0, 4, m_rainbowColors);
			else
				pMap->setTints(0, 4, tileTints);

			pMap->importSamples(leftSide.data(), 0, 1, 0, tileW);
			pMap->importSamples(tileSamples.data(), 1, 4, 0, tileW);

			(i == 0 ? m_pTilingMap : m_pTilingGradientMap) = pMap;
		}

		m_pSmallMap = pFactory->createRastermap(WGBP(Rastermap, _.size = { 50, 100 }, _.colors = 4, _.edges = 4, _.layout = Rastermap::Layout::Simple));
		m_pSmallMap->setColors(0, 4, m_rainbowColors);
		m_pSmallMap->importSamples(leftSide.data(), 0, 1, 0, 101);
		m_pSmallMap->importSamples(samples.data(), 1, 4, 0, 101, c_samples);

		return true;
	}

	bool exit(GfxDevice * pDevice, const RectI& canvas)
	{
		m_pMap = nullptr;
		m_pSmallMap = nullptr;
		m_pGlobalTint = nullptr;
		m_pTilingMap = nullptr;
		m_pTilingGradientMap = nullptr;

		for (auto& pMap : m_pGradientMaps)
			pMap = nullptr;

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

	// The flips of the edgemap tests are None, Rot90, FlipX, FlipY, Rot90FlipX and Rot90FlipY.

	bool gradientsX(GfxDevice * pDevice, const RectI& canvas)				{ return draw(pDevice, canvas, 0, GfxFlip::Rot90FlipX); }
	bool gradientsY(GfxDevice * pDevice, const RectI& canvas)				{ return draw(pDevice, canvas, 1, GfxFlip::Rot90FlipX); }
	bool gradientsXY(GfxDevice * pDevice, const RectI& canvas)				{ return draw(pDevice, canvas, 2, GfxFlip::Rot90FlipX); }

	bool gradientsX90(GfxDevice * pDevice, const RectI& canvas)				{ return draw(pDevice, canvas, 0, GfxFlip::FlipX); }
	bool gradientsY90(GfxDevice * pDevice, const RectI& canvas)				{ return draw(pDevice, canvas, 1, GfxFlip::FlipX); }
	bool gradientsXY90(GfxDevice * pDevice, const RectI& canvas)			{ return draw(pDevice, canvas, 2, GfxFlip::FlipX); }

	bool gradientsXYFlipX(GfxDevice * pDevice, const RectI& canvas)			{ return draw(pDevice, canvas, 2, GfxFlip::Rot90); }
	bool gradientsXYFlipY(GfxDevice * pDevice, const RectI& canvas)			{ return draw(pDevice, canvas, 2, GfxFlip::Rot270); }

	bool gradientsXYRot90FlipX(GfxDevice * pDevice, const RectI& canvas)	{ return draw(pDevice, canvas, 2, GfxFlip::None); }
	bool gradientsXYRot90FlipY(GfxDevice * pDevice, const RectI& canvas)	{ return draw(pDevice, canvas, 2, GfxFlip::Rot180); }

	// Drawn with GfxFlip::Rot270 by the edgemap test.

	bool globalTint(GfxDevice * pDevice, const RectI& canvas)
	{
		pDevice->setTint(RectSPX(100, 50, 250, 100) * 64, m_pGlobalTint);
		pDevice->flipDrawRastermap(CoordSPX(100, 50) * 64, m_pSmallMap, GfxFlip::FlipY);
		pDevice->clearTint();
		return true;
	}

	// The tiling tests: as they are, Rot90 with a shift, with tints and a shift, and FlipY
	// with a tint on the device.

	bool tile(GfxDevice * pDevice, const RectI& canvas)
	{
		pDevice->flipTileRastermap(canvas, m_pTilingMap, GfxFlip::Rot90FlipX);
		return true;
	}

	bool tileRot90Shifted(GfxDevice * pDevice, const RectI& canvas)
	{
		pDevice->flipTileRastermap(canvas, m_pTilingMap, GfxFlip::FlipX, CoordSPX(13, -7) * 64);
		return true;
	}

	bool tileGradientsXY(GfxDevice * pDevice, const RectI& canvas)
	{
		pDevice->flipTileRastermap(canvas, m_pTilingGradientMap, GfxFlip::Rot90FlipX, CoordSPX(-20, 15) * 64);
		return true;
	}

	bool tileGlobalTint(GfxDevice * pDevice, const RectI& canvas)
	{
		pDevice->setTint(canvas, m_pGlobalTint);
		pDevice->flipTileRastermap(canvas, m_pTilingMap, GfxFlip::Rot270);
		pDevice->clearTint();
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

	bool draw(GfxDevice * pDevice, const RectI& canvas, int map, GfxFlip flip)
	{
		pDevice->flipDrawRastermap(canvas.pos(), m_pGradientMaps[map], flip);
		return true;
	}

	static constexpr int c_samples = 512 + 1;

	Rastermap_p	m_pMap;
	Rastermap_p	m_pSmallMap;
	Rastermap_p	m_pTilingMap;
	Rastermap_p	m_pTilingGradientMap;
	Rastermap_p	m_pGradientMaps[3];				// Tints along the edgemap, across it and both ways.
	Tint_p		m_pGlobalTint;

	Color	m_rainbowColors[8] = { Color::Red, Color::Orange, Color::Yellow, Color::Green, Color::Blue, Color::Indigo, Color::Violet, Color8(255, 255, 255, 128) };
};
