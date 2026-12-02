#include "testsuite.h"

#include <wax_edgemapring.h>

// Rings made into edgemaps by EdgemapRing.

class EdgemapRingTests : public TestSuite
{
public:
	EdgemapRingTests()
	{
		name = "EdgemapRingTests";

		addTest("OutlinedDonut", &EdgemapRingTests::outlinedDonut );
		addTest("PieChart", &EdgemapRingTests::pieChart );
		addTest("DonutChart", &EdgemapRingTests::donutChart );
		addTest("Gauge", &EdgemapRingTests::gauge );
		addTest("Tinted", &EdgemapRingTests::tinted );
	}

	bool init(GfxDevice * pDevice, const RectSPX& canvas, wapp::API * pAppAPI)
	{
		if (!pDevice->edgemapFactory())
			return false;

		auto create = [pDevice](RingSpec spec, const std::vector<RingSlice>& slices)
		{
			spec.nSlices = int(slices.size());
			spec.pSlices = slices.data();
			return EdgemapRing::create(WGBP(EdgemapRing, _.factory = pDevice->edgemapFactory()), spec);
		};

		std::vector<RingSlice> seven = { { 0.1f, Color::Red }, { 0.2f, Color::Orange }, { 0.05f, Color::Yellow }, { 0.15f, Color::Green },
										 { 0.25f, Color::Blue }, { 0.13f, Color::Indigo }, { 0.12f, Color::Violet } };

		RingSpec spec;

		spec.rect = canvas;
		spec.thickness = 20 * 64;
		spec.outline = 2 * 64;
		spec.outlineColor = Color::White;
		m_pOutlinedDonut = create(spec, { { 1.f, Color::Blue } });

		// Center between pixels.

		spec = {};
		spec.rect = { canvas.x + 20 * 64 + 19, canvas.y + 20 * 64 + 38, canvas.w - 41 * 64, canvas.w - 41 * 64 };
		spec.start = 0.1f;
		m_pPieChart = create(spec, seven);

		spec = {};
		spec.rect = { canvas.x + 20 * 64, canvas.y + 20 * 64, canvas.w - 40 * 64, canvas.w - 40 * 64 };
		spec.thickness = canvas.w / 6;
		spec.outline = 2 * 64;
		spec.outlineColor = Color::White;
		spec.hubColor = Color::DarkGray;
		m_pDonutChart = create(spec, seven);

		spec = {};
		spec.rect = { canvas.x + 40 * 64, canvas.y + 40 * 64, canvas.w - 80 * 64, canvas.w - 80 * 64 };
		spec.thickness = 24 * 64;
		spec.start = 0.625f;
		spec.backColor = Color(4096, 4096, 4096, 1024);
		m_pGauge = create(spec, { { 0.45f, Color::Cyan }, { 0.3f, Color::Undefined } });

		// Every color with a Tint of its own, placed in a rect between pixels that is wider
		// than the ring. The ring keeps the Tints.

		auto pLinear = Tint::create(Color(4096, 4096, 4096, 4096), Color(1000, 1000, 2500, 4096));
		auto pSlanted = Tint::create({ { 0.f, Color::Yellow }, { 0.4f, Color::Pink }, { 1.f, Color::Cyan } }, { 0.2f, 0.1f }, { 0.7f, 0.9f });
		auto pRadial = Tint::create(WGBP(Tint, _.shape = TintShape::Radial, _.stops = { { 0.f, Color(4096, 4096, 4096, 4096) }, { 1.f, Color(1500, 1500, 1500, 4096) } }));
		auto pCircle = Tint::create(WGBP(Tint, _.shape = TintShape::Radial, _.radius = { 0.2f, 0.2f }, _.radiusMode = TintRadius::Circle, _.spread = TintSpread::Reflect,
										 _.stops = { { 0.f, Color::White }, { 1.f, Color(1500, 1500, 4096, 4096) } }));

		spec = {};
		spec.rect = { canvas.x + 10 * 64 + 19, canvas.y + 60 * 64 + 38, canvas.w - 21 * 64, canvas.h - 121 * 64 };
		spec.thickness = canvas.w / 8;
		spec.outline = 3 * 64;
		spec.start = 0.05f;
		spec.outlineColor = Color::White;
		spec.pOutlineTint = pLinear;
		spec.hubColor = Color::White;
		spec.pHubTint = pCircle;
		spec.backColor = Color(4096, 4096, 4096, 2048);
		spec.pBackTint = pSlanted;
		m_pTinted = create(spec, { { 0.2f, Color::White, pSlanted }, { 0.25f, Color::Red, pRadial }, { 0.1f, Color::Green }, { 0.3f, Color(4096, 4096, 4096, 3000), pLinear } });

		return m_pOutlinedDonut && m_pPieChart && m_pDonutChart && m_pGauge && m_pTinted;
	}

	bool exit(GfxDevice * pDevice, const RectSPX& canvas)
	{
		m_pOutlinedDonut = nullptr;
		m_pPieChart = nullptr;
		m_pDonutChart = nullptr;
		m_pGauge = nullptr;
		m_pTinted = nullptr;
		return true;
	}

	bool outlinedDonut(GfxDevice * pDevice, const RectSPX& canvas)
	{
		m_pOutlinedDonut->draw(pDevice);
		return true;
	}

	bool pieChart(GfxDevice * pDevice, const RectSPX& canvas)
	{
		m_pPieChart->draw(pDevice);
		return true;
	}

	bool donutChart(GfxDevice * pDevice, const RectSPX& canvas)
	{
		m_pDonutChart->draw(pDevice);
		return true;
	}

	bool gauge(GfxDevice * pDevice, const RectSPX& canvas)
	{
		m_pGauge->draw(pDevice);
		return true;
	}

	bool tinted(GfxDevice * pDevice, const RectSPX& canvas)
	{
		m_pTinted->draw(pDevice);
		return true;
	}

private:

	EdgemapRing_p	m_pOutlinedDonut;
	EdgemapRing_p	m_pPieChart;
	EdgemapRing_p	m_pDonutChart;
	EdgemapRing_p	m_pGauge;
	EdgemapRing_p	m_pTinted;
};
