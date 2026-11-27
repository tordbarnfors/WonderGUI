/*=========================================================================

                             >>> WonderGUI <<<

  This file is part of Tord Bärnfors' WonderGUI UI Toolkit and copyright
  Tord Bärnfors, Sweden [mail: first name AT barnfors DOT c_o_m].

                                -----------

  The WonderGUI UI Toolkit is free software; you can redistribute
  this file and/or modify it under the terms of the GNU General Public
  License as published by the Free Software Foundation; either
  version 2 of the License, or (at your option) any later version.

                                -----------

  The WonderGUI UI Toolkit is also available for use in commercial
  closed source projects under a separate license. Interested parties
  should contact Bärnfors Technology AB [www.barnfors.com] for details.

=========================================================================*/
#include <wax_rastermappolyline.h>
#include <wax_base.h>

#include <algorithm>
#include <climits>
#include <cstdlib>

namespace wax
{

	const TypeInfo RastermapPolyline::TYPEINFO = { "RastermapPolyline", &Object::TYPEINFO };

	//____ Outline ____________________________________________________________
	/*
		The outline of a polyline: the cap of its first end, one side of its segments up to
		the cap of its last end, and the other side back again. Positions are a along a
		segment and w across it, to the left of its direction as seen on the canvas (y pointing
		down), in 1/16 spx, with the side at w = r called 1 and the one at w = -r called -1.

		At a joint the polyline turns towards one of the sides, its inside. There the sides of
		the two segments meet, r * tan(angle / 2) before and after the joint, the angle being
		how much the polyline turns. On the other side they are r apart and the outline follows
		the round join between them, an arc flattened as round caps are. A joint where the
		polyline goes straight on adds nothing to the outline.

		When a segment is too short for its side to reach the points where it meets the sides
		of its neighbors, or the polyline turns straight back, the outline goes from the side of
		one segment to the point of the joint and on to the side of the next instead. It crosses
		itself then, but covers the same as the sides would, counted by winding number.

		The outline is kept as its chains: the parts of it going steadily down or up the canvas,
		each an edge with its vertices in order down the canvas. What is right of a chain is
		inside if the chains left of it, counted 1 for those going down and -1 for those going
		up, don't add up to zero. Splits are where chains begin and end and where two of them
		cross, so between two splits the same chains are there, in the same order.

		An end whose cut reaches beyond the other end of its segment, as a Vertical end on a
		steep and short one can, is cut off there.

		Everything is integer math. Caps and arcs are flattened as SoftShapes flattens those of
		lines, to within 1 spx, and vertices are rounded to whole spx.
	*/

	namespace
	{
		//____ Sine table _____________________________________________________
		// sin(i/1024 * pi/2) in 2.30 fixed point, generated at compile time.

		constexpr double constexprSin(double x)
		{
			double term = x, sum = x;
			for (int n = 1; n < 20; n++)
			{
				term *= -x * x / ((2 * n) * (2 * n + 1));
				sum += term;
			}
			return sum;
		}

		struct SinTable
		{
			int32_t v[1026];

			constexpr SinTable() : v{}
			{
				for (int i = 0; i <= 1025; i++)
				{
					double angle = (i > 1024 ? 1024 : i) * (3.14159265358979323846 / 2) / 1024;
					v[i] = int32_t(constexprSin(angle) * 1073741824.0 + 0.5);
				}
			}
		};

		constexpr SinTable c_sinTable;

		//____ highestBit() ___________________________________________________
		// Position of the highest set bit of a value that isn't 0.

		inline int highestBit(uint32_t value)
		{
#if defined(__GNUC__) || defined(__clang__)
			return 31 - __builtin_clz(value);
#else
			int bit = 0;
			for (int step = 16; step > 0; step >>= 1)
				if ((value >> (bit + step)) != 0)
					bit += step;
			return bit;
#endif
		}

		//____ isqrt() ________________________________________________________
		// Square root rounded to nearest, digit by digit.

		inline int64_t isqrt(uint64_t value)
		{
			if (value == 0)
				return 0;

#if defined(__GNUC__) || defined(__clang__)
			int topBit = 63 - __builtin_clzll(value);
#else
			int topBit = 0;
			for (int step = 32; step > 0; step >>= 1)
				if ((value >> (topBit + step)) != 0)
					topBit += step;
#endif

			uint64_t root = 0;
			uint64_t bit = uint64_t(1) << (topBit & ~1);

			while (bit != 0)
			{
				if (value >= root + bit)
				{
					value -= root + bit;
					root = (root >> 1) + bit;
				}
				else
					root >>= 1;

				bit >>= 2;
			}

			return int64_t(root + (value > root ? 1 : 0));
		}

		// Position on the canvas, spx, of the point a along and w across a line from px, py
		// in direction ux, uy (2.30), in 1/16 spx.

		inline void lineToCanvas(int64_t px, int64_t py, int32_t ux, int32_t uy, int32_t a, int32_t w, int64_t& x, int64_t& y)
		{
			const int64_t half = int64_t(1) << 33;
			x = px + ((int64_t(a) * ux - int64_t(w) * uy + half) >> 34);
			y = py + ((int64_t(a) * uy + int64_t(w) * ux + half) >> 34);
		}

		// Direction of a segment from the difference between its points: scaled by a power of
		// two to 2^29 -> 2^30 (dir), which is exact for differences below 2^30, and of length
		// 1 as 2.30 (unit). Returns the length of the segment in spx shifted up by unitShift.

		inline int64_t segmentDirection(int64_t dx, int64_t dy, int unitShift, int32_t dir[2], int32_t unit[2])
		{
			int down = 0;

			while (std::max(std::abs(dx), std::abs(dy)) >= (int64_t(1) << 30))
			{
				dx /= 2;
				dy /= 2;
				down++;
			}

			const uint32_t largest = std::max(uint32_t(std::abs(dx)), uint32_t(std::abs(dy)));
			const int up = 29 - highestBit(largest);

			dir[0] = int32_t(dx) * (int32_t(1) << up);
			dir[1] = int32_t(dy) * (int32_t(1) << up);

			const int64_t length = isqrt(uint64_t(int64_t(dir[0]) * dir[0] + int64_t(dir[1]) * dir[1]));

			unit[0] = int32_t(int64_t(dir[0]) * (int64_t(1) << 30) / length);
			unit[1] = int32_t(int64_t(dir[1]) * (int64_t(1) << 30) / length);

			const int shift = down + unitShift - up;
			return shift >= 0 ? length << shift : length >> -shift;
		}

		// x of an edge at y, between its vertices before and at index.

		inline int64_t chainX(const int64_t* pY, const int64_t* pX, int index, int64_t y)
		{
			const int64_t ya = pY[index - 1], yb = pY[index];

			if (y <= ya)
				return pX[index - 1];

			if (y >= yb)
				return pX[index];

			return pX[index - 1] + (pX[index] - pX[index - 1]) * (y - ya) / (yb - ya);
		}

		inline int sign(int64_t value)
		{
			return value > 0 ? 1 : value < 0 ? -1 : 0;
		}

		//____ PolylineOutline ________________________________________________

		class PolylineOutline
		{
		public:

			// Edge with vertices in order of increasing y.

			struct Polyline
			{
				const int64_t*	pY;
				const int64_t*	pX;
				int				n;
				int				line;			// Line last used, from vertex line to line + 1.
			};

			struct Chain
			{
				Polyline	polyline;
				int64_t		top, bottom;
				int			winding;			// 1 if the outline goes down along it, -1 if up.
			};

			// Makes the outline of a polyline through nPoints points, none the same as the
			// one before it. Returns false if there is nothing to draw.

			bool	prepare(int nPoints, const CoordSPX* pPoints, spx thickness, LineCaps caps);

			static inline int64_t	_polylineX(Polyline& polyline, int64_t y);

			std::vector<Chain>		m_chains;			// In order of top.
			std::vector<int64_t>	m_chainSplits;
			std::vector<int>		m_activeChains;		// Room for one of each chain.
			std::vector<int64_t>	m_activeKeys;
			int64_t					m_outlineBounds[4] = { 0, 0, 0, 0 };	// Left, top, right, bottom, spx.

		protected:

			static constexpr int		c_maxSagitta = 1;						// Most a chord may stray from its circle, spx.
			static constexpr int		c_lineUnitShift = 4;					// Lines are worked out in 1/16 spx.
			static constexpr int64_t	c_maxCapReach = int64_t(1) << 26;		// 65536 pixels in 1/16 spx.
			static constexpr int		c_maxLineThickness = 65535;				// spx.

			struct ProfilePoint
			{
				int32_t		w;					// Across the line.
				int32_t		a;					// Along the line, where the line begins at w.
			};

			static int32_t	_sin30(uint32_t angle);

			void	_capProfile(LineCap cap, int32_t r, int32_t dirX, int32_t dirY, std::vector<ProfilePoint>& profile);
			void	_roundJoinArc(int32_t r);
			void	_addOutlinePoint(int64_t x, int64_t y);
			void	_addJoin(int64_t x, int64_t y, const int32_t* pDirA, const int32_t* pDirB, int32_t r, int side, bool bReversed, bool bArc, int32_t inset, bool bInsetOK);
			void	_makeChains();
			void	_addCrossingSplits();

			std::vector<ProfilePoint>	m_profiles[2];
			std::vector<ProfilePoint>	m_arc;				// Half circle of a round join, as a round cap.
			std::vector<int32_t>		m_arcCos;			// Cosine of the angle of each of its points, 2.30.
			std::vector<int32_t>		m_segmentDirs;		// Of each segment: direction scaled, then of length 1 (2.30).
			std::vector<int64_t>		m_segmentLengths;	// 1/16 spx.
			std::vector<int64_t>		m_joinInsets;		// How far from each joint the sides meet on its inside, 1/16 spx.
			std::vector<int8_t>			m_joinSides;		// Side that is the inside of each joint, 0 if straight.
			std::vector<int64_t>		m_outlineX;
			std::vector<int64_t>		m_outlineY;
			std::vector<int64_t>		m_joinX;
			std::vector<int64_t>		m_joinY;
			std::vector<int64_t>		m_chainX;
			std::vector<int64_t>		m_chainY;
		};

		//____ _polylineX() ___________________________________________________
		// x of polyline at y, between its first and last vertex.

		inline int64_t PolylineOutline::_polylineX(Polyline& polyline, int64_t y)
		{
			const int64_t* pY = polyline.pY;
			int k = polyline.line;

			while (k > 0 && pY[k] > y)
				k--;

			while (k < polyline.n - 2 && pY[k + 1] < y)
				k++;

			polyline.line = k;

			const int64_t y1 = pY[k], y2 = pY[k + 1];
			const int64_t x1 = polyline.pX[k], x2 = polyline.pX[k + 1];

			if (y <= y1 || x1 == x2)
				return x1;

			if (y >= y2)
				return x2;

			// Weighted by distance to the other vertex, the same whichever vertex comes first.

			const int64_t base = std::min(x1, x2);
			const int64_t h = y2 - y1;
			const int64_t d = (x1 - base) * (y2 - y) + (x2 - base) * (y - y1);

			return base + (d + h / 2) / h;
		}
	}

	//____ _sin30() ___________________________________________________________
	// Sine in 2.30 fixed point, of angle where 2^32 is a full turn.

	int32_t PolylineOutline::_sin30(uint32_t angle)
	{
		uint32_t quadrant = angle >> 30;
		uint32_t a = angle & 0x3FFFFFFF;

		if (quadrant & 1)
			a = 0x40000000 - a;

		uint32_t idx = a >> 20;
		uint32_t frac = a & 0xFFFFF;

		int32_t v0 = c_sinTable.v[idx];
		int32_t v1 = c_sinTable.v[idx + 1];
		int32_t v = v0 + int32_t((int64_t(v1 - v0) * int32_t(frac)) >> 20);

		return quadrant >= 2 ? -v : v;
	}

	//____ _capProfile() ______________________________________________________
	/*
		Profile of a cap from w = -r to r. dirX and dirY is the direction of the line, either
		way. Vertical and Horizontal ends need it to have some extent along x or y.
	*/

	void PolylineOutline::_capProfile(LineCap cap, int32_t r, int32_t dirX, int32_t dirY, std::vector<ProfilePoint>& profile)
	{
		// Only reaches of Vertical and Horizontal ends can get beyond c_maxCapReach.

		auto limited = [](int64_t a) { return int32_t(std::min(std::max(a, -c_maxCapReach), c_maxCapReach)); };

		switch (cap.shape)
		{
			case LineCapShape::Square:
				profile.resize(2);
				profile[0] = { -r, -r };
				profile[1] = { r, -r };
				break;

			case LineCapShape::Vertical:					// Through the end along y: a = w * dirY / dirX.
			{
				const int64_t a = int64_t(r) * dirY / dirX;
				profile.resize(2);
				profile[0] = { -r, limited(-a) };
				profile[1] = { r, limited(a) };
				break;
			}

			case LineCapShape::Horizontal:					// Through the end along x: a = -w * dirX / dirY.
			{
				const int64_t a = int64_t(r) * dirX / dirY;
				profile.resize(2);
				profile[0] = { -r, limited(a) };
				profile[1] = { r, limited(-a) };
				break;
			}

			case LineCapShape::Spear:						// Tip on the end, full width at spearLength percent of thickness.
			{
				const int32_t length = r * std::min(std::max(int(cap.spearLength), 25), 800) / 50;
				profile.resize(3);
				profile[0] = { -r, length };
				profile[1] = { 0, 0 };
				profile[2] = { r, length };
				break;
			}

			case LineCapShape::Round:
			{
				// Half circle into chords as in _quarter(), vertices between the ends moved out
				// by half the sagitta.

				const int32_t rSpx = r >> c_lineUnitShift;
				const int32_t halves = rSpx >= 64 * 64 ? 2 : 1;

				const int n = 2 * std::max(int((isqrt(uint64_t(rSpx * halves / c_maxSagitta)) * 569 + 1023) >> 10), 1);

				const int64_t cosHalfStep = _sin30((0x40000000u / n) + 0x40000000);
				const int32_t rOut = int32_t((int64_t(r) << 31) / ((int64_t(1) << 30) + cosHalfStep));		// 2r / (1 + cos(angle / 2)), 1/2^30.

				// Half a turn over the profile, angle k is (k << 31) / n.

				const uint32_t step = 0x80000000u / n;
				const uint32_t stepRest = 0x80000000u - step * n;

				uint32_t angle = 0;
				uint32_t angleRest = 0;

				profile.resize(n + 1);
				ProfilePoint* pPoint = profile.data();

				for (int k = 0; k <= n; k++)
				{
					const int32_t cos30 = _sin30(angle + 0x40000000);

					if (k == 0 || k == n)
						pPoint[k] = { int32_t((int64_t(-r) * cos30 + (1 << 29)) >> 30), 0 };
					else
					{
						const int32_t sin30 = _sin30(angle);
						pPoint[k] = { int32_t((int64_t(-rOut) * cos30 + (1 << 29)) >> 30), int32_t((int64_t(-rOut) * sin30 + (1 << 29)) >> 30) };
					}

					angle += step;
					angleRest += stepRest;

					if (angleRest >= uint32_t(n))
					{
						angleRest -= n;
						angle++;
					}
				}
				break;
			}

			default:										// Flat
				profile.resize(2);
				profile[0] = { -r, 0 };
				profile[1] = { r, 0 };
				break;
		}
	}

	//____ _roundJoinArc() ____________________________________________________
	/*
		The half circle of a round join in m_arc, the profile of a round cap, and the cosine
		of the angle of each of its points in m_arcCos, from 1 at the first to -1 at the last.
	*/

	void PolylineOutline::_roundJoinArc(int32_t r)
	{
		_capProfile(LineCap(LineCapShape::Round), r, 1, 0, m_arc);

		const int n = int(m_arc.size()) - 1;
		m_arcCos.resize(n + 1);

		// Angles as in _capProfile().

		const uint32_t step = 0x80000000u / n;
		const uint32_t stepRest = 0x80000000u - step * n;

		uint32_t angle = 0;
		uint32_t angleRest = 0;

		for (int k = 0; k <= n; k++)
		{
			m_arcCos[k] = _sin30(angle + 0x40000000);

			angle += step;
			angleRest += stepRest;

			if (angleRest >= uint32_t(n))
			{
				angleRest -= n;
				angle++;
			}
		}

		m_arcCos[0] = int32_t(1) << 30;
		m_arcCos[n] = -(int32_t(1) << 30);
	}

	//____ _addOutlinePoint() _________________________________________________

	void PolylineOutline::_addOutlinePoint(int64_t x, int64_t y)
	{
		if (!m_outlineX.empty() && m_outlineX.back() == x && m_outlineY.back() == y)
			return;

		m_outlineX.push_back(x);
		m_outlineY.push_back(y);
	}

	//____ _addJoin() _________________________________________________________
	/*
		Adds the outline of one side of the joint at x, y between a segment with direction
		pDirA and the next with pDirB, both of length 1. In order along the polyline, or
		the other way if bReversed.

		With bArc the side is the outside of the joint and gets the arc of the round join.
		Otherwise it gets the point inset before the joint where the sides meet, if bInsetOK,
		and else goes by way of the joint.
	*/

	void PolylineOutline::_addJoin(int64_t x, int64_t y, const int32_t* pDirA, const int32_t* pDirB, int32_t r, int side, bool bReversed, bool bArc, int32_t inset, bool bInsetOK)
	{
		m_joinX.clear();
		m_joinY.clear();

		auto add = [&](int32_t ux, int32_t uy, int32_t a, int32_t w)
		{
			int64_t px, py;
			lineToCanvas(x, y, ux, uy, a, w, px, py);
			m_joinX.push_back(px);
			m_joinY.push_back(py);
		};

		if (bArc)
		{
			// The arc is in the frame of the end of the first segment, where it starts at the
			// first point of m_arc on side 1 and at the last on side -1. It ends where it has
			// turned as much as the polyline does.

			const int n = int(m_arc.size()) - 1;
			const int64_t cosTurn = (int64_t(pDirA[0]) * pDirB[0] + int64_t(pDirA[1]) * pDirB[1]) >> 30;

			add(pDirA[0], pDirA[1], 0, side * r);

			if (side > 0)
			{
				for (int k = 1; k < n && m_arcCos[k] > cosTurn; k++)
					add(-pDirA[0], -pDirA[1], m_arc[k].a, m_arc[k].w);
			}
			else
			{
				for (int k = n - 1; k > 0 && -int64_t(m_arcCos[k]) > cosTurn; k--)
					add(-pDirA[0], -pDirA[1], m_arc[k].a, m_arc[k].w);
			}

			add(pDirB[0], pDirB[1], 0, side * r);
		}
		else if (bInsetOK)
			add(pDirA[0], pDirA[1], -inset, side * r);
		else
		{
			add(pDirA[0], pDirA[1], 0, side * r);
			m_joinX.push_back(x);
			m_joinY.push_back(y);
			add(pDirB[0], pDirB[1], 0, side * r);
		}

		const int nPoints = int(m_joinX.size());

		for (int i = 0; i < nPoints; i++)
		{
			const int k = bReversed ? nPoints - 1 - i : i;
			_addOutlinePoint(m_joinX[k], m_joinY[k]);
		}
	}

	//____ _makeChains() ______________________________________________________
	/*
		Makes the chains of the outline, and the splits where they begin and end.
	*/

	void PolylineOutline::_makeChains()
	{
		const int n = int(m_outlineX.size());

		m_chains.clear();
		m_chainX.clear();
		m_chainY.clear();
		m_chainSplits.clear();

		// Chains as they come along the outline, with where their vertices start instead of
		// pointers to them until all are in place. Level edges belong to none.

		int first = -1;						// Vertex the chain being followed starts at...
		int direction = 0;					// ...and its direction, 0 if there is none.

		auto close = [&](int last)
		{
			if (direction == 0)
				return;

			const int count = last - first + 1;
			const int start = int(m_chainY.size());

			for (int i = 0; i < count; i++)
			{
				const int vertex = (direction > 0 ? first + i : last - i) % n;
				m_chainX.push_back(m_outlineX[vertex]);
				m_chainY.push_back(m_outlineY[vertex]);
			}

			Chain chain;
			chain.polyline = { nullptr, nullptr, count, start };
			chain.top = m_chainY[start];
			chain.bottom = m_chainY[start + count - 1];
			chain.winding = direction;
			m_chains.push_back(chain);

			m_chainSplits.push_back(chain.top);
			m_chainSplits.push_back(chain.bottom);

			direction = 0;
		};

		for (int i = 0; i < n; i++)
		{
			const int64_t dy = m_outlineY[(i + 1) % n] - m_outlineY[i];
			const int edgeDirection = dy > 0 ? 1 : dy < 0 ? -1 : 0;

			if (edgeDirection != direction)
			{
				close(i);
				first = i;
				direction = edgeDirection;
			}
		}

		close(n);

		for (Chain& chain : m_chains)
		{
			const int start = chain.polyline.line;
			chain.polyline.pY = m_chainY.data() + start;
			chain.polyline.pX = m_chainX.data() + start;
			chain.polyline.line = 0;
		}

		std::sort(m_chains.begin(), m_chains.end(), [](const Chain& a, const Chain& b) { return a.top < b.top; });

		std::sort(m_chainSplits.begin(), m_chainSplits.end());
		m_chainSplits.erase(std::unique(m_chainSplits.begin(), m_chainSplits.end()), m_chainSplits.end());

		if (m_activeChains.size() < m_chains.size())
		{
			m_activeChains.resize(m_chains.size());
			m_activeKeys.resize(m_chains.size());
		}
	}

	//____ _addCrossingSplits() _______________________________________________
	/*
		Adds splits where two chains cross each other, so that no sub-row has edges changing
		order within it. Crossings between whole spx get a split on each side.

		Chains are compared two and two between each pair of splits, where both go all the
		way, by following them from vertex to vertex.
	*/

	void PolylineOutline::_addCrossingSplits()
	{
		const int nChains = int(m_chains.size());
		const int nSplits = int(m_chainSplits.size());

		const Chain* pChains = m_chains.data();
		int* pActive = m_activeChains.data();

		int nActive = 0;
		int next = 0;

		const int64_t c_none = INT64_MIN;

		for (int k = 0; k + 1 < nSplits; k++)
		{
			const int64_t y0 = m_chainSplits[k];
			const int64_t y1 = m_chainSplits[k + 1];

			while (next < nChains && pChains[next].top <= y0)
				pActive[nActive++] = next++;

			int n = 0;
			for (int i = 0; i < nActive; i++)
				if (pChains[pActive[i]].bottom >= y1)
					pActive[n++] = pActive[i];

			nActive = n;

			for (int i = 0; i < nActive; i++)
			{
				const Polyline& a = pChains[pActive[i]].polyline;
				const int firstA = int(std::upper_bound(a.pY, a.pY + a.n, y0) - a.pY);

				for (int j = i + 1; j < nActive; j++)
				{
					const Polyline& b = pChains[pActive[j]].polyline;

					int ia = firstA;
					int ib = int(std::upper_bound(b.pY, b.pY + b.n, y0) - b.pY);

					int64_t y = y0;
					int64_t distance = chainX(a.pY, a.pX, ia, y) - chainX(b.pY, b.pX, ib, y);
					int side = sign(distance);				// Side a was last on, 0 if none yet.
					int64_t meetY = c_none;					// Where they have met since.

					while (y < y1)
					{
						const int64_t nextY = std::min(std::min(a.pY[ia], b.pY[ib]), y1);
						const int64_t nextDistance = chainX(a.pY, a.pX, ia, nextY) - chainX(b.pY, b.pX, ib, nextY);
						const int nextSide = sign(nextDistance);

						if (nextSide == 0)
						{
							if (meetY == c_none)
								meetY = nextY;
						}
						else
						{
							if (side != 0 && nextSide != side)
							{
								int64_t crossY = meetY;
								bool bBetween = false;

								if (crossY == c_none)
								{
									const int64_t before = std::abs(distance), after = std::abs(nextDistance);
									const int64_t scaled = (nextY - y) * before;

									crossY = y + scaled / (before + after);
									bBetween = scaled % (before + after) != 0;
								}

								if (crossY > y0 && crossY < y1)
									m_chainSplits.push_back(crossY);

								if (bBetween && crossY + 1 < y1)
									m_chainSplits.push_back(crossY + 1);
							}

							side = nextSide;
							meetY = c_none;
						}

						distance = nextDistance;
						y = nextY;

						if (a.pY[ia] == y && ia < a.n - 1)
							ia++;

						if (b.pY[ib] == y && ib < b.n - 1)
							ib++;
					}
				}
			}
		}

		if (int(m_chainSplits.size()) > nSplits)
		{
			std::sort(m_chainSplits.begin(), m_chainSplits.end());
			m_chainSplits.erase(std::unique(m_chainSplits.begin(), m_chainSplits.end()), m_chainSplits.end());
		}
	}

	//____ prepare() __________________________________________________________

	bool PolylineOutline::prepare(int nPoints, const CoordSPX* pPoints, spx thickness, LineCaps caps)
	{
		m_chains.clear();

		if (nPoints < 2 || thickness <= 0 || thickness > c_maxLineThickness)
			return false;

		const int nSegments = nPoints - 1;
		const int32_t r = thickness << (c_lineUnitShift - 1);

		// Directions and lengths of segments.

		m_segmentDirs.resize(nSegments * 4);
		m_segmentLengths.resize(nSegments);

		int32_t* pDirs = m_segmentDirs.data();
		int64_t* pLengths = m_segmentLengths.data();

		for (int i = 0; i < nSegments; i++)
		{
			const int64_t dx = int64_t(pPoints[i + 1].x) - pPoints[i].x;
			const int64_t dy = int64_t(pPoints[i + 1].y) - pPoints[i].y;

			if (dx == 0 && dy == 0)
				return false;

			pLengths[i] = segmentDirection(dx, dy, c_lineUnitShift, pDirs + i * 4, pDirs + i * 4 + 2);
		}

		// Caps, of the first end from its first point at w = -r to its last at w = r and of the
		// last end the other way, as seen along the polyline.

		const int32_t* pFirstDir = pDirs;
		const int32_t* pLastDir = pDirs + (nSegments - 1) * 4;

		LineCap capOf[2] = { caps.begin, caps.end };
		const int32_t* pCapDirs[2] = { pFirstDir, pLastDir };

		for (int e = 0; e < 2; e++)
		{
			const int32_t* pDir = pCapDirs[e];
			LineCap& cap = capOf[e];

			if (cap.shape == LineCapShape::None)
				cap.shape = std::abs(pDir[0]) > std::abs(pDir[1]) ? LineCapShape::Vertical : LineCapShape::Horizontal;

			if ((cap.shape == LineCapShape::Vertical && pDir[0] == 0) || (cap.shape == LineCapShape::Horizontal && pDir[1] == 0))
				return false;

			_capProfile(cap, r, pDir[0], pDir[1], m_profiles[e]);

			// Cut off where it reaches beyond the other end of its segment.

			const int64_t length = pLengths[e == 0 ? 0 : nSegments - 1];
			std::vector<ProfilePoint>& profile = m_profiles[e];

			for (size_t i = 0; i < profile.size(); i++)
			{
				if (i > 0 && (profile[i - 1].a > length) != (profile[i].a > length))
				{
					const ProfilePoint from = profile[i - 1], to = profile[i];
					const int32_t w = int32_t(from.w + int64_t(to.w - from.w) * (length - from.a) / (to.a - from.a));

					profile.insert(profile.begin() + i, { w, int32_t(length) });
					i++;
				}
			}

			for (ProfilePoint& point : profile)
				if (point.a > length)
					point.a = int32_t(length);
		}

		_roundJoinArc(r);

		// Joints: the side that is the inside and how far from the joint the sides meet there.
		// A polyline turning straight back has no such point.

		const int64_t c_noInset = int64_t(1) << 60;

		m_joinSides.resize(nPoints);
		m_joinInsets.resize(nPoints);

		for (int j = 1; j < nSegments; j++)
		{
			const int32_t* pA = pDirs + (j - 1) * 4;
			const int32_t* pB = pDirs + j * 4;

			const int64_t cross = int64_t(pA[0]) * pB[1] - int64_t(pA[1]) * pB[0];
			const int64_t dot = int64_t(pA[0]) * pB[0] + int64_t(pA[1]) * pB[1];

			if (cross == 0 && dot > 0)
			{
				m_joinSides[j] = 0;
				m_joinInsets[j] = 0;
			}
			else if (cross == 0)
			{
				m_joinSides[j] = -1;
				m_joinInsets[j] = c_noInset;
			}
			else
			{
				const int64_t sinTurn = (int64_t(pA[2]) * pB[3] - int64_t(pA[3]) * pB[2]) >> 30;
				const int64_t cosTurn = (int64_t(pA[2]) * pB[2] + int64_t(pA[3]) * pB[3]) >> 30;
				const int64_t denominator = (int64_t(1) << 30) + cosTurn;

				m_joinSides[j] = cross > 0 ? 1 : -1;
				m_joinInsets[j] = denominator > 0 ? std::min(int64_t(r) * std::abs(sinTurn) / denominator, c_noInset) : c_noInset;
			}
		}

		// What the cap or joint at a point takes of a side of its segments.

		auto taken = [&](int point, int side) -> int64_t
		{
			if (point == 0)
				return std::max(side > 0 ? m_profiles[0].back().a : m_profiles[0].front().a, 0);

			if (point == nPoints - 1)
				return std::max(side > 0 ? m_profiles[1].front().a : m_profiles[1].back().a, 0);

			return m_joinSides[point] == side ? m_joinInsets[point] : 0;
		};

		auto insetOK = [&](int j)
		{
			const int64_t inset = m_joinInsets[j];
			const int side = m_joinSides[j];

			return inset < (int64_t(1) << 30) && inset <= pLengths[j - 1] - taken(j - 1, side) && inset <= pLengths[j] - taken(j + 1, side);
		};

		// The outline.

		m_outlineX.clear();
		m_outlineY.clear();

		auto addCap = [&](int e, CoordSPX end, int32_t ux, int32_t uy)
		{
			for (const ProfilePoint& point : m_profiles[e])
			{
				int64_t x, y;
				lineToCanvas(end.x, end.y, ux, uy, point.a, point.w, x, y);
				_addOutlinePoint(x, y);
			}
		};

		auto addJoin = [&](int j, int side, bool bReversed)
		{
			if (m_joinSides[j] == 0)
				return;

			const bool bInside = m_joinSides[j] == side;
			const bool bOK = bInside && insetOK(j);

			_addJoin(pPoints[j].x, pPoints[j].y, pDirs + (j - 1) * 4 + 2, pDirs + j * 4 + 2, r, side, bReversed, !bInside, bOK ? int32_t(m_joinInsets[j]) : 0, bOK);
		};

		addCap(0, pPoints[0], pFirstDir[2], pFirstDir[3]);

		for (int j = 1; j < nSegments; j++)
			addJoin(j, 1, false);

		addCap(1, pPoints[nPoints - 1], -pLastDir[2], -pLastDir[3]);

		for (int j = nSegments - 1; j >= 1; j--)
			addJoin(j, -1, true);

		while (m_outlineX.size() > 1 && m_outlineX.back() == m_outlineX.front() && m_outlineY.back() == m_outlineY.front())
		{
			m_outlineX.pop_back();
			m_outlineY.pop_back();
		}

		if (m_outlineX.size() < 3)
			return false;

		m_outlineBounds[0] = *std::min_element(m_outlineX.begin(), m_outlineX.end());
		m_outlineBounds[1] = *std::min_element(m_outlineY.begin(), m_outlineY.end());
		m_outlineBounds[2] = *std::max_element(m_outlineX.begin(), m_outlineX.end());
		m_outlineBounds[3] = *std::max_element(m_outlineY.begin(), m_outlineY.end());

		_makeChains();
		_addCrossingSplits();

		return !m_chains.empty();
	}
	//____ RastermapPolyline::Outline _________________________________________

	class RastermapPolyline::Outline : public PolylineOutline
	{
	};

	//____ create() ____________________________________________________________

	RastermapPolyline_p RastermapPolyline::create(const Blueprint& blueprint)
	{
		return RastermapPolyline_p(new RastermapPolyline(blueprint));
	}

	//____ constructor _________________________________________________________

	RastermapPolyline::RastermapPolyline(const Blueprint& bp)
	{
		m_color = bp.color;
		m_thickness = bp.thickness;
		m_caps = bp.caps;
		m_tolerance = std::max(bp.tolerance, spx(0));

		if (bp.finalizer)
			setFinalizer(bp.finalizer);

		m_pOutline = new Outline();
	}

	//____ destructor __________________________________________________________

	RastermapPolyline::~RastermapPolyline()
	{
		delete m_pOutline;
	}

	//____ typeInfo() _________________________________________________________

	const TypeInfo& RastermapPolyline::typeInfo(void) const
	{
		return TYPEINFO;
	}

	//____ setColor() _________________________________________________________
	// Set in the rastermap right away, unless something else holds it too.

	void RastermapPolyline::setColor(Color color)
	{
		if (color == m_color)
			return;

		m_color = color;

		if (m_pRastermap && m_pRastermap->refcount() == 1)
			m_pRastermap->setColor(0, color);
		else
			m_bDirty = true;
	}

	//____ setThickness() _____________________________________________________

	void RastermapPolyline::setThickness(spx thickness)
	{
		if (thickness != m_thickness)
		{
			m_thickness = thickness;
			m_bDirty = true;
		}
	}

	//____ setCaps() __________________________________________________________

	void RastermapPolyline::setCaps(LineCaps caps)
	{
		m_caps = caps;
		m_bDirty = true;
	}

	//____ setTolerance() _____________________________________________________

	void RastermapPolyline::setTolerance(spx tolerance)
	{
		tolerance = std::max(tolerance, spx(0));

		if (tolerance != m_tolerance)
		{
			m_tolerance = tolerance;
			m_bDirty = true;
		}
	}

	//____ setPoints() ________________________________________________________

	void RastermapPolyline::setPoints(int nPoints, const CoordSPX* pPoints)
	{
		m_points.clear();

		for (int i = 0; i < nPoints; i++)
			if (i == 0 || pPoints[i] != pPoints[i - 1])
				m_points.push_back(pPoints[i]);

		m_bDirty = true;
	}

	//____ draw() _____________________________________________________________

	void RastermapPolyline::draw(Device* pDevice, CoordSPX dest)
	{
		generate();

		if (m_pRastermap)
			pDevice->drawRastermap(dest + m_offset, m_pRastermap);
	}

	//____ generate() _________________________________________________________
	/*
		Makes the outline and writes it into the rastermap row by row. A row is divided
		where the outline has a split in it, and each part becomes a band, or several, see
		_emitBands(), unless nothing of the polyline is in it.

		The edges of a band are the chains that go through it with the inside on one side
		and the outside on the other, in order from the left.
	*/

	void RastermapPolyline::generate()
	{
		if (!m_bDirty)
			return;

		m_bDirty = false;

		PolylineOutline& outline = *m_pOutline;

		if (m_points.size() < 2 || !outline.prepare(int(m_points.size()), m_points.data(), m_thickness, m_caps))
		{
			m_pRastermap = nullptr;
			return;
		}

		// The pixels the outline touches.

		const int64_t limit = int64_t(1) << 24;

		const int64_t left = std::max(outline.m_outlineBounds[0] >> 6, -limit);
		const int64_t top = std::max(outline.m_outlineBounds[1] >> 6, -limit);
		const int64_t right = std::min((outline.m_outlineBounds[2] + 63) >> 6, limit);
		const int64_t bottom = std::min((outline.m_outlineBounds[3] + 63) >> 6, limit);

		if (right <= left || bottom <= top)
		{
			m_pRastermap = nullptr;
			return;
		}

		if (right - left > Rastermap::maxWidth())
		{
			Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "Polyline is wider than Rastermap::maxWidth().",
				this, &TYPEINFO, __func__, __FILE__, __LINE__);

			m_pRastermap = nullptr;
			return;
		}

		const SizeI size = { int(right - left), int(bottom - top) };

		if (!m_pRastermap || m_pRastermap->pixelSize() != size || m_pRastermap->refcount() > 1)
			m_pRastermap = Rastermap::create(WAXBP(Rastermap, _.size = size));

		m_pRastermap->setColor(0, m_color);
		m_offset = { spx(left * 64), spx(top * 64) };

		// Rows

		PolylineOutline::Chain* pChains = outline.m_chains.data();
		const int nChains = int(outline.m_chains.size());

		for (int i = 0; i < nChains; i++)
			pChains[i].polyline.line = 0;

		const int64_t* pSplits = outline.m_chainSplits.data();
		const int nSplits = int(outline.m_chainSplits.size());

		int* pActive = outline.m_activeChains.data();
		int64_t* pKeys = outline.m_activeKeys.data();

		if ((int)m_bandChains.size() < nChains)
		{
			m_bandChains.resize(nChains);
			m_bandColors.resize(nChains);
			m_bandTop.resize(nChains);
			m_bandBottom.resize(nChains);
		}

		int nActive = 0;
		int next = 0;
		int split = 0;

		const int64_t originX = left * 64;

		m_pRastermap->beginContent();

		for (int row = 0; row < size.h; row++)
		{
			const int64_t y0 = (top + row) * 64;
			const int64_t y1 = y0 + 64;

			m_pRastermap->beginRow();

			while (split < nSplits && pSplits[split] <= y0)
				split++;

			int64_t ya = y0;

			while (ya < y1)
			{
				int64_t yb = y1;

				if (split < nSplits && pSplits[split] < y1)
					yb = pSplits[split++];

				// Chains going through, those that have ended dropped and the rest put in order
				// of where they are at the top and bottom together, which they mostly are already.

				while (next < nChains && pChains[next].top <= ya)
					pActive[nActive++] = next++;

				int n = 0;

				for (int i = 0; i < nActive; i++)
				{
					const int id = pActive[i];
					PolylineOutline::Chain& chain = pChains[id];

					if (chain.bottom < yb)
						continue;

					const int64_t key = PolylineOutline::_polylineX(chain.polyline, ya) + PolylineOutline::_polylineX(chain.polyline, yb);

					int k = n;
					while (k > 0 && pKeys[k - 1] > key)
					{
						pKeys[k] = pKeys[k - 1];
						pActive[k] = pActive[k - 1];
						k--;
					}

					pKeys[k] = key;
					pActive[k] = id;
					n++;
				}

				nActive = n;

				// Edges are the chains between inside and outside.

				int winding = 0;
				int nEdges = 0;

				for (int i = 0; i < nActive; i++)
				{
					const int after = winding + pChains[pActive[i]].winding;

					if ((winding == 0) != (after == 0))
					{
						m_bandChains[nEdges] = pActive[i];
						m_bandColors[nEdges++] = after != 0 ? 1 : 0;
					}

					winding = after;
				}

				if (nEdges > 0)
					_emitBands(ya, yb, nEdges, originX);

				ya = yb;
			}
		}

		m_pRastermap->endContent();
	}

	//____ _emitBands() _______________________________________________________
	/*
		Adds what is between ya and yb of a row as a band with the edges in m_bandChains,
		straight from where each chain is at ya to where it is at yb. If a chain has a vertex
		in between that is more than the tolerance from that, it becomes two bands instead,
		divided at the vertex furthest off, and so on.
	*/

	void RastermapPolyline::_emitBands(int64_t ya, int64_t yb, int nEdges, int64_t originX)
	{
		PolylineOutline::Chain* pChains = m_pOutline->m_chains.data();

		int64_t worst = m_tolerance;
		int64_t divideAt = INT64_MIN;

		for (int i = 0; i < nEdges; i++)
		{
			PolylineOutline::Polyline& polyline = pChains[m_bandChains[i]].polyline;

			const int64_t xa = PolylineOutline::_polylineX(polyline, ya);
			const int first = polyline.line + 1;
			const int64_t xb = PolylineOutline::_polylineX(polyline, yb);

			m_bandTop[i] = xa;
			m_bandBottom[i] = xb;

			for (int k = first; k < polyline.n && polyline.pY[k] < yb; k++)
			{
				if (polyline.pY[k] <= ya)
					continue;

				const int64_t straight = xa + (xb - xa) * (polyline.pY[k] - ya) / (yb - ya);
				const int64_t off = std::abs(polyline.pX[k] - straight);

				if (off > worst)
				{
					worst = off;
					divideAt = polyline.pY[k];
				}
			}
		}

		if (divideAt != INT64_MIN)
		{
			_emitBands(ya, divideAt, nEdges, originX);
			_emitBands(divideAt, yb, nEdges, originX);
			return;
		}

		m_pRastermap->addBand(int(yb - ya));

		// Edges are kept in order, which straightening them may have upset by a little.

		int64_t topLimit = originX;
		int64_t bottomLimit = originX;

		for (int i = 0; i < nEdges; i++)
		{
			topLimit = std::max(topLimit, m_bandTop[i]);
			bottomLimit = std::max(bottomLimit, m_bandBottom[i]);

			m_pRastermap->addEdge(spx(topLimit - originX), spx(bottomLimit - originX), m_bandColors[i]);
		}
	}
}
