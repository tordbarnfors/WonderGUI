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
#include <wax_rastermapshape.h>
#include <wax_device.h>
#include <wax_base.h>
#include <wax_util.h>

#include <algorithm>
#include <cmath>

namespace wax
{
	const TypeInfo RastermapShape::TYPEINFO = { "RastermapShape", &Object::TYPEINFO };

	//____ typeInfo() ____________________________________________________________

	const TypeInfo& RastermapShape::typeInfo(void) const
	{
		return TYPEINFO;
	}

	//____ bounds() ______________________________________________________________
	/**
	 * @brief Rectangle covered by the rastermap of the shape.
	 */

	RectSPX RastermapShape::bounds() const
	{
		if( !m_pRastermap )
			return RectSPX();

		return { m_offset, m_pRastermap->pixelSize() * 64 };
	}

	//____ draw() ________________________________________________________________
	/**
	 * @brief Draw the shape.
	 *
	 * Calls generate(), then draws the rastermap, moved by offset, which is rounded
	 * to whole pixels.
	 */

	void RastermapShape::draw( Device * pDevice, CoordSPX offset )
	{
		generate();

		if( m_pRastermap )
			pDevice->drawRastermap(m_offset + Util::roundToPixels(offset) * 64, m_pRastermap);
	}

	//____ generate() ____________________________________________________________
	/**
	 * @brief Make changes to the shape into its rastermap.
	 *
	 * Does nothing if nothing has changed since the last generate(). If the rastermap can't be
	 * made, that is reported as an error.
	 */

	void RastermapShape::generate()
	{
		_applyBuilds();
	}

	//____ _applyBuilds() _________________________________________________________

	bool RastermapShape::_applyBuilds()
	{
		if (!m_bBuilt)
			return true;

		m_bBuilt = false;
		bool bOk = _applyPieces(m_builds, m_pBuildFactory);		// m_builds is left with buffers to reuse.

		if (!bOk)
			Base::throwError(ErrorLevel::Error, ErrorCode::FailedPrerequisite, "Failed to make the rastermap of the shape: no rastermap factory, or the shape is too complex for a rastermap.",
				this, &typeInfo(), __func__, __FILE__, __LINE__);
		return bOk;
	}

	//____ _factoryOrDefault() ___________________________________________________

	RastermapFactory_p RastermapShape::_factoryOrDefault( RastermapFactory * pFactory )
	{
		return pFactory ? RastermapFactory_p(pFactory) : Base::defaultRastermapFactory();
	}

	//____ _buildPieces() ________________________________________________________
	/*
		Builds the pieces of the shape as laid out, from the regions along lines through them, for
		generate() to write into the rastermap. Pieces where nothing is drawn are left out.

		The rastermap is not touched, and if the regions of a piece can't be lined up nothing is
		changed, not even pieces built before and not yet generated.
	*/

	RastermapShape::BuildResult RastermapShape::_buildPieces( const std::vector<Layout>& layout, const RegionFunc& regions, const Color * pColors, RastermapFactory * pFactory )
	{
		std::vector<Build>	builds;

		for (auto& piece : layout)
		{
			if (piece.rect.w <= 0 || piece.rect.h <= 0)
				continue;

			Build build;
			if (!_buildPiece(piece, regions, pColors, build))
				return BuildResult::TooManySegments;

			if (!build.bEmpty)
				builds.push_back(std::move(build));
		}

		m_builds = std::move(builds);
		m_pBuildFactory = pFactory;
		m_bBuilt = true;
		return BuildResult::Ok;
	}

	//____ _buildPiece() _________________________________________________________
	/*
		Builds the segments and samples of a piece from the regions along its lines.

		The regions are lined up in the order they appear along all lines, regions missing from a
		line getting no width there. Neighbouring regions with the same color become one segment.

		Fails if the regions can't be lined up in one order or are more than a piece can have.
	*/

	bool RastermapShape::_buildPiece( const Layout& layout, const RegionFunc& regions, const Color * pColors, Build& out )
	{
		const RectI& rect = layout.rect;
		bool bRows = layout.bRows;

		static const double c_inset = 1.0 / 4096;			// How far lines at the edges are moved into the piece.

		int nLines = (bRows ? rect.h : rect.w) + 1;
		int lineLength = bRows ? rect.w : rect.h;
		double begin = bRows ? rect.x : rect.y;
		int firstLine = bRows ? rect.y : rect.x;

		// Regions along each line, empty ones dropped and neighbours with the same key joined.

		std::vector<std::vector<Region>> lines(nLines);

		for (int i = 0; i < nLines; i++)
		{
			double pos = firstLine + i;
			if (i == 0)
				pos += c_inset;
			else if (i == nLines - 1)
				pos -= c_inset;

			auto& line = lines[i];
			regions(rect, bRows, pos, begin, begin + lineLength, line);

			size_t n = 0;
			double prevEnd = 0.0;
			for (auto& region : line)
			{
				double end = std::min(region.end, double(lineLength));
				if (end <= prevEnd)
					continue;

				if (n > 0 && line[n - 1].key == region.key)
					line[n - 1].end = end;
				else
				{
					line[n] = region;
					line[n].end = end;
					n++;
				}
				prevEnd = end;
			}
			line.resize(n);
		}

		// Collect the regions and which ones follow which.

		struct Node
		{
			uint32_t			key;
			int					color;
			double				position = 0.0;			// Sum of where it starts on the lines it is on.
			int					count = 0;				// Lines it is on.
			int					before = 0;				// Regions that must come before it, not yet placed.
			std::vector<int>	after;					// Regions that must come after it.
		};

		std::vector<Node> nodes;

		auto nodeOf = [&nodes](const Region& region)
		{
			for (int k = 0; k < (int)nodes.size(); k++)
				if (nodes[k].key == region.key)
					return k;

			nodes.push_back({ region.key, region.color });
			return int(nodes.size()) - 1;
		};

		for (auto& line : lines)
		{
			int prev = -1;
			double start = 0.0;
			for (auto& region : line)
			{
				int k = nodeOf(region);
				nodes[k].position += start / std::max(lineLength, 1);
				nodes[k].count++;

				if (prev >= 0 && std::find(nodes[prev].after.begin(), nodes[prev].after.end(), k) == nodes[prev].after.end())
				{
					nodes[prev].after.push_back(k);
					nodes[k].before++;
				}

				prev = k;
				start = region.end;
			}
		}

		// Order them. Of the regions free to go next, the one furthest back on average goes first.

		std::vector<int> order;
		std::vector<bool> placed(nodes.size(), false);

		while (order.size() < nodes.size())
		{
			int best = -1;
			bool bFree = false;

			for (int k = 0; k < (int)nodes.size(); k++)
			{
				if (placed[k])
					continue;

				bool bKFree = nodes[k].before == 0;
				double pos = nodes[k].position / nodes[k].count;

				if (best < 0 || (bKFree && !bFree) || (bKFree == bFree && pos < nodes[best].position / nodes[best].count))
				{
					best = k;
					bFree = bKFree;
				}
			}

			if (!bFree)
				return false;

			placed[best] = true;
			order.push_back(best);
			for (int k : nodes[best].after)
				nodes[k].before--;
		}

		// Group neighbouring regions with the same color into segments.

		auto colorOf = [pColors](int color) { return color >= 0 ? pColors[color] : Color::Undefined; };

		std::vector<int> groupOf(nodes.size());				// Segment of each region.
		std::vector<Color> colors;
		bool bEmpty = true;

		for (int k : order)
		{
			Color color = colorOf(nodes[k].color);
			if (colors.empty() || color != colors.back())
				colors.push_back(color);

			groupOf[k] = int(colors.size()) - 1;

			if (nodes[k].color >= 0)
				bEmpty = false;
		}

		// End of each segment on each line.

		int nGroups = (int)colors.size();
		std::vector<double> ends(nLines * nGroups);

		for (int i = 0; i < nLines; i++)
		{
			double* pEnds = &ends[i * nGroups];
			double pos = 0.0;

			for (int k : order)
			{
				for (auto& region : lines[i])
				{
					if (region.key == nodes[k].key)
					{
						pos = std::max(pos, region.end);
						break;
					}
				}

				pEnds[groupOf[k]] = pos;
			}
		}

		if (nGroups > c_maxPieceSegments)
			return false;

		// Edges in spx. A single segment gets a second one with no width, so that every piece has an edge.

		if (nGroups == 1)
			colors.push_back(colors.back());

		int nEdges = (int)colors.size() - 1;

		out.rect = rect;
		out.bRows = bRows;
		out.bEmpty = bEmpty;
		out.colors = std::move(colors);
		out.samples.resize(nLines * nEdges);

		for (int i = 0; i < nLines; i++)
		{
			spx prev = 0;
			for (int e = 0; e < nEdges; e++)
			{
				spx edge = nGroups == 1 ? lineLength * 64 : spx(std::lround(ends[i * nGroups + e] * 64));
				edge = std::clamp(edge, prev, lineLength * 64);
				out.samples[i * nEdges + e] = edge;
				prev = edge;
			}
		}

		if (nGroups > 1)
			_adjustSamples(layout, nEdges, out.samples.data());

		return true;
	}

	//____ _applyPieces() ________________________________________________________
	/*
		Writes builds into the rastermap of the shape, all pieces into one: a row of the
		rastermap has the edges of the pieces that are on it, one piece after the other from the
		left, each between an edge at its left side and one at its right side where it has a
		color there.

		An edge is cut off at the sides of its piece, as when each piece was something drawn by
		itself. Where an edge crosses a side inside a row, the row is divided into bands there,
		to the nearest 64th of it, so that the edge follows the side in one band and leaves it in
		the next.

		The rastermap is kept if it is as large as what is to be written, has colors enough and
		nothing else holds it (such as a draw that isn't rendered yet). If only colors differ
		from what it was written from, only they are set. Otherwise a new one is made.

		Returns false if the rastermap could not be made, or not hold the shape.
	*/

	bool RastermapShape::_applyPieces( std::vector<Build>& builds, RastermapFactory * pFactory )
	{
		if (builds.empty())
		{
			m_pRastermap = nullptr;
			m_offset = { 0, 0 };
			m_stored.clear();
			m_storedColors.clear();
			return true;
		}

		// Pieces from the left, which is the order their edges come in.

		std::stable_sort(builds.begin(), builds.end(), [](const Build& a, const Build& b) { return a.rect.x < b.rect.x; });

		RectI bounds = builds[0].rect;

		for (size_t i = 1; i < builds.size(); i++)
			bounds.growToContain(builds[i].rect);

		// The colors of the rastermap, and which of them each segment has: 0 for none.

		std::vector<Color> colors;

		for (Build& build : builds)
		{
			build.indexes.clear();

			for (const Color& color : build.colors)
			{
				size_t index = 0;

				if (!color.isUndefined())
				{
					auto it = std::find(colors.begin(), colors.end(), color);

					index = size_t(it - colors.begin()) + 1;

					if (it == colors.end())
						colors.push_back(color);
				}

				build.indexes.push_back(uint8_t(std::min(index, size_t(255))));
			}
		}

		if (colors.empty() || int(colors.size()) > Rastermap::maxColors())
		{
			const bool bNothing = colors.empty();

			m_pRastermap = nullptr;
			m_offset = { 0, 0 };
			m_stored.clear();
			m_storedColors.clear();
			return bNothing;
		}

		const bool bHeld = m_pRastermap && m_pRastermap->refcount() > 1;

		// The same edges between the same colors as it has: the colors are all there is to set.

		bool bSameContent = m_pRastermap && !bHeld && m_stored.size() == builds.size() && m_storedColors.size() == colors.size();

		for (size_t i = 0; i < builds.size() && bSameContent; i++)
			bSameContent = (m_stored[i].rect == builds[i].rect && m_stored[i].indexes == builds[i].indexes && m_stored[i].samples == builds[i].samples);

		if (bSameContent)
		{
			if (m_storedColors != colors)
			{
				m_pRastermap->setColors(0, int(colors.size()), colors.data());
				m_storedColors = colors;
			}

			return true;
		}

		if (!m_pRastermap || bHeld || m_pRastermap->pixelSize() != bounds.size() || m_pRastermap->nbColors() < int(colors.size()))
		{
			m_pRastermap = pFactory ? pFactory->createRastermap(WAXBP(Rastermap, _.size = bounds.size(), _.colors = int(colors.size()))) : nullptr;

			if (!m_pRastermap)
			{
				m_stored.clear();
				m_storedColors.clear();
				return false;
			}
		}

		Rastermap * pRastermap = m_pRastermap;

		pRastermap->setColors(0, int(colors.size()), colors.data());

		// An edge through a band, from this many 64ths down its row to that many, cut off at
		// the sides of its piece, which is width wide: where it is at the top of the band and
		// at its bottom.
		//
		// A row can only be divided at whole 64ths, so an edge may cross a side a little
		// inside a band, and near the top or bottom of a row it does so without the row being
		// divided at all. Straight between where it is cut off at the top and at the bottom of
		// the band, it would then have more or less of the band on its left than it has, a
		// whole pixel wide for an edge that comes in from far outside in the last bit of a row.
		// So the end that is not at a side is moved to give it what it has.

		auto through = [](spx top, spx bottom, int from, int to, spx width, spx& xTop, spx& xBottom)
		{
			const double w = width;
			const double atTop = top + double(bottom - top) * from / Rastermap::c_fullHeight;
			const double atBottom = top + double(bottom - top) * to / Rastermap::c_fullHeight;

			double a = std::clamp(atTop, 0.0, w);
			double b = std::clamp(atBottom, 0.0, w);

			if (atTop != a || atBottom != b)
			{
				// What it has on its left on average, cut off: nothing where it is left of the
				// piece, all where it is right of it.

				const double lo = std::min(atTop, atBottom), hi = std::max(atTop, atBottom);
				double mean;

				if (hi <= 0.0)
					mean = 0.0;
				else if (lo >= w)
					mean = w;
				else
				{
					const double span = hi - lo;
					const double enters = std::clamp((0.0 - lo) / span, 0.0, 1.0);
					const double leaves = std::clamp((w - lo) / span, 0.0, 1.0);

					mean = ((lo + span * enters) + (lo + span * leaves)) / 2 * (leaves - enters) + w * (1.0 - leaves);
				}

				const bool bTopAtSide = (atTop != a), bBottomAtSide = (atBottom != b);

				if (bBottomAtSide && !bTopAtSide)
					a = std::clamp(2 * mean - b, 0.0, w);
				else
					b = std::clamp(2 * mean - a, 0.0, w);
			}

			xTop = spx(std::lround(a));
			xBottom = spx(std::lround(b));
		};

		std::vector<int> cuts;

		pRastermap->beginContent();

		for (int y = bounds.y; y < bounds.y + bounds.h; y++)
		{
			pRastermap->beginRow();

			// Where the row is to be divided: where an edge crosses a side of its piece.

			cuts.clear();
			cuts.push_back(0);
			cuts.push_back(Rastermap::c_fullHeight);

			bool bAny = false;

			for (const Build& build : builds)
			{
				if (y < build.rect.y || y >= build.rect.y + build.rect.h)
					continue;

				bAny = true;

				const int nEdges = int(build.colors.size()) - 1;
				const spx* pTop = build.samples.data() + (y - build.rect.y) * nEdges;
				const spx* pBottom = pTop + nEdges;
				const spx width = build.rect.w * 64;

				for (int e = 0; e < nEdges; e++)
				{
					const spx top = pTop[e], bottom = pBottom[e];

					for (spx side : { spx(0), width })
					{
						if (top != bottom && ((top < side) != (bottom < side) || (top > side) != (bottom > side)))
						{
							const int at = int(std::lround(double(side - top) * Rastermap::c_fullHeight / (bottom - top)));

							if (at > 0 && at < Rastermap::c_fullHeight)
								cuts.push_back(at);
						}
					}
				}
			}

			if (!bAny)
				continue;

			std::sort(cuts.begin(), cuts.end());
			cuts.erase(std::unique(cuts.begin(), cuts.end()), cuts.end());

			for (size_t band = 0; band + 1 < cuts.size(); band++)
			{
				const int from = cuts[band], to = cuts[band + 1];

				pRastermap->addBand(to - from);

				int current = 0;			// The color right of the last edge added.

				for (const Build& build : builds)
				{
					if (y < build.rect.y || y >= build.rect.y + build.rect.h)
						continue;

					const int nEdges = int(build.colors.size()) - 1;
					const spx* pTop = build.samples.data() + (y - build.rect.y) * nEdges;
					const spx* pBottom = pTop + nEdges;

					const spx left = (build.rect.x - bounds.x) * 64;
					const spx width = build.rect.w * 64;

					// The left side of the piece, where its first segment begins.

					int color = build.indexes[0];

					if (color != current)
					{
						pRastermap->addEdge(left, left, color);
						current = color;
					}

					spx lastTop = 0, lastBottom = 0;

					for (int e = 0; e < nEdges; e++)
					{
						color = build.indexes[e + 1];

						if (color == current)
							continue;

						// Edges stay in order, also where moving an end has put one past another.

						spx xTop, xBottom;
						through(pTop[e], pBottom[e], from, to, width, xTop, xBottom);

						xTop = std::max(xTop, lastTop);
						xBottom = std::max(xBottom, lastBottom);

						pRastermap->addEdge(left + xTop, left + xBottom, color);

						lastTop = xTop;
						lastBottom = xBottom;
						current = color;
					}

					// Its right side, where its last segment ends.

					if (current != 0)
					{
						pRastermap->addEdge(left + width, left + width, 0);
						current = 0;
					}
				}
			}
		}

		if (!pRastermap->endContent())
		{
			m_pRastermap = nullptr;
			m_stored.clear();
			m_storedColors.clear();
			return false;
		}

		m_offset = bounds.pos() * 64;

		std::swap(m_stored, builds);
		m_storedColors = std::move(colors);

		return true;
	}

} // namespace wax
