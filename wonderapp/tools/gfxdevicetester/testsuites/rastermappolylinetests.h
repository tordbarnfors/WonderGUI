#include "testsuite.h"

#include <wax_tint.h>
#include <wax_rastermappolyline.h>

#include <cmath>
#include <initializer_list>
#include <map>
#include <vector>

// Rastermaps of polylines, see RastermapPolyline. The polylines are in transparent colors, so
// that pixels blended twice would show as darker spots and background showing through between
// two segments as lighter ones, also where they cross themselves and turn back on themselves.
//
// The polylines of a test are made the first time it is drawn and kept, as a widget would keep
// them. ReferenceBackend draws the same rastermaps, so the tests tell if a backend draws what a
// rastermap holds, not if RastermapPolyline made it right, which the unit tests do.

class RastermapPolylineTests : public TestSuite
{
public:
	RastermapPolylineTests()
	{
		name = "RastermapPolylineTests";

		addTest("Wires", &RastermapPolylineTests::wires);
		addTest("Angles", &RastermapPolylineTests::angles);
		addTest("Thin angles", &RastermapPolylineTests::thinAngles);
		addTest("Thick angles", &RastermapPolylineTests::thickAngles);
		addTest("Caps", &RastermapPolylineTests::caps);
		addTest("Zigzags", &RastermapPolylineTests::zigzags);
		addTest("Curves", &RastermapPolylineTests::curves);
		addTest("Short segments", &RastermapPolylineTests::shortSegments);
		addTest("Crossing itself", &RastermapPolylineTests::crossing);
		addTest("Tight turns", &RastermapPolylineTests::tightTurns);
		addTest("Clipped", &RastermapPolylineTests::clipped);
		addTest("Tinted", &RastermapPolylineTests::setTint, &RastermapPolylineTests::angles, &RastermapPolylineTests::clearTint);
		addTest("BlendModes", &RastermapPolylineTests::blendModes);
	}

	bool init(GfxDevice * pDevice, const RectSPX& canvas, wapp::API * pAppAPI)
	{
		m_pFactory = pDevice->rastermapFactory();

		if (!m_pFactory)
			return false;						// The backend draws no rastermaps.

		m_pTint = Tint::create( { {0.f, Color(4096, 1000, 1000, 4096)}, {0.5f, Color(4096, 4096, 1000, 4096)}, {1.f, Color(1000, 1000, 4096, 2500)} }, {0.f, 0.f}, {1.f, 1.f} );
		return true;
	}

	bool exit(GfxDevice * pDevice, const RectSPX& canvas)
	{
		m_pFactory = nullptr;
		m_pTint = nullptr;
		m_sets.clear();
		return true;
	}

	bool setTint(GfxDevice * pDevice, const RectSPX& canvas)
	{
		pDevice->setTint(canvas, m_pTint);
		pDevice->setTintColor(Color(4096, 4096, 4096, 3500));
		return true;
	}

	bool clearTint(GfxDevice * pDevice, const RectSPX& canvas)
	{
		pDevice->clearTint();
		pDevice->setTintColor(Color::White);
		return true;
	}

	// Wires between nodes: along x and y with a stub at each end, at positions between pixels,
	// and some straight across.

	bool wires(GfxDevice * pDevice, const RectSPX& canvas)
	{
		Set& set = m_sets[0];

		if (set.empty())
		{
			for (int i = 0; i < 12; i++)
			{
				double thickness = 1.0 + (i % 6) * 0.9;
				double x1 = 20 + i * 3.37, y1 = 20 + i * 40.21;
				double x2 = 480 - i * 5.13, y2 = 480 - i * 36.4;
				double mid = 120 + i * 24.6;

				Color color = (i & 1) ? Color(4096, 3200, 800, 2400) : Color(1000, 3000, 4096, 2800);

				add(set, { x1, y1,  x1 + 12, y1,  mid, y1,  mid, y2,  x2 - 12, y2,  x2, y2 }, thickness, LineCap::Flat, color);
			}

			for (int i = 0; i < 6; i++)
			{
				double y = 30 + i * 80.3;
				add(set, { 40.2, y,  60.2, y,  440.7, 500 - y,  460.7, 500 - y }, 2.0 + i * 0.5, LineCap::Round, Color(3000, 4096, 2000, 2000));
			}
		}

		draw(pDevice, set);
		return true;
	}

	// Two segments at every angle to each other, in eight directions.

	bool angles(GfxDevice * pDevice, const RectSPX& canvas)
	{
		angleGrid(pDevice, m_sets[1], 7.0, 24.0);
		return true;
	}

	bool thinAngles(GfxDevice * pDevice, const RectSPX& canvas)
	{
		angleGrid(pDevice, m_sets[2], 1.3, 26.0);
		return true;
	}

	bool thickAngles(GfxDevice * pDevice, const RectSPX& canvas)
	{
		angleGrid(pDevice, m_sets[3], 13.0, 22.0);
		return true;
	}

	// Each cap at the ends of polylines of three segments, turning both ways.

	bool caps(GfxDevice * pDevice, const RectSPX& canvas)
	{
		Set& set = m_sets[4];

		if (set.empty())
		{
			const LineCap capList[8] = { LineCap::None, LineCap::Flat, LineCap::Square, LineCap::Round, LineCap::Vertical,
										 LineCap::Horizontal, LineCap::Spear(50), LineCap::Spear(300) };

			for (int c = 0; c < 8; c++)
			{
				for (int r = 0; r < 8; r++)
				{
					double cx = c * 64 + 32.3;
					double cy = r * 64 + 32.6;
					double angle = (r * 45 + 11) * c_pi / 180;
					double ux = std::cos(angle), uy = std::sin(angle);

					add(set, { cx - ux * 22 + uy * 8, cy - uy * 22 - ux * 8,  cx - ux * 6, cy - uy * 6,
							   cx + ux * 6 - uy * 9, cy + uy * 6 + ux * 9,  cx + ux * 22 - uy * 4, cy + uy * 22 + ux * 4 },
						6.0, LineCaps(capList[c], capList[(c + r) % 8]), Color(4096, 3000, 1200, 3000));
				}
			}
		}

		// Vertical and horizontal cuts reach far beyond the end of a segment that nearly follows
		// them, so each polyline is clipped to its cell.

		for (int i = 0; i < 64; i++)
		{
			RectSPX cell = { (i / 8) * 64 * 64, (i % 8) * 64 * 64, 64 * 64, 64 * 64 };
			pDevice->pushClipList(1, &cell);
			set[i]->draw(pDevice, { 0, 0 });
			pDevice->popClipList();
		}
		return true;
	}

	// Many segments, long compared to the thickness.

	bool zigzags(GfxDevice * pDevice, const RectSPX& canvas)
	{
		Set& set = m_sets[5];

		if (set.empty())
		{
			for (int row = 0; row < 6; row++)
			{
				std::vector<double> points;

				double y = 40 + row * 80;
				double step = 14 + row * 9;
				double height = 10 + row * 9;

				for (int i = 0; 20 + i * step < 492; i++)
				{
					points.push_back(20 + i * step + row * 0.21);
					points.push_back(y + ((i & 1) ? height : -height) * (1.0 - i * 0.02));
				}

				add(set, points, 1.5 + row * 1.1, LineCaps(LineCap::Round, LineCap::Spear(200)), Color(4096, 2500, 1000, 2600));
			}
		}

		draw(pDevice, set);
		return true;
	}

	// Curves as many short segments.

	bool curves(GfxDevice * pDevice, const RectSPX& canvas)
	{
		Set& set = m_sets[6];

		if (set.empty())
		{
			for (int i = 0; i < 5; i++)
			{
				std::vector<double> points;

				double radius = 30 + i * 42;

				for (int k = 0; k <= 48; k++)
				{
					double angle = (20 + k * 5.5 + i * 9) * c_pi / 180;
					points.push_back(256.3 + std::cos(angle) * radius);
					points.push_back(256.6 + std::sin(angle) * radius * 0.9);
				}

				add(set, points, 1.5 + i * 2.6, LineCaps(LineCap::Flat, LineCap::Round), Color(1200, 3600, 4096, 2800));
			}

			for (int i = 0; i < 3; i++)
			{
				std::vector<double> points;

				for (int k = 0; k <= 120; k++)
				{
					points.push_back(16.2 + k * 4.0);
					points.push_back(60 + i * 190 + std::sin(k * 0.21 + i) * (18 + i * 8) * std::cos(k * 0.013));
				}

				add(set, points, 2.0 + i * 3.0, LineCap::Round, Color(4096, 1500, 3000, 2400));
			}
		}

		draw(pDevice, set);
		return true;
	}

	// Segments shorter than the polyline is thick, and shorter than a pixel.

	bool shortSegments(GfxDevice * pDevice, const RectSPX& canvas)
	{
		Set& set = m_sets[7];

		if (set.empty())
		{
			for (int row = 0; row < 8; row++)
			{
				std::vector<double> points;

				double length = 0.4 + row * 0.9;
				double x = 20.3, y = 34.6 + row * 60;

				while (x < 490)
				{
					points.push_back(x);
					points.push_back(y);

					double angle = std::sin(x * 0.05 + row) * 0.5;
					x += std::cos(angle) * length;
					y += std::sin(angle) * length;
				}

				add(set, points, 3.0 + row * 1.7, LineCaps(LineCap::Square, LineCap::Flat), Color(3200, 4096, 1500, 2500));
			}
		}

		draw(pDevice, set);
		return true;
	}

	// Stars, crossing themselves.

	bool crossing(GfxDevice * pDevice, const RectSPX& canvas)
	{
		Set& set = m_sets[8];

		if (set.empty())
		{
			for (int i = 0; i < 4; i++)
			{
				std::vector<double> points;

				double cx = 130.4 + (i & 1) * 250, cy = 130.7 + (i >> 1) * 250;
				int nTips = 5 + i * 2;

				for (int k = 0; k <= nTips; k++)
				{
					double angle = k * 2 * c_pi * ((nTips - 1) / 2) / nTips;
					points.push_back(cx + std::sin(angle) * 110);
					points.push_back(cy - std::cos(angle) * 110);
				}

				add(set, points, 3.0 + i * 3.0, LineCap::Round, Color(4096, 3000 - i * 600, 800 + i * 900, 2600));
			}
		}

		draw(pDevice, set);
		return true;
	}

	// Turning back within less than the thickness: zigzags closing in, and a spiral.

	bool tightTurns(GfxDevice * pDevice, const RectSPX& canvas)
	{
		Set& set = m_sets[9];

		if (set.empty())
		{
			for (int row = 0; row < 4; row++)
			{
				std::vector<double> points;

				for (int i = 0; i < 40; i++)
				{
					points.push_back(20.3 + i * (12 - row * 2.5) * (1.0 - i * 0.012));
					points.push_back(40.6 + row * 70 + ((i & 1) ? 24 : -24));
				}

				add(set, points, 4.0 + row * 4.0, LineCap::Flat, Color(1000 + row * 900, 3500, 4096, 2600));
			}

			std::vector<double> points;

			for (int k = 0; k < 200; k++)
			{
				double angle = k * 0.35;
				double radius = 2 + k * 0.45;
				points.push_back(256.2 + std::cos(angle) * radius);
				points.push_back(400.4 + std::sin(angle) * radius);
			}

			add(set, points, 14.0, LineCap::Round, Color(4096, 2000, 2000, 2600));
		}

		draw(pDevice, set);
		return true;
	}

	// Through a clip list of separate rectangles, and partly outside the canvas.

	bool clipped(GfxDevice * pDevice, const RectSPX& canvas)
	{
		Set& set = m_sets[10];

		if (set.empty())
		{
			add(set, { 12.3, 20.2,  480.4, 60.1,  30.6, 150.7,  470.2, 240.3,  40.8, 330.9,  490.1, 420.2,  20.5, 500.4 },
				22.0, LineCap::Round, Color(4096, 2200, 1200, 2800));

			add(set, { 250.3, 4.4,  250.3, 180.2,  330.7, 180.2,  330.7, 400.6,  120.2, 400.6,  120.2, 506.1 },
				9.0, LineCap::Flat, Color(1200, 2200, 4096, 2800));
		}

		std::vector<RectSPX> clip;

		for (int y = 0; y < 5; y++)
			for (int x = 0; x < 5; x++)
				clip.push_back(RectSPX(spx(10 + x * 100) * 64, spx(14 + y * 100) * 64, spx(70 + x * 5) * 64, spx(60 + y * 6) * 64));

		pDevice->pushClipList(int(clip.size()), clip.data());
		draw(pDevice, set);
		set[0]->draw(pDevice, { -64 * 40, 64 * 30 });
		pDevice->popClipList();
		return true;
	}

	bool blendModes(GfxDevice * pDevice, const RectSPX& canvas)
	{
		Set& set = m_sets[11];

		const BlendMode modes[9] = { BlendMode::Replace, BlendMode::Blend, BlendMode::Add, BlendMode::Subtract, BlendMode::Multiply,
									 BlendMode::Invert, BlendMode::Min, BlendMode::Max, BlendMode::Morph };

		if (set.empty())
		{
			for (int m = 0; m < 9; m++)
			{
				double y = 30 + m * 54;
				add(set, { 30.3, y,  90.3, y + 20,  150.3, y - 4,  230.3, y + 14 }, 12.0, LineCap::Round, Color(4096, 2000, 1000, 3000));
				add(set, { 280.6, y + 14,  330.6, y + 14,  330.6, y - 6,  420.6, y - 6,  480.6, y + 18 }, 5.0,
					LineCaps(LineCap::Square, LineCap::Spear(300)), Color(1000, 4096, 2000, 3000));
			}
		}

		// Stripes to blend onto.

		for (int i = 0; i < 8; i++)
			pDevice->fill(RectSPX(0, i * 64 * 64, canvas.w, 32 * 64), Color(i * 500, 2000, 4096 - i * 500, 4096));

		pDevice->setMorphFactor(0.4f);

		for (int m = 0; m < 9; m++)
		{
			pDevice->setBlendMode(modes[m]);
			set[m * 2]->draw(pDevice, { 0, 0 });
			set[m * 2 + 1]->draw(pDevice, { 0, 0 });
		}

		pDevice->setBlendMode(BlendMode::Blend);
		pDevice->setMorphFactor(0.5f);
		return true;
	}

private:

	static constexpr double c_pi = 3.14159265358979323846;

	using Set = std::vector<RastermapPolyline_p>;

	void add(Set& set, const std::vector<double>& coords, double thickness, LineCaps caps, Color color)
	{
		std::vector<CoordSPX> points;

		for (size_t i = 0; i + 1 < coords.size(); i += 2)
			points.push_back({ spx(std::lround(coords[i] * 64)), spx(std::lround(coords[i + 1] * 64)) });

		auto pPolyline = RastermapPolyline::create({ .caps = caps, .color = color, .factory = m_pFactory, .thickness = spx(std::lround(thickness * 64)) });
		pPolyline->setPoints(int(points.size()), points.data());
		set.push_back(pPolyline);
	}

	void add(Set& set, std::initializer_list<double> coords, double thickness, LineCaps caps, Color color)
	{
		add(set, std::vector<double>(coords), thickness, caps, color);
	}

	void draw(GfxDevice * pDevice, Set& set)
	{
		for (auto& pPolyline : set)
			pPolyline->draw(pDevice, { 0, 0 });
	}

	// A first segment in each of eight directions (rows), a second turning from it by eight
	// angles (columns), half of them to each side, up to nearly straight back.

	void angleGrid(GfxDevice * pDevice, Set& set, double thickness, double length)
	{
		if (set.empty())
		{
			const double turns[8] = { 8, -25, 45, -72, 90, -118, 145, -168 };

			for (int c = 0; c < 8; c++)
			{
				for (int r = 0; r < 8; r++)
				{
					double cx = c * 64 + 32.3;
					double cy = r * 64 + 32.6;

					double first = (r * 45 + 7) * c_pi / 180;
					double second = first + turns[c] * c_pi / 180;

					double ax = -std::cos(first) * length, ay = -std::sin(first) * length;
					double bx = std::cos(second) * length, by = std::sin(second) * length;
					double jx = cx - (ax + bx) / 3, jy = cy - (ay + by) / 3;

					add(set, { jx + ax, jy + ay,  jx, jy,  jx + bx, jy + by }, thickness, LineCap::Flat, Color(4096, 3000, 1200, 3000));
				}
			}
		}

		draw(pDevice, set);
	}

	Tint_p				m_pTint;
	RastermapFactory_p	m_pFactory;					// That of the device the suite is for.
	std::map<int, Set>	m_sets;
};
