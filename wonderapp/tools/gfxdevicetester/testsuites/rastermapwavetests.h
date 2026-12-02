#include "testsuite.h"
#include <wax_rastermapwave.h>

#include <cmath>

// A RastermapWave as it is, with its samples set anew before each draw, as a chart that moves,
// and with a Tint, turned a quarter.

class RastermapWaveTests : public TestSuite
{
public:
	RastermapWaveTests()
	{
		name = "RastermapWaveTests";

		addTest("BasicWave", &RastermapWaveTests::basic);
		addTest("Moving wave", &RastermapWaveTests::moving);
		addTest("Tinted and flipped", &RastermapWaveTests::tinted);
	}

	bool init(GfxDevice * pDevice, const RectSPX& canvas, wapp::API * pAppAPI)
	{
		if (!pDevice->rastermapFactory())
			return false;

		const SizeI pixels = canvas.size() / 64;

		m_nbSamples = pixels.w + 1;
		m_height = pixels.h;

		const Tint_p pTint = Tint::create(Color(4096, 4096, 0, 4096), Color(0, 4096, 4096, 2500), { 0.f, 0.f }, { 1.f, 0.5f });

		// Turned a quarter, a wave is as long as the canvas is high.

		const SizeSPX turned = { canvas.h, canvas.w };

		m_pWave = RastermapWave::create(WGBP(RastermapWave, _.size = canvas.size(), _.color = Color::Blue, _.bottomOutlineThickness = 10 * 64,
											 _.topOutlineThickness = 3 * 64, _.outlineColor = Color::Red, _.factory = pDevice->rastermapFactory()));

		m_pTintedWave = RastermapWave::create(WGBP(RastermapWave, _.size = turned, _.tint = pTint, _.bottomOutlineThickness = 6 * 64,
												   _.topOutlineThickness = 2 * 64, _.outlineColor = Color::White, _.factory = pDevice->rastermapFactory()));

		setSamples(m_pWave, 0, m_nbSamples, m_height);

		setSamples(m_pTintedWave, 7, pixels.h + 1, pixels.w);

		return true;
	}

	bool exit(GfxDevice * pDevice, const RectSPX& canvas)
	{
		m_pWave = nullptr;
		m_pTintedWave = nullptr;
		return true;
	}

	void setSamples(RastermapWave * pWave, int phase, int nbSamples, int height)
	{
		std::vector<spx> top(nbSamples), bottom(nbSamples);

		for (int i = 0; i < nbSamples; i++)
		{
			top[i] = (int)((height * 0.2 + std::sin((i + phase) / 10.0) * height * 0.16) * 64);
			bottom[i] = (int)((height * 0.6 + std::sin((i + phase) / 20.0) * 6) * 64);
		}

		pWave->setSamples(0, nbSamples, top.data(), bottom.data());
	}

	bool basic(GfxDevice * pDevice, const RectI& canvas)
	{
		m_pWave->draw(pDevice, canvas.pos());
		return true;
	}

	// Other samples all over before each draw, and those it had put back after it, so that
	// every draw has all samples to bring to its rastermap.

	bool moving(GfxDevice * pDevice, const RectI& canvas)
	{
		setSamples(m_pWave, 43, m_nbSamples, m_height);
		m_pWave->draw(pDevice, canvas.pos());
		setSamples(m_pWave, 0, m_nbSamples, m_height);
		return true;
	}

	bool tinted(GfxDevice * pDevice, const RectI& canvas)
	{
		m_pTintedWave->draw(pDevice, canvas.pos(), GfxFlip::Rot90);
		return true;
	}

private:

	RastermapWave_p	m_pWave;
	RastermapWave_p	m_pTintedWave;

	int				m_nbSamples = 0;
	int				m_height = 0;
};
