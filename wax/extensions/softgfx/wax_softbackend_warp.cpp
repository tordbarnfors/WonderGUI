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

/*
	Drawing through Warpmaps (Command::WarpBlit, Command::WarpDrawEdgemap and
	Command::WarpDrawRastermap) for SoftBackend and LinearBackend, following the definition in
	Warpmap.

	Triangles are set up when the content of the Warpmap changes, see SoftWarpmap::Setup, with
	where their edges start and how they step from row to row worked out then, and drawn row by
	row: for each row of pixels, the pixels of each triangle on it are found by stepping the edges
	of the triangle from the row above, exactly and without divisions, in 32 bits but for the
	column, by the rule for pixel centers on edges in Warpmap. Only the triangles on the rows being
	drawn are kept while drawing. They make spans of pixels along the row, with
	positions that are linear along the span, classified from the bounds of their positions:

	- Outside: no part of the span reaches into the source. Nothing is drawn.

	- Solid: the whole span is inside the source and, for an edgemap, inside one segment, or for
	  a rastermap inside one color. Flat colored segments and colors are drawn as runs with the
	  fill kernels, like shapes. Tinted ones and blits get colors for each pixel, from the
	  position of its center. Where a rastermap has no color it is as outside.

	- Mixed: coverage is estimated for each pixel from the position of its center and how fast the
	  position changes over the pixel (the derivatives of the mapping of the triangle). Each border
	  (of the source and of each edge) is taken as straight over the pixel, which gives the exact
	  area on each side of it without supersampling, see halfPlaneCoverage(). Coverage of the
	  segments between edges is the difference between the areas below them. A rastermap has
	  bands as well, which are strips of the pixel, see _warpRastermapCoverage().

	Partly covered pixels and pixels with colors of their own are drawn with the coverage kernels,
	which blend by the rules in "Blending and transparency".

	Without perspective, positions are linear over a triangle, so a span takes them from the setup
	of the triangle and steps them along the row, and triangles all outside the source or all in
	one segment are classified once. With perspective, positions and their derivatives are divided
	out at most every 16 pixels and are linear in between, see _addWarpSpans(). Positions are int64
	to cope with any Warpmap, but only added and compared per pixel, except where coverage is
	estimated.
*/

#include <wax_softbackend.h>
#include <wax_softedgemap.h>
#include <wax_softrastermap.h>
#include <wax_softwarpmap.h>
#include <wax_base.h>
#include <wax_util.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <limits>

namespace wax
{
	namespace
	{
		const int64_t	c_one = 65536;					// 1.0 with 16 binals.
		const int64_t	c_maxPos = int64_t(1) << 40;	// Positions are kept within +-2^24 pixels.
		const int64_t	c_maxGradient = int64_t(1) << 31;	// Derivatives limited to 2^15 source pixels per pixel for coverage.
		const int		c_runShift = 0;					// Perspective runs keep within 1/4 >> c_runShift of a pixel,
		const int		c_mixedRunShift = 4;			// and those with borders or edges in them within 1/4 >> c_mixedRunShift.
		const int		c_maxSolidColumns = 64;			// Spans reaching over more edgemap columns are drawn as mixed.

		inline int64_t abs64(int64_t v) { return v < 0 ? -v : v; }

		// Division rounded towards minus infinity, b > 0.

		inline int64_t floorDiv(int64_t a, int64_t b)
		{
			int64_t q = a / b;
			return (q * b > a) ? q - 1 : q;
		}

		inline int64_t ceilDiv(int64_t a, int64_t b)
		{
			return -floorDiv(-a, b);
		}

		// floorDiv(a + n / 2, n), a shift where n is a power of two, as runs mostly are.

		inline int64_t divideRounded(int64_t a, int n)
		{
			if ((n & (n - 1)) == 0)
			{
				int shift = 0;
				while ((1 << shift) < n)
					shift++;
				return (a + (n >> 1)) >> shift;			// Arithmetic shift, rounding down as floorDiv().
			}
			return floorDiv(a + n / 2, int64_t(n));
		}

		//____ Reciprocal _____________________________________________________
		/*
			Divides by the same d > 0 several times, with one division to set it up and a multiplication
			for each, exactly as floorDiv(a + d / 2, d). The quotient from r = floor(2^62 / d) is at most
			3 below the true one, for values within 2^63, which steps of the remainder correct.
		*/

		inline uint64_t mulHigh62(uint64_t a, uint64_t b)			// floor(a * b / 2^62).
		{
#if defined(__SIZEOF_INT128__)
			return uint64_t(((unsigned __int128) a * b) >> 62);
#else
			uint64_t a0 = a & 0xFFFFFFFF, a1 = a >> 32, b0 = b & 0xFFFFFFFF, b1 = b >> 32;
			uint64_t p00 = a0 * b0, p01 = a0 * b1, p10 = a1 * b0, p11 = a1 * b1;
			uint64_t mid = (p00 >> 32) + (p01 & 0xFFFFFFFF) + (p10 & 0xFFFFFFFF);
			uint64_t lo = (p00 & 0xFFFFFFFF) | (mid << 32);
			uint64_t hi = p11 + (p01 >> 32) + (p10 >> 32) + (mid >> 32);
			return (hi << 2) | (lo >> 62);
#endif
		}

		struct Reciprocal
		{
			Reciprocal(int64_t divisor) : d(divisor), half(divisor / 2), r((uint64_t(1) << 62) / uint64_t(divisor)) {}

			int64_t divideRounded(int64_t a) const
			{
				int64_t n = a + half;

				// floor(n / d) = -1 - floor((-n - 1) / d) for n < 0.

				bool bNegative = n < 0;
				uint64_t m = bNegative ? uint64_t(-(n + 1)) : uint64_t(n);
				uint64_t q = mulHigh62(m, r);
				uint64_t rem = m - q * uint64_t(d);
				while (rem >= uint64_t(d))
				{
					q++;
					rem -= uint64_t(d);
				}
				return bNegative ? -1 - int64_t(q) : int64_t(q);
			}

			int64_t		d;
			int64_t		half;
			uint64_t	r;
		};

		// a * num / den rounded down, without the overflow of a * num, 0 <= num <= den.

		inline int64_t mulDiv(int64_t a, int64_t num, int64_t den)
		{
			int64_t q = floorDiv(a, den);
			int64_t r = a - q * den;
			return q * num + (r * num) / den;
		}

		inline int64_t wrap(int64_t v, int64_t period)
		{
			if (period > 0 && (v < 0 || v >= period))
				v -= floorDiv(v, period) * period;
			return v;
		}

		// Shift counts kept within range for both branches, as MSVC warns about the one not taken.

		inline int64_t toBinal(int64_t v)
		{
			constexpr int c_up = BINAL_SHIFT >= 16 ? BINAL_SHIFT - 16 : 0;
			constexpr int c_down = BINAL_SHIFT >= 16 ? 0 : 16 - BINAL_SHIFT;

			if constexpr (BINAL_SHIFT >= 16)
				return v << c_up;
			else
				return v >> c_down;
		}

		//____ halfPlaneCoverage() ____________________________________________
		/*
			Part (0 -> 4096) of a pixel where f + gx * dx + gy * dy >= 0, dx and dy going from -0.5 to 0.5
			over the pixel. That is the area of a square on one side of a straight line, which depends on
			f and the larger (a) and smaller (b) of |gx| and |gy|. Over the pixel the value goes from
			f - (a + b) / 2 to f + (a + b) / 2. Within (a - b) / 2 of the center the area grows linearly,
			further out it is a triangle in the corner of the pixel.
		*/

		int halfPlaneCoverage(int64_t f, int64_t gx, int64_t gy)
		{
			int64_t a = abs64(gx);
			int64_t b = abs64(gy);
			if (a < b)
				std::swap(a, b);

			int64_t sum = a + b;

			if (2 * f >= sum)
				return 4096;
			if (2 * f <= -sum)
				return 0;

			// |f| < a here. Keep 16 bits of a, more than the 12 bits of the result need, so that
			// the rest fits in 32 bits and takes 32 bit divisions only. 32 bit CPUs divide those
			// in hardware or a short routine, 64 bit ones in a much longer one.

			while (a >= (int64_t(1) << 24))
			{
				a >>= 8;
				b >>= 8;
				f >>= 8;
			}

			while (a >= (int64_t(1) << 16))
			{
				a >>= 1;
				b >>= 1;
				f >>= 1;
			}

			int32_t a32 = int32_t(a);
			int32_t b32 = int32_t(b);
			int32_t f32 = int32_t(f);
			int32_t absF = f32 < 0 ? -f32 : f32;

			if (b32 == 0 || 2 * absF <= a32 - b32)
				return std::clamp(2048 + (f32 * 4096) / a32, 0, 4096);

			// The corner triangle has the area t^2 / (8ab), t being twice its height, up to 2b, which
			// rounding above can take it just outside of. t / a and t / b, at most 2, are taken with
			// 14 binals, so they multiply within 32 bits.

			uint32_t t = uint32_t(std::clamp(a32 + b32 - 2 * absF, 0, 2 * b32));
			uint32_t ta = (t << 14) / uint32_t(a32);
			uint32_t tb = (t << 14) / uint32_t(b32);
			int corner = int((ta * tb) >> 19);

			return f32 > 0 ? 4096 - corner : corner;
		}

		//____ PixelPart ______________________________________________________
		/*
			A part of a pixel, as a convex polygon: what is left of the pixel when it has been cut
			along straight lines. In 1/8192 of a pixel from its center, so from -4096 to 4096.
			The pixel cut three times has at most seven corners.
		*/

		struct PixelPart
		{
			int			n;
			int32_t		u[8], v[8];
		};

		void wholePixel(PixelPart& part)
		{
			part.n = 4;
			part.u[0] = -4096;	part.v[0] = -4096;
			part.u[1] = 4096;	part.v[1] = -4096;
			part.u[2] = 4096;	part.v[2] = 4096;
			part.u[3] = -4096;	part.v[3] = 4096;
		}

		// What a part has where f + gu * du + gv * dv >= 0, du and dv going from -0.5 to 0.5 over
		// the pixel, as for halfPlaneCoverage().

		void cutPixelPart(const PixelPart& in, int64_t f, int64_t gu, int64_t gv, PixelPart& out)
		{
			out.n = 0;

			int64_t d[8];

			for (int i = 0; i < in.n; i++)
				d[i] = f + ((gu * in.u[i] + gv * in.v[i]) >> 13);

			for (int i = 0; i < in.n; i++)
			{
				const int j = i + 1 < in.n ? i + 1 : 0;

				if (d[i] >= 0 && out.n < 8)
				{
					out.u[out.n] = in.u[i];
					out.v[out.n] = in.v[i];
					out.n++;
				}

				if ((d[i] >= 0) != (d[j] >= 0) && out.n < 8)
				{
					const int64_t whole = d[i] - d[j];

					out.u[out.n] = int32_t(in.u[i] + (in.u[j] - in.u[i]) * d[i] / whole);
					out.v[out.n] = int32_t(in.v[i] + (in.v[j] - in.v[i]) * d[i] / whole);
					out.n++;
				}
			}
		}

		// Area of a part, 0 -> 4096.

		int pixelPartArea(const PixelPart& part)
		{
			int64_t sum = 0;

			for (int i = 0; i < part.n; i++)
			{
				const int j = i + 1 < part.n ? i + 1 : 0;
				sum += int64_t(part.u[i]) * part.v[j] - int64_t(part.u[j]) * part.v[i];
			}

			return int((abs64(sum) + (1 << 14)) >> 15);
		}

		//____ forWrappedSpans() ______________________________________________
		/*
			Splits a span of positions (x,y), (x+dx, y+dy) ... into parts where positions wrapped into
			the periods stay linear, calling func(begin, length, x, y) with the wrapped start of each.
			Positions are wrapped into low -> low + period.
		*/

		template<class Func>
		void forWrappedSpans(const int64_t period[2], const int64_t low[2], int64_t x, int64_t y, int64_t dx, int64_t dy, int length, Func&& func)
		{
			int i = 0;
			while (i < length)
			{
				int64_t pos[2] = { x + dx * i, y + dy * i };
				int64_t step[2] = { dx, dy };
				int n = length - i;

				for (int a = 0; a < 2; a++)
				{
					int64_t p = period[a];
					if (p <= 0)
						continue;

					pos[a] = low[a] + wrap(pos[a] - low[a], p);

					int64_t last = pos[a] + step[a] * (n - 1);
					if (last >= low[a] && last < low[a] + p)
						continue;										// All of it within the period, the common case.

					int64_t m = n;
					if (step[a] > 0)
						m = ceilDiv(low[a] + p - pos[a], step[a]);
					else if (step[a] < 0)
						m = floorDiv(pos[a] - low[a], -step[a]) + 1;

					n = int(std::max(int64_t(1), std::min(int64_t(n), m)));
				}

				func(i, n, pos[0], pos[1]);
				i += n;
			}
		}

		//____ linearRange() __________________________________________________
		// Range of i (begin -> end) within 0 -> length where lo <= s + d * i <= hi.

		void linearRange(int64_t s, int64_t d, int64_t lo, int64_t hi, int length, int& begin, int& end)
		{
			int64_t last = s + d * (length - 1);
			if (s >= lo && s <= hi && last >= lo && last <= hi)
			{
				begin = 0;												// All of it within, the common case.
				end = length;
				return;
			}

			int64_t b, e;

			if (d > 0)
			{
				b = ceilDiv(lo - s, d);
				e = floorDiv(hi - s, d) + 1;
			}
			else if (d < 0)
			{
				b = ceilDiv(s - hi, -d);
				e = floorDiv(s - lo, -d) + 1;
			}
			else
			{
				b = 0;
				e = (s >= lo && s <= hi) ? length : 0;
			}

			begin = int(std::clamp(b, int64_t(0), int64_t(length)));
			end = int(std::clamp(e, int64_t(begin), int64_t(length)));
		}
	}

	//____ _beginWarp() _________________________________________________________
	/*
		Prepares drawing of a WarpBlit (pEdgemap and pRastermap are null), WarpDrawEdgemap or
		WarpDrawRastermap. Returns false if
		there is nothing to draw.
	*/

	bool SoftBackend::_beginWarp(const WarpParams& params, SoftWarpmap* pWarpmap, SoftEdgemap* pEdgemap, Rastermap* pRastermap)
	{
		if (m_blendMode == BlendMode::Ignore)
			return false;

		if (!pEdgemap && !pRastermap && (!m_pBlitSource || !m_pBlitSource->m_pData))
			return false;

		// Rastermaps of this backend are SoftRastermaps, which keep their Tints prepared.

		if (pRastermap && (&pRastermap->typeInfo() != &SoftRastermap::TYPEINFO || int(params.flip) < 0 || int(params.flip) >= GfxFlip_size))
		{
			Base::throwError(ErrorLevel::SilentError, ErrorCode::RenderFailure,
				&pRastermap->typeInfo() != &SoftRastermap::TYPEINFO ?
					"Failed warpDrawRastermap operation. The rastermap is not a SoftRastermap, as those made by the rastermap factory of the backend are." :
					"Failed warpDrawRastermap operation. The flip value is out of range.",
				this, &TYPEINFO, __func__, __FILE__, __LINE__);
			return false;
		}

		// Check that we have the kernels needed.

		auto pKernels = m_pKernels[(int)m_canvasSoftFormat];

		if (!pKernels || !pKernels->pCoverageKernels[(int)m_blendMode] || !pKernels->pFillKernels[(int)TintMode::Flat][(int)m_blendMode])
		{
			char errorMsg[1024];

			snprintf(errorMsg, 1024, "Failed warp operation. SoftBackend is missing fill or coverage kernel for BlendMode::%s onto surface of format %s.",
				toString(m_blendMode),
				toString(m_canvasSoftFormat));

			Base::throwError(ErrorLevel::SilentError, ErrorCode::RenderFailure, errorMsg, this, &TYPEINFO, __func__, __FILE__, __LINE__);
			return false;
		}

		m_pShapeCoverageOp = pKernels->pCoverageKernels[(int)m_blendMode];

		WarpSetup& w = m_warp;

		// Paint modes on a canvas without alpha give each part of a pixel the color of what covers
		// it, the result of the blend mode for it as if the canvas was opaque. For Replace that is
		// the color of the source, for Morph (by m) dst * (1 - q) + color * q, where
		// q = a * m / (1 - m + a * m) and a is the alpha of the source. Mixed by area, a pixel is then
		// dst * (1 - sum(part * q)) + sum(part * q * color), which the Replace coverage kernel gives
		// from colors weighted by q in place of alpha and their coverage set to the sum of q.

		w.bOpaquePaint = false;
		w.opaqueMorph = 4096;

		if ((m_blendMode == BlendMode::Replace || m_blendMode == BlendMode::Morph) && !SoftFormatInfo::hasAlpha(m_canvasSoftFormat) &&
			pKernels->pCoverageKernels[(int)BlendMode::Replace])
		{
			w.bOpaquePaint = true;
			w.opaqueMorph = (m_blendMode == BlendMode::Morph) ? m_colTrans.morphFactor : 4096;
			m_pShapeCoverageOp = pKernels->pCoverageKernels[(int)BlendMode::Replace];
		}

		w.pWarpmap = pWarpmap;
		w.pEdgemap = pEdgemap;
		w.pRastermap = static_cast<SoftRastermap*>(pRastermap);
		w.dest = Util::roundToPixels(params.dest);

		if (pEdgemap)
		{
			w.size[0] = int64_t(pEdgemap->m_size.w) * c_one;
			w.size[1] = int64_t(pEdgemap->m_size.h) * c_one;
		}
		else if (pRastermap)
		{
			// The source is the rastermap as flipped. A position there is this far along x and
			// y of the rastermap itself, from the corner the flip has it begin at.

			const Transform& mtx = s_standardTransforms[int(params.flip)];
			const SizeI mapSize = pRastermap->pixelSize();

			w.mapFlip[0] = int(mtx.xx);
			w.mapFlip[1] = int(mtx.xy);
			w.mapFlip[2] = int(mtx.yx);
			w.mapFlip[3] = int(mtx.yy);

			w.mapAxis[0] = w.mapFlip[0] != 0 ? 0 : 1;
			w.mapAxis[1] = 1 - w.mapAxis[0];

			w.mapSign[0] = w.mapAxis[0] == 0 ? w.mapFlip[0] : w.mapFlip[2];
			w.mapSign[1] = w.mapAxis[1] == 0 ? w.mapFlip[1] : w.mapFlip[3];

			w.mapCorner[0] = (w.mapFlip[0] < 0 || w.mapFlip[2] < 0) ? int64_t(mapSize.w) * c_one : 0;
			w.mapCorner[1] = (w.mapFlip[1] < 0 || w.mapFlip[3] < 0) ? int64_t(mapSize.h) * c_one : 0;

			w.size[w.mapAxis[0]] = int64_t(mapSize.w) * c_one;
			w.size[w.mapAxis[1]] = int64_t(mapSize.h) * c_one;

			w.bMapSimple = (pRastermap->layout() == Rastermap::Layout::Simple);
		}
		else
		{
			w.size[0] = int64_t(params.source.w) << 10;
			w.size[1] = int64_t(params.source.h) << 10;
			w.sourcePos[0] = int64_t(params.source.x) << 10;
			w.sourcePos[1] = int64_t(params.source.y) << 10;
		}

		if (w.size[0] <= 0 || w.size[1] <= 0)
			return false;

		int64_t periods[2] = { int64_t(pWarpmap->uPeriod()) << 10, int64_t(pWarpmap->vPeriod()) << 10 };
		int64_t offsets[2] = { int64_t(params.sourceOffset.x) << 10, int64_t(params.sourceOffset.y) << 10 };

		for (int a = 0; a < 2; a++)
		{
			int64_t period = std::clamp(periods[a], int64_t(0), c_maxPos);

			w.period[a] = period;
			w.inside[a] = period > 0 ? std::min(w.size[a], period) : w.size[a];
			w.colorLow[a] = period > 0 ? (w.inside[a] + period) / 2 + 1 - period : 0;
			w.bAlwaysInside[a] = period > 0 && period <= w.size[a];
			w.offset[a] = period > 0 ? wrap(offsets[a], period) : std::clamp(offsets[a], -c_maxPos, c_maxPos);
		}

		// Transparent colors can be skipped where a transparent source has no effect, as for
		// edgemaps, see _beginEdgemapTinting().

		const bool bAlphaOnly = (m_canvasSoftFormat == SoftFormat::Alpha_8);
		const bool bSkipTransparent = (m_blendMode != BlendMode::Replace && m_blendMode != BlendMode::BlendFixedColor && m_blendMode != BlendMode::Morph &&
									   !(bAlphaOnly && (m_blendMode == BlendMode::Multiply || m_blendMode == BlendMode::Min)));

		const bool bDeviceFlat = m_softTint.isFlat();
		const Color deviceColor = bDeviceFlat ? m_softTint.flatColor() : Color::White;

		const int nWarpColors = pEdgemap ? pEdgemap->m_nbRenderSegments : pRastermap ? pRastermap->nbColors() + 1 : 1;

		if ((int)m_warpColors.size() < nWarpColors)
			m_warpColors.resize(nWarpColors);

		w.pColors = m_warpColors.data();

		if (pRastermap)
		{
			// The part of the rastermap that is inside the source, which is all of it unless
			// a period is less than its size.

			for (int j = 0; j < 2; j++)
			{
				const int a = w.mapAxis[j];

				w.mapLo[j] = w.mapSign[j] > 0 ? 0 : w.size[a] - w.inside[a];
				w.mapHi[j] = w.mapSign[j] > 0 ? w.inside[a] : w.size[a];
			}

			// Colors, with none first. Flat ones are prepared as shape segments, for runs
			// drawn with the fill kernels.

			const int nColors = pRastermap->nbColors();
			w.nSegments = nWarpColors;

			if ((int)m_shapeSegments.size() < nWarpColors)
				m_shapeSegments.resize(nWarpColors);

			if ((int)m_warpMapCoverage.size() < nWarpColors)
			{
				m_warpMapCoverage.assign(nWarpColors, 0);
				m_warpMapTouched.resize(nWarpColors);
			}

			m_nWarpMapTouched = 0;

			w.pColors[0].bTinted = false;
			w.pColors[0].bSkip = true;
			w.pColors[0].flat = Color::Transparent;
			w.pColors[0].mix[0] = w.pColors[0].mix[1] = w.pColors[0].mix[2] = w.pColors[0].mix[3] = 0;
			m_shapeSegments[0].bActive = false;

			for (int i = 1; i <= nColors; i++)
			{
				WarpColor& color = w.pColors[i];

				color.bTinted = pRastermap->hasTints() && pRastermap->tints()[i - 1];

				const uint16_t* pNoWords = nullptr;
				const Color* pNoColors = nullptr;

				if (color.bTinted)
				{
					m_shapeSegments[i].bActive = false;
					color.flat = Color::White;
					color.bSkip = bSkipTransparent && (_warpColorTint(i).isTransparent() || m_softTint.isTransparent());
				}
				else
				{
					_setupShapeSegment(m_shapeSegments[i], true, pRastermap->colors()[i - 1], false, pNoWords, pNoColors);
					color.flat = pRastermap->colors()[i - 1].toLinear();
					color.bSkip = bSkipTransparent && (color.flat.a == 0 || m_softTint.isTransparent());
				}

				Color c = color.flat * deviceColor;

				color.mix[0] = int16_t((c.b * c.a) >> 12);
				color.mix[1] = int16_t((c.g * c.a) >> 12);
				color.mix[2] = int16_t((c.r * c.a) >> 12);
				color.mix[3] = c.a;
			}
		}
		else if (pEdgemap)
		{
			// Segments. Flat colored segments are prepared as shape segments, for runs drawn
			// with the fill kernels.

			int nSegments = pEdgemap->m_nbRenderSegments;
			w.nSegments = nSegments;

			if ((int)m_shapeSegments.size() < nSegments)
				m_shapeSegments.resize(nSegments);

			for (int seg = 0; seg < nSegments; seg++)
			{
				const SoftTint& segTint = pEdgemap->m_segmentTints[seg];

				w.pColors[seg].bSkip = bSkipTransparent && (segTint.isTransparent() || m_softTint.isTransparent());
				w.pColors[seg].bTinted = !segTint.isFlat();

				const uint16_t* pNoWords = nullptr;
				const Color* pNoColors = nullptr;

				if (w.pColors[seg].bTinted)
					m_shapeSegments[seg].bActive = false;
				else
					_setupShapeSegment(m_shapeSegments[seg], true, pEdgemap->m_pFlatColors[seg], false, pNoWords, pNoColors);

				w.pColors[seg].flat = segTint.flatColor();

				Color c = (w.pColors[seg].bTinted ? Color::White : segTint.flatColor()) * deviceColor;

				w.pColors[seg].mix[0] = int16_t((c.b * c.a) >> 12);
				w.pColors[seg].mix[1] = int16_t((c.g * c.a) >> 12);
				w.pColors[seg].mix[2] = int16_t((c.r * c.a) >> 12);
				w.pColors[seg].mix[3] = c.a;
			}
		}
		else
		{
			// Source is read into a Color buffer with the first pass of two-pass blits, then
			// drawn with the coverage kernel.

			SoftSurface* pSource = m_pBlitSource;
			SoftFormat srcFormat = pSource->softFormat();

			if (srcFormat == SoftFormat::Undefined)
				return false;

			w.bBilinear = (pSource->sampleMethod() == SampleMethod::Bilinear);
			w.bTileRead = pSource->isTiling();

			// A non-tiling surface is read as if the edge pixels of the source rectangle continued
			// outside it, so positions are kept within the rectangle (and the surface): between the
			// centers of its edge pixels when bilinear, inside it when nearest. The kernels take
			// bilinear positions relative to pixel centers, which puts that range at lo -> hi - 1.

			int64_t surfaceSize[2] = { int64_t(pSource->pixelSize().w) << 16, int64_t(pSource->pixelSize().h) << 16 };

			for (int a = 0; a < 2; a++)
			{
				int64_t lo = std::max(w.sourcePos[a], int64_t(0));
				int64_t hi = std::min(w.sourcePos[a] + w.size[a], surfaceSize[a]);

				w.readMin[a] = lo;
				w.readMax[a] = w.bBilinear ? hi - c_one : hi - 1;

				if (w.readMax[a] < w.readMin[a])				// Less than a pixel wide.
				{
					w.readMin[a] = w.bBilinear ? (lo + hi) / 2 - c_one / 2 : lo;
					w.readMax[a] = w.readMin[a];
				}
			}

			SampleMethod sampleMethod = w.bBilinear ? SampleMethod::Bilinear : SampleMethod::Nearest;
			ReadOp readOp = w.bTileRead ? ReadOp::Tile : ReadOp::Normal;

			w.pReadOp = m_pTransformMoveToHiColorKernels[(int)srcFormat][(int)sampleMethod][(int)readOp];

			// Spans all inside the source are drawn straight onto the canvas by the one-pass kernel of
			// a transform blit or tile, when it has one, as fast as such a blit and without reading into
			// a buffer and blending by coverage, which costs about as much again. Not when tinted other
			// than flat, which blits do in spans of their own, nor for paint modes on a canvas without
			// alpha, which are drawn by their own rules, see above. The blit functions are up to date,
			// see processCommands().

			w.pDirectOp = nullptr;

			if (m_softTint.isFlat() && !m_bBlitTintRuns && !w.bOpaquePaint)
			{
				if (w.bTileRead && m_pTransformTileOp == &SoftBackend::_onePassTransformBlit)
					w.pDirectOp = m_pTransformTileFirstPassOp;
				else if (!w.bTileRead && m_pTransformBlitOp == &SoftBackend::_onePassTransformBlit)
					w.pDirectOp = m_pTransformBlitFirstPassOp;
			}

			if (!w.pReadOp)
			{
				char errorMsg[1024];

				snprintf(errorMsg, 1024, "Failed WarpBlit operation. SoftBackend is missing transform kernel reading %s into Color buffer.",
					toString(srcFormat));

				Base::throwError(ErrorLevel::SilentError, ErrorCode::RenderFailure, errorMsg, this, &TYPEINFO, __func__, __FILE__, __LINE__);
				return false;
			}

			w.nSegments = 1;
			w.pColors[0].bTinted = true;
			w.pColors[0].bSkip = false;
		}

		return true;
	}

	//____ _drawWarp() __________________________________________________________
	/*
		Row by row, with the triangles that cover the row. A triangle starts being drawn on its first
		row, or the first row of the clip rectangle, and is dropped after its last, leaving its entry
		for the next one to start. Triangles that are all outside the source, or all in a segment
		that is skipped, aren't drawn at all.

		The pixels of each triangle on a row are then sorted along the row, which they mostly are
		already, from the row above, and made into spans by _addWarpSpans().
	*/

	void SoftBackend::_drawWarp(const RectI& clip, uint8_t* pOrigin, int pitch)
	{
		WarpSetup& w = m_warp;
		SoftWarpmap* pMap = w.pWarpmap;

		RectI area = RectI::overlap(clip, RectI(w.dest, pMap->pixelSize()));
		if (area.w <= 0 || area.h <= 0)
			return;

		// Area in pixels of the Warpmap.

		int x0 = area.x - w.dest.x;
		int x1 = x0 + area.w;
		int y0 = area.y - w.dest.y;
		int y1 = y0 + area.h;

		if ((int)m_warpRuns.size() < area.w)
			m_warpRuns.resize(area.w);

		if ((int)m_warpPixels.size() < area.w)
			m_warpPixels.resize(area.w);

		const std::vector<SoftWarpmap::Setup>& setups = pMap->m_setups;
		const std::vector<int>& order = pMap->m_order;

		m_warpTriangles.clear();
		m_warpFree.clear();
		m_warpRowOrder.clear();
		size_t next = 0;

		for (int y = y0; y < y1; y++)
		{
			const int nOld = int(m_warpRowOrder.size());

			// Triangles starting on this row, or above it on the first row.

			while (next < order.size() && setups[order[next]].rowBeg <= y)
			{
				const SoftWarpmap::Setup& setup = setups[order[next++]];

				if (setup.rowEnd <= y || setup.colEnd <= x0 || setup.colBeg >= x1)
					continue;

				int kind = c_warpMixed;

				if (setup.perspective < 0)
				{
					int64_t lo[2], hi[2];
					for (int a = 0; a < 2; a++)
					{
						lo[a] = setup.lo[a] + w.offset[a];
						hi[a] = setup.hi[a] + w.offset[a];
					}

					kind = _warpClassify(lo, hi);

					if (kind == c_warpOutside || (kind >= 0 && w.pColors[kind].bSkip))
						continue;

					if (setup.fade >= 0)
						kind = c_warpMixed;
				}

				int index;
				if (m_warpFree.empty())
				{
					index = int(m_warpTriangles.size());
					m_warpTriangles.emplace_back();
				}
				else
				{
					index = m_warpFree.back();
					m_warpFree.pop_back();
				}

				WarpTriangle& triangle = m_warpTriangles[index];
				triangle.pSetup = &setup;
				triangle.pPerspective = setup.perspective < 0 ? nullptr : &pMap->m_perspective[setup.perspective];
				triangle.pFade = setup.fade < 0 ? nullptr : &pMap->m_fades[setup.fade];
				triangle.kind = kind;
				_beginWarpTriangle(triangle, y);
				m_warpRowOrder.push_back(index);
			}

			// Pixels of each triangle on this row, dropping those that have ended, then sorted along
			// the row. They are kept in the order of the row above, which mostly stays, so the
			// insertion sort is fast.

			int nTriangles = 0;
			int nKept = 0;								// Of those that were on the row above, which come first.

			if (m_warpRowX.size() < m_warpRowOrder.size())
				m_warpRowX.resize(m_warpRowOrder.size());

			int* pRowX = m_warpRowX.data();

			for (int k = 0; k < (int)m_warpRowOrder.size(); k++)
			{
				int index = m_warpRowOrder[k];
				WarpTriangle& triangle = m_warpTriangles[index];

				if (k == nOld)
					nKept = nTriangles;

				if (triangle.pSetup->rowEnd <= y)
				{
					m_warpFree.push_back(index);
					continue;
				}

				_warpTriangleRow(triangle);
				triangle.xBeg = std::max(triangle.xBeg, x0);
				triangle.xEnd = std::min(triangle.xEnd, x1);

				pRowX[nTriangles] = triangle.xBeg;
				m_warpRowOrder[nTriangles++] = index;
			}

			if ((int)m_warpRowOrder.size() <= nOld)
				nKept = nTriangles;

			m_warpRowOrder.resize(nTriangles);

			int* pRowOrder = m_warpRowOrder.data();

			auto insertionSort = [&](int begin, int end)
			{
				for (int k = begin + 1; k < end; k++)
				{
					int index = pRowOrder[k];
					int xBeg = pRowX[k];
					int j = k;
					while (j > begin && pRowX[j - 1] > xBeg)
					{
						pRowOrder[j] = pRowOrder[j - 1];
						pRowX[j] = pRowX[j - 1];
						j--;
					}
					pRowOrder[j] = index;
					pRowX[j] = xBeg;
				}
			};

			insertionSort(0, nKept);
			insertionSort(nKept, nTriangles);

			if (nKept > 0 && nKept < nTriangles && pRowX[nKept - 1] > pRowX[nKept])
			{
				// Merged by first pixel, those kept first where equal, as insertion would.

				if ((int)m_warpMerge.size() < nTriangles * 2)
					m_warpMerge.resize(nTriangles * 2);

				int* pOrder = m_warpMerge.data();
				int* pX = pOrder + nTriangles;
				int a = 0, b = nKept, n = 0;

				while (a < nKept && b < nTriangles)
				{
					if (pRowX[b] < pRowX[a])
					{
						pOrder[n] = pRowOrder[b];
						pX[n++] = pRowX[b++];
					}
					else
					{
						pOrder[n] = pRowOrder[a];
						pX[n++] = pRowX[a++];
					}
				}
				for (; a < nKept; a++, n++)
				{
					pOrder[n] = pRowOrder[a];
					pX[n] = pRowX[a];
				}
				for (; b < nTriangles; b++, n++)
				{
					pOrder[n] = pRowOrder[b];
					pX[n] = pRowX[b];
				}

				std::memcpy(pRowOrder, pOrder, nTriangles * sizeof(int));
				std::memcpy(pRowX, pX, nTriangles * sizeof(int));
			}

			if (nTriangles == 0)
				continue;

			m_nWarpSpans = 0;

			for (int index : m_warpRowOrder)
			{
				if (m_warpTriangles[index].xBeg < m_warpTriangles[index].xEnd)
					_addWarpSpans(m_warpTriangles[index], y);
			}

			if (m_nWarpSpans == 0)
				continue;

			int canvasY = y + w.dest.y;
			int prefetchRow = (canvasY + 1 < area.y + area.h) ? canvasY + 1 : -1;

			_drawWarpRow(canvasY, area.x, area.x + area.w, pOrigin, pitch, prefetchRow);
		}
	}

	//____ _beginWarpTriangle() _________________________________________________
	/*
		Sets up the edges of a triangle for drawing from a row on, from where they are at its first
		row, see SoftWarpmap::Setup. A triangle that starts above the first row drawn has its edges
		stepped by all the rows above at once, with a division only for the remainder.
	*/

	void SoftBackend::_beginWarpTriangle(WarpTriangle& triangle, int row)
	{
		const SoftWarpmap::Setup& s = *triangle.pSetup;
		const int64_t rows = row - s.rowBeg;

		if (!triangle.pPerspective)
		{
			for (int a = 0; a < 2; a++)
			{
				triangle.step[a] = std::clamp((s.f[a][1] + (int64_t(1) << 15)) >> 16, -c_maxGradient, c_maxGradient);
				triangle.dy[a] = std::clamp((s.f[a][2] + (int64_t(1) << 15)) >> 16, -c_maxGradient, c_maxGradient);
			}
		}

		for (int i = 0; i < s.nLower + s.nUpper; i++)
		{
			const SoftWarpmap::Edge& e = s.edges[i];

			int64_t col = e.col;
			int64_t rem = e.rem;

			if (rows > 0)
			{
				col += int64_t(e.stepCol) * rows;
				rem -= int64_t(e.stepRem) * rows;

				if (rem < 0)
				{
					int64_t wraps = (e.divisor - 1 - rem) / e.divisor;
					rem += wraps * e.divisor;
					col += wraps;
				}
			}

			triangle.col[i] = col;
			triangle.rem[i] = int32_t(rem);
		}
	}

	//____ _warpTriangleRow() ___________________________________________________
	// Pixels of the triangle on the current row, then steps its edges to the next, without
	// branches that depend on the row.

	void SoftBackend::_warpTriangleRow(WarpTriangle& triangle)
	{
		const int64_t c_limit = int64_t(1) << 30;
		const SoftWarpmap::Setup& s = *triangle.pSetup;

		int64_t beg = -c_limit, end = c_limit;

		const int nLower = s.nLower;
		const int nBounds = nLower + s.nUpper;

		for (int i = 0; i < nBounds; i++)
		{
			const SoftWarpmap::Edge& e = s.edges[i];
			int64_t col = triangle.col[i];

			if (i < nLower)
				beg = std::max(beg, col);
			else
				end = std::min(end, col);

			int32_t rem = triangle.rem[i] - e.stepRem;
			int32_t negative = rem >> 31;					// -1 if the remainder went below 0.
			triangle.rem[i] = rem + (e.divisor & negative);
			triangle.col[i] = col + e.stepCol - negative;
		}

		triangle.xBeg = int(std::clamp(beg, -c_limit, c_limit));
		triangle.xEnd = int(std::clamp(end, -c_limit, c_limit));
	}

	//____ _addWarpSpans() ______________________________________________________
	/*
		Spans of a triangle on a row of the Warpmap. Without perspective, positions are linear over
		the triangle and taken from SoftWarpmap::Setup at the start of each span. A triangle that
		isn't all inside or outside the source is split into spans of up to 32 pixels, so that most of
		them can be drawn as inside, or skipped, as a whole.

		With perspective, positions and their derivatives are divided out at the start of each run of
		1, 2, 4, 8 or 16 pixels and are linear in between. Interpolating over L pixels is off by about
		L^2 / (4 * d) pixels, d being the distance to the horizon, so a run is as long as keeps that
		within a quarter of a pixel (c_runShift) at its start and end: W at its start at least
		(L^2 + L) times the change of W per pixel. Runs that aren't all inside or outside the
		source, or in one segment, are split into shorter runs that keep within 1/64 of a pixel
		(c_mixedRunShift), since their coverage depends on where borders and edges are, but keep the
		derivatives interpolated over the whole run. A pixel next to the horizon, where W at the start
		or end of its run isn't positive, is drawn on its own, or not at all if its center is beyond
		the horizon.
	*/

	void SoftBackend::_addWarpSpans(const WarpTriangle& triangle, int row)
	{
		const WarpSetup& w = m_warp;
		const SoftWarpmap::Setup& s = *triangle.pSetup;

		const int xBeg = triangle.xBeg;
		const int xEnd = triangle.xEnd;
		const int64_t zero[2] = { 0, 0 };

		// Coverage of the vertices along the row, for _addWarpSpan(), at canvas columns.

		m_warpRowFade.bActive = triangle.pFade != nullptr;
		if (triangle.pFade)
		{
			const int64_t* f = triangle.pFade->f;
			m_warpRowFade.row = f[0] - f[1] * (int64_t(s.ox) + w.dest.x) + f[2] * (int64_t(row) - s.oy);
			m_warpRowFade.step = f[1];
		}

		if (!triangle.pPerspective)
		{
			const int chunk = triangle.kind == c_warpMixed ? 32 : xEnd - xBeg;

			int64_t rowPos[2];
			for (int a = 0; a < 2; a++)
				rowPos[a] = s.f[a][0] + s.f[a][2] * (row - s.oy) + (int64_t(1) << 15);

			for (int x = xBeg; x < xEnd; x += chunk)
			{
				int64_t pos[2];
				for (int a = 0; a < 2; a++)
					pos[a] = ((rowPos[a] + s.f[a][1] * (x - s.ox)) >> 16) + w.offset[a];

				_addLinearWarpSpan(triangle.kind, x + w.dest.x, std::min(chunk, xEnd - x), pos, triangle.step, triangle.dy);
			}
			return;
		}

		const SoftWarpmap::Perspective& p = *triangle.pPerspective;

		auto divide = [](int64_t a, int64_t b)
		{
			return floorDiv(a + b / 2, b);
		};

		const int64_t Y = row - s.oy;
		const int64_t rowW = p.f[2][0] + p.f[2][2] * Y;
		const int64_t rowU[2] = { p.f[0][0] + p.f[0][2] * Y, p.f[1][0] + p.f[1][2] * Y };

		// Position at the center of pixel x of the row, and optionally its derivatives along x and
		// y. False beyond the horizon.

		auto position = [&](int x, int64_t* pPos, int64_t& W)
		{
			int64_t X = x - s.ox;
			W = rowW + p.f[2][1] * X;
			if (W <= 0)
				return false;

			for (int a = 0; a < 2; a++)
				pPos[a] = p.ref[a] + divide(rowU[a] + p.f[a][1] * X, W) + w.offset[a];
			return true;
		};

		// The same with derivatives, all divided by W, set up once for the six of them.

		auto evaluate = [&](int x, int64_t* pPos, int64_t* pDx, int64_t* pDy, int64_t& W)
		{
			int64_t X = x - s.ox;
			W = rowW + p.f[2][1] * X;
			if (W <= 0)
				return false;

			Reciprocal byW(W);

			for (int a = 0; a < 2; a++)
			{
				int64_t relative = byW.divideRounded(rowU[a] + p.f[a][1] * X);
				pPos[a] = p.ref[a] + relative + w.offset[a];
				pDx[a] = byW.divideRounded(p.f[a][1] - relative * p.f[2][1]);
				pDy[a] = byW.divideRounded(p.f[a][2] - relative * p.f[2][2]);
			}
			return true;
		};

		const int64_t gradient = p.gradientW;

		// Pixels from a run start with W that keep the error within 1/4 >> shift of a pixel.

		auto runLength = [gradient](int64_t W, int shift)
		{
			for (int length : { 16, 8, 4, 2 })
			{
				if (W >= (int64_t(length * length + length) * gradient) << shift)
					return length;
			}
			return 1;
		};

		int64_t pos[2], dx[2], dy[2], W;
		bool bValid = evaluate(xBeg, pos, dx, dy, W);

		for (int x = xBeg; x < xEnd; )
		{
			int n = bValid ? std::min(runLength(W, c_runShift), xEnd - x) : 1;

			int64_t nextPos[2], nextDx[2], nextDy[2], nextW;
			bool bNextValid = evaluate(x + n, nextPos, nextDx, nextDy, nextW);

			if (bValid && bNextValid)
			{
				int64_t step[2], dxStep[2], dyStep[2];
				for (int a = 0; a < 2; a++)
				{
					step[a] = n > 1 ? divideRounded(nextPos[a] - pos[a], n) : dx[a];
					dxStep[a] = divideRounded(nextDx[a] - dx[a], n);
					dyStep[a] = divideRounded(nextDy[a] - dy[a], n);
				}

				if (n == 1 || _addWarpSpan(c_warpMixed, x + w.dest.x, n, pos, step, dx, dy, dxStep, dyStep, 6, false) != c_warpMixed)
				{
					if (n == 1)
						_addWarpSpan(c_warpMixed, x + w.dest.x, 1, pos, dx, dx, dy, zero, zero, 4);
				}
				else
				{
					// Borders or edges in the run: shorter runs, with positions divided out at their
					// ends and derivatives still interpolated over the whole run. W is positive all
					// along the run, since it is at both ends.

					int64_t subPos[2] = { pos[0], pos[1] };

					for (int k = 0; k < n; )
					{
						int64_t subW = rowW + p.f[2][1] * (x + k - s.ox);
						int m = std::min(runLength(subW, c_mixedRunShift), n - k);

						int64_t endPos[2], endW;
						if (k + m == n)
						{
							endPos[0] = nextPos[0];
							endPos[1] = nextPos[1];
						}
						else
							position(x + k + m, endPos, endW);

						int64_t subStep[2], d[2], e[2];
						for (int a = 0; a < 2; a++)
						{
							subStep[a] = divideRounded(endPos[a] - subPos[a], m);
							d[a] = dx[a] + dxStep[a] * k;
							e[a] = dy[a] + dyStep[a] * k;
						}

						_addWarpSpan(c_warpMixed, x + k + w.dest.x, m, subPos, subStep, d, e, dxStep, dyStep, 5);

						subPos[0] = endPos[0];
						subPos[1] = endPos[1];
						k += m;
					}
				}
			}
			else
			{
				for (int k = 0; k < n; k++)
				{
					int64_t p[2], d[2], e[2], pixelW;
					if (evaluate(x + k, p, d, e, pixelW))
						_addWarpSpan(c_warpMixed, x + k + w.dest.x, 1, p, d, d, e, zero, zero, 4);
				}
			}

			x += n;
			bValid = bNextValid;
			W = nextW;
			for (int a = 0; a < 2; a++)
			{
				pos[a] = nextPos[a];
				dx[a] = nextDx[a];
				dy[a] = nextDy[a];
			}
		}
	}

	//____ _addWarpSpan() _______________________________________________________
	/*
		Adds a span to the row, positions brought into the period on periodic axes. Spans of
		c_warpMixed are classified from the bounds of their positions, with a margin for the area of
		the pixels: half of how much the position changes over a pixel (marginEighths 4), or more
		for positions that are only close to linear. Returns the kind of the span. A span that is
		mixed isn't added unless bAddMixed is set.
	*/

	int SoftBackend::_addWarpSpan(int kind, int x, int length, const int64_t pos[2], const int64_t step[2], const int64_t dx[2], const int64_t dy[2],
								  const int64_t dxStep[2], const int64_t dyStep[2], int64_t marginEighths, bool bAddMixed)
	{
		const WarpSetup& w = m_warp;

		WarpSpan span;
		span.x = x;
		span.w = length;

		for (int a = 0; a < 2; a++)
		{
			int64_t p = std::clamp(pos[a], -c_maxPos, c_maxPos);
			int64_t period = w.period[a];
			if (period > 0 && (p < 0 || p >= period))
			{
				// Usually within a period or two, without a division.

				if (p >= period && p < 2 * period)
					p -= period;
				else if (p < 0 && p >= -period)
					p += period;
				else
					p -= floorDiv(p, period) * period;
			}

			span.pos[a] = p;
			span.step[a] = std::clamp(step[a], -c_maxGradient, c_maxGradient);
			span.dx[a] = std::clamp(dx[a], -c_maxGradient, c_maxGradient);
			span.dy[a] = std::clamp(dy[a], -c_maxGradient, c_maxGradient);
			span.dxStep[a] = std::clamp(dxStep[a], -c_maxGradient, c_maxGradient);
			span.dyStep[a] = std::clamp(dyStep[a], -c_maxGradient, c_maxGradient);
		}

		if (kind == c_warpMixed)
		{
			int64_t lo[2], hi[2];

			for (int a = 0; a < 2; a++)
			{
				int64_t last = span.pos[a] + span.step[a] * (length - 1);
				int64_t dxLast = span.dx[a] + span.dxStep[a] * (length - 1);
				int64_t dyLast = span.dy[a] + span.dyStep[a] * (length - 1);
				int64_t margin = ((std::max(abs64(span.dx[a]), abs64(dxLast)) + std::max(abs64(span.dy[a]), abs64(dyLast))) * marginEighths) / 8 + 64;

				lo[a] = std::min(span.pos[a], last) - margin;
				hi[a] = std::max(span.pos[a], last) + margin;
			}

			kind = _warpClassify(lo, hi);
		}

		if (kind == c_warpOutside || (kind >= 0 && w.pColors[kind].bSkip))
			return kind;

		// Coverage of the vertices: none at all leaves the span out, less than full makes it mixed.

		span.bFade = false;

		if (m_warpRowFade.bActive)
		{
			const int64_t c_full = int64_t(4096) << 16;
			int64_t first = m_warpRowFade.row + m_warpRowFade.step * x;
			int64_t last = first + m_warpRowFade.step * (length - 1);

			if (std::max(first, last) < (int64_t(1) << 16))
				return c_warpOutside;

			if (std::min(first, last) < c_full)
			{
				span.bFade = true;
				span.fade = first;
				span.fadeStep = m_warpRowFade.step;
				kind = c_warpMixed;
			}
		}

		if (kind == c_warpMixed && !bAddMixed)
			return kind;

		span.kind = kind;
		_newWarpSpan() = span;
		return kind;
	}

	//____ _addLinearWarpSpan() _________________________________________________
	/*
		The same as _addWarpSpan() for a span of a triangle without perspective, where the derivatives
		are the step along the row and dy, already limited for the triangle, and don't change along
		the row. The span is made in place.
	*/

	int SoftBackend::_addLinearWarpSpan(int kind, int x, int length, const int64_t pos[2], const int64_t step[2], const int64_t dy[2])
	{
		const WarpSetup& w = m_warp;

		int64_t p[2];
		for (int a = 0; a < 2; a++)
		{
			int64_t v = std::clamp(pos[a], -c_maxPos, c_maxPos);
			int64_t period = w.period[a];
			if (period > 0 && (v < 0 || v >= period))
			{
				if (v >= period && v < 2 * period)
					v -= period;
				else if (v < 0 && v >= -period)
					v += period;
				else
					v -= floorDiv(v, period) * period;
			}
			p[a] = v;
		}

		if (kind == c_warpMixed)
		{
			int64_t lo[2], hi[2];

			for (int a = 0; a < 2; a++)
			{
				int64_t last = p[a] + step[a] * (length - 1);
				int64_t margin = ((abs64(step[a]) + abs64(dy[a])) * 4) / 8 + 64;

				lo[a] = std::min(p[a], last) - margin;
				hi[a] = std::max(p[a], last) + margin;
			}

			kind = _warpClassify(lo, hi);
		}

		if (kind == c_warpOutside || (kind >= 0 && w.pColors[kind].bSkip))
			return kind;

		bool bFade = false;
		int64_t fade = 0, fadeStep = 0;

		if (m_warpRowFade.bActive)
		{
			const int64_t c_full = int64_t(4096) << 16;
			int64_t first = m_warpRowFade.row + m_warpRowFade.step * x;
			int64_t last = first + m_warpRowFade.step * (length - 1);

			if (std::max(first, last) < (int64_t(1) << 16))
				return c_warpOutside;

			if (std::min(first, last) < c_full)
			{
				bFade = true;
				fade = first;
				fadeStep = m_warpRowFade.step;
				kind = c_warpMixed;
			}
		}

		WarpSpan& span = _newWarpSpan();
		span.x = x;
		span.w = length;
		span.kind = kind;

		for (int a = 0; a < 2; a++)
		{
			span.pos[a] = p[a];
			span.step[a] = step[a];
			span.dx[a] = step[a];
			span.dy[a] = dy[a];
			span.dxStep[a] = 0;
			span.dyStep[a] = 0;
		}

		span.bFade = bFade;
		span.fade = fade;
		span.fadeStep = fadeStep;
		return kind;
	}

	//____ _newWarpSpan() _______________________________________________________
	// Room for one more span of the row, not cleared, as it is filled in by the caller.

	SoftBackend::WarpSpan& SoftBackend::_newWarpSpan()
	{
		if (m_nWarpSpans == int(m_warpSpans.size()))
			m_warpSpans.resize(std::max(size_t(64), m_warpSpans.size() * 2));

		return m_warpSpans[m_nWarpSpans++];
	}

	//____ _warpClassify() ______________________________________________________
	/*
		Kind of a span or triangle with positions within lo -> hi: c_warpOutside if none are inside
		the source, the segment (0 for a blit) or the color of a rastermap that covers all of it if
		it is all inside, otherwise c_warpMixed. On a periodic axis, against the copy of the source in the period lo is in.
	*/

	int SoftBackend::_warpClassify(const int64_t lo[2], const int64_t hi[2]) const
	{
		const WarpSetup& w = m_warp;

		int64_t copy[2];
		int classes[2];

		for (int a = 0; a < 2; a++)
		{
			// Along the axis: 0 = outside, 1 = mixed, 2 = inside.

			int64_t period = w.period[a];
			int64_t base = 0;
			if (period > 0 && (lo[a] < 0 || lo[a] >= period))
				base = (lo[a] < 0 && lo[a] >= -period) ? -period : (lo[a] < 2 * period && lo[a] >= period) ? period : floorDiv(lo[a], period) * period;
			copy[a] = base;

			if (w.bAlwaysInside[a] || (lo[a] >= base && hi[a] <= base + w.inside[a]))
				classes[a] = 2;
			else if (period > 0 ? (lo[a] >= base + w.inside[a] && hi[a] <= base + period) : (hi[a] <= 0 || lo[a] >= w.inside[a]))
				classes[a] = 0;
			else
				classes[a] = 1;
		}

		if (classes[0] == 0 || classes[1] == 0)
			return c_warpOutside;

		if (classes[0] == 2 && classes[1] == 2)
		{
			if (w.pRastermap)
			{
				// Where a rastermap has no color there is nothing to draw.

				int color = _warpSolidColor(lo, hi, copy);
				return color == 0 ? c_warpOutside : color;
			}

			if (!w.pEdgemap)
				return 0;

			int64_t loCopy[2] = { lo[0], lo[1] }, hiCopy[2] = { hi[0], hi[1] };
			return _warpSolidSegment(loCopy, hiCopy, copy);
		}

		return c_warpMixed;
	}

	//____ _warpSolidSegment() __________________________________________________
	/*
		Segment of the edgemap covering all of a box of positions inside the source (lo -> hi,
		copy being the start of the period it is in), or c_warpMixed.

		Edges are pushed down to the edges above them (effective edge k is the max of edges 0 -> k),
		so the box is in segment s if effective edge s - 1 is above the box and effective edge s below
		it, for all columns of the box. The latter is checked against the max of the minimums of
		edges 0 -> s, which is a lower bound of the minimum of the effective edge.
	*/

	int SoftBackend::_warpSolidSegment(const int64_t lo[2], const int64_t hi[2], const int64_t copy[2]) const
	{
		const WarpSetup& w = m_warp;
		const SoftEdgemap* pEdgemap = w.pEdgemap;

		const int nEdges = w.nSegments - 1;
		if (nEdges == 0)
			return 0;

		const int width = pEdgemap->m_size.w;
		const int samplePitch = pEdgemap->m_nbSegments - 1;

		int64_t ylo = lo[1] - copy[1];
		int64_t yhi = hi[1] - copy[1];

		if (yhi > w.inside[1])
			return c_warpMixed;					// Crosses the seam of a periodic axis.

		// Columns of samples touched, in one or two ranges if crossing the seam of a periodic axis.

		int64_t xlo = lo[0] - copy[0];
		int64_t xhi = hi[0] - copy[0];

		int ranges[2][2];
		int nRanges = 1;

		auto sampleRange = [width](int64_t beg, int64_t end, int* pRange)
		{
			pRange[0] = int(std::clamp(beg >> 16, int64_t(0), int64_t(width)));
			pRange[1] = int(std::clamp((end + c_one - 1) >> 16, int64_t(0), int64_t(width)));
		};

		if (w.period[0] > 0 && xhi > w.period[0])
		{
			if (xhi - w.period[0] >= xlo)
				return c_warpMixed;

			sampleRange(xlo, w.period[0], ranges[0]);
			sampleRange(0, xhi - w.period[0], ranges[1]);
			nRanges = 2;
		}
		else
			sampleRange(xlo, xhi, ranges[0]);

		int nColumns = 0;
		for (int r = 0; r < nRanges; r++)
			nColumns += ranges[r][1] - ranges[r][0] + 1;

		if (nColumns > c_maxSolidColumns)
			return c_warpMixed;

		spx colMin[Edgemap::maxSegments];
		spx colMax[Edgemap::maxSegments];

		for (int e = 0; e < nEdges; e++)
		{
			colMin[e] = std::numeric_limits<spx>::max();
			colMax[e] = std::numeric_limits<spx>::min();
		}

		for (int r = 0; r < nRanges; r++)
		{
			for (int col = ranges[r][0]; col <= ranges[r][1]; col++)
			{
				const spx* pSamples = pEdgemap->m_pSamples + col * samplePitch;

				for (int e = 0; e < nEdges; e++)
				{
					colMin[e] = std::min(colMin[e], pSamples[e]);
					colMax[e] = std::max(colMax[e], pSamples[e]);
				}
			}
		}

		int s = 0;
		int64_t cumMax = std::numeric_limits<int64_t>::min();

		while (s < nEdges)
		{
			cumMax = std::max(cumMax, int64_t(colMax[s]) << 10);
			if (cumMax > ylo)
				break;
			s++;
		}

		if (s < nEdges)
		{
			int64_t lowerBound = std::numeric_limits<int64_t>::min();
			for (int e = 0; e <= s; e++)
				lowerBound = std::max(lowerBound, int64_t(colMin[e]) << 10);

			if (lowerBound <= yhi)
				return c_warpMixed;
		}

		return s;
	}

	//____ _warpSolidColor() ____________________________________________________
	/*
		Color of the rastermap covering all of a box of positions inside the source (lo -> hi,
		copy being the start of the period it is in): 0 for none, otherwise 1 + index of color,
		or c_warpMixed.
	*/

	int SoftBackend::_warpSolidColor(const int64_t lo[2], const int64_t hi[2], const int64_t copy[2]) const
	{
		const WarpSetup& w = m_warp;

		// The box in the rastermap.

		int64_t mapLo[2], mapHi[2];

		for (int j = 0; j < 2; j++)
		{
			const int a = w.mapAxis[j];

			const int64_t boxLo = lo[a] - copy[a];
			const int64_t boxHi = hi[a] - copy[a];

			if (boxLo < 0 || boxHi > w.inside[a])
				return c_warpMixed;					// Crosses the seam of a periodic axis.

			mapLo[j] = w.mapSign[j] > 0 ? boxLo : w.mapCorner[j] - boxHi;
			mapHi[j] = w.mapSign[j] > 0 ? boxHi : w.mapCorner[j] - boxLo;
		}

		return _warpRastermapSolid(mapLo[0], mapHi[0], mapLo[1], mapHi[1], c_maxSolidColumns);
	}

	//____ _warpRastermapSolid() ________________________________________________
	/*
		Color covering all of a box of positions in the rastermap, in its pixels with 16 binals: 0
		for none, otherwise 1 + index of color, or c_warpMixed. Also c_warpMixed if the box is not
		all inside the source, or if more than maxRows rows would have to be looked at.

		The box has one color if that is the color at its place in every band it reaches: right
		of where an edge is at most, left of where the next one is at least. What the bands of a
		row leave of it has no color, see Rastermap.
	*/

	int SoftBackend::_warpRastermapSolid(int64_t xlo, int64_t xhi, int64_t ylo, int64_t yhi, int maxRows) const
	{
		const WarpSetup& w = m_warp;
		const Rastermap* pMap = w.pRastermap;

		if (xlo < w.mapLo[0] || xhi > w.mapHi[0] || ylo < w.mapLo[1] || yhi > w.mapHi[1])
			return c_warpMixed;

		const int height = pMap->pixelSize().h;
		const int nColors = pMap->nbColors();

		const int rowBeg = int(std::clamp(ylo >> 16, int64_t(0), int64_t(height - 1)));
		const int rowEnd = int(std::clamp((yhi - 1) >> 16, int64_t(0), int64_t(height - 1)));

		// The sides of the box in spx, as the edges are: the last an edge can be at to be left
		// of all of the box, and the first it can be at to be right of it.

		const int64_t leftOfBox = xlo >> 10;
		const int64_t rightOfBox = (xhi + 1023) >> 10;

		const int c_unset = -2;

		int result = c_unset;
		int nRows = 0;

		for (int row = rowBeg; row <= rowEnd; )
		{
			if (++nRows > maxRows)
				return c_warpMixed;

			const int64_t rowTop = int64_t(row) << 16;
			const int nBands = pMap->rowBands(row);

			int64_t bandTop = rowTop;

			for (int b = 0; b < nBands; b++)
			{
				const Rastermap::Band band = pMap->band(row, b);
				const int64_t bandBottom = bandTop + (int64_t(band.height) << 10);

				if (bandBottom > ylo && bandTop < yhi)
				{
					int color = 0;

					for (int e = 0; e < band.nEdges; e++)
					{
						const spx top = band.pTop[e];
						const spx bottom = band.pBottom[e];

						if (top <= leftOfBox && bottom <= leftOfBox)
						{
							color = band.pColors[e];
							continue;
						}

						if (top >= rightOfBox && bottom >= rightOfBox)
							break;

						return c_warpMixed;
					}

					if (color > nColors)
						color = 0;

					if (result == c_unset)
						result = color;
					else if (result != color)
						return c_warpMixed;
				}

				bandTop = bandBottom;
			}

			if (bandTop < rowTop + c_one && bandTop < yhi)
			{
				if (result == c_unset)
					result = 0;
				else if (result != 0)
					return c_warpMixed;
			}

			// Rows that are the same as this one are done, if all of it was looked at.

			if (rowTop >= ylo && rowTop + c_one <= yhi)
				row += pMap->sameRows(row);
			else
				row++;
		}

		return result == c_unset ? 0 : result;
	}

	//____ _warpRastermapCoverage() _____________________________________________
	/*
		Coverage of each color of the rastermap for a pixel whose center is at sx, sy of the source
		(wrapped into the periods), with derivatives ax, ay along x and bx, by along y of the canvas.
		Returns the total. The colors that have any are the first m_nWarpMapTouched of
		m_warpMapTouched, with their coverage in m_warpMapCoverage, both of which the caller is to
		reset. If all of the pixel is in one color (or none, 0) that is solidColor instead, which
		is -1 otherwise, and nothing is touched.

		The source is taken as straight over the pixel, as for edgemaps, so a band of a row is a
		strip of the pixel between two lines, and what is right of an edge in it is what a third
		line leaves of that strip: the area of a polygon, see PixelPart. Where the band has all of
		the pixel that is halfPlaneCoverage(). The left and the right side of the rastermap are
		edges too, with nothing outside them. Each color between two edges has the difference
		between what is right of them, kept decreasing.

		The rows looked at are that of the center and those next to it. What the pixel has of
		them stands for all it has inside the source, which is exact unless it reaches further.

		A rastermap with Layout::Simple has one band in each row, and each of its edges goes on
		where it ended in the row above. For that the row of the center is taken to be all of the
		pixel, with its edges going on as they are, which is how an edgemap is drawn.
	*/

	int SoftBackend::_warpRastermapCoverage(int64_t sx, int64_t sy, int64_t ax, int64_t bx, int64_t ay, int64_t by, int& solidColor)
	{
		const WarpSetup& w = m_warp;
		const Rastermap* pMap = w.pRastermap;

		solidColor = -1;

		const int rowAxis = w.mapAxis[1];
		const int colAxis = w.mapAxis[0];

		// How much of the pixel is inside the source from the first row to the last.

		const int covRows = rowAxis == 0 ? _warpAxisCoverage(0, sx, ax, bx) : _warpAxisCoverage(1, sy, ay, by);
		if (covRows == 0)
			return 0;

		// A center in the gap between copies on a periodic axis is in the nearest copy.

		int64_t s[2] = { sx, sy };

		for (int a = 0; a < 2; a++)
		{
			if (s[a] >= w.inside[a] && w.period[a] > 0 && s[a] - w.inside[a] > w.period[a] - s[a])
				s[a] -= w.period[a];
		}

		// Position and derivatives in the rastermap.

		const int* f = w.mapFlip;

		const int64_t mx = w.mapCorner[0] + s[0] * f[0] + s[1] * f[2];
		const int64_t my = w.mapCorner[1] + s[0] * f[1] + s[1] * f[3];

		const int64_t gxa = ax * f[0] + ay * f[2];
		const int64_t gxb = bx * f[0] + by * f[2];
		const int64_t gya = ax * f[1] + ay * f[3];
		const int64_t gyb = bx * f[1] + by * f[3];

		const int64_t extX = (abs64(gxa) + abs64(gxb)) / 2 + 1;
		const int64_t extY = (abs64(gya) + abs64(gyb)) / 2 + 1;

		const int height = pMap->pixelSize().h;
		const int nColors = pMap->nbColors();

		const int centerRow = int(std::clamp(my >> 16, int64_t(0), int64_t(height - 1)));

		// The common case of a pixel that is all in one color.

		if (covRows == 4096 && w.bMapSimple)
		{
			// As for an edgemap: each edge of the row of the center passes left or right of all
			// of the pixel, which is when the distance to the edge is more than half the extent
			// of the pixel along the row, extended by the slope of the edge times its extent
			// across the rows. Same as the full calculation below would give, only faster.

			if (mx - extX >= w.mapLo[0] && mx + extX <= w.mapHi[0] && pMap->rowBands(centerRow) > 0)
			{
				const Rastermap::Band band = pMap->band(centerRow, 0);
				const int64_t inRow = my - (int64_t(centerRow) << 16);

				int color = 0;
				int e = 0;

				for (; e < band.nEdges; e++)
				{
					const int64_t diff = int64_t(band.pBottom[e]) - band.pTop[e];
					const int64_t distance = mx - (int64_t(band.pTop[e]) << 10) - ((diff * inRow) >> 6);
					const int64_t margin = extX + ((abs64(diff << 10) * extY) >> 16);

					if (distance >= margin)
					{
						color = band.pColors[e];		// Right of the edge.
						continue;
					}

					if (distance <= -margin)
						break;							// Left of the edge, so in the color before it.

					e = -1;								// The edge crosses the pixel.
					break;
				}

				if (e >= 0)
				{
					solidColor = color <= nColors ? color : 0;
					return solidColor == 0 ? 0 : 4096;
				}
			}
		}
		else if (covRows == 4096)
		{
			int color = _warpRastermapSolid(mx - extX, mx + extX, my - extY, my + extY, 3);

			if (color >= 0)
			{
				solidColor = color;
				return color == 0 ? 0 : 4096;
			}
		}

		int* pCoverage = m_warpMapCoverage.data();
		int* pTouched = m_warpMapTouched.data();
		int nTouched = 0;

		auto add = [&](int color, int amount)
		{
			if (amount <= 0 || color == 0 || color > nColors)
				return;

			if (pCoverage[color] == 0)
				pTouched[nTouched++] = color;

			pCoverage[color] += amount;
		};

		// Copies of the rastermap next to this one along its rows, where the pixel reaches them.

		const int64_t period = w.period[colAxis];

		const int copyBeg = (period > 0 && mx - extX < w.mapHi[0] - period) ? -1 : 0;
		const int copyEnd = (period > 0 && mx + extX > w.mapLo[0] + period) ? 1 : 0;

		// The strip of the pixel that is at the height of the band being gone through, and how
		// much of it is right of a line: f is how far right of the line the center is, gu and
		// gv how that changes along x and y of the canvas.

		PixelPart strip;
		bool bAllOfPixel = true;
		int stripArea = 4096;

		auto rightOf = [&](int64_t f, int64_t gu, int64_t gv)
		{
			const int64_t ext = (abs64(gu) + abs64(gv)) / 2;

			if (f >= ext)
				return stripArea;

			if (f <= -ext)
				return 0;

			if (bAllOfPixel)
				return halfPlaneCoverage(f, gu, gv);

			PixelPart part;
			cutPixelPart(strip, f, gu, gv, part);
			return std::min(pixelPartArea(part), stripArea);
		};

		// The edges of a band, whose top is dy above the center, for each copy.

		const int64_t c_maxSlope = int64_t(1) << 30;
		const int64_t c_maxAbove = int64_t(1) << 31;

		auto addBand = [&](const Rastermap::Band& band, int64_t dy)
		{
			dy = std::clamp(dy, -c_maxAbove, c_maxAbove);

			for (int copy = copyBeg; copy <= copyEnd; copy++)
			{
				const int64_t x = mx - copy * period;

				if (x + extX <= w.mapLo[0] || x - extX >= w.mapHi[0])
					continue;

				int right = rightOf(x - w.mapLo[0], gxa, gxb);
				int color = 0;

				for (int e = 0; e < band.nEdges && right > 0; e++)
				{
					// How far the edge goes sideways for each row down, and so where it is
					// level with the center, on the line it is part of.

					const int64_t slope = std::clamp(((int64_t(band.pBottom[e]) - band.pTop[e]) << 16) / band.height, -c_maxSlope, c_maxSlope);
					const int64_t edge = (int64_t(band.pTop[e]) << 10) + ((slope * dy) >> 16);

					const int next = std::min(right, rightOf(x - edge, gxa - ((slope * gya) >> 16), gxb - ((slope * gyb) >> 16)));

					add(color, right - next);

					right = next;
					color = band.pColors[e];
				}

				if (right > 0)
					add(color, right - std::min(right, rightOf(x - w.mapHi[0], gxa, gxb)));
			}
		};

		int reached = 4096;

		if (w.bMapSimple)
		{
			if (pMap->rowBands(centerRow) > 0)
				addBand(pMap->band(centerRow, 0), my - (int64_t(centerRow) << 16));
		}
		else
		{
			const int rowBeg = std::max(centerRow - 1, int(std::clamp((my - extY) >> 16, int64_t(0), int64_t(height - 1))));
			const int rowEnd = std::min(centerRow + 1, int(std::clamp((my + extY) >> 16, int64_t(0), int64_t(height - 1))));

			reached = 0;

			for (int row = rowBeg; row <= rowEnd; row++)
			{
				const int64_t rowTop = int64_t(row) << 16;

				reached += halfPlaneCoverage(my - rowTop, gya, gyb) - halfPlaneCoverage(my - rowTop - c_one, gya, gyb);

				const int nBands = pMap->rowBands(row);

				int64_t bandTop = rowTop;

				for (int b = 0; b < nBands; b++)
				{
					const Rastermap::Band band = pMap->band(row, b);
					const int64_t bandHeight = int64_t(band.height) << 10;

					if (band.nEdges > 0)
					{
						const int atHeight = halfPlaneCoverage(my - bandTop, gya, gyb) - halfPlaneCoverage(my - bandTop - bandHeight, gya, gyb);

						if (atHeight > 0)
						{
							bAllOfPixel = (atHeight == 4096);
							stripArea = 4096;

							if (!bAllOfPixel)
							{
								PixelPart pixel, below;

								wholePixel(pixel);
								cutPixelPart(pixel, my - bandTop, gya, gyb, below);
								cutPixelPart(below, bandTop + bandHeight - my, -gya, -gyb, strip);

								stripArea = pixelPartArea(strip);
							}

							if (stripArea > 0)
								addBand(band, my - bandTop);
						}
					}

					bandTop += bandHeight;
				}
			}
		}

		m_nWarpMapTouched = nTouched;

		// What the pixel has of the rows looked at is all of it that is inside the source.

		int total = 0;

		for (int i = 0; i < nTouched; i++)
		{
			int& coverage = pCoverage[pTouched[i]];

			if (reached != 4096 || covRows != 4096)
				coverage = reached > 0 ? int(int64_t(coverage) * covRows / reached) : 0;

			total += coverage;
		}

		return std::min(total, 4096);
	}

	//____ _drawWarpRow() _______________________________________________________
	/*
		Draws pixels xBeg -> xEnd of canvas row y, from the spans of the row in m_warpSpans, which are
		in order along the row and don't overlap.
	*/

	void SoftBackend::_drawWarpRow(int y, int xBeg, int xEnd, uint8_t* pOrigin, int pitch, int prefetchRow)
	{
		WarpSetup& w = m_warp;

		SoftShapes::Run* pRuns = m_warpRuns.data();
		CoveragePixel* pPixels = m_warpPixels.data();
		int nRuns = 0;
		int nPixels = 0;

		auto addRun = [&](int begin, int end, int segment)
		{
			if (nRuns > 0 && pRuns[nRuns - 1].end == begin && pRuns[nRuns - 1].segment == segment)
				pRuns[nRuns - 1].end = end;
			else
				pRuns[nRuns++] = { begin, end, segment };
		};

		// Device tint along the row, unless flat and already in the colors.

		const Color* pDevice = nullptr;
		Color deviceFlat = m_softTint.flatColor();

		if (!m_softTint.isFlat())
		{
			Color* p = _warpBuffer(c_maxSegments + 1, xEnd - xBeg);
			m_softTint.generate(xBeg, y, 1, 0, xEnd - xBeg, p);
			pDevice = p - xBeg;
		}

		// Adds a pixel of a color (not premultiplied, without device tint), covered by coverage.

		auto addColoredPixel = [&](int x, Color c, int coverage = 4096)
		{
			c = pDevice ? c * pDevice[x] : c * deviceFlat;

			CoveragePixel& px = pPixels[nPixels++];

			if (w.bOpaquePaint)
			{
				int a = (_warpOpaqueAlpha(c.a) * coverage) >> 12;

				px.b = int16_t((c.b * a) >> 12);
				px.g = int16_t((c.g * a) >> 12);
				px.r = int16_t((c.r * a) >> 12);
				px.a = int16_t(a);
				px.coverage = int16_t(a);
			}
			else
				px = _coveragePixel(c, coverage);

			addRun(x, x + 1, -1);
		};


		const int nSpans = m_nWarpSpans;

		for (int i = 0; i < nSpans; i++)
		{
			const WarpSpan& span = m_warpSpans[i];

			int beg = std::max(span.x, xBeg);
			int end = std::min(span.x + span.w, xEnd);
			int length = end - beg;

			if (length <= 0)
				continue;

			const int kind = span.kind;

			if (kind == c_warpOutside)
				continue;

			if (kind >= 0 && (w.pEdgemap || w.pRastermap))
			{
				if (w.pColors[kind].bSkip)
					continue;

				if (!w.pColors[kind].bTinted)
				{
					addRun(beg, end, kind);
					continue;
				}
			}

			// Positions and derivatives at the first pixel and steps along the row.

			int64_t pos[2], step[2], dx[2], dy[2];
			const int64_t* dxStep = span.dxStep;
			const int64_t* dyStep = span.dyStep;

			const int skipped = beg - span.x;

			for (int a = 0; a < 2; a++)
			{
				step[a] = span.step[a];
				if (skipped == 0)
				{
					pos[a] = span.pos[a];
					dx[a] = span.dx[a];
					dy[a] = span.dy[a];
				}
				else
				{
					pos[a] = span.pos[a] + span.step[a] * skipped;
					dx[a] = span.dx[a] + span.dxStep[a] * skipped;
					dy[a] = span.dy[a] + span.dyStep[a] * skipped;
				}
			}

			if (kind >= 0)
			{
				// Fully covered, colors for each pixel.

				Color* pColors = _warpBuffer(c_maxSegments, length);

				if (w.pEdgemap || w.pRastermap)
					_warpTintSpan(_warpColorTint(kind), pos[0], pos[1], step[0], step[1], length, pColors);
				else if (w.pDirectOp)
				{
					// Straight onto the canvas, except pixels needing reads kept inside the source.

					if ((int)m_warpDrawn.size() < length)
						m_warpDrawn.resize(length);

					uint8_t* pDrawn = m_warpDrawn.data();

					if (!_warpReadSpan(pos[0], pos[1], step[0], step[1], length, pColors, nullptr,
									   pOrigin + y * pitch + beg * m_canvasPixelBytes, { beg, y }, pDrawn))
					{
						for (int k = 0; k < length; k++)
						{
							if (!pDrawn[k])
								addColoredPixel(beg + k, pColors[k]);
						}
					}
					continue;
				}
				else
					_warpReadSpan(pos[0], pos[1], step[0], step[1], length, pColors, nullptr);

				for (int k = 0; k < length; k++)
					addColoredPixel(beg + k, pColors[k]);

				continue;
			}

			// Mixed span, coverage for each pixel.

			if (w.pRastermap)
			{
				// Mixed span of a rastermap. Colors that have a Tint are generated for the span when
				// first needed, for as many colors as there are buffers, and pixel by pixel beyond.

				int slotColor[c_maxSegments];
				int nSlots = 0;

				auto tinted = [&](int color, int k) -> Color
				{
					for (int i = 0; i < nSlots; i++)
					{
						if (slotColor[i] == color)
							return m_warpBuffers[i][k];
					}

					if (nSlots < c_maxSegments)
					{
						_warpTintSpan(_warpColorTint(color), pos[0], pos[1], step[0], step[1], length, _warpBuffer(nSlots, length));
						slotColor[nSlots] = color;
						return m_warpBuffers[nSlots++][k];
					}

					Color c;
					_warpTintSpan(_warpColorTint(color), pos[0] + step[0] * k, pos[1] + step[1] * k, 0, 0, 1, &c);
					return c;
				};

				int* pCoverage = m_warpMapCoverage.data();
				const int* pTouched = m_warpMapTouched.data();

				int64_t sx = pos[0], sy = pos[1], ax = dx[0], ay = dx[1], bx = dy[0], by = dy[1];

				for (int k = 0; k < length; k++, sx += step[0], sy += step[1], ax += dxStep[0], ay += dxStep[1], bx += dyStep[0], by += dyStep[1])
				{
					int64_t gax = std::clamp(ax, -c_maxGradient, c_maxGradient);
					int64_t gay = std::clamp(ay, -c_maxGradient, c_maxGradient);
					int64_t gbx = std::clamp(bx, -c_maxGradient, c_maxGradient);
					int64_t gby = std::clamp(by, -c_maxGradient, c_maxGradient);

					int solidColor;
					int total = _warpRastermapCoverage(wrap(sx, w.period[0]), wrap(sy, w.period[1]), gax, gbx, gay, gby, solidColor);

					// The colors of the pixel, which have their coverage taken back as they are used.

					const int* pList = pTouched;
					int nList = m_nWarpMapTouched;
					m_nWarpMapTouched = 0;

					int fade = 4096;

					if (span.bFade && total > 0)
					{
						// Coverage of the vertices scales the parts of the colors.

						fade = int(std::clamp((span.fade + span.fadeStep * (beg - span.x + k)) >> 16, int64_t(0), int64_t(4096)));
						total = (total * fade) >> 12;
					}

					if (total == 0)
					{
						for (int i = 0; i < nList; i++)
							pCoverage[pList[i]] = 0;
						continue;
					}

					if (solidColor >= 0)
					{
						// Whole pixel in one color, drawn as part of a run if flat.

						if (w.pColors[solidColor].bSkip)
							continue;

						if (fade == 4096)
						{
							if (!w.pColors[solidColor].bTinted)
								addRun(beg + k, beg + k + 1, solidColor);
							else
								addColoredPixel(beg + k, tinted(solidColor, k));
							continue;
						}

						pCoverage[solidColor] = 4096;
						pList = &solidColor;
						nList = 1;
					}

					int sumB = 0, sumG = 0, sumR = 0, sumA = 0;
					int x = beg + k;

					for (int i = 0; i < nList; i++)
					{
						const int index = pList[i];
						const WarpColor& color = w.pColors[index];

						int cov = (pCoverage[index] * fade) >> 12;
						pCoverage[index] = 0;

						if (cov == 0 || color.bSkip)
							continue;

						if (w.bOpaquePaint)
						{
							// Each color by its own result, see _beginWarp(). Device tint included here.

							Color c = color.bTinted ? tinted(index, k) : color.flat;
							c = pDevice ? c * pDevice[x] : c * deviceFlat;

							int a = _warpOpaqueAlpha(c.a);

							sumB += ((c.b * a) >> 12) * cov;
							sumG += ((c.g * a) >> 12) * cov;
							sumR += ((c.r * a) >> 12) * cov;
							sumA += a * cov;
						}
						else if (color.bTinted)
						{
							Color c = tinted(index, k);
							if (!pDevice)
								c = c * deviceFlat;

							sumB += ((c.b * c.a) >> 12) * cov;
							sumG += ((c.g * c.a) >> 12) * cov;
							sumR += ((c.r * c.a) >> 12) * cov;
							sumA += c.a * cov;
						}
						else
						{
							const int16_t* pMix = color.mix;

							sumB += pMix[0] * cov;
							sumG += pMix[1] * cov;
							sumR += pMix[2] * cov;
							sumA += pMix[3] * cov;
						}
					}

					CoveragePixel& px = pPixels[nPixels++];

					if (pDevice && !w.bOpaquePaint)
					{
						const Color& t = pDevice[x];
						int ta = t.a;

						px.b = int16_t((int64_t(sumB >> 12) * ((t.b * ta) >> 12)) >> 12);
						px.g = int16_t((int64_t(sumG >> 12) * ((t.g * ta) >> 12)) >> 12);
						px.r = int16_t((int64_t(sumR >> 12) * ((t.r * ta) >> 12)) >> 12);
						px.a = int16_t(((sumA >> 12) * ta) >> 12);
					}
					else
					{
						px.b = int16_t(sumB >> 12);
						px.g = int16_t(sumG >> 12);
						px.r = int16_t(sumR >> 12);
						px.a = int16_t(sumA >> 12);
					}

					px.coverage = w.bOpaquePaint ? px.a : int16_t(total);
					addRun(x, x + 1, -1);
				}

				continue;
			}

			if (!w.pEdgemap)
			{
				// Coverage first, then the source for covered pixels.

				if ((int)m_warpCoverage.size() < length)
					m_warpCoverage.resize(length);

				int* pCoverage = m_warpCoverage.data();
				bool bAny = false;

				// Pixels known to be fully covered, worked out for the row rather than pixel by pixel.

				int insideBeg, insideEnd;
				_warpInsideRange(span, pos, length, insideBeg, insideEnd);

				int64_t sx = pos[0], sy = pos[1], ax = dx[0], ay = dx[1], bx = dy[0], by = dy[1];

				for (int k = 0; k < length; k++, sx += step[0], sy += step[1], ax += dxStep[0], ay += dxStep[1], bx += dyStep[0], by += dyStep[1])
				{
					if (k >= insideBeg && k < insideEnd)
					{
						pCoverage[k] = 4096;
						bAny = true;
						continue;
					}

					int64_t gax = std::clamp(ax, -c_maxGradient, c_maxGradient);
					int64_t gay = std::clamp(ay, -c_maxGradient, c_maxGradient);
					int64_t gbx = std::clamp(bx, -c_maxGradient, c_maxGradient);
					int64_t gby = std::clamp(by, -c_maxGradient, c_maxGradient);

					int covX = _warpAxisCoverage(0, wrap(sx, w.period[0]), gax, gbx);
					int cov = covX > 0 ? (covX * _warpAxisCoverage(1, wrap(sy, w.period[1]), gay, gby)) >> 12 : 0;

					pCoverage[k] = cov;
					bAny |= (cov > 0);
				}

				if (span.bFade)
				{
					bAny = false;
					int64_t fade = span.fade + span.fadeStep * (beg - span.x);
					for (int k = 0; k < length; k++, fade += span.fadeStep)
					{
						int f = int(std::clamp(fade >> 16, int64_t(0), int64_t(4096)));
						pCoverage[k] = (pCoverage[k] * f) >> 12;
						bAny |= (pCoverage[k] > 0);
					}
				}

				if (!bAny)
					continue;

				Color* pColors = _warpBuffer(c_maxSegments, length);

				// Runs of fully covered pixels go straight onto the canvas as for solid spans, when the
				// blit allows it, which long spans with the border of the source in them need to be fast.
				// Pixels drawn are left out of the rest.

				if (w.pDirectOp)
				{
					if ((int)m_warpDrawn.size() < length)
						m_warpDrawn.resize(length);

					uint8_t* pDrawn = m_warpDrawn.data();

					for (int k = 0; k < length; )
					{
						if (pCoverage[k] < 4096)
						{
							k++;
							continue;
						}

						int runEnd = k + 1;
						while (runEnd < length && pCoverage[runEnd] == 4096)
							runEnd++;

						bool bAllDrawn = _warpReadSpan(pos[0] + step[0] * k, pos[1] + step[1] * k, step[0], step[1], runEnd - k, pColors + k, nullptr,
													   pOrigin + y * pitch + (beg + k) * m_canvasPixelBytes, { beg + k, y }, pDrawn + k);

						for (int j = k; j < runEnd; j++)
						{
							if (bAllDrawn || pDrawn[j])
								pCoverage[j] = 0;
						}

						k = runEnd;
					}

					// The rest, in runs of pixels still covered.

					for (int k = 0; k < length; )
					{
						if (pCoverage[k] == 0)
						{
							k++;
							continue;
						}

						int runEnd = k + 1;
						while (runEnd < length && pCoverage[runEnd] != 0)
							runEnd++;

						_warpReadSpan(pos[0] + step[0] * k, pos[1] + step[1] * k, step[0], step[1], runEnd - k, pColors + k, pCoverage + k);
						k = runEnd;
					}
				}
				else
					_warpReadSpan(pos[0], pos[1], step[0], step[1], length, pColors, pCoverage);

				for (int k = 0; k < length; k++)
				{
					int cov = pCoverage[k];
					if (cov == 0)
						continue;

					addColoredPixel(beg + k, pColors[k], cov);
				}
				continue;
			}

			// Mixed span of an edgemap. Colors of tinted segments are generated for the span when first needed.

			bool bGenerated[c_maxSegments] = {};
			const int nSegments = w.nSegments;

			int64_t sx = pos[0], sy = pos[1], ax = dx[0], ay = dx[1], bx = dy[0], by = dy[1];

			for (int k = 0; k < length; k++, sx += step[0], sy += step[1], ax += dxStep[0], ay += dxStep[1], bx += dyStep[0], by += dyStep[1])
			{
				int coverage[c_maxSegments];

				int64_t gax = std::clamp(ax, -c_maxGradient, c_maxGradient);
				int64_t gay = std::clamp(ay, -c_maxGradient, c_maxGradient);
				int64_t gbx = std::clamp(bx, -c_maxGradient, c_maxGradient);
				int64_t gby = std::clamp(by, -c_maxGradient, c_maxGradient);

				int solidSegment;
				int total = _warpEdgemapCoverage(wrap(sx, w.period[0]), wrap(sy, w.period[1]), gax, gbx, gay, gby, coverage, solidSegment);
				if (total == 0)
					continue;

				if (span.bFade)
				{
					// Coverage of the vertices scales the parts of the segments.

					int f = int(std::clamp((span.fade + span.fadeStep * (beg - span.x + k)) >> 16, int64_t(0), int64_t(4096)));
					if (f == 0)
						continue;

					if (f < 4096)
					{
						if (solidSegment >= 0)
						{
							for (int seg = 0; seg < nSegments; seg++)
								coverage[seg] = 0;
							coverage[solidSegment] = 4096;
							solidSegment = -1;
						}

						for (int seg = 0; seg < nSegments; seg++)
							coverage[seg] = (coverage[seg] * f) >> 12;
						total = (total * f) >> 12;
						if (total == 0)
							continue;
					}
				}

				if (solidSegment >= 0)
				{
					// Whole pixel in one segment, drawn as part of a run if flat.

					if (w.pColors[solidSegment].bSkip)
						continue;

					if (!w.pColors[solidSegment].bTinted)
					{
						addRun(beg + k, beg + k + 1, solidSegment);
						continue;
					}

					if (!bGenerated[solidSegment])
					{
						_warpTintSpan(w.pEdgemap->m_segmentTints[solidSegment], pos[0], pos[1], step[0], step[1], length, _warpBuffer(solidSegment, length));
						bGenerated[solidSegment] = true;
					}

					addColoredPixel(beg + k, m_warpBuffers[solidSegment][k]);
					continue;
				}

				int sumB = 0, sumG = 0, sumR = 0, sumA = 0;
				int x = beg + k;

				for (int seg = 0; seg < nSegments; seg++)
				{
					int cov = coverage[seg];
					if (cov == 0 || w.pColors[seg].bSkip)
						continue;

					if (w.pColors[seg].bTinted && !bGenerated[seg])
					{
						_warpTintSpan(w.pEdgemap->m_segmentTints[seg], pos[0], pos[1], step[0], step[1], length, _warpBuffer(seg, length));
						bGenerated[seg] = true;
					}

					if (w.bOpaquePaint)
					{
						// Each segment by its own result, see _beginWarp(). Device tint included here.

						Color c = w.pColors[seg].bTinted ? m_warpBuffers[seg][k] : w.pColors[seg].flat;
						c = pDevice ? c * pDevice[x] : c * deviceFlat;

						int a = _warpOpaqueAlpha(c.a);

						sumB += ((c.b * a) >> 12) * cov;
						sumG += ((c.g * a) >> 12) * cov;
						sumR += ((c.r * a) >> 12) * cov;
						sumA += a * cov;
					}
					else if (w.pColors[seg].bTinted)
					{
						Color c = m_warpBuffers[seg][k];
						if (!pDevice)
							c = c * deviceFlat;

						sumB += ((c.b * c.a) >> 12) * cov;
						sumG += ((c.g * c.a) >> 12) * cov;
						sumR += ((c.r * c.a) >> 12) * cov;
						sumA += c.a * cov;
					}
					else
					{
						const int16_t* pMix = w.pColors[seg].mix;

						sumB += pMix[0] * cov;
						sumG += pMix[1] * cov;
						sumR += pMix[2] * cov;
						sumA += pMix[3] * cov;
					}
				}

				CoveragePixel& px = pPixels[nPixels++];

				if (pDevice && !w.bOpaquePaint)
				{
					const Color& t = pDevice[x];
					int ta = t.a;

					px.b = int16_t((int64_t(sumB >> 12) * ((t.b * ta) >> 12)) >> 12);
					px.g = int16_t((int64_t(sumG >> 12) * ((t.g * ta) >> 12)) >> 12);
					px.r = int16_t((int64_t(sumR >> 12) * ((t.r * ta) >> 12)) >> 12);
					px.a = int16_t(((sumA >> 12) * ta) >> 12);
				}
				else
				{
					px.b = int16_t(sumB >> 12);
					px.g = int16_t(sumG >> 12);
					px.r = int16_t(sumR >> 12);
					px.a = int16_t(sumA >> 12);
				}

				px.coverage = w.bOpaquePaint ? px.a : int16_t(total);
				addRun(x, x + 1, -1);
			}
		}

		if (nRuns > 0)
			_drawShapeRuns(pOrigin, pitch, y, y + 1, nRuns, pRuns, pPixels, prefetchRow);
	}

	//____ _warpAxisCoverage() __________________________________________________
	/*
		Part of a pixel (0 -> 4096) that is inside the source along one axis, where s is the position
		(wrapped into the period) at the center of the pixel and gx, gy its derivatives along x and y
		of the canvas. On periodic axes the copies of the source in the periods next to it count too.
	*/

	int SoftBackend::_warpAxisCoverage(int axis, int64_t s, int64_t gx, int64_t gy) const
	{
		const WarpSetup& w = m_warp;

		if (w.bAlwaysInside[axis])
			return 4096;

		const int64_t extent = (abs64(gx) + abs64(gy)) / 2 + 1;
		const int64_t inside = w.inside[axis];
		const int64_t period = w.period[axis];

		if (s - extent >= 0 && s + extent <= inside)
			return 4096;

		if (period == 0)
		{
			if (s + extent <= 0 || s - extent >= inside)
				return 0;

			return halfPlaneCoverage(s, gx, gy) - halfPlaneCoverage(s - inside, gx, gy);
		}

		int coverage = 0;

		for (int k = -1; k <= 1; k++)
		{
			int64_t lo = k * period;

			if (s + extent <= lo || s - extent >= lo + inside)
				continue;

			coverage += halfPlaneCoverage(s - lo, gx, gy) - halfPlaneCoverage(s - lo - inside, gx, gy);
		}

		return std::min(coverage, 4096);
	}

	//____ _warpInsideRange() ___________________________________________________
	/*
		Range of pixels insideBeg -> insideEnd of a span along a row, starting at position pos and
		length pixels long, that are fully inside the source, which _warpAxisCoverage() would give
		4096 for. Positions are pos + step * k for pixel k, so per axis that is a range of k, found
		with the largest extent of a pixel over the span, which makes it at most as large as pixel by
		pixel. A periodic axis with a gap between copies isn't worked out, its range is empty.
	*/

	void SoftBackend::_warpInsideRange(const WarpSpan& span, const int64_t* pos, int length, int& insideBeg, int& insideEnd) const
	{
		const WarpSetup& w = m_warp;

		insideBeg = 0;
		insideEnd = length;

		for (int a = 0; a < 2 && insideBeg < insideEnd; a++)
		{
			if (w.bAlwaysInside[a])
				continue;

			if (w.period[a] > 0)
			{
				insideEnd = 0;
				return;
			}

			// Largest derivatives over the whole span, which covers the part of it drawn.

			int64_t dxEnd = span.dx[a] + span.dxStep[a] * (span.w - 1);
			int64_t dyEnd = span.dy[a] + span.dyStep[a] * (span.w - 1);
			int64_t extent = (std::max(abs64(span.dx[a]), abs64(dxEnd)) + std::max(abs64(span.dy[a]), abs64(dyEnd))) / 2 + 1;

			int64_t step = span.step[a];
			int64_t lo = extent - pos[a];							// step * k >= lo
			int64_t hi = w.inside[a] - extent - pos[a];				// step * k <= hi

			int64_t beg, end;

			if (step > 0)
			{
				beg = ceilDiv(lo, step);
				end = floorDiv(hi, step) + 1;
			}
			else if (step < 0)
			{
				beg = ceilDiv(-hi, -step);
				end = floorDiv(-lo, -step) + 1;
			}
			else
			{
				beg = 0;
				end = (lo <= 0 && hi >= 0) ? length : 0;
			}

			insideBeg = int(std::clamp(beg, int64_t(insideBeg), int64_t(length)));
			insideEnd = int(std::clamp(end, int64_t(0), int64_t(insideEnd)));
		}

		if (insideEnd < insideBeg)
			insideEnd = insideBeg;
	}

	//____ _warpEdgemapCoverage() _______________________________________________
	/*
		Coverage of each segment of the edgemap for a pixel whose center is at sx, sy (wrapped into the
		periods), with derivatives ax, ay along x and bx, by along y of the canvas. Returns the total.

		Each edge is linear across a column of the edgemap, so at the pixel the border of the area below
		it is sy - edge(sx) = 0, with derivatives from those of the position and the slope of the edge.
		The areas below the top of the source, each edge and the bottom of the source are measured, kept
		decreasing as edges are pushed down to the edges above them, and their differences give the
		coverage of the segments. That is then scaled by the coverage along x.
	*/

	int SoftBackend::_warpEdgemapCoverage(int64_t sx, int64_t sy, int64_t ax, int64_t bx, int64_t ay, int64_t by, int* pCoverage, int& solidSegment) const
	{
		const WarpSetup& w = m_warp;
		const int nSegments = w.nSegments;

		const SoftEdgemap* pEdgemap = w.pEdgemap;
		const int nEdges = nSegments - 1;
		const int samplePitch = pEdgemap->m_nbSegments - 1;

		solidSegment = -1;

		// Edges are linear across the column at the center of the pixel, extended past the first
		// and last columns for pixels at the left and right borders. A center in the gap between
		// copies on a periodic axis takes the edges of the nearest copy.

		if (sx >= w.inside[0] && w.period[0] > 0 && sx - w.inside[0] > w.period[0] - sx)
			sx -= w.period[0];

		int column = int(std::clamp(sx >> 16, int64_t(0), int64_t(pEdgemap->m_size.w - 1)));
		int64_t frac = sx - (int64_t(column) << 16);

		const spx* pLeft = pEdgemap->m_pSamples + column * samplePitch;
		const spx* pRight = pLeft + samplePitch;

		const int64_t extent = (abs64(ay) + abs64(by)) / 2 + 1;
		const int64_t inside = w.inside[1];
		const int64_t period = w.period[1];

		// Quick check for the common case of a pixel that is all in one segment: inside the source
		// and each edge passing above or below all of it, which is when the distance to the edge is
		// more than half the extent of the pixel along y, extended by the slope of the edge times the
		// extent along x. Same as the full calculation below would give, only faster.

		const int64_t extentX = (abs64(ax) + abs64(bx)) / 2 + 1;

		if ((w.bAlwaysInside[0] || (sx - extentX >= 0 && sx + extentX <= w.inside[0])) && sy - extent >= 0 && sy + extent <= inside)
		{
			int e = 0;

			for (; e < nEdges; e++)
			{
				int64_t diff = int64_t(pRight[e]) - pLeft[e];
				int64_t f = sy - (int64_t(pLeft[e]) << 10) - ((diff * frac) >> 6);
				int64_t margin = extent + ((abs64(diff << 10) * extentX) >> 16);

				if (f >= margin)
					continue;					// Below the edge.

				if (f <= -margin)
					break;						// Above the edge, so in the segment above it.

				e = -1;							// Edge crosses the pixel.
				break;
			}

			if (e >= 0)
			{
				solidSegment = e;
				return 4096;
			}
		}

		for (int seg = 0; seg < nSegments; seg++)
			pCoverage[seg] = 0;

		int covX = _warpAxisCoverage(0, sx, ax, bx);
		if (covX == 0)
			return 0;

		int kBeg = period > 0 ? -1 : 0;
		int kEnd = period > 0 ? 1 : 0;

		for (int k = kBeg; k <= kEnd; k++)
		{
			int64_t s = sy - k * period;

			if (s + extent <= 0 || s - extent >= inside)
				continue;

			int above = halfPlaneCoverage(s, ay, by);

			for (int e = 0; e < nEdges; e++)
			{
				int64_t diff = int64_t(pRight[e]) - pLeft[e];
				int64_t edge = (int64_t(pLeft[e]) << 10) + ((diff * frac) >> 6);
				int64_t slope = diff << 10;

				int64_t gx = ay - ((slope * ax) >> 16);
				int64_t gy = by - ((slope * bx) >> 16);

				int below = std::min(above, halfPlaneCoverage(s - edge, gx, gy));
				pCoverage[e] += above - below;
				above = below;
			}

			int below = std::min(above, halfPlaneCoverage(s - inside, ay, by));
			pCoverage[nEdges] += above - below;
		}

		int total = 0;

		for (int seg = 0; seg < nSegments; seg++)
		{
			int cov = (pCoverage[seg] * covX) >> 12;
			pCoverage[seg] = cov;
			total += cov;
		}

		return std::min(total, 4096);
	}

	//____ _warpTintSpan() ______________________________________________________
	// Colors of a segment tint for positions (x,y), (x+dx, y+dy) ... in pixels of the source, wrapped into the periods
	// with a center in the gap between copies in the nearest one (see WarpSetup::colorLow).

	void SoftBackend::_warpTintSpan(const SoftTint& tint, int64_t x, int64_t y, int64_t dx, int64_t dy, int length, Color* pOutput)
	{
		if (tint.isFlat())
		{
			Color c = tint.flatColor();
			for (int i = 0; i < length; i++)
				pOutput[i] = c;
			return;
		}

		if (m_warp.pRastermap)
		{
			// The Tint is over the rastermap as it is, not as flipped.

			const WarpSetup& w = m_warp;
			const int* f = w.mapFlip;

			forWrappedSpans(w.period, w.colorLow, x, y, dx, dy, length, [&](int begin, int n, int64_t px, int64_t py)
			{
				tint.generateSpan(w.mapCorner[0] + px * f[0] + py * f[2], w.mapCorner[1] + px * f[1] + py * f[3],
								  dx * f[0] + dy * f[2], dx * f[1] + dy * f[3], n, pOutput + begin);
			});
			return;
		}

		forWrappedSpans(m_warp.period, m_warp.colorLow, x, y, dx, dy, length, [&](int begin, int n, int64_t px, int64_t py)
		{
			tint.generateSpan(px, py, dx, dy, n, pOutput + begin);
		});
	}

	//____ _warpColorTint() _____________________________________________________
	// The Tint of a segment of the edgemap, or of a color of the rastermap that has one.

	const SoftTint& SoftBackend::_warpColorTint(int index) const
	{
		const WarpSetup& w = m_warp;

		return w.pEdgemap ? w.pEdgemap->m_segmentTints[index] : w.pRastermap->m_softTints[index - 1];
	}

	//____ _warpReadSpan() ______________________________________________________
	/*
		Reads the blit source for positions (x,y), (x+dx, y+dy) ... in pixels of the source rectangle,
		wrapped into the periods with a center in the gap between copies in the nearest one (see
		WarpSetup::colorLow). A non-tiling surface is read as if the edge pixels of the source
		rectangle continued outside it, which the kernels can't do, so positions outside are clamped
		and read one by one. If pCoverage is set, pixels without coverage are not read.

		If pDirect is set (the first pixel of the span on the canvas, at directPos), pixels that the
		kernel reads as they are are drawn straight onto the canvas by WarpSetup::pDirectOp instead,
		marked 1 in pDrawn and the others 0, unless all are drawn, which is returned. Only for spans
		all covered.
	*/

	bool SoftBackend::_warpReadSpan(int64_t x, int64_t y, int64_t dx, int64_t dy, int length, Color* pOutput, const int* pCoverage,
									uint8_t* pDirect, CoordI directPos, uint8_t* pDrawn)
	{
		const WarpSetup& w = m_warp;
		const SoftSurface* pSource = m_pBlitSource;

		const int64_t half = w.bBilinear ? c_one / 2 : 0;		// Bilinear kernels take positions relative to pixel centers.

		binalInt matrix[2][2] = { { binalInt(toBinal(dx)), binalInt(toBinal(dy)) }, { 0, 0 } };

		bool bAllDrawn = pDirect != nullptr;

		forWrappedSpans(w.period, w.colorLow, x, y, dx, dy, length, [&](int begin, int n, int64_t px, int64_t py)
		{
			int64_t sx = w.sourcePos[0] + px - half;
			int64_t sy = w.sourcePos[1] + py - half;

			auto read = [&](int beg, int count, int64_t posX, int64_t posY)
			{
				BinalCoord pos = { binalInt(toBinal(posX)), binalInt(toBinal(posY)) };
				w.pReadOp(pSource, pos, matrix, (uint8_t*)(pOutput + begin + beg), 8, 0, 1, count, m_colTrans, { 0,0 });
			};

			// Draws straight onto the canvas if pDirect is set, otherwise reads.

			auto draw = [&](int beg, int count, int64_t posX, int64_t posY)
			{
				if (!pDirect)
				{
					read(beg, count, posX, posY);
					return;
				}

				int i = begin + beg;
				BinalCoord pos = { binalInt(toBinal(posX)), binalInt(toBinal(posY)) };
				w.pDirectOp(pSource, pos, matrix, pDirect + i * m_canvasPixelBytes, m_canvasPixelBytes, 0, 1, count, m_colTrans, { directPos.x + i, directPos.y });
				std::memset(pDrawn + i, 1, count);
			};

			if (w.bTileRead)
			{
				// Kernel wraps around the surface.

				const int64_t periodX = int64_t(pSource->pixelSize().w) * c_one;
				const int64_t periodY = int64_t(pSource->pixelSize().h) * c_one;

				sx %= periodX;
				sy %= periodY;

				draw(0, n, sx < 0 ? sx + periodX : sx, sy < 0 ? sy + periodY : sy);
				return;
			}

			// Positions the kernel can read as they are, see WarpSetup::readMin. A bilinear kernel
			// doesn't read the neighbor of a pixel it is exactly on.

			const int64_t minX = w.readMin[0], maxX = w.readMax[0];
			const int64_t minY = w.readMin[1], maxY = w.readMax[1];

			int begX, endX, begY, endY;
			linearRange(sx, dx, minX, maxX, n, begX, endX);
			linearRange(sy, dy, minY, maxY, n, begY, endY);

			int innerBeg = std::max(begX, begY);
			int innerEnd = std::min(endX, endY);

			if (innerBeg < innerEnd)
				draw(innerBeg, innerEnd - innerBeg, sx + dx * innerBeg, sy + dy * innerBeg);
			else
				innerBeg = innerEnd = n;

			for (int i = 0; i < n; i++)
			{
				if (i == innerBeg)
				{
					i = innerEnd - 1;
					continue;
				}

				if (pCoverage && pCoverage[begin + i] == 0)
					continue;

				if (pDirect)
				{
					pDrawn[begin + i] = 0;
					bAllDrawn = false;
				}

				read(i, 1, std::clamp(sx + dx * i, minX, maxX), std::clamp(sy + dy * i, minY, maxY));
			}
		});

		return bAllDrawn;
	}

	//____ _warpOpaqueAlpha() __________________________________________________
	// Weight of a color of alpha a in a pixel painted on a canvas without alpha, see _beginWarp().

	int SoftBackend::_warpOpaqueAlpha(int a) const
	{
		const int m = m_warp.opaqueMorph;

		if (m >= 4096)
			return 4096;
		if (m <= 0 || a <= 0)
			return 0;

		// am * 4096 / den, divided by 16 above and below to fit a 32 bit division. den is at least
		// 4096 here, so den / 16 keeps plenty of precision.

		uint32_t am = uint32_t(a) * uint32_t(m);
		uint32_t den = uint32_t(4096 - m) * 4096 + am;

		return int((am << 8) / (den >> 4));
	}

	//____ _warpBuffer() ________________________________________________________

	Color* SoftBackend::_warpBuffer(int index, int length)
	{
		auto& buffer = m_warpBuffers[index];
		if ((int)buffer.size() < length)
			buffer.resize(length);
		return buffer.data();
	}

} // namespace wax
