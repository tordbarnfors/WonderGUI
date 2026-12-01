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
#include <cfloat>
#include <cmath>
#include <wax_softbackend.h>
#include <wax_softsurfacefactory.h>
#include <wax_softedgemapfactory.h>
#include <wax_softrastermapfactory.h>
#include <wax_softrastermap.h>
#include <wax_softedgemap.h>
#include <wax_softwarpmapfactory.h>
#include <wax_softwarpmap.h>
#include <algorithm>
#include <wax_base.h>
#include <cstring>
#include <climits>

// Prefetches memory about to be written, nothing where not supported. Keep it in code doing
// more than prefetching, compilers may drop calls to functions that don't.

#if defined(__GNUC__) || defined(__clang__)
#	define WAX_PREFETCH_FOR_WRITE(p)	__builtin_prefetch((p), 1)
#elif defined(_MSC_VER) && (defined(_M_X64) || defined(_M_IX86))
#	include <xmmintrin.h>
#	define WAX_PREFETCH_FOR_WRITE(p)	_mm_prefetch((const char*)(p), _MM_HINT_T0)
#else
#	define WAX_PREFETCH_FOR_WRITE(p)	((void)0)
#endif


using namespace std;

namespace wax
{
	const TypeInfo SoftBackend::TYPEINFO = { "SoftBackend", &Backend::TYPEINFO };

	int		SoftBackend::s_lineThicknessTable[17];

	alignas(kCacheLineSize) int SoftBackend::s_mulTab[256];

	alignas(kCacheLineSize) int16_t SoftBackend::s_limit4096Tab[4097 * 3];
	alignas(kCacheLineSize) uint32_t SoftBackend::s_reciprocalTab[4097];
	alignas(kCacheLineSize) uint8_t SoftBackend::s_round_channel_5[256];
	alignas(kCacheLineSize) uint8_t SoftBackend::s_round_channel_6[256];

	bool SoftBackend::s_bTablesInitialized = false;


	alignas(kCacheLineSize) const int16_t SoftBackend::s_channel_5_linear[32] = { 4096 * 0 / 31, 4096 * 1 / 31, 4096 * 2 / 31, 4096 * 3 / 31, 4096 * 4 / 31, 4096 * 5 / 31, 4096 * 6 / 31, 4096 * 7 / 31, 4096 * 8 / 31, 4096 * 9 / 31, 4096 * 10 / 31, 4096 * 11 / 31, 4096 * 12 / 31, 4096 * 13 / 31, 4096 * 14 / 31, 4096 * 15 / 31,
											4096 * 16 / 31, 4096 * 17 / 31, 4096 * 18 / 31, 4096 * 19 / 31, 4096 * 20 / 31, 4096 * 21 / 31, 4096 * 22 / 31, 4096 * 23 / 31, 4096 * 24 / 31, 4096 * 25 / 31, 4096 * 26 / 31, 4096 * 27 / 31, 4096 * 28 / 31, 4096 * 29 / 31, 4096 * 30 / 31, 4096 * 31 / 31 };

	alignas(kCacheLineSize) const int16_t SoftBackend::s_channel_6_linear[64] = { 4096 * 0 / 63, 4096 * 1 / 63, 4096 * 2 / 63, 4096 * 3 / 63, 4096 * 4 / 63, 4096 * 5 / 63, 4096 * 6 / 63, 4096 * 7 / 63, 4096 * 8 / 63, 4096 * 9 / 63, 4096 * 10 / 63, 4096 * 11 / 63, 4096 * 12 / 63, 4096 * 13 / 63, 4096 * 14 / 63, 4096 * 15 / 63,
											4096 * 16 / 63, 4096 * 17 / 63, 4096 * 18 / 63, 4096 * 19 / 63, 4096 * 20 / 63, 4096 * 21 / 63, 4096 * 22 / 63, 4096 * 23 / 63, 4096 * 24 / 63, 4096 * 25 / 63, 4096 * 26 / 63, 4096 * 27 / 63, 4096 * 28 / 63, 4096 * 29 / 63, 4096 * 30 / 63, 4096 * 31 / 63,
											4096 * 32 / 63, 4096 * 33 / 63, 4096 * 34 / 63, 4096 * 35 / 63, 4096 * 36 / 63, 4096 * 37 / 63, 4096 * 38 / 63, 4096 * 39 / 63, 4096 * 40 / 63, 4096 * 41 / 63, 4096 * 42 / 63, 4096 * 43 / 63, 4096 * 44 / 63, 4096 * 45 / 63, 4096 * 46 / 63, 4096 * 47 / 63,
											4096 * 48 / 63, 4096 * 49 / 63, 4096 * 50 / 63, 4096 * 51 / 63, 4096 * 52 / 63, 4096 * 53 / 63, 4096 * 54 / 63, 4096 * 55 / 63, 4096 * 56 / 63, 4096 * 57 / 63, 4096 * 58 / 63, 4096 * 59 / 63, 4096 * 60 / 63, 4096 * 61 / 63, 4096 * 62 / 63, 4096 * 63 / 63 };

	alignas(kCacheLineSize) const int16_t SoftBackend::s_channel_5_sRGB[32] = { 0, 10, 22, 39, 62, 91, 128, 171, 222, 281, 348, 423, 508, 601, 704, 817,
														939, 1071, 1214, 1367, 1531, 1706, 1892, 2089, 2298, 2518, 2751, 2995, 3251, 3520, 3802, 4096 };

	alignas(kCacheLineSize) const int16_t SoftBackend::s_channel_6_sRGB[64] = { 0, 5, 10, 15, 22, 29, 38, 48, 60, 74, 89, 105, 124, 144, 166, 189,
														215, 242, 272, 303, 337, 372, 410, 449, 491, 535, 581, 630, 681, 734, 789, 847,
														907, 970, 1035, 1102, 1172, 1245, 1320, 1398, 1478, 1561, 1647, 1735, 1826, 1919, 2016, 2115,
														2217, 2322, 2429, 2540, 2653, 2770, 2889, 3011, 3136, 3264, 3395, 3529, 3666, 3806, 3950, 4096 };


	alignas(kCacheLineSize) const uint8_t SoftBackend::s_fast8_channel_5[32] = { 0x00, 0x08, 0x10, 0x18, 0x20, 0x29, 0x31, 0x39, 0x41, 0x4a, 0x52, 0x5a, 0x62, 0x6a, 0x73, 0x7b,
											0x83, 0x8b, 0x94, 0x9c, 0xa4, 0xac, 0xb4, 0xbd, 0xc5, 0xcd, 0xd5, 0xde, 0xe6, 0xee, 0xf6, 0xff };

	alignas(kCacheLineSize) const uint8_t SoftBackend::s_fast8_channel_6[64] = { 0x00, 0x04, 0x08, 0x0c, 0x10, 0x14, 0x18, 0x1c, 0x20, 0x24, 0x28, 0x2c, 0x30, 0x34, 0x38, 0x3c,
											0x40, 0x44, 0x48, 0x4c, 0x50, 0x55, 0x59, 0x5d, 0x61, 0x65, 0x69, 0x6d, 0x71, 0x75, 0x79, 0x7d,
											0x81, 0x85, 0x89, 0x8d, 0x91, 0x95, 0x99, 0x9d, 0xa1, 0xa5, 0xaa, 0xae, 0xb2, 0xb6, 0xba, 0xbe,
											0xc2, 0xc6, 0xca, 0xce, 0xd2, 0xd6, 0xda, 0xde, 0xe2, 0xe6, 0xea, 0xee, 0xf2, 0xf6, 0xfa, 0xff };




	//____ create() _____________________________________________

	SoftBackend_p SoftBackend::create()
	{
		return SoftBackend_p(new SoftBackend());
	}

	SoftBackend_p SoftBackend::create( const Blueprint& blueprint )
	{
		return SoftBackend_p(new SoftBackend(blueprint));
	}

	//____ constructor _____________________________________________

	SoftBackend::SoftBackend() : SoftBackend(Blueprint())
	{
	}

	SoftBackend::SoftBackend( const Blueprint& blueprint )
	{
		if (blueprint.finalizer)
			setFinalizer(blueprint.finalizer);

		m_shapes.setMirrorBuffer(blueprint.mirrorBuffer, blueprint.maxMirrorBuffer);

		_initTables();

		// clear kernel tables

		for (int i = 0; i < SoftFormat_size; i++)
		{
			m_pKernels[i] = nullptr;

			for (int op = 0; op < ReadOp_size; op++)
			{
				m_pStraightMoveToBGRA8Kernels[i][op] = nullptr;
				m_pStraightMoveToHiColorKernels[i][op] = nullptr;

				for (int sm = 0; sm < SampleMethod_size; sm++)
				{
					m_pTransformMoveToBGRA8Kernels[i][sm][op] = nullptr;
					m_pTransformMoveToHiColorKernels[i][sm][op] = nullptr;
				}
			}
		}

	}

	//____ destructor _____________________________________________

	SoftBackend::~SoftBackend()
	{
		for (int i = 0; i < SoftFormat_size; i++)
		{
			if (m_pKernels[i])
			{
				delete m_pKernels[i];
				m_pKernels[i] = nullptr;
			}
		}
	}

	//____ typeInfo() _________________________________________________________

	const TypeInfo& SoftBackend::typeInfo(void) const
	{
		return TYPEINFO;
	}


	//____ beginRender() _____________________________________________

	void SoftBackend::beginRender()
	{
	}

	//____ endRender() _____________________________________________

	void SoftBackend::endRender()
	{
		if (m_pCanvas)
		{
			m_pCanvas->pullPixels(m_buffer,false);
			m_pCanvas->freePixelBuffer(m_buffer);
			m_pCanvas = nullptr;
		}
	}

	//____ _beginSession() _______________________________________________________

	void SoftBackend::beginSession( CanvasRef canvasRef, Surface * pCanvas, int nUpdateRects, const RectSPX * pUpdateRects, const SessionInfo * pInfo )
	{
		if( canvasRef != CanvasRef::None )
			setCanvas(canvasRef);
		else
			setCanvas(pCanvas);
	}

	//____ _endSession() _______________________________________________________

	void SoftBackend::endSession()
	{
	}

	//____ setCanvas() _____________________________________________

	void SoftBackend::setCanvas(CanvasRef ref)
	{
		auto pInfo = canvasInfo(ref);

		if (!pInfo)
		{
			//TODO: Error handling!

			return;
		}

		setCanvas(pInfo->pSurface);
	}

	void SoftBackend::setCanvas(Surface* _pSurface)
	{
		// Wax should be able to run without RTTI.

		auto pSurface = _pSurface->isInstanceOf(SoftSurface::TYPEINFO) ? static_cast<SoftSurface*>(_pSurface) : nullptr;

		if (m_pCanvas)
		{
			m_pCanvas->pullPixels(m_buffer,false);
			m_pCanvas->freePixelBuffer(m_buffer);
		}

		m_pCanvas = pSurface;

		m_buffer = m_pCanvas->allocPixelBuffer();
		m_pCanvasPixels		= m_buffer.pixels;
		m_canvasSoftFormat	= SoftFormatInfo::softFormat(m_buffer.format, m_buffer.colorSpace, m_buffer.bigEndian);
		m_canvasPitch		= m_buffer.pitch;
		m_canvasPixelBytes	= m_pCanvas->pixelDescription()->bits/8;

		_resetStates();
	}


	//____ _resetStates() ________________________________________________________

	void SoftBackend::_resetStates()
	{
		m_blendMode = BlendMode::Blend;

		m_pBlitSource = nullptr;
		m_bBlitFunctionNeedsUpdate = true;

		m_colTrans.mode = TintMode::None;
		m_colTrans.flatTintColor = Color::White;
		m_colTrans.bTintOpaque = true;
		m_colTrans.tintRect.clear();
		m_colTrans.pTintAxisX = nullptr;
		m_colTrans.pTintAxisY = nullptr;
		m_colTrans.morphFactor = 2048;

		m_tintColor = Color::White;
		m_tint.nLayers = 0;
		_updateTint();
		m_colTrans.fixedBlendColor = Color::White;

		_updateBlurRadius(s_defaultBlurRadius);

		for (int i = 0; i < 9; i++)
		{
			m_colTrans.blurMtxR[i] = s_defaultBlur[i];
			m_colTrans.blurMtxG[i] = s_defaultBlur[i];
			m_colTrans.blurMtxB[i] = s_defaultBlur[i];
		}

	}


	//____ setObjects() _____________________________________________

	void SoftBackend::setObjects(Object* const * pBeg, Object* const * pEnd)
	{
		m_pObjectsBeg = pBeg;
		m_pObjectsEnd = pEnd;
	}

	//____ setRects() _____________________________________________

	void SoftBackend::setRects(const RectSPX* pBeg, const RectSPX* pEnd)
	{
		m_pRectsBeg = pBeg;
		m_pRectsEnd = pEnd;
		m_pRectsPtr = pBeg;
	}

	//____ setColors() _____________________________________________

	void SoftBackend::setColors(const Color* pBeg, const Color* pEnd)
	{
		m_pColorsBeg = pBeg;
		m_pColorsEnd = pEnd;
		m_pColorsPtr = pBeg;
	}

	//____ setTransforms() _____________________________________________

	void SoftBackend::setTransforms(const Transform* pBeg, const Transform* pEnd)
	{
		m_pTransformsBeg = pBeg;
		m_pTransformsEnd = pEnd;
	}

	//____ processCommands() _____________________________________________

	void SoftBackend::processCommands(const uint16_t* pBeg, const uint16_t* pEnd, int version)
	{
		const RectSPX *	pRects = m_pRectsPtr;
		const Color*	pColors = m_pColorsPtr;

		int 		customTransformStart = version == 1 ? GfxFlip_size : NbStandardTransforms;

		auto p = pBeg;
		while (p < pEnd)
		{
			auto cmd = Command(*p++);
			switch (cmd)
			{
			case Command::None:
				break;

			case Command::StateChange:
			{
				int32_t statesChanged = *p++;

				if (statesChanged & uint8_t(StateChange::BlitSource))
				{
					auto pBlitSource = static_cast<SoftSurface*>(m_pObjectsBeg[readObjectIndex(p)]);

					if (!pBlitSource || !m_pBlitSource || pBlitSource->softFormat() != m_pBlitSource->softFormat() ||
						pBlitSource->sampleMethod() != m_pBlitSource->sampleMethod())
						m_bBlitFunctionNeedsUpdate = true;

					m_pBlitSource = pBlitSource;
				}

				if (statesChanged & uint8_t(StateChange::TintColor))
				{
					m_tintColor = (*pColors++).toLinear();
					if (!(statesChanged & uint8_t(StateChange::Tint)))
						_updateTint();
				}

				if (statesChanged & uint8_t(StateChange::Tint))
					p = _setTint(p, pColors);

				if (statesChanged & uint8_t(StateChange::BlendMode))
				{
					m_blendMode = (BlendMode)*p++;

					m_bBlitFunctionNeedsUpdate = true;
				}

				if (statesChanged & uint8_t(StateChange::MorphFactor))
				{
					m_colTrans.morphFactor = *p++;
				}

				if (statesChanged & uint8_t(StateChange::FixedBlendColor))
				{
					m_colTrans.fixedBlendColor = (*pColors++).toLinear();
				}

				if (statesChanged & uint8_t(StateChange::Blur))
				{
					spx		radius = *p++;

					const uint16_t* pRed = p;
					const uint16_t* pGreen = p + 9;
					const uint16_t* pBlue = p + 18;
					p += 27;

					_updateBlurRadius(radius);

					for (int i = 0; i < 9; i++)
					{
						m_colTrans.blurMtxR[i] = int(pRed[i]) * 2;
						m_colTrans.blurMtxG[i] = int(pGreen[i]) * 2;
						m_colTrans.blurMtxB[i] = int(pBlue[i]) * 2;
					}
				}

				// Take care of alignment

				if( (uintptr_t(p) & 0x2) == 2 )
					p++;

				break;
			}

			case Command::Fill:
			{
				int32_t nRects = *p++;

				Color col = (*pColors++).toLinear();

				// Optimize calls

				BlendMode blendMode = m_blendMode;
				if (blendMode == BlendMode::Blend && col.a == 4096 && m_colTrans.bTintOpaque )
				{
					blendMode = BlendMode::Replace;
				}

				auto pKernels = m_pKernels[(int)m_canvasSoftFormat];

				// Get kernel, fall back to Flat kernels drawn in runs if GradientX kernels are missing.

				auto getKernel = [&](BlendMode mode, bool& bRuns) -> FillOp_p
				{
					bRuns = false;
					if (!pKernels)
						return nullptr;

					FillOp_p pKernel = pKernels->pFillKernels[(int)m_colTrans.mode][(int)mode];
					if (!pKernel && m_colTrans.mode == TintMode::GradientX)
					{
						pKernel = pKernels->pFillKernels[(int)TintMode::Flat][(int)mode];
						bRuns = (pKernel != nullptr);
					}
					return pKernel;
				};

				auto reportMissingKernel = [&](BlendMode mode)
				{
					char errorMsg[1024];

					snprintf(errorMsg, 1024, "Failed fill operation. SoftBackend is missing fill kernel for TintMode::%s, BlendMode::%s onto surface of format %s.",
						toString(m_colTrans.mode),
						toString(mode),
						toString(m_canvasSoftFormat));

					Base::throwError(ErrorLevel::SilentError, ErrorCode::RenderFailure, errorMsg, this, &TYPEINFO, __func__, __FILE__, __LINE__);
				};

				// Fills a rectangle of whole pixels with given kernel, taking tint into account.

				auto fillPixels = [&](FillOp_p pOp, bool bRuns, const RectI& rect, Color color)
				{
					_forTintSpans(rect, bRuns, [&](const RectI& sub)
					{
						uint8_t* pDst = m_pCanvasPixels + sub.y * m_canvasPitch + sub.x * m_canvasPixelBytes;
						pOp(pDst, m_canvasPixelBytes, m_canvasPitch - sub.w * m_canvasPixelBytes, sub.h, sub.w, color, m_colTrans, sub.pos());
					});
				};

				bool bRuns;
				FillOp_p pFunc = getKernel(blendMode, bRuns);

				if (!pFunc)
				{
					pRects += nRects;

					if (blendMode == BlendMode::Ignore)
						break;

					reportMissingKernel(blendMode);
					break;
				}

				for (int i = 0; i < nRects; i++)
				{
					RectI patch = * pRects++;

					if (((patch.x | patch.y | patch.w | patch.h) & 63) == 0)
					{
						// Pixel aligned fill

						fillPixels(pFunc, bRuns, patch / 64, col);
					}
					else
					{
						// Subpixel fill. Fill all but anti-aliased edges

						int x1 = ((patch.x + 63) >> 6);
						int y1 = ((patch.y + 63) >> 6);
						int x2 = ((patch.x + patch.w) >> 6);
						int y2 = ((patch.y + patch.h) >> 6);

						fillPixels(pFunc, bRuns, RectI(x1, y1, x2 - x1, y2 - y1), col);

						// Draw the sides

						int aaLeft = (4096 - (patch.x & 0x3F) * 64) & 4095;
						int aaTop = (4096 - (patch.y & 0x3F) * 64) & 4095;
						int aaRight = ((patch.x + patch.w) & 0x3F) * 64;
						int aaBottom = ((patch.y + patch.h) & 0x3F) * 64;

						int aaTopLeft = aaTop * aaLeft / 4096;
						int aaTopRight = aaTop * aaRight / 4096;
						int aaBottomLeft = aaBottom * aaLeft / 4096;
						int aaBottomRight = aaBottom * aaRight / 4096;

						RectI pixelPatch = patch / 64;

						// Partly covered pixels are drawn by fading the source by the coverage where that gives
						// what the blend mode should, see _fadeByCoverage(). Otherwise the coverage kernel draws them.

						CoverageOp_p pCoverageOp = nullptr;

						if (!_fadeByCoverage(blendMode, col.a == 4096 && m_colTrans.bTintOpaque))
							pCoverageOp = pKernels->pCoverageKernels[(int)blendMode];

						if (pCoverageOp)
						{
							auto edge = [&](int coverage, const RectI& rect)
							{
								if (coverage != 0)
									_drawCoverageEdge(pCoverageOp, rect, coverage, col, m_pCanvasPixels, m_canvasPitch);
							};

							edge(aaTop, RectI(x1, pixelPatch.y, x2 - x1, 1));
							edge(aaBottom, RectI(x1, y2, x2 - x1, 1));
							edge(aaLeft, RectI(pixelPatch.x, y1, 1, y2 - y1));
							edge(aaRight, RectI(x2, y1, 1, y2 - y1));

							edge(aaTopLeft, RectI(pixelPatch.x, pixelPatch.y, 1, 1));
							edge(aaTopRight, RectI(x2, pixelPatch.y, 1, 1));
							edge(aaBottomLeft, RectI(pixelPatch.x, y2, 1, 1));
							edge(aaBottomRight, RectI(x2, y2, 1, 1));
							continue;
						}

						// Edges and corners are blended even if the fill is Replace, by Blend which then gives the same.

						BlendMode	edgeBlendMode = (blendMode == BlendMode::Replace) ? BlendMode::Blend : blendMode;

						bool bEdgeRuns;
						FillOp_p pEdgeFunc = getKernel(edgeBlendMode, bEdgeRuns);

						if (pEdgeFunc == nullptr)
						{
							pRects += (nRects - i - 1);

							if (blendMode == BlendMode::Ignore)
								break;

							reportMissingKernel(edgeBlendMode);
							break;
						}

						if (blendMode != BlendMode::Replace)
						{
							int alpha = col.a;

							aaLeft = aaLeft * alpha >> 12;
							aaTop = aaTop * alpha >> 12;
							aaRight = aaRight * alpha >> 12;
							aaBottom = aaBottom * alpha >> 12;

							aaTopLeft = aaTopLeft * alpha >> 12;
							aaTopRight = aaTopRight * alpha >> 12;
							aaBottomLeft = aaBottomLeft * alpha >> 12;
							aaBottomRight = aaBottomRight * alpha >> 12;
						}

						auto edge = [&](int alpha, const RectI& rect)
						{
							if (alpha != 0)
							{
								Color color = col;
								color.a = alpha;
								fillPixels(pEdgeFunc, bEdgeRuns, rect, color);
							}
						};

						edge(aaTop, RectI(x1, pixelPatch.y, x2 - x1, 1));
						edge(aaBottom, RectI(x1, y2, x2 - x1, 1));
						edge(aaLeft, RectI(pixelPatch.x, y1, 1, y2 - y1));
						edge(aaRight, RectI(x2, y1, 1, y2 - y1));

						// Draw corner pieces

						edge(aaTopLeft, RectI(pixelPatch.x, pixelPatch.y, 1, 1));
						edge(aaTopRight, RectI(x2, pixelPatch.y, 1, 1));
						edge(aaBottomLeft, RectI(pixelPatch.x, y2, 1, 1));
						edge(aaBottomRight, RectI(x2, y2, 1, 1));
					}
				}
				break;
			}

			case Command::Line:
			{
				int32_t nClipRects = * p++;
				int32_t nLines = *p++;
				p++;

				const RectSPX * pClipRects = pRects;
				pRects += nClipRects;

				//

				ClipLineOp_p pOp = nullptr;

				auto pKernels = m_pKernels[(int)m_canvasSoftFormat];
				if (pKernels)
					pOp = pKernels->pClipLineKernels[(int)m_blendMode];

				if (pOp == nullptr)
				{
					if (m_blendMode == BlendMode::Ignore)
						return;

					char errorMsg[1024];

					snprintf(errorMsg, 1024, "Failed drawLine operation. SoftBackend is missing clipLine kernel for BlendMode::%s onto surface of format %s.",
						toString(m_blendMode),
						toString(m_canvasSoftFormat));

					Base::throwError(ErrorLevel::SilentError, ErrorCode::RenderFailure, errorMsg, this, &TYPEINFO, __func__, __FILE__, __LINE__);
					return;
				}


				// The line kernels are only tinted by the flat tint color. Lines with a Tint are drawn
				// by the coverage kernel instead, see _drawTintedLine().

				CoverageOp_p pTintedOp = (!m_softTint.isFlat() && pKernels) ? pKernels->pCoverageKernels[(int)m_blendMode] : nullptr;

				uint8_t* pRow;
				int		rowInc, pixelInc;
				int 	length, width;
				int		pos, slope;
				int		clipStart, clipEnd;

				for (int line = 0; line < nLines; line++)
				{
					Color color = *pColors++;
					Color fillColor = color.toLinear();
					Color tintedColor = fillColor;

					if( m_tintColor != Color::White )
						fillColor = fillColor * m_tintColor;

					CoordSPX beg, end;

					auto p32 = (const spx *) p;
					beg.x = *p32++;
					beg.y = *p32++;
					end.x = *p32++;
					end.y = *p32++;
					p = (const uint16_t*) p32;

					spx thickness = * p++;
					uint16_t capsWord = *p++;

					// Lines with caps

					if (capsWord != 0)
					{
						if (_beginCappedLine(beg, end, thickness, decodeLineCaps(capsWord), color))
						{
							for (int i = 0; i < nClipRects; i++)
								_drawCappedLine(pClipRects[i] / 64, m_pCanvasPixels, m_canvasPitch);
						}
						continue;
					}

					// Lines without caps, from pixel to pixel.

					beg = Util::roundToPixels(beg);
					end = Util::roundToPixels(end);


					if (std::abs(beg.x - end.x) > std::abs(beg.y - end.y))
					{
						// Prepare mainly horizontal line segment

						if (beg.x > end.x)
							swap(beg, end);

						length = end.x - beg.x;
						slope = ((end.y - beg.y) * 65536) / length;

						width = _scaleLineThickness(thickness / 64.f, slope);
						pos = (beg.y << 16) - width / 2 + 32768;

						rowInc = m_canvasPixelBytes;
						pixelInc = m_canvasPitch;

						pRow = m_pCanvasPixels + beg.x * rowInc;

						// Loop through patches

						for (int i = 0; i < nClipRects; i++)
						{
							// Do clipping

							const RectI clip = pClipRects[i] / 64;

							int _length = length;
							int _pos = pos;
							uint8_t* _pRow = pRow;

							if (beg.x < clip.x)
							{
								int cut = clip.x - beg.x;
								_length -= cut;
								_pRow += rowInc * cut;
								_pos += slope * cut;
							}

							if (end.x > clip.x + clip.w)
								_length -= end.x - (clip.x + clip.w);

							clipStart = clip.y << 16;
							clipEnd = (clip.y + clip.h) << 16;

							//  Draw

							if (pTintedOp)
								_drawTintedLine(pTintedOp, true, std::max(beg.x, clip.x), _length, width, _pos, slope, clipStart, clipEnd, tintedColor, m_pCanvasPixels, m_canvasPitch);
							else
								pOp(clipStart, clipEnd, _pRow, rowInc, pixelInc, _length, width, _pos, slope, fillColor, m_colTrans, { 0,0 });
						}
					}
					else
					{
						// Prepare mainly vertical line segment

						if (beg.y > end.y)
							swap(beg, end);

						length = end.y - beg.y;
						if (length == 0)
							continue;								// TODO: Should stil draw the caps!

						// Need multiplication instead of shift as operand might be negative
						slope = ((end.x - beg.x) * 65536) / length;
						width = _scaleLineThickness(thickness / 64.f, slope);
						pos = (beg.x << 16) - width / 2 + 32768;

						rowInc = m_canvasPitch;
						pixelInc = m_canvasPixelBytes;

						pRow = m_pCanvasPixels + beg.y * rowInc;

						// Loop through patches

						for (int i = 0; i < nClipRects; i++)
						{
							// Do clipping

							const RectI clip = pClipRects[i] / 64;

							int _length = length;
							int _pos = pos;
							uint8_t* _pRow = pRow;

							if (beg.y < clip.y)
							{
								int cut = clip.y - beg.y;
								_length -= cut;
								_pRow += rowInc * cut;
								_pos += slope * cut;
							}

							if (end.y > clip.y + clip.h)
								_length -= end.y - (clip.y + clip.h);

							clipStart = clip.x << 16;
							clipEnd = (clip.x + clip.w) << 16;

							//  Draw

							if (pTintedOp)
								_drawTintedLine(pTintedOp, false, std::max(beg.y, clip.y), _length, width, _pos, slope, clipStart, clipEnd, tintedColor, m_pCanvasPixels, m_canvasPitch);
							else
								pOp(clipStart, clipEnd, _pRow, rowInc, pixelInc, _length, width, _pos, slope, fillColor, m_colTrans, { 0,0 });
						}
					}
				}

				break;
			}


			case Command::WarpDrawRastermap:
			{
				// Not drawn by the software backends yet.

				WarpParams params;
				p = decodeWarp(cmd, p, params);
				pRects += params.nRects;

				Base::throwError(ErrorLevel::SilentError, ErrorCode::RenderFailure, "Rastermaps are not drawn through Warpmaps by the software backends yet.",
					this, &TYPEINFO, __func__, __FILE__, __LINE__);
				break;
			}

			case Command::WarpBlit:
			case Command::WarpDrawEdgemap:
			{
				WarpParams params;
				p = decodeWarp(cmd, p, params);

				// Blits through Warpmaps can use the blit kernels, see _beginWarp().

				if (cmd == Command::WarpBlit && m_bBlitFunctionNeedsUpdate)
				{
					_updateBlitFunctions();
					m_bBlitFunctionNeedsUpdate = false;
				}

				auto pWarpmap = static_cast<SoftWarpmap*>(m_pObjectsBeg[params.warpmap]);
				auto pEdgemap = (cmd == Command::WarpDrawEdgemap) ? static_cast<SoftEdgemap*>(m_pObjectsBeg[params.edgemap]) : nullptr;

				const RectSPX* pMyRects = pRects;
				pRects += params.nRects;

				if (_beginWarp(params, pWarpmap, pEdgemap))
				{
					for (int i = 0; i < params.nRects; i++)
						_drawWarp(pMyRects[i] / 64, m_pCanvasPixels, m_canvasPitch);
				}
				break;
			}

			case Command::DrawRastermap:
			case Command::TileRastermap:
			{
				int32_t nRects = *p++;
				GfxFlip flip = GfxFlip(*p++);
				p++;						// padding

				auto pRastermap = static_cast<Rastermap*>(m_pObjectsBeg[readObjectIndex(p)]);

				auto p32 = (const spx *) p;
				CoordI dest = { Util::roundToPixels(p32[0]), Util::roundToPixels(p32[1]) };
				p = (const uint16_t*) (p32 + 2);

				const RectSPX * pMyRects = pRects;
				pRects += nRects;

				if (_beginRastermap(pRastermap, dest, flip))
				{
					for (int i = 0; i < nRects; i++)
					{
						if (cmd == Command::TileRastermap)
							_tileRastermap(pRastermap, dest, flip, pMyRects[i] / 64, m_pCanvasPixels, m_canvasPitch);
						else
							_drawRastermap(pRastermap, dest, flip, pMyRects[i] / 64, m_pCanvasPixels, m_canvasPitch);
					}
				}
				break;
			}

			case Command::DrawEdgemap:
			case Command::TileEdgemap:
			{
				bool bTile = (cmd == Command::TileEdgemap);		// Origo is for one of the copies, rects give area to fill.

				int32_t nRects = *p++;
				int32_t	flip = *p++;
				p++;						// padding

				auto pEdgemap = static_cast<SoftEdgemap*>(m_pObjectsBeg[readObjectIndex(p)]);

				auto p32 = (const spx *) p;
				int32_t	destX = *p32++;
				int32_t	destY = *p32++;
				p = (const uint16_t*) p32;


				const RectSPX * pMyRects = pRects;
				pRects += nRects;

				int32_t nSegments = pEdgemap->renderSegments();		// Segments to draw. Last one extends to the end.
				
				int nEdgeStrips = pEdgemap->m_size.w + 1;

				//TODO: Proper 26:6 support


				auto& mtx = s_standardTransforms[flip];

				RectI _dest = { 
					Util::roundToPixels(destX), 
					Util::roundToPixels(destY), 
					pEdgemap->m_size.w * int(abs(mtx.xx)) + pEdgemap->m_size.h * int(abs(mtx.yx)),
					pEdgemap->m_size.w * int(abs(mtx.xy)) + pEdgemap->m_size.h * int(abs(mtx.yy)),
				};

				RectI dest = _dest;

				int xPitch = m_canvasPixelBytes;
				int yPitch = m_canvasPitch;

				// We need to modify our transform since we are moving the destination pointer, not the source pointer, according to the transform.

				int simpleTransform[2][2];

				simpleTransform[0][0] = mtx.xx;
				simpleTransform[1][1] = mtx.yy;

				if (mtx.xx == 0 || mtx.yy == 0)
				{
					simpleTransform[0][1] = mtx.yx;
					simpleTransform[1][0] = mtx.xy;
				}
				else
				{
					simpleTransform[0][1] = mtx.xy;
					simpleTransform[1][0] = mtx.yx;
				}

				// Calculate pitches

				int colPitch = simpleTransform[0][0] * xPitch + simpleTransform[0][1] * yPitch;

				// Calculate start coordinate

				CoordI start = dest.pos();

				if (simpleTransform[0][0] + simpleTransform[1][0] < 0)
					start.x += dest.w - 1;

				if (simpleTransform[0][1] + simpleTransform[1][1] < 0)
					start.y += dest.h - 1;

				// Detect if strip columns are lined horizontally or verically

				bool bHorizontalColumns = (abs(colPitch) == xPitch);

				// Limit size of destination rect by number of edgestrips.

				if (bHorizontalColumns)
				{
					if (dest.w > nEdgeStrips - 1)
					{
						if (colPitch < 0)
							dest.x += dest.w - nEdgeStrips - 1;

						dest.w = nEdgeStrips - 1;
					}
				}
				else
				{
					if (dest.h > nEdgeStrips - 1)
					{
						if (colPitch < 0)
							dest.y += dest.h - nEdgeStrips - 1;

						dest.h = nEdgeStrips - 1;
					}
				}

				// Apply tinting

				EdgemapTinting tinting;
				_beginEdgemapTinting(pEdgemap, nSegments, tinting, simpleTransform);

				// Copies of a tiled edgemap get different colors from a device tint that isn't flat,
				// so colors generated for one column can't be reused for all.

				if (bTile && !m_softTint.isFlat())
					tinting.bColumnInvariant = false;

				bool* opaqueSegments = tinting.opaque;

				// Modify opaqueSegments if our state isn't blend

				if (m_blendMode != BlendMode::Blend && m_blendMode != BlendMode::BlendFixedColor)
				{
					bool val = (m_blendMode == BlendMode::Replace);

					for (int seg = 0; seg < nSegments; seg++)
						opaqueSegments[seg] = val;
				}

				
				StripSource stripSource = tinting.bPerPixel ? StripSource::Tintmaps : StripSource::Colors;

				SegmentOp_p	pOp = nullptr;
				auto pKernels = m_pKernels[(int)m_canvasSoftFormat];
				if (pKernels)
				{
					pOp = pKernels->pSegmentKernels[(int)stripSource][(int)m_blendMode];

					if (!pOp && stripSource == StripSource::Tintmaps && pKernels->pSegmentKernels[(int)StripSource::Colors][(int)m_blendMode])
					{
						_flattenEdgemapTinting(pEdgemap, nSegments, tinting, { _dest.x + _dest.w / 2, _dest.y + _dest.h / 2 });
						pOp = pKernels->pSegmentKernels[(int)StripSource::Colors][(int)m_blendMode];
					}
				}

				if (pOp == nullptr)
				{
					_endEdgemapTinting(tinting);

					if (m_blendMode == BlendMode::Ignore)
						break;

					char errorMsg[1024];

					snprintf(errorMsg, 1024, "Failed draw segments operation. SoftBackend is missing segments kernel %s tint for BlendMode::%s onto surface of format %s.",
						tinting.bPerPixel ? "with" : "without",
						toString(m_blendMode),
						toString(m_canvasSoftFormat));

					Base::throwError(ErrorLevel::SilentError, ErrorCode::RenderFailure, errorMsg, this, &TYPEINFO, __func__, __FILE__, __LINE__);
					break;
				}

				// Loop through patches

				for (int patchIdx = 0; patchIdx < nRects; patchIdx++)
				{
					RectI patch = Util::roundToPixels(pMyRects[patchIdx]);		// Rounded like the position of the edgemap.
					if (!bTile)
						patch = RectI::overlap(dest, patch);

					if (patch.w == 0 || patch.h == 0)
						continue;

					_drawEdgemapPatch(pEdgemap, bTile, patch, dest, start, simpleTransform, m_pCanvasPixels, { 0,0 },
									  xPitch, yPitch, nSegments, tinting, pOp);
				}

				// Free what we have reserved on the memStack.

				_endEdgemapTinting(tinting);

				break;
			}

			case Command::DrawShape:
			{
				auto kind = ShapeKind(p[0]);
				int nRects = p[1];
				int nColors = p[2];
				int nWords = p[3];
				const uint16_t* pPayload = p + c_drawShapeHeaderWords - 1;
				p = pPayload + nWords;

				const RectSPX* pMyRects = pRects;
				pRects += nRects;

				const Color* pMyColors = pColors;
				pColors += nColors;

				if (_beginShape(kind, pPayload, pMyColors))
				{
					for (int i = 0; i < nRects; i++)
						_drawShape(pMyRects[i] / 64, m_pCanvasPixels, m_canvasPitch);
				}
				break;
			}

			case Command::Blur:
			case Command::Blit:
			case Command::ClipBlit:
			case Command::Tile:
			{
				if (m_bBlitFunctionNeedsUpdate)
				{
					_updateBlitFunctions();
					m_bBlitFunctionNeedsUpdate = false;
				}

				int32_t nRects = *p++;


				for (int i = 0; i < nRects; i++)
				{
					auto p32 = (const spx *) p;
					int srcX = *p32++;
					int srcY = *p32++;
					spx dstX = *p32++;
					spx dstY = *p32++;
					p = (const uint16_t*) p32;

					int32_t transform = *p++;
					p++;							// padding

					RectI	patch = (*pRects++) / 64;

					if (transform < customTransformStart )
					{
						const Transform& mtx = s_standardTransforms[transform];

						// Step forward _src by half a pixel, so we start from correct pixel.

						srcX += (mtx.xx + mtx.yx) * 512;
						srcY += (mtx.xy + mtx.yy) * 512;

						//

						CoordI src0 = { srcX >> 10, srcY >> 10 };		// Floor, tile positions can be negative.
						CoordI dest = { dstX / 64, dstY / 64 };

						_forTintSpans(patch, m_bBlitTintRuns, [&](const RectI& sub)
						{
							CoordI	patchOfs = sub.pos() - dest;
							CoordI	src = src0;

							src.x += patchOfs.x * mtx.xx + patchOfs.y * mtx.yx;
							src.y += patchOfs.x * mtx.xy + patchOfs.y * mtx.yy;

							// The tile kernels find their position in the source from where they start
							// reading, which must then be inside it.

							if (cmd == Command::Tile)
								src = m_pBlitSource->wrapTilePos(src);

							if (cmd == Command::Blit)
								(this->*m_pStraightBlitOp)(sub, src, mtx, sub.pos(), m_pStraightBlitFirstPassOp);
							else if (cmd == Command::Tile)
								(this->*m_pStraightTileOp)(sub, src, mtx, sub.pos(), m_pStraightTileFirstPassOp);
							else
								(this->*m_pStraightBlurOp)(sub, src, mtx, sub.pos(), m_pStraightBlurFirstPassOp);
						});
					}
					else
					{
						binalInt mtx[2][2];

						const Transform* pTransform = &m_pTransformsBeg[transform - customTransformStart];

						mtx[0][0] = _transformStep(pTransform->xx);
						mtx[0][1] = _transformStep(pTransform->xy);
						mtx[1][0] = _transformStep(pTransform->yx);
						mtx[1][1] = _transformStep(pTransform->yy);

						//

						BinalCoord src0 = { srcX * (BINAL_MUL / 1024), srcY * (BINAL_MUL / 1024) };
						CoordI dest = { dstX / 64, dstY / 64 };

						_forTintSpans(patch, m_bBlitTintRuns, [&](const RectI& sub)
						{
							CoordI	patchOfs = sub.pos() - dest;
							BinalCoord src = src0;

							src.x += patchOfs.x * mtx[0][0] + patchOfs.y * mtx[1][0];
							src.y += patchOfs.x * mtx[0][1] + patchOfs.y * mtx[1][1];

							if( cmd == Command::Blit)
								(this->*m_pTransformBlitOp)(sub, src, mtx, sub.pos(), m_pTransformBlitFirstPassOp, cmd);
							else if (cmd == Command::ClipBlit)
								(this->*m_pTransformClipBlitOp)(sub, src, mtx, sub.pos(), m_pTransformClipBlitFirstPassOp, cmd);
							else if (cmd == Command::Tile)
								(this->*m_pTransformTileOp)(sub, src, mtx, sub.pos(), m_pTransformTileFirstPassOp, cmd);
							else
								(this->*m_pTransformBlurOp)(sub, src, mtx, sub.pos(), m_pTransformBlurFirstPassOp, cmd);
						});
					}
				}
				break;
			}

			default:
				break;
			}
		}

		// Save progress.

		m_pRectsPtr = pRects;
		m_pColorsPtr = pColors;

	}

	//____ _transformStep() ___________________________________________________
	/*
		Converts a step of a custom transform to binals.

		Steps are floats, which can't describe steps like 1/3 exactly, so stepping n pixels with a step
		of 1/n might end up a tiny bit before the next source pixel instead of on it. Like the reference,
		we want positions within the rounding error of the float from a pixel boundary to be on it.

		We do that by rounding every step up, past the rounding error of the float. A step forward then
		reaches the boundary (e.g. a 3x nearest stretch), while a step backwards (flipped or rotated)
		doesn't pass it, which it otherwise would whenever the float is a tiny bit too long.
	*/

	binalInt SoftBackend::_transformStep(float step)
	{
		double binals = step * double(BINAL_MUL);

		return binalInt(std::ceil(binals + std::abs(binals) * FLT_EPSILON));
	}

	//____ defineCanvas() _____________________________________________

	bool SoftBackend::defineCanvas(CanvasRef ref, SoftSurface* pSurface)
	{

		auto it = std::find_if(m_definedCanvases.begin(), m_definedCanvases.end(), [ref](CanvasInfo& entry) { return (ref == entry.ref); });

		if (it == m_definedCanvases.end())
		{
			if (pSurface)
				m_definedCanvases.push_back(CanvasInfo(ref, pSurface, pSurface->pixelSize() * 64, pSurface->pixelFormat(), pSurface->scale(),
													   pSurface->colorSpace(), pSurface->isBigEndian()));
		}
		else
		{
			if (pSurface)
			{
				it->pSurface = pSurface;
				it->size = pSurface->pixelSize() * 64;
				it->scale = pSurface->scale();
				it->format = pSurface->pixelFormat();
				it->colorSpace = pSurface->colorSpace();
				it->bigEndian = pSurface->isBigEndian();
			}
			else
			{
				m_definedCanvases.erase(it);
			}
		}

		return true;
	}

	//____ canvasInfo() _____________________________________________

	const CanvasInfo* SoftBackend::canvasInfo(CanvasRef ref) const
	{
		auto it = std::find_if(m_definedCanvases.begin(), m_definedCanvases.end(), [ref](const CanvasInfo& entry) { return (ref == entry.ref); });

		if (it != m_definedCanvases.end())
			return &*it;

		return nullptr;
	}


	//____ surfaceFactory() ___________________________________________________

	SurfaceFactory_p SoftBackend::surfaceFactory()
	{
		if (!m_pSurfaceFactory)
			m_pSurfaceFactory = SoftSurfaceFactory::create();

		return m_pSurfaceFactory;
	}


	//____ edgemapFactory() ___________________________________________________

	EdgemapFactory_p SoftBackend::edgemapFactory()
	{
		if (!m_pEdgemapFactory)
			m_pEdgemapFactory = SoftEdgemapFactory::create();

		return m_pEdgemapFactory;
	}

	//____ rastermapFactory() _________________________________________________

	RastermapFactory_p SoftBackend::rastermapFactory()
	{
		if (!m_pRastermapFactory)
			m_pRastermapFactory = SoftRastermapFactory::create();

		return m_pRastermapFactory;
	}

	//____ warpmapFactory() ___________________________________________________

	WarpmapFactory_p SoftBackend::warpmapFactory()
	{
		if (!m_pWarpmapFactory)
			m_pWarpmapFactory = SoftWarpmapFactory::create();

		return m_pWarpmapFactory;
	}


	//____ maxEdges() _____________________________________________

	int SoftBackend::maxEdges() const
	{
		return c_maxSegments-1;
	}

	//____ canBeBlitSource() ___________________________________________

	bool SoftBackend::canBeBlitSource(const TypeInfo& type) const
	{
		return (type == SoftSurface::TYPEINFO);
	}

	//____ canBeCanvas() ______________________________________________

	bool SoftBackend::canBeCanvas(const TypeInfo& type) const
	{
		// Any type of surface can be a backend for software rendering as long as pixelbuffer can be reserved.

		return true;
	}

	//____ waitForCompletion() ___________________________________________________

	void SoftBackend::waitForCompletion()
	{
		return;
	}

	//____ setLineKernel() ____________________________________________________

	bool SoftBackend::setLineKernel(BlendMode blendMode, SoftFormat destFormat, LineOp_p pKernel)
	{
		if (!_setupDestFormatKernels(destFormat))
			return false;

		m_pKernels[(int)destFormat]->pLineKernels[(int)blendMode] = pKernel;
		return true;
	}

	//____ setClipLineKernel() ________________________________________________

	bool SoftBackend::setClipLineKernel(BlendMode blendMode, SoftFormat destFormat, ClipLineOp_p pKernel)
	{
		if (!_setupDestFormatKernels(destFormat))
			return false;

		m_pKernels[(int)destFormat]->pClipLineKernels[(int)blendMode] = pKernel;
		return true;
	}

	//____ setFillKernel() ____________________________________________________

	bool SoftBackend::setFillKernel(TintMode tintMode, BlendMode blendMode, SoftFormat destFormat, FillOp_p pKernel)
	{
		if (!_setupDestFormatKernels(destFormat))
			return false;

		m_pKernels[(int)destFormat]->pFillKernels[(int)tintMode][(int)blendMode] = pKernel;
		return true;
	}

	//____ setStraightBlitKernel() ____________________________________________

	bool SoftBackend::setStraightBlitKernel(SoftFormat sourceFormat, SoftBackend::ReadOp readOp, TintMode tintMode, BlendMode blendMode, SoftFormat destFormat, StraightBlitOp_p pKernel)
	{
		bool success = false;

		if (_setupDestFormatKernels(destFormat))
		{
			int singlePassKernelsIdx = m_pKernels[(int)destFormat]->singlePassBlitKernels[(int)sourceFormat];
			if (singlePassKernelsIdx == 0)
			{
				m_singlePassBlitKernels.emplace_back();
				singlePassKernelsIdx = (int)m_singlePassBlitKernels.size();
				m_pKernels[(int)destFormat]->singlePassBlitKernels[(int)sourceFormat] = (uint16_t)singlePassKernelsIdx;
			}
			singlePassKernelsIdx--;

			int straightBlitKernelsIdx = m_singlePassBlitKernels[singlePassKernelsIdx].straightBlitKernels[(int)blendMode];
			if (straightBlitKernelsIdx == 0)
			{
				m_singlePassStraightBlitKernels.emplace_back();
				straightBlitKernelsIdx = (int)m_singlePassStraightBlitKernels.size();
				m_singlePassBlitKernels[singlePassKernelsIdx].straightBlitKernels[(int)blendMode] = straightBlitKernelsIdx;
			}
			straightBlitKernelsIdx--;

			m_singlePassStraightBlitKernels[straightBlitKernelsIdx].pKernels[(int)readOp][(int)tintMode] = pKernel;
			success = true;

			if (sourceFormat == SoftFormat::Undefined && readOp == ReadOp::Normal)
				m_pKernels[(int)destFormat]->pStraightBlitFromHiColorKernels[(int)tintMode][(int)blendMode] = pKernel;

			if (sourceFormat == SoftFormat::ARGB_8_linear && readOp == ReadOp::Normal)
				m_pKernels[(int)destFormat]->pStraightBlitFromBGRA8Kernels[(int)tintMode][(int)blendMode] = pKernel;
		}

		if (destFormat == SoftFormat::Undefined && blendMode == BlendMode::Replace && tintMode == TintMode::None)			// Special case for Color destination.
		{
			m_pStraightMoveToHiColorKernels[(int)sourceFormat][(int)readOp] = pKernel;
			success = true;
		}

		if (destFormat == SoftFormat::ARGB_8_linear && blendMode == BlendMode::Replace && tintMode == TintMode::None)		// Special case for 8-bit linear destination.
		{
			m_pStraightMoveToBGRA8Kernels[(int)sourceFormat][(int)readOp] = pKernel;
			success = true;
		}

		return success;
	}

	//____ setTransformBlitKernel() ___________________________________________

	bool SoftBackend::setTransformBlitKernel(SoftFormat sourceFormat, SampleMethod sampleMethod, SoftBackend::ReadOp edgeOp, TintMode tintMode, BlendMode blendMode, SoftFormat destFormat, TransformBlitOp_p pKernel)
	{
		bool success = false;
		
		if( _setupDestFormatKernels(destFormat) )
		{
			int singlePassKernelsIdx = m_pKernels[(int)destFormat]->singlePassBlitKernels[(int)sourceFormat];
			if( singlePassKernelsIdx == 0 )
			{
				m_singlePassBlitKernels.emplace_back();
				singlePassKernelsIdx = (int) m_singlePassBlitKernels.size();
				m_pKernels[(int)destFormat]->singlePassBlitKernels[(int)sourceFormat] = (uint16_t) singlePassKernelsIdx;
			}
			singlePassKernelsIdx--;
			
			int transformBlitKernelsIdx = m_singlePassBlitKernels[singlePassKernelsIdx].transformBlitKernels[(int)blendMode];
			if( transformBlitKernelsIdx == 0 )
			{
				m_singlePassTransformBlitKernels.emplace_back();
				transformBlitKernelsIdx = (int) m_singlePassTransformBlitKernels.size();
				m_singlePassBlitKernels[singlePassKernelsIdx].transformBlitKernels[(int)blendMode] = transformBlitKernelsIdx;
			}
			transformBlitKernelsIdx--;
			
			m_singlePassTransformBlitKernels[transformBlitKernelsIdx].pKernels[(int)sampleMethod][(int)edgeOp][(int)tintMode] = pKernel;
			success = true;
		}
		
		if( destFormat == SoftFormat::Undefined && blendMode == BlendMode::Replace && tintMode == TintMode::None )			// Special case for Color destination.
		{
			m_pTransformMoveToHiColorKernels[(int)sourceFormat][(int)sampleMethod][(int)edgeOp] = pKernel;
			success = true;
		}
			
		if( destFormat == SoftFormat::ARGB_8_linear && blendMode == BlendMode::Replace && tintMode == TintMode::None )		// Special case for 8-bit linear destination.
		{
			m_pTransformMoveToBGRA8Kernels[(int)sourceFormat][(int)sampleMethod][(int)edgeOp] = pKernel;
			success = true;
		}
				
		return success;
	}

	//____ setSegmentStripKernel() ____________________________________________

	bool SoftBackend::setSegmentStripKernel(SoftBackend::StripSource stripSource, BlendMode blendMode, SoftFormat destFormat, SegmentOp_p pKernel)
	{
		if (!_setupDestFormatKernels(destFormat))
			return false;

		m_pKernels[(int)destFormat]->pSegmentKernels[(int)stripSource][(int)blendMode] = pKernel;
		return true;
	}

	//____ setRastermapStripKernel() __________________________________________

	bool SoftBackend::setRastermapStripKernel(bool bPerPixel, BlendMode blendMode, SoftFormat destFormat, RastermapOp_p pKernel)
	{
		if (!_setupDestFormatKernels(destFormat))
			return false;

		m_pKernels[(int)destFormat]->pRastermapKernels[bPerPixel ? 1 : 0][(int)blendMode] = pKernel;
		return true;
	}

	//____ setCoverageKernel() ________________________________________________

	bool SoftBackend::setCoverageKernel(BlendMode blendMode, SoftFormat destFormat, CoverageOp_p pKernel)
	{
		if (!_setupDestFormatKernels(destFormat))
			return false;

		m_pKernels[(int)destFormat]->pCoverageKernels[(int)blendMode] = pKernel;
		return true;
	}

	//____ _onePassStraightBlit() _____________________________________________

	void SoftBackend::_onePassStraightBlit(const RectI& dest, CoordI src, const Transform& mtx, CoordI patchPos, StraightBlitOp_p pPassOneOp)
	{
		const SoftSurface* pSource = m_pBlitSource;

		int srcPixelBytes = pSource->m_pPixelDescription->bits / 8;
		int dstPixelBytes = m_canvasPixelBytes;

		Pitches pitches;

		pitches.srcX = srcPixelBytes * mtx.xx + pSource->m_pitch * mtx.xy;
		pitches.dstX = dstPixelBytes;
		pitches.srcY = srcPixelBytes * mtx.yx + pSource->m_pitch * mtx.yy - pitches.srcX * dest.w;
		pitches.dstY = m_canvasPitch - dstPixelBytes * dest.w;

		uint8_t* pDst = m_pCanvasPixels + dest.y * m_canvasPitch + dest.x * dstPixelBytes;
		uint8_t* pSrc = pSource->m_pData + src.y * pSource->m_pitch + src.x * srcPixelBytes;

		pPassOneOp(pSrc, pDst, pSource, pitches, dest.h, dest.w, m_colTrans, patchPos, &mtx);
	}

	//____ _twoPassStraightBlit() _____________________________________________

	void SoftBackend::_twoPassStraightBlit(const RectI& dest, CoordI src, const Transform& mtx, CoordI patchPos, StraightBlitOp_p pPassOneOp)
	{
		SoftSurface* pSource = m_pBlitSource;

		int srcPixelBytes = pSource->m_pPixelDescription->bits / 8;
		int dstPixelBytes = m_canvasPixelBytes;

		Pitches pitchesPass1, pitchesPass2;

		pitchesPass1.srcX = srcPixelBytes * mtx.xx + pSource->m_pitch * mtx.xy;
		pitchesPass1.dstX = 8;
		pitchesPass1.srcY = srcPixelBytes * mtx.yx + pSource->m_pitch * mtx.yy - pitchesPass1.srcX * dest.w;
		pitchesPass1.dstY = 0;

		pitchesPass2.srcX = 8;
		pitchesPass2.dstX = dstPixelBytes;
		pitchesPass2.srcY = 0;
		pitchesPass2.dstY = m_canvasPitch - dstPixelBytes * dest.w;

		int chunkLines;

		if (dest.w >= 2048)
			chunkLines = 1;
		else if (dest.w * dest.h <= 2048)
			chunkLines = dest.h;
		else
			chunkLines = 2048 / dest.w;

		int memBufferSize = chunkLines * dest.w * 8;

		uint8_t* pChunkBuffer = (uint8_t*)Base::memStackAlloc(memBufferSize);

		int line = 0;

		while (line < dest.h)
		{
			int thisChunkLines = std::min(dest.h - line, chunkLines);

			CoordI chunkSrc = { src.x + line * int(mtx.yx), src.y + line * int(mtx.yy) };

			if (pSource->m_bTiling)
				chunkSrc = pSource->wrapTilePos(chunkSrc);		// Tile kernels must start inside the source.

			uint8_t* pDst = m_pCanvasPixels + (dest.y + line) * m_canvasPitch + dest.x * dstPixelBytes;
			uint8_t* pSrc = pSource->m_pData + chunkSrc.y * pSource->m_pitch + chunkSrc.x * srcPixelBytes;

			pPassOneOp(pSrc, pChunkBuffer, pSource, pitchesPass1, thisChunkLines, dest.w, m_colTrans, { 0,0 }, &mtx);
			m_pBlitSecondPassOp(pChunkBuffer, pDst, pSource, pitchesPass2, thisChunkLines, dest.w, m_colTrans, patchPos, nullptr);

			patchPos.y += thisChunkLines;
			line += thisChunkLines;
		}

		Base::memStackFree(memBufferSize);
	}

	//____ _onePassTransformBlit() ____________________________________________

	void SoftBackend::_onePassTransformBlit(const RectI& dest, BinalCoord pos, const binalInt transformMatrix[2][2], CoordI patchPos, TransformBlitOp_p pPassOneOp, Command cmd)
	{
		const SoftSurface* pSource = m_pBlitSource;

		int dstPixelBytes = m_canvasPixelBytes;

		uint8_t* pDst = m_pCanvasPixels + dest.y * m_canvasPitch + dest.x * dstPixelBytes;

		pPassOneOp(pSource, pos, transformMatrix, pDst, dstPixelBytes, m_canvasPitch - dstPixelBytes * dest.w, dest.h, dest.w, m_colTrans, patchPos);
	}


	//____ _twoPassTransformBlit() ____________________________________________

	void SoftBackend::_twoPassTransformBlit(const RectI& dest, BinalCoord pos, const binalInt transformMatrix[2][2],
		CoordI patchPos, TransformBlitOp_p pPassOneOp, Command cmd)
	{
		const SoftSurface* pSource = m_pBlitSource;
		StraightBlitOp_p pPassTwoOp = (cmd == Command::ClipBlit) ? m_pClipBlitSecondPassOp : m_pBlitSecondPassOp;

		int dstPixelBytes = m_canvasPixelBytes;

		Pitches pitchesPass2;

		pitchesPass2.srcX = 8;
		pitchesPass2.dstX = dstPixelBytes;
		pitchesPass2.srcY = 0;
		pitchesPass2.dstY = m_canvasPitch - dstPixelBytes * dest.w;

		int chunkLines;

		if (dest.w >= 2048)
			chunkLines = 1;
		else if (dest.w * dest.h <= 2048)
			chunkLines = dest.h;
		else
			chunkLines = 2048 / dest.w;

		int memBufferSize = chunkLines * dest.w * 8;

		uint8_t* pChunkBuffer = (uint8_t*)Base::memStackAlloc(memBufferSize);

		int line = 0;

		while (line < dest.h)
		{
			int thisChunkLines = std::min(dest.h - line, chunkLines);

			uint8_t* pDst = m_pCanvasPixels + (dest.y + line) * m_canvasPitch + dest.x * dstPixelBytes;

			pPassOneOp(pSource, pos, transformMatrix, pChunkBuffer, 8, 0, thisChunkLines, dest.w, m_colTrans, { 0,0 });
			pPassTwoOp(pChunkBuffer, pDst, pSource, pitchesPass2, thisChunkLines, dest.w, m_colTrans, patchPos, nullptr);

			pos.x += transformMatrix[1][0] * thisChunkLines;
			pos.y += transformMatrix[1][1] * thisChunkLines;

			patchPos.y += thisChunkLines;
			line += thisChunkLines;
		}

		Base::memStackFree(memBufferSize);
	}

	//____ _dummyStraightBlit() _________________________________________________

	void SoftBackend::_dummyStraightBlit(const RectI& dest, CoordI pos, const Transform& mtx, CoordI patchPos, StraightBlitOp_p pPassOneOp)
	{
		if (m_blendMode == BlendMode::Ignore)
			return;

		char errorMsg[1024];

		if (m_pBlitSource == nullptr)
		{
			snprintf(errorMsg, 1024, "Failed blit operation. Blit source is not set.");
		}
		else
		{
			snprintf(errorMsg, 1024, "Failed blit operation. SoftBackend is missing straight blit kernel for:\n source format = %s\n tile = %s\n tint mode = %s\n blend mode = %s\n, dest format = %s\n", toString(m_pBlitSource->softFormat()),
				m_pBlitSource->isTiling() ? "true" : "false",
				toString(m_colTrans.mode),
				toString(m_blendMode),
				toString(m_canvasSoftFormat));
		}

		Base::throwError(ErrorLevel::SilentError, ErrorCode::RenderFailure, errorMsg, this, &TYPEINFO, __func__, __FILE__, __LINE__);
	}

	//____ _dummyTransformBlit() ________________________________________________

	void SoftBackend::_dummyTransformBlit(const RectI& dest, BinalCoord pos, const binalInt transformMatrix[2][2], CoordI patchPos, TransformBlitOp_p pPassOneOp, Command cmd)
	{
		if (m_blendMode == BlendMode::Ignore)
			return;

		const static char * commandText[4] = { "Blit", "ClipBlit", "Tile", "Blur" };

		const char * pCmd = nullptr;

		switch( cmd )
		{
			case Command::Blit:
				pCmd = commandText[0];
				break;
			case Command::ClipBlit:
				pCmd = commandText[1];
				break;
			case Command::Tile:
				pCmd = commandText[2];
				break;
			case Command::Blur:
				pCmd = commandText[3];
				break;
			default:
				assert(false);						// Should never get here.
				break;
		}

		char errorMsg[1024];
		snprintf(errorMsg, 1024, "Failed %s operation. SoftBackend is missing transform blit kernel for:\n source format = %s\n sample method = %s\n tint mode = %s\n blend mode = %s\n, dest format = %s\n",
		    pCmd,
			toString(m_pBlitSource->softFormat()),
			toString(m_pBlitSource->sampleMethod()),
			toString(m_colTrans.mode),
			toString(m_blendMode),
			toString(m_canvasSoftFormat));

		Base::throwError(ErrorLevel::SilentError, ErrorCode::RenderFailure, errorMsg, this, &TYPEINFO, __func__, __FILE__, __LINE__);

	}

	//____ _updateBlitFunctions() _____________________________________________

	void SoftBackend::_updateBlitFunctions()
	{
		m_bBlitTintRuns = false;
		_selectBlitFunctions(m_colTrans.mode);

		// Kernel sets without GradientX kernels: use Flat kernels and draw tint in runs of same color.

		if (m_colTrans.mode == TintMode::GradientX && m_pStraightBlitOp == &SoftBackend::_dummyStraightBlit &&
			m_pBlitSource && m_pBlitSource->m_pData && m_blendMode != BlendMode::Ignore )
		{
			_selectBlitFunctions(TintMode::Flat);
			m_bBlitTintRuns = (m_pStraightBlitOp != &SoftBackend::_dummyStraightBlit);

			if (!m_bBlitTintRuns)
				_selectBlitFunctions(m_colTrans.mode);		// So that error messages report the right tint mode.
		}
	}

	//____ _selectBlitFunctions() _____________________________________________

	void SoftBackend::_selectBlitFunctions(TintMode tintMode)
	{
		// Start with dummy kernels.

		m_pStraightBlitOp = &SoftBackend::_dummyStraightBlit;
		m_pStraightTileOp = &SoftBackend::_dummyStraightBlit;
		m_pStraightBlurOp = &SoftBackend::_dummyStraightBlit;

		m_pTransformBlitOp = &SoftBackend::_dummyTransformBlit;
		m_pTransformClipBlitOp = &SoftBackend::_dummyTransformBlit;
		m_pTransformTileOp = &SoftBackend::_dummyTransformBlit;
		m_pTransformBlurOp = &SoftBackend::_dummyTransformBlit;

		// Sanity checking...

		if (/*!m_pRenderLayerSurface ||*/ !m_pBlitSource /*|| !m_pCanvasPixels*/ || !m_pBlitSource->m_pData || m_blendMode == BlendMode::Ignore)
			return;

		//

		SampleMethod	sampleMethod = m_pBlitSource->sampleMethod();
		SoftFormat		srcFormat = m_pBlitSource->softFormat();
		SoftFormat		dstFormat = m_canvasSoftFormat;

		BlendMode		blendMode = m_blendMode;
		BlendMode		clipBlendMode = m_blendMode;		// ClipBlits leave pixels outside the source alone, so not optimized below.

		// Sources of formats no kernels can be made for are Undefined, which is the
		// key of kernels for our own Color buffers, so we need to stop here.

		if (srcFormat == SoftFormat::Undefined || m_pKernels[(int)dstFormat] == nullptr)
			return;

		// Optimize BlendMode

		// TODO: Optimize by having flag for alpha in m_colTrans, which also is calculated on gradient tints.

		if (m_colTrans.bTintOpaque && (tintMode == TintMode::None || tintMode == TintMode::Flat))
		{
			// TODO: Optimize by using a lookup table.

			if (blendMode == BlendMode::Blend && !SoftFormatInfo::hasAlpha(srcFormat))
			{
				blendMode = BlendMode::Replace;
			}
		}
        
		// Add two-pass rendering fallback.

		if (SoftFormatInfo::isLinear(dstFormat) && SoftFormatInfo::isLinear(srcFormat))
		{
			m_pStraightBlitFirstPassOp = m_pStraightMoveToBGRA8Kernels[(int)srcFormat][int(ReadOp::Normal)];
			m_pStraightTileFirstPassOp = m_pStraightMoveToBGRA8Kernels[(int)srcFormat][int(ReadOp::Tile)];
			m_pStraightBlurFirstPassOp = m_pStraightMoveToBGRA8Kernels[(int)srcFormat][int(ReadOp::Blur)];
			m_pTransformBlitFirstPassOp = m_pTransformMoveToBGRA8Kernels[(int)srcFormat][(int)sampleMethod][int(ReadOp::Normal)];
			m_pTransformTileFirstPassOp = m_pTransformMoveToBGRA8Kernels[(int)srcFormat][(int)sampleMethod][int(ReadOp::Tile)];
			m_pTransformClipBlitFirstPassOp = m_pTransformMoveToBGRA8Kernels[(int)srcFormat][(int)sampleMethod][int(ReadOp::Clip)];
			m_pTransformBlurFirstPassOp = m_pTransformMoveToBGRA8Kernels[(int)srcFormat][(int)sampleMethod][int(ReadOp::Blur)];

			m_pBlitSecondPassOp = m_pKernels[(int)dstFormat]->pStraightBlitFromBGRA8Kernels[(int)tintMode][(int)blendMode];
			m_pClipBlitSecondPassOp = m_pKernels[(int)dstFormat]->pStraightBlitFromBGRA8Kernels[(int)tintMode][(int)clipBlendMode];
		}
		else
		{
			m_pStraightBlitFirstPassOp = m_pStraightMoveToHiColorKernels[(int)srcFormat][int(ReadOp::Normal)];
			m_pStraightTileFirstPassOp = m_pStraightMoveToHiColorKernels[(int)srcFormat][int(ReadOp::Tile)];
			m_pStraightBlurFirstPassOp = m_pStraightMoveToHiColorKernels[(int)srcFormat][int(ReadOp::Blur)];
			m_pTransformBlitFirstPassOp = m_pTransformMoveToHiColorKernels[(int)srcFormat][(int)sampleMethod][int(ReadOp::Normal)];
			m_pTransformTileFirstPassOp = m_pTransformMoveToHiColorKernels[(int)srcFormat][(int)sampleMethod][int(ReadOp::Tile)];
			m_pTransformClipBlitFirstPassOp = m_pTransformMoveToHiColorKernels[(int)srcFormat][(int)sampleMethod][int(ReadOp::Clip)];
			m_pTransformBlurFirstPassOp = m_pTransformMoveToHiColorKernels[(int)srcFormat][(int)sampleMethod][int(ReadOp::Blur)];

			m_pBlitSecondPassOp = m_pKernels[(int)dstFormat]->pStraightBlitFromHiColorKernels[(int)tintMode][(int)blendMode];
			m_pClipBlitSecondPassOp = m_pKernels[(int)dstFormat]->pStraightBlitFromHiColorKernels[(int)tintMode][(int)clipBlendMode];
		}


		// Try to find suitable one-pass kernels.

		StraightBlitOp_p	pStraightBlitSinglePassKernel = nullptr;
		StraightBlitOp_p	pStraightTileSinglePassKernel = nullptr;
		StraightBlitOp_p	pStraightBlurSinglePassKernel = nullptr;
		TransformBlitOp_p	pTransformBlitSinglePassKernel = nullptr;
		TransformBlitOp_p	pTransformTileSinglePassKernel = nullptr;
		TransformBlitOp_p	pTransformClipBlitSinglePassKernel = nullptr;
		TransformBlitOp_p	pTransformBlurSinglePassKernel = nullptr;


		int singleBlitKernelsIdx = m_pKernels[(int)dstFormat]->singlePassBlitKernels[(int)srcFormat];
		if (singleBlitKernelsIdx > 0)
		{
			auto pSingleBlitKernels = &m_singlePassBlitKernels[singleBlitKernelsIdx - 1];

			int straightBlitKernelsIdx = pSingleBlitKernels->straightBlitKernels[(int)blendMode];
			int transformBlitKernelsIdx = pSingleBlitKernels->transformBlitKernels[(int)blendMode];

			if (straightBlitKernelsIdx > 0)
			{
				auto pStraightBlitKernels = m_singlePassStraightBlitKernels[straightBlitKernelsIdx - 1].pKernels;

				pStraightBlitSinglePassKernel = pStraightBlitKernels[int(ReadOp::Normal)][int(tintMode)];
				pStraightTileSinglePassKernel = pStraightBlitKernels[int(ReadOp::Tile)][int(tintMode)];
				pStraightBlurSinglePassKernel = pStraightBlitKernels[int(ReadOp::Blur)][int(tintMode)];
			}

			if (transformBlitKernelsIdx > 0)
			{
				auto pTransformBlitKernels = m_singlePassTransformBlitKernels[transformBlitKernelsIdx - 1].pKernels;

				pTransformBlitSinglePassKernel = pTransformBlitKernels[(int)sampleMethod][int(ReadOp::Normal)][int(tintMode)];
				pTransformTileSinglePassKernel = pTransformBlitKernels[(int)sampleMethod][int(ReadOp::Tile)][int(tintMode)];
				pTransformBlurSinglePassKernel = pTransformBlitKernels[(int)sampleMethod][int(ReadOp::Blur)][int(tintMode)];
			}

			int clipBlitKernelsIdx = pSingleBlitKernels->transformBlitKernels[(int)clipBlendMode];

			if (clipBlitKernelsIdx > 0)
			{
				auto pTransformBlitKernels = m_singlePassTransformBlitKernels[clipBlitKernelsIdx - 1].pKernels;

				pTransformClipBlitSinglePassKernel = pTransformBlitKernels[(int)sampleMethod][int(ReadOp::Clip)][int(tintMode)];
			}
		}

		// Set kernels to use

		if (pStraightBlitSinglePassKernel)
		{
			m_pStraightBlitOp = &SoftBackend::_onePassStraightBlit;
			m_pStraightBlitFirstPassOp = pStraightBlitSinglePassKernel;
		}
		else if (m_pStraightBlitFirstPassOp && m_pBlitSecondPassOp)
			m_pStraightBlitOp = &SoftBackend::_twoPassStraightBlit;


		if (pStraightTileSinglePassKernel)
		{
			m_pStraightTileOp = &SoftBackend::_onePassStraightBlit;
			m_pStraightTileFirstPassOp = pStraightTileSinglePassKernel;
		}
		else if (m_pStraightTileFirstPassOp && m_pBlitSecondPassOp)
			m_pStraightTileOp = &SoftBackend::_twoPassStraightBlit;

		if (pStraightBlurSinglePassKernel)
		{
			m_pStraightBlurOp = &SoftBackend::_onePassStraightBlit;
			m_pStraightBlurFirstPassOp = pStraightBlurSinglePassKernel;
		}
		else if (m_pStraightBlurFirstPassOp && m_pBlitSecondPassOp)
			m_pStraightBlurOp = &SoftBackend::_twoPassStraightBlit;



		if (pTransformBlitSinglePassKernel)
		{
			m_pTransformBlitOp = &SoftBackend::_onePassTransformBlit;
			m_pTransformBlitFirstPassOp = pTransformBlitSinglePassKernel;
		}
		else if (m_pTransformBlitFirstPassOp && m_pBlitSecondPassOp)
			m_pTransformBlitOp = &SoftBackend::_twoPassTransformBlit;


		if (pTransformClipBlitSinglePassKernel)
		{
			m_pTransformClipBlitOp = &SoftBackend::_onePassTransformBlit;
			m_pTransformClipBlitFirstPassOp = pTransformClipBlitSinglePassKernel;
		}
		else if (m_pTransformClipBlitFirstPassOp && m_pClipBlitSecondPassOp)
			m_pTransformClipBlitOp = &SoftBackend::_twoPassTransformBlit;


		if (pTransformTileSinglePassKernel)
		{
			m_pTransformTileOp = &SoftBackend::_onePassTransformBlit;
			m_pTransformTileFirstPassOp = pTransformTileSinglePassKernel;
		}
		else if (m_pTransformTileFirstPassOp && m_pBlitSecondPassOp)
			m_pTransformTileOp = &SoftBackend::_twoPassTransformBlit;

		if (pTransformBlurSinglePassKernel)
		{
			m_pTransformBlurOp = &SoftBackend::_onePassTransformBlit;
			m_pTransformBlurFirstPassOp = pTransformBlurSinglePassKernel;
		}
		else if (m_pTransformBlurFirstPassOp && m_pBlitSecondPassOp)
			m_pTransformBlurOp = &SoftBackend::_twoPassTransformBlit;


		return;
	}

	//____ _setTintColor() ___________________________________________________

	void SoftBackend::_setTintColor(Color color)
	{
		m_tintColor = color;
		_updateTint();
	}

	//____ _setTint() __________________________________________________________

	const uint16_t* SoftBackend::_setTint(const uint16_t* p, const Color*& pColors)
	{
		p = TintTools::decodeTint(p, pColors, m_tint);
		_updateTint();
		return p;
	}

	//____ _updateTint() _______________________________________________________
	/*
		Recalculates everything derived from m_tintColor and m_tint: layout, TintMode,
		opacity and lookup tables. The tint color is included in the lookup tables.
	*/

	void SoftBackend::_updateTint()
	{
		m_softTint.set(m_tint, m_tintColor);

		m_colTrans.pTintAxisX = nullptr;
		m_colTrans.pTintAxisY = nullptr;
		m_colTrans.tintRect.clear();
		m_colTrans.bTintOpaque = m_softTint.isOpaque();

		if (m_softTint.isFlat())
		{
			Color color = m_softTint.flatColor();

			m_tintLayout = TintLayout::None;
			m_colTrans.flatTintColor = color;
			m_colTrans.mode = color.isOpaqueWhite() ? TintMode::None : TintMode::Flat;
		}
		else
		{
			m_colTrans.flatTintColor = m_tintColor;			// Overwritten per span in Vertical layout.

			if (!m_softTint.variesAlongX())
			{
				m_tintLayout = TintLayout::Vertical;
				m_colTrans.mode = TintMode::Flat;
			}
			else if (!m_softTint.variesAlongY())
			{
				m_tintLayout = TintLayout::Horizontal;
				m_colTrans.mode = TintMode::GradientX;
			}
			else
			{
				m_tintLayout = TintLayout::General;
				m_colTrans.mode = TintMode::GradientX;
			}
		}

		// Blit functions depend on tint mode and opacity.

		m_bBlitFunctionNeedsUpdate = true;
	}

	//____ _beginEdgemapTinting() _____________________________________________
	/*
		Prepares colors for drawing an edgemap. Flat colors per segment if neither segments
		nor device tint vary over the edgemap. Also flat colors, but updated for each column
		by _tintEdgemapColumn(), if no tint varies along the columns (e.g. horizontal tints on
		an edgemap that isn't rotated). Otherwise a buffer for colors per pixel, filled in by
		_tintEdgemapColumn() for every column, or just once if no tint varies from column to
		column (e.g. vertical tints on an edgemap that isn't rotated).

		simpleTransform gives the canvas step from one column to the next (simpleTransform[0])
		and from one row to the next (simpleTransform[1]).
	*/

	void SoftBackend::_beginEdgemapTinting(SoftEdgemap* pEdgemap, int nSegments, EdgemapTinting& t, const int simpleTransform[2][2])
	{
		const SoftTint& global = m_softTint;

		t.bPerPixel = pEdgemap->hasTints() || !global.isFlat();
		t.pColumns = nullptr;
		t.pGlobal = nullptr;
		t.pitch = 0;
		t.bufferBytes = 0;
		t.bColumnInvariant = false;
		t.bColumnsDone = false;
		t.bColorPerColumn = false;

		// Transparent segments are skipped, except in blend modes where they still affect the canvas.

		// Transparent segments can be skipped where a transparent source has no effect: not in Replace
		// and Morph, which paint with it, nor in Multiply and Min on alpha-only canvases, where the
		// alpha of the source is the value. BlendFixedColor writes the fixed color.

		bool bAlphaOnly = (m_canvasSoftFormat == SoftFormat::Alpha_8);
		bool bSkipTransparent = (m_blendMode != BlendMode::Replace && m_blendMode != BlendMode::BlendFixedColor && m_blendMode != BlendMode::Morph &&
								 !(bAlphaOnly && (m_blendMode == BlendMode::Multiply || m_blendMode == BlendMode::Min)));

		for (int seg = 0; seg < nSegments; seg++)
		{
			const SoftTint& segTint = pEdgemap->m_segmentTints[seg];

			t.transparent[seg] = bSkipTransparent && (segTint.isTransparent() || global.isTransparent());
			t.opaque[seg] = segTint.isOpaque() && global.isOpaque();
		}

		if (t.bPerPixel)
		{
			// Check which way the tints vary. Segment tints are placed in edgemap space, where
			// columns run along x and rows along y. The device tint is placed in canvas space.

			bool bVariesAlongColumns = false;		// From one column to the next.
			bool bVariesAlongRows = false;			// From one row to the next.

			for (int seg = 0; seg < nSegments; seg++)
			{
				if (t.transparent[seg])
					continue;

				const SoftTint& segTint = pEdgemap->m_segmentTints[seg];

				bVariesAlongColumns |= segTint.variesAlongX();
				bVariesAlongRows |= segTint.variesAlongY();
			}

			bVariesAlongColumns |= (simpleTransform[0][0] != 0 && global.variesAlongX()) || (simpleTransform[0][1] != 0 && global.variesAlongY());
			bVariesAlongRows |= (simpleTransform[1][0] != 0 && global.variesAlongX()) || (simpleTransform[1][1] != 0 && global.variesAlongY());

			if (!bVariesAlongRows)
			{
				t.bPerPixel = false;
				t.bColorPerColumn = true;
			}
			else
				t.bColumnInvariant = !bVariesAlongColumns;
		}

		for (int seg = 0; seg < nSegments; seg++)
		{
			if (!t.bPerPixel && !t.bColorPerColumn)
			{
				Color col = pEdgemap->m_segmentTints[seg].flatColor() * global.flatColor();

				t.colors[seg][0] = col.b;
				t.colors[seg][1] = col.g;
				t.colors[seg][2] = col.r;
				t.colors[seg][3] = col.a;
			}
			else
			{
				t.colors[seg][0] = 4096;
				t.colors[seg][1] = 4096;
				t.colors[seg][2] = 4096;
				t.colors[seg][3] = 4096;
			}
		}

		if (t.bPerPixel)
		{
			int length = pEdgemap->m_size.h;

			t.pitch = length;
			t.bufferBytes = sizeof(Color) * (nSegments + 1) * length;
			t.pColumns = (Color*)Base::memStackAlloc(t.bufferBytes);
			t.pGlobal = t.pColumns + nSegments * length;
		}
	}

	//____ _tintEdgemapColumn() ________________________________________________
	/*
		Generates colors for rows rowBeg -> rowEnd of one column of the edgemap, for the
		segments visible there. Segment tints are evaluated in edgemap space, the device
		tint in canvas space.

		canvasStart and simpleTransform give canvas pixel of column c, row r as:
		canvasStart + c * (simpleTransform[0][0], simpleTransform[0][1]) + r * (simpleTransform[1][0], simpleTransform[1][1])
	*/

	void SoftBackend::_tintEdgemapColumn(SoftEdgemap* pEdgemap, int nSegments, EdgemapTinting& t, int column, int rowBeg, int rowEnd,
										 const int* pEdgeStrips, CoordI canvasStart, const int simpleTransform[2][2])
	{
		// One color per segment for the whole column.

		if (t.bColorPerColumn)
		{
			const SoftTint& global = m_softTint;

			Color globalColor = global.flatColor();
			if (!global.isFlat())
				global.generate(canvasStart.x + column * simpleTransform[0][0], canvasStart.y + column * simpleTransform[0][1], 0, 0, 1, &globalColor);

			// Transparent segments too, the kernels blend their color at edges.

			for (int seg = 0; seg < nSegments; seg++)
			{
				const SoftTint& segTint = pEdgemap->m_segmentTints[seg];

				Color col = segTint.flatColor();
				if (!segTint.isFlat())
					segTint.generate(column, 0, 0, 0, 1, &col);

				col = col * globalColor;

				t.colors[seg][0] = col.b;
				t.colors[seg][1] = col.g;
				t.colors[seg][2] = col.r;
				t.colors[seg][3] = col.a;
			}
			return;
		}

		if (!t.bPerPixel || rowEnd <= rowBeg)
			return;

		// If no tint varies from column to column, all rows of all segments are generated
		// once and reused for every column.

		if (t.bColumnInvariant)
		{
			if (!t.bColumnsDone)
			{
				_tintEdgemapRows(pEdgemap, nSegments, t, column, 0, pEdgemap->m_size.h, nullptr, canvasStart, simpleTransform);
				t.bColumnsDone = true;
			}
			return;
		}

		_tintEdgemapRows(pEdgemap, nSegments, t, column, rowBeg, rowEnd, pEdgeStrips, canvasStart, simpleTransform);
	}

	//____ _tintEdgemapRows() __________________________________________________
	/*
		Generates colors for rows rowBeg -> rowEnd of one column, for each segment only the rows
		it covers in the column given by pEdgeStrips, or all rows if pEdgeStrips is nullptr.
	*/

	void SoftBackend::_tintEdgemapRows(SoftEdgemap* pEdgemap, int nSegments, EdgemapTinting& t, int column, int rowBeg, int rowEnd,
									   const int* pEdgeStrips, CoordI canvasStart, const int simpleTransform[2][2])
	{
		const SoftTint& global = m_softTint;
		int edgeStripPitch = pEdgemap->m_nbSegments - 1;

		// Device tint along the column

		bool bGlobalFlat = global.isFlat();
		Color globalFlat = global.flatColor();

		if (!bGlobalFlat)
		{
			int dx = simpleTransform[1][0];
			int dy = simpleTransform[1][1];
			int x = canvasStart.x + column * simpleTransform[0][0] + rowBeg * dx;
			int y = canvasStart.y + column * simpleTransform[0][1] + rowBeg * dy;

			global.generate(x, y, dx, dy, rowEnd - rowBeg, t.pGlobal + rowBeg);
		}

		// Generates colors for rows top -> bottom of a segment.

		auto generateRows = [&](int seg, int top, int bottom)
		{
			if (top >= bottom)
				return;

			Color* pOut = t.pColumns + seg * t.pitch + top;
			int length = bottom - top;

			const SoftTint& segTint = pEdgemap->m_segmentTints[seg];

			if (segTint.isFlat())
			{
				Color col = segTint.flatColor();

				if (bGlobalFlat)
				{
					col = col * globalFlat;
					for (int i = 0; i < length; i++)
						pOut[i] = col;
				}
				else
				{
					const Color* pGlobal = t.pGlobal + top;
					for (int i = 0; i < length; i++)
						pOut[i] = pGlobal[i] * col;
				}
			}
			else
			{
				segTint.generate(column, top, 0, 1, length, pOut);

				if (!bGlobalFlat)
				{
					const Color* pGlobal = t.pGlobal + top;
					for (int i = 0; i < length; i++)
						pOut[i] = pOut[i] * pGlobal[i];
				}
				else if (globalFlat != Color::White)
				{
					for (int i = 0; i < length; i++)
						pOut[i] = pOut[i] * globalFlat;
				}
			}
		};

		// Segments

		for (int seg = 0; seg < nSegments; seg++)
		{
			// Rows covered by segment in this column, from edge above (if any) to edge below (if any),
			// sampled at both sides of the column. Edges are in spx, e.g. 26.6.

			int top = rowBeg;
			int bottom = rowEnd;

			int topEdgeEnd = rowBeg;			// End of rows the edge above passes through.
			int bottomEdgeBeg = rowEnd;			// Beginning of rows the edge below passes through.

			if (pEdgeStrips && seg > 0)
			{
				int e1 = pEdgeStrips[seg - 1];
				int e2 = pEdgeStrips[seg - 1 + edgeStripPitch];
				top = std::max(top, (std::min(e1, e2) >> 6) - 1);
				topEdgeEnd = std::min(rowEnd, (std::max(e1, e2) >> 6) + 2);
			}

			if (pEdgeStrips && seg < nSegments - 1)
			{
				int e1 = pEdgeStrips[seg];
				int e2 = pEdgeStrips[seg + edgeStripPitch];
				bottom = std::min(bottom, (std::max(e1, e2) >> 6) + 2);
				bottomEdgeBeg = std::max(rowBeg, (std::min(e1, e2) >> 6) - 1);
			}

			// The kernels skip the inside of transparent segments, but blend their color into
			// pixels that edges pass through, so only rows around the edges are needed.

			if (t.transparent[seg] && pEdgeStrips)
			{
				if (seg > 0)
					generateRows(seg, top, std::min(bottom, topEdgeEnd));

				if (seg < nSegments - 1)
					generateRows(seg, std::max(top, bottomEdgeBeg), bottom);
			}
			else
				generateRows(seg, top, bottom);
		}
	}

	//____ _flattenEdgemapTinting() ____________________________________________
	/*
		Fallback for kernel sets without per pixel segment kernels: each segment gets one color,
		its tint sampled at the center of the edgemap times the device tint at the center of
		where the edgemap is drawn.
	*/

	void SoftBackend::_flattenEdgemapTinting(SoftEdgemap* pEdgemap, int nSegments, EdgemapTinting& t, CoordI canvasCenter)
	{
		if (!t.bPerPixel)
			return;

		Color global;
		m_softTint.generate(canvasCenter.x, canvasCenter.y, 0, 0, 1, &global);

		for (int seg = 0; seg < nSegments; seg++)
		{
			Color col;
			pEdgemap->m_segmentTints[seg].generate(pEdgemap->m_size.w / 2, pEdgemap->m_size.h / 2, 0, 0, 1, &col);
			col = col * global;

			t.colors[seg][0] = col.b;
			t.colors[seg][1] = col.g;
			t.colors[seg][2] = col.r;
			t.colors[seg][3] = col.a;
		}

		_endEdgemapTinting(t);
		t.bPerPixel = false;
		t.pColumns = nullptr;
		t.pGlobal = nullptr;

		static bool bWarned = false;
		if (!bWarned)
		{
			Base::throwError(ErrorLevel::Warning, ErrorCode::RenderFailure, "Kernels for tinted edgemaps missing, tints on edgemaps are approximated with flat colors.", this, &TYPEINFO, __func__, __FILE__, __LINE__);
			bWarned = true;
		}
	}

	//____ _drawEdgemapPatch() ________________________________________________
	/*
		Draws the part of an edgemap that is within patch, one column of the edgemap at the time.

		dest is the edgemap rectangle on the canvas and start the canvas pixel of the edgemap's
		first sample column and row, see simpleTransform in _tintEdgemapColumn(). When tiling,
		dest and start are for the copy at the origo given to the command. Other copies are found
		by stepping whole edgemaps in edgemap space, the patch can be anywhere.

		pBase is a pointer to canvas pixel baseCoord, pixels are found from it using xPitch and yPitch.

		When tiling, each column is drawn by one kernel call per copy of the edgemap it passes
		through vertically (in edgemap space), with its row range clipped to that copy. Horizontally
		the columns wrap around. A tiling edgemap has a mirror of its first sample column stored
		after the last, so the last column needs no special treatment.
	*/

	void SoftBackend::_drawEdgemapPatch(SoftEdgemap* pEdgemap, bool bTile, const RectI& patch, const RectI& dest, CoordI start,
									   const int simpleTransform[2][2], uint8_t* pBase, CoordI baseCoord, int xPitch, int yPitch,
									   int nSegments, EdgemapTinting& tinting, SegmentOp_p pOp)
	{
		int colPitch = simpleTransform[0][0] * xPitch + simpleTransform[0][1] * yPitch;
		int rowPitch = simpleTransform[1][0] * xPitch + simpleTransform[1][1] * yPitch;

		bool bHorizontalColumns = (simpleTransform[0][0] != 0);

		int edgeStripPitch = pEdgemap->m_nbSegments - 1;

		int mapW = pEdgemap->m_size.w;
		int mapH = pEdgemap->m_size.h;

		// Offset of patch in edgemap space, relative to the edgemap at dest.

		int columnOfs;
		int rowOfs;

		int columns;
		int rows;

		if (bHorizontalColumns)
		{
			columnOfs = colPitch > 0 ? patch.x - dest.x : dest.right() - patch.right();
			rowOfs = rowPitch > 0 ? patch.y - dest.y : dest.bottom() - patch.bottom();

			columns = patch.w;
			rows = patch.h;
		}
		else
		{
			columnOfs = colPitch > 0 ? patch.y - dest.y : dest.bottom() - patch.bottom();
			rowOfs = rowPitch > 0 ? patch.x - dest.x : dest.right() - patch.right();

			columns = patch.h;
			rows = patch.w;
		}

		// Split offsets into copy of edgemap and column/row within it.

		int columnCopy = 0;
		int rowCopy = 0;

		if (bTile)
		{
			columnCopy = (columnOfs >= 0 ? columnOfs : columnOfs - mapW + 1) / mapW;
			columnOfs -= columnCopy * mapW;

			rowCopy = (rowOfs >= 0 ? rowOfs : rowOfs - mapH + 1) / mapH;
			rowOfs -= rowCopy * mapH;
		}

		// Canvas pixel offset from start to the same position in the next copy, column and row wise.

		CoordI columnCopyStep = { mapW * simpleTransform[0][0], mapW * simpleTransform[0][1] };
		CoordI rowCopyStep = { mapH * simpleTransform[1][0], mapH * simpleTransform[1][1] };

		// Byte offset from pBase to sample column 0, row 0 of the edgemap at dest.

		ptrdiff_t startOfs = ptrdiff_t(start.y - baseCoord.y) * yPitch + ptrdiff_t(start.x - baseCoord.x) * xPitch;

		SegmentEdge edges[c_maxSegments - 1];

		for (int x = 0; x < columns; x++)
		{
			const int* pEdgeStrips = pEdgemap->m_pSamples + columnOfs * edgeStripPitch;
			ptrdiff_t columnStartOfs = startOfs + ptrdiff_t(columnCopy * mapW + columnOfs) * colPitch;

			int row = rowOfs;
			int copy = rowCopy;
			int rowsLeft = rows;

			while (rowsLeft > 0)
			{
				int nRows = std::min(rowsLeft, mapH - row);			// Never more than rowsLeft when not tiling.

				int clipBeg = row * 256;
				int clipEnd = clipBeg + (nRows * 256);

				int nEdges = 0;
				int skippedSegments = 0;

				for (int y = 0; y < nSegments - 1; y++)
				{
					int beg = pEdgeStrips[y] * 4;
					int end = pEdgeStrips[y + edgeStripPitch] * 4;

					if (beg > end)
						swap(beg, end);

					if (beg >= clipEnd)
						break;

					if (end > clipBeg)
					{
						int coverageInc = (end == beg) ? 0 : (65536 * 256) / (end - beg);
						int coverage = 0;

						if (beg < clipBeg)
						{
							int cut = clipBeg - beg;
							beg = clipBeg;
							coverage += (coverageInc * cut) >> 8;
						}

						if (end > clipEnd)
							end = clipEnd;


						edges[nEdges].begin = beg;
						edges[nEdges].end = end;
						edges[nEdges].coverage = coverage;
						edges[nEdges].coverageInc = coverageInc;
						nEdges++;
					}
					else
						skippedSegments++;
				}

				// Generate colors for column if tint varies over edgemap. Device tint is placed in canvas
				// space, so we give the start of the copy we are in.

				if (tinting.bPerPixel || tinting.bColorPerColumn)
				{
					CoordI copyStart = start + CoordI(columnCopyStep.x * columnCopy + rowCopyStep.x * copy, columnCopyStep.y * columnCopy + rowCopyStep.y * copy);
					_tintEdgemapColumn(pEdgemap, nSegments, tinting, columnOfs, row, row + nRows, pEdgeStrips, copyStart, simpleTransform);
				}

				const int16_t* pColors = &tinting.colors[skippedSegments][0];

				//

				uint8_t* pStripStart = pBase + columnStartOfs + ptrdiff_t(copy * mapH) * rowPitch;

				pOp(clipBeg, clipEnd, pStripStart, rowPitch, nEdges, edges, pColors, tinting.pColumns + skippedSegments * tinting.pitch, tinting.pitch,
					tinting.transparent + skippedSegments, tinting.opaque + skippedSegments, m_colTrans);

				rowsLeft -= nRows;
				row = 0;
				copy++;
			}

			columnOfs++;
			if (columnOfs == mapW && bTile)
			{
				columnOfs = 0;
				columnCopy++;
			}
		}
	}

	//____ _endEdgemapTinting() ________________________________________________

	void SoftBackend::_endEdgemapTinting(EdgemapTinting& t)
	{
		if (t.bufferBytes > 0)
			Base::memStackFree(t.bufferBytes);

		t.bufferBytes = 0;
	}

	//____ _tintRowBuffer() ____________________________________________________

	Color* SoftBackend::_tintRowBuffer(int length)
	{
		if ((int)m_tintRow.size() < length)
			m_tintRow.resize(length);

		return m_tintRow.data();
	}

	//____ _updateBlurRadius() _____________________________________________________

	void SoftBackend::_updateBlurRadius(spx radius)
	{
		spx cornerRadius = radius * 7 / 10;			// Same as the GPU backends.

		m_colTrans.blurOfsSPX[0] = { -cornerRadius, -cornerRadius };
		m_colTrans.blurOfsSPX[1] = { 0, -radius };
		m_colTrans.blurOfsSPX[2] = { cornerRadius, -cornerRadius };
		m_colTrans.blurOfsSPX[3] = { -radius, 0 };
		m_colTrans.blurOfsSPX[4] = { 0, 0 };
		m_colTrans.blurOfsSPX[5] = { radius, 0 };
		m_colTrans.blurOfsSPX[6] = { -cornerRadius, cornerRadius };
		m_colTrans.blurOfsSPX[7] = { 0, radius };
		m_colTrans.blurOfsSPX[8] = { cornerRadius, cornerRadius };

		// Rounded to nearest pixel, which is what the GPU backends get by sampling at
		// the center of the destination pixel plus the offset.

		for (int i = 0; i < 9; i++)
		{
			m_colTrans.blurOfsPixel[i].x = (m_colTrans.blurOfsSPX[i].x + 32) >> 6;
			m_colTrans.blurOfsPixel[i].y = (m_colTrans.blurOfsSPX[i].y + 32) >> 6;
		}
	}


	//____ _setupDestFormatKernels() _____________________________________________

	bool SoftBackend::_setupDestFormatKernels(SoftFormat format)
	{
		if (!SoftFormatInfo::isDestination(format))
			return false;

		if (!m_pKernels[(int)format])
			m_pKernels[(int)format] = new DestFormatKernels();

		return true;
	}

	//____ _initTables() ____________________________________________________

	void SoftBackend::_initTables()
	{
		if (!s_bTablesInitialized)
		{
			// Init sRGBtoLinearTab

			for (int i = 0; i <= 4096; i++)
				s_limit4096Tab[i] = 0;

			for (int i = 0; i <= 4096; i++)
				s_limit4096Tab[4097 + i] = i;

			for (int i = 0; i <= 4096; i++)
				s_limit4096Tab[4097 * 2 + i] = 4096;

			// Init tables for rounding channels to fewer bits. Fewer bits are expanded as
			// value * 255 / max, so packing rounds value * max / 255.

			for (int i = 0; i < 256; i++)
			{
				s_round_channel_5[i] = uint8_t(((i * 31 + 127) / 255) << 3);
				s_round_channel_6[i] = uint8_t(((i * 63 + 127) / 255) << 2);
			}

			// Init mulTab

			for (int i = 0; i < 256; i++)
				s_mulTab[i] = 65536 * i / 255;

			// Init reciprocalTab

			s_reciprocalTab[0] = 0;
			for (int i = 1; i <= 4096; i++)
				s_reciprocalTab[i] = 0xFFFFFFFFu / i;

			// Init line thickness table

			for (int i = 0; i < 17; i++)
			{
				double b = i / 16.0;
				s_lineThicknessTable[i] = (int)(Util::squareRoot(1.0 + b * b) * 65536);
			}

			s_bTablesInitialized = true;
		}
	}

	//____ _scaleLineThickness() ___________________________________________________

	int SoftBackend::_scaleLineThickness(float thickness, int slope)
	{
		slope = std::abs(slope);

		int scale = s_lineThicknessTable[slope >> 12];

		if (slope < (1 << 16))
		{
			int scale2 = s_lineThicknessTable[(slope >> 12) + 1];
			scale += ((scale2 - scale) * (slope & 0xFFF)) >> 12;
		}

		return (int)(thickness * scale);
	}

	//____ DestFormatKernels::constructor ________________________________________

	SoftBackend::DestFormatKernels::DestFormatKernels()
	{
		std::memset(this, 0, sizeof(DestFormatKernels));
	}

	//____ SinglePassBlitKernels::constructor ____________________________________

	SoftBackend::SinglePassBlitKernels::SinglePassBlitKernels()
	{
		std::memset(this, 0, sizeof(SinglePassBlitKernels));
	}


	//____ _beginShape() _______________________________________________________
	/*
		Decodes the payload of a DrawShape command and prepares the colors of its segments.
		Returns false if nothing should be drawn.
	*/

	bool SoftBackend::_beginShape(Backend::ShapeKind kind, const uint16_t* pPayload, const Color* pColors)
	{
		if (m_blendMode == BlendMode::Ignore)
			return false;

		if (kind != ShapeKind::RoundedBox && kind != ShapeKind::Ring)
		{
			Base::throwError(ErrorLevel::SilentError, ErrorCode::RenderFailure, "Failed DrawShape operation. Unsupported kind of shape.",
				this, &TYPEINFO, __func__, __FILE__, __LINE__);
			return false;
		}

		// Check that we have the kernels needed.

		auto pKernels = m_pKernels[(int)m_canvasSoftFormat];

		if (!pKernels || !pKernels->pCoverageKernels[(int)m_blendMode] || !pKernels->pFillKernels[(int)TintMode::Flat][(int)m_blendMode])
		{
			char errorMsg[1024];

			snprintf(errorMsg, 1024, "Failed DrawShape operation. SoftBackend is missing fill or coverage kernel for BlendMode::%s onto surface of format %s.",
				toString(m_blendMode),
				toString(m_canvasSoftFormat));

			Base::throwError(ErrorLevel::SilentError, ErrorCode::RenderFailure, errorMsg, this, &TYPEINFO, __func__, __FILE__, __LINE__);
			return false;
		}

		m_shapeKind = kind;
		m_pShapeCoverageOp = pKernels->pCoverageKernels[(int)m_blendMode];

		if (kind == ShapeKind::RoundedBox)
		{
			const RoundedBoxPayload box = decodeRoundedBox(pPayload);
			auto has = [&box](RoundedBoxFlags flag) { return (box.flags & uint16_t(flag)) != 0; };

			m_roundedBox.rect = box.rect;

			for (int i = 0; i < 4; i++)
				m_roundedBox.radius[i] = box.radius[i];

			m_roundedBox.outline = box.outline;

			// Colors come first, then the colors of the tints, in the same order.

			const uint16_t* pTintWords = box.pTints;

			Color fillColor = has(RoundedBoxFlags::HasFill) ? *pColors++ : Color::Transparent;
			Color outlineColor = has(RoundedBoxFlags::HasOutline) ? *pColors++ : Color::Transparent;

			if (m_shapeSegments.size() < 2)
				m_shapeSegments.resize(2);

			_setupShapeSegment(m_shapeSegments[0], has(RoundedBoxFlags::HasFill), fillColor, has(RoundedBoxFlags::HasFillTint), pTintWords, pColors);
			_setupShapeSegment(m_shapeSegments[1], has(RoundedBoxFlags::HasOutline), outlineColor, has(RoundedBoxFlags::HasOutlineTint), pTintWords, pColors);
		}
		else
		{
			const RingPayload ring = decodeRing(pPayload);
			auto has = [&ring](RingFlags flag) { return (ring.flags & uint16_t(flag)) != 0; };
			auto sliceHas = [&ring](int slice, RingSliceFlags flag) { return (ring.sliceFlags(slice) & uint16_t(flag)) != 0; };

			const int nSlices = ring.nSlices;

			m_ringSliceSizes.resize(nSlices);
			for (int i = 0; i < nSlices; i++)
				m_ringSliceSizes[i] = ring.sliceSize(i);

			m_ring.rect = ring.rect;
			m_ring.thickness = ring.thickness;
			m_ring.outline = ring.outline;
			m_ring.bSquare = has(RingFlags::Square);
			m_ring.bBack = has(RingFlags::HasBack);
			m_ring.start = ring.start;
			m_ring.nSlices = nSlices;
			m_ring.pSliceSizes = m_ringSliceSizes.data();

			// Colors come first, then the colors of the tints, in the same order.

			const uint16_t* pTintWords = ring.pTints;

			Color outlineColor = has(RingFlags::HasOutline) ? *pColors++ : Color::Transparent;
			Color hubColor = has(RingFlags::HasHub) ? *pColors++ : Color::Transparent;
			Color backColor = has(RingFlags::HasBack) ? *pColors++ : Color::Transparent;

			const Color* pSliceColors = pColors;

			for (int i = 0; i < nSlices; i++)
				if (sliceHas(i, RingSliceFlags::Drawn))
					pColors++;

			int nSegments = SoftShapes::c_ringFirstSliceSegment + nSlices;
			if ((int)m_shapeSegments.size() < nSegments)
				m_shapeSegments.resize(nSegments);

			_setupShapeSegment(m_shapeSegments[SoftShapes::c_ringOutlineSegment], has(RingFlags::HasOutline), outlineColor, has(RingFlags::HasOutlineTint), pTintWords, pColors);
			_setupShapeSegment(m_shapeSegments[SoftShapes::c_ringHubSegment], has(RingFlags::HasHub), hubColor, has(RingFlags::HasHubTint), pTintWords, pColors);
			_setupShapeSegment(m_shapeSegments[SoftShapes::c_ringBackSegment], has(RingFlags::HasBack), backColor, has(RingFlags::HasBackTint), pTintWords, pColors);

			for (int i = 0; i < nSlices; i++)
			{
				const bool bDrawn = sliceHas(i, RingSliceFlags::Drawn);
				Color color = bDrawn ? *pSliceColors++ : Color::Transparent;

				_setupShapeSegment(m_shapeSegments[SoftShapes::c_ringFirstSliceSegment + i], bDrawn, color, sliceHas(i, RingSliceFlags::Tinted), pTintWords, pColors);
			}
		}

		return true;
	}

	//____ _drawShape() ________________________________________________________

	void SoftBackend::_drawShape(const RectI& clip, uint8_t* pOrigin, int pitch)
	{
		ShapeSink sink;
		sink.pBackend = this;
		sink.pOrigin = pOrigin;
		sink.pitch = pitch;
		sink.rowEnd = clip.y + clip.h;

		if (m_shapeKind == ShapeKind::RoundedBox)
			m_shapes.rasterizeRoundedBox(m_roundedBox, clip, &sink);
		else
			m_shapes.rasterizeRing(m_ring, clip, &sink);
	}

	// 2^24 / n for the edges of rastermaps less than four pixels wide, 0 for none.

	namespace
	{
		struct Recip24Table
		{
			int v[1024];

			constexpr Recip24Table() : v{}
			{
				for (int i = 1; i < 1024; i++)
					v[i] = (1 << 24) / i;
			}
		};

		constexpr Recip24Table c_recip24Table;
		constexpr const int* s_recip24 = c_recip24Table.v;
	}

	//____ _setRastermapColor() ________________________________________________
	// The values the kernels have for a color that is the same along a strip, and whether it
	// can be skipped or written. color is linear, with all tints in it.

	void SoftBackend::_setRastermapColor(int index, Color c)
	{
		int16_t* pColor = m_rastermapColors.data() + index * 8;

		pColor[0] = c.b;
		pColor[1] = c.g;
		pColor[2] = c.r;
		pColor[3] = c.a;

		pColor[4] = int16_t((c.b * c.a) >> 12);
		pColor[5] = int16_t((c.g * c.a) >> 12);
		pColor[6] = int16_t((c.r * c.a) >> 12);
		pColor[7] = c.a;

		// A color that is transparent can be skipped where a transparent source has no effect,
		// as for the segments of edgemaps. One that covers what was there can be written, unless
		// it gets a tint for each pixel that might not.

		uint8_t flags = 0;

		if (m_bRastermapSkipTransparent && c.a == 0)
			flags = c_rastermapTransparent;
		else if (m_blendMode == BlendMode::Replace || ((m_blendMode == BlendMode::Blend || m_blendMode == BlendMode::BlendFixedColor) && c.a == 4096 &&
				 (!m_bRastermapDeviceRow || m_softTint.isOpaque())))
			flags = c_rastermapOpaque;

		m_rastermapFlags[index] = flags;
	}

	//____ _beginRastermap() ___________________________________________________
	/*
		Prepares the colors of a rastermap to be drawn at dest: which kind each is of, see
		the header, and what it is if it is the same for all strips. Returns false if nothing
		should be drawn.

		A Tint of a color is over the rastermap, where a strip goes along x. The tint of the
		device is over the canvas, where a strip goes the way the flip has it.
	*/

	bool SoftBackend::_beginRastermap(Rastermap* pRastermap, CoordI dest, GfxFlip flip)
	{
		if (m_blendMode == BlendMode::Ignore)
			return false;

		const int nColors = pRastermap->nbColors();
		const SizeI size = pRastermap->pixelSize();

		const Transform& mtx = s_standardTransforms[int(flip)];
		const int xx = int(mtx.xx), xy = int(mtx.xy), yx = int(mtx.yx), yy = int(mtx.yy);

		const SoftTint& device = m_softTint;

		const bool bDeviceFlat = device.isFlat();
		const bool bDeviceAlong = !bDeviceFlat && ((xx != 0 && device.variesAlongX()) || (yx != 0 && device.variesAlongY()));
		const bool bDeviceAcross = !bDeviceFlat && ((xy != 0 && device.variesAlongX()) || (yy != 0 && device.variesAlongY()));

		const Color deviceFlat = bDeviceFlat ? device.flatColor() : Color::White;

		m_rastermapDeviceColor = deviceFlat;
		m_bRastermapDeviceColor = (deviceFlat.b != 4096 || deviceFlat.g != 4096 || deviceFlat.r != 4096 || deviceFlat.a != 4096);

		// Rastermaps of this backend are SoftRastermaps, which keep their Tints prepared.

		if (&pRastermap->typeInfo() != &SoftRastermap::TYPEINFO)
		{
			Base::throwError(ErrorLevel::SilentError, ErrorCode::RenderFailure, "Failed drawRastermap operation. The rastermap is not a SoftRastermap, as those made by the rastermap factory of the backend are.",
				this, &TYPEINFO, __func__, __FILE__, __LINE__);
			return false;
		}

		m_pRastermapTints = static_cast<SoftRastermap*>(pRastermap)->m_softTints.data();

		const bool bAlphaOnly = (m_canvasSoftFormat == SoftFormat::Alpha_8);

		m_bRastermapSkipTransparent = (m_blendMode != BlendMode::Replace && m_blendMode != BlendMode::BlendFixedColor && m_blendMode != BlendMode::Morph &&
									   !(bAlphaOnly && (m_blendMode == BlendMode::Multiply || m_blendMode == BlendMode::Min)));

		m_rastermapColors.assign((nColors + 1) * 8, 0);
		m_rastermapFlags.assign(nColors + 1, 0);
		m_rastermapFlags[0] = c_rastermapTransparent;

		auto pKernels = m_pKernels[(int)m_canvasSoftFormat];

		// Nothing that varies, as for most rastermaps: all colors are the same for all strips.

		if (!pRastermap->hasTints() && bDeviceFlat)
		{
			m_bRastermapPerPixel = false;
			m_bRastermapDynamic = false;
			m_bRastermapPerStrip = false;
			m_bRastermapDeviceRow = false;
			m_bRastermapDeviceRowPerStrip = false;
			m_bRastermapDevicePerStrip = false;

			m_pRastermapOp = pKernels ? pKernels->pRastermapKernels[0][(int)m_blendMode] : nullptr;

			if (!m_pRastermapOp)
				return _missingRastermapKernel();

			for (int i = 1; i <= nColors; i++)
				_setRastermapColor(i, pRastermap->colors()[i - 1].toLinear() * deviceFlat);

			return true;
		}

		m_rastermapKinds.assign(nColors + 1, c_rastermapFixed);
		m_rastermapBase.assign(nColors + 1, Color::Transparent);
		m_rastermapSlots.assign(nColors + 1, -1);

		// The kind of each color, by its own tint.

		bool bAnyRow = false, bAnyRowPerStrip = false, bAnyPerStrip = false;

		m_nRastermapRowSlots = 0;
		m_nRastermapColumnSlots = 0;

		for (int i = 1; i <= nColors; i++)
		{
			Tint* pTint = pRastermap->tints()[i - 1];

			if (!pTint)
			{
				m_rastermapBase[i] = pRastermap->colors()[i - 1].toLinear() * deviceFlat;
				continue;
			}

			// The Tint is kept prepared by the rastermap, without the color of the device,
			// which the colors made from it are multiplied by.

			const SoftTint& tint = m_pRastermapTints[i - 1];

			if (tint.isFlat())
				m_rastermapBase[i] = tint.flatColor() * deviceFlat;
			else if (m_bRastermapSkipTransparent && (tint.isTransparent() || deviceFlat.a == 0))
				m_rastermapBase[i] = Color::Transparent;
			else if (tint.variesAlongX())
			{
				m_rastermapKinds[i] = tint.variesAlongY() ? c_rastermapRowPerStrip : c_rastermapRow;
				m_rastermapSlots[i] = m_nRastermapRowSlots++;

				bAnyRow = true;
				bAnyRowPerStrip = bAnyRowPerStrip || tint.variesAlongY();
			}
			else
			{
				m_rastermapKinds[i] = c_rastermapPerStrip;
				m_rastermapSlots[i] = m_nRastermapColumnSlots++;
				bAnyPerStrip = true;
			}
		}

		// The tint of the device: a row of its own if colors are for each pixel anyway or it
		// varies along the strips, otherwise part of each color, for each strip.

		m_bRastermapPerPixel = bAnyRow || bDeviceAlong;
		m_bRastermapDeviceRow = !bDeviceFlat && m_bRastermapPerPixel;
		m_bRastermapDeviceRowPerStrip = m_bRastermapDeviceRow && bDeviceAcross;
		m_bRastermapDevicePerStrip = !bDeviceFlat && !m_bRastermapPerPixel;

		if (m_bRastermapDevicePerStrip)
		{
			for (int i = 1; i <= nColors; i++)
				m_rastermapKinds[i] = c_rastermapPerStrip;			// Those that were Fixed have no slot, their color is their flat one.

			bAnyPerStrip = true;
		}

		m_bRastermapDynamic = bAnyRow || bAnyPerStrip;
		m_bRastermapPerStrip = bAnyPerStrip || bAnyRowPerStrip || m_bRastermapDeviceRowPerStrip;

		// The kernel.

		m_pRastermapOp = pKernels ? pKernels->pRastermapKernels[m_bRastermapPerPixel ? 1 : 0][(int)m_blendMode] : nullptr;

		if (!m_pRastermapOp)
			return _missingRastermapKernel();

		// Colors that are the same for all strips, and what can be said beforehand of those
		// with a row: one that covers what was there all along can be written.

		for (int i = 1; i <= nColors; i++)
		{
			const uint8_t kind = m_rastermapKinds[i];

			if (kind == c_rastermapFixed)
				_setRastermapColor(i, m_rastermapBase[i]);
			else if (kind != c_rastermapPerStrip)
			{
				if (m_blendMode == BlendMode::Replace || ((m_blendMode == BlendMode::Blend || m_blendMode == BlendMode::BlendFixedColor) && m_pRastermapTints[i - 1].isOpaque() &&
					deviceFlat.a == 4096 && (!m_bRastermapDeviceRow || device.isOpaque())))
					m_rastermapFlags[i] = c_rastermapOpaque;
			}
		}

		return true;
	}

	//____ _missingRastermapKernel() ___________________________________________

	bool SoftBackend::_missingRastermapKernel()
	{
		char errorMsg[1024];

		snprintf(errorMsg, 1024, "Failed drawRastermap operation. SoftBackend is missing rastermap strip kernel%s for BlendMode::%s onto surface of format %s.",
			m_bRastermapPerPixel ? " for colors for each pixel" : "",
			toString(m_blendMode),
			toString(m_canvasSoftFormat));

		Base::throwError(ErrorLevel::SilentError, ErrorCode::RenderFailure, errorMsg, this, &TYPEINFO, __func__, __FILE__, __LINE__);
		return false;
	}

	//____ _tileRastermap() ____________________________________________________
	// Draws what is within clip of a rastermap repeated along x and y, one of the copies at
	// origo: each copy that reaches into clip, as a rastermap of its own.

	void SoftBackend::_tileRastermap(Rastermap* pRastermap, CoordI origo, GfxFlip flip, const RectI& clip, uint8_t* pOrigin, int pitch)
	{
		if (clip.w <= 0 || clip.h <= 0)
			return;

		const Transform& mtx = s_standardTransforms[int(flip)];
		const SizeI size = pRastermap->pixelSize();

		const int w = mtx.xx != 0 ? size.w : size.h;
		const int h = mtx.yy != 0 ? size.h : size.w;

		auto copyOf = [](int position, int length) { return position >= 0 ? position / length : -((-position + length - 1) / length); };

		const int xBeg = copyOf(clip.x - origo.x, w), xEnd = copyOf(clip.x + clip.w - 1 - origo.x, w) + 1;
		const int yBeg = copyOf(clip.y - origo.y, h), yEnd = copyOf(clip.y + clip.h - 1 - origo.y, h) + 1;

		for (int y = yBeg; y < yEnd; y++)
			for (int x = xBeg; x < xEnd; x++)
				_drawRastermap(pRastermap, { origo.x + x * w, origo.y + y * h }, flip, clip, pOrigin, pitch);
	}

	//____ _drawRastermap() ____________________________________________________
	/*
		Draws what is within clip of a rastermap at dest.

		Each row of the rastermap is a strip of pixels on the canvas: along a row
		or a column and from either end, as flip has it. The transform of the flip tells how
		far a step along x and along y of the canvas is in the rastermap, which is turned
		around here to steps on the canvas for a column and a row of the rastermap. Rows the
		rastermap keeps as one are drawn by one call.
	*/

	void SoftBackend::_drawRastermap(Rastermap* pRastermap, CoordI dest, GfxFlip flip, const RectI& clip, uint8_t* pOrigin, int pitch)
	{
		const Transform& mtx = s_standardTransforms[int(flip)];
		const int xx = int(mtx.xx), xy = int(mtx.xy), yx = int(mtx.yx), yy = int(mtx.yy);

		const SizeI size = pRastermap->pixelSize();
		const RectI area = RectI::overlap(clip, { dest.x, dest.y, xx != 0 ? size.w : size.h, yy != 0 ? size.h : size.w });

		if (area.w <= 0 || area.h <= 0)
			return;

		// Column and row of the rastermap at dest, and at the corners of what is to be drawn.

		const int originX = (xx + yx < 0) ? size.w - 1 : 0;
		const int originY = (xy + yy < 0) ? size.h - 1 : 0;

		const int dx0 = area.x - dest.x, dy0 = area.y - dest.y;
		const int dx1 = dx0 + area.w - 1, dy1 = dy0 + area.h - 1;

		const int columnA = originX + dx0 * xx + dy0 * yx, columnB = originX + dx1 * xx + dy1 * yx;
		const int rowA = originY + dx0 * xy + dy0 * yy, rowB = originY + dx1 * xy + dy1 * yy;

		const int columnBeg = std::min(columnA, columnB), columnEnd = std::max(columnA, columnB) + 1;
		const int rowBeg = std::min(rowA, rowB), rowEnd = std::max(rowA, rowB) + 1;

		// Steps on the canvas for a column and a row, and where column 0 of row 0 is.

		const int xPitch = m_canvasPixelBytes;

		const int columnPitch = xx * xPitch + yx * pitch;
		const int rowPitch = xy * xPitch + yy * pitch;

		uint8_t* pFirst = pOrigin + ptrdiff_t(dest.y - originX * yx - originY * yy) * pitch + ptrdiff_t(dest.x - originX * xx - originY * xy) * xPitch;

		//

		const int maxBands = std::max(pRastermap->maxBands(), 1);
		const int maxRowEdges = maxBands * std::max(pRastermap->maxEdges(), 1);

		if ((int)m_rastermapBands.size() < maxBands)
			m_rastermapBands.resize(maxBands);

		if ((int)m_rastermapEdges.size() < maxRowEdges)
			m_rastermapEdges.resize(maxRowEdges);

		RastermapBand* pBands = m_rastermapBands.data();
		RastermapEdge* pEdges = m_rastermapEdges.data();

		const int nColors = pRastermap->nbColors();

		// Colors that are not the same for all strips are made for the row being drawn, when
		// it has them. Rows of colors are for the columns drawn, and pointed at so that they
		// are indexed by column. A row that is made for each strip is only made for the
		// pixels the color has in it, from the first edge it is after to the edge after the
		// last: m_rastermapSpans has that for the colors in m_rastermapTouched.

		const int width = columnEnd - columnBeg;
		const bool bDynamic = m_bRastermapDynamic;

		const Color** pColorRows = nullptr;
		bool bDeviceRowMade = false;

		if (bDynamic)
		{
			m_rastermapStamps.assign(nColors + 1, -1);

			if ((int)m_rastermapSpans.size() < (nColors + 1) * 2)
				m_rastermapSpans.resize((nColors + 1) * 2);
		}

		if (m_bRastermapPerPixel)
		{
			m_rastermapRows.assign(nColors + 1, nullptr);
			pColorRows = m_rastermapRows.data();

			if ((int)m_rastermapRowBuffer.size() < (m_nRastermapRowSlots + 1) * width)
				m_rastermapRowBuffer.resize((m_nRastermapRowSlots + 1) * width);
		}

		auto canvasOf = [&](int column, int row) -> CoordI
		{
			return { dest.x + (column - originX) * xx + (row - originY) * xy, dest.y + (column - originX) * yx + (row - originY) * yy };
		};

		// Colors made from a Tint, by the color of the device.

		auto multiply = [this](Color* pColors, int n)
		{
			const int b = m_rastermapDeviceColor.b, g = m_rastermapDeviceColor.g, r = m_rastermapDeviceColor.r, a = m_rastermapDeviceColor.a;

			for (int i = 0; i < n; i++)
			{
				pColors[i].b = int16_t((pColors[i].b * b) >> 12);
				pColors[i].g = int16_t((pColors[i].g * g) >> 12);
				pColors[i].r = int16_t((pColors[i].r * r) >> 12);
				pColors[i].a = int16_t((pColors[i].a * a) >> 12);
			}
		};

		// Colors that are the same along a strip and not from one to the next, by a Tint of
		// their own or by that of the device: what they are for each row to be drawn, made
		// here in one go for each.

		const int nRowsDrawn = rowEnd - rowBeg;

		const Color* pDeviceColumn = nullptr;

		if (m_nRastermapColumnSlots > 0 || m_bRastermapDevicePerStrip)
		{
			if ((int)m_rastermapColumnBuffer.size() < (m_nRastermapColumnSlots + 1) * nRowsDrawn)
				m_rastermapColumnBuffer.resize((m_nRastermapColumnSlots + 1) * nRowsDrawn);

			for (int i = 1; i <= nColors; i++)
			{
				if (m_rastermapKinds[i] == c_rastermapPerStrip && m_rastermapSlots[i] >= 0)
				{
					Color* pColumn = m_rastermapColumnBuffer.data() + m_rastermapSlots[i] * nRowsDrawn;

					m_pRastermapTints[i - 1].generate(0, rowBeg, 0, 1, nRowsDrawn, pColumn);

					if (m_bRastermapDeviceColor)
						multiply(pColumn, nRowsDrawn);
				}
			}

			if (m_bRastermapDevicePerStrip)
			{
				Color* pColumn = m_rastermapColumnBuffer.data() + m_nRastermapColumnSlots * nRowsDrawn;
				const CoordI at = canvasOf(columnBeg, rowBeg);

				m_softTint.generate(at.x, at.y, xy, yy, nRowsDrawn, pColumn);
				pDeviceColumn = pColumn;
			}
		}

		// Color has pixels begin up to end of the row being set up.

		auto touch = [&](int color, int row, int begin, int end)
		{
			int* pSpan = m_rastermapSpans.data() + color * 2;

			if (m_rastermapStamps[color] != row)
			{
				m_rastermapStamps[color] = row;
				m_rastermapTouched.push_back(color);

				pSpan[0] = begin;
				pSpan[1] = end;
			}
			else
			{
				pSpan[0] = std::min(pSpan[0], begin);
				pSpan[1] = std::max(pSpan[1], end);
			}
		};

		auto makeColor = [&](int color, int row)
		{
			const uint8_t kind = m_rastermapKinds[color];

			if (kind == c_rastermapPerStrip)
			{
				const int slot = m_rastermapSlots[color];

				Color c = slot >= 0 ? m_rastermapColumnBuffer[slot * nRowsDrawn + (row - rowBeg)] : m_rastermapBase[color];

				if (pDeviceColumn)
					c = c * pDeviceColumn[row - rowBeg];

				_setRastermapColor(color, c);
			}
			else
			{
				Color* pRow = m_rastermapRowBuffer.data() + m_rastermapSlots[color] * width;

				int begin = columnBeg, end = columnEnd;

				if (kind == c_rastermapRow)
					m_rastermapStamps[color] = INT_MAX;					// Made once, for all strips.
				else
				{
					begin = std::max(m_rastermapSpans[color * 2], columnBeg);
					end = std::min(m_rastermapSpans[color * 2 + 1], columnEnd);
				}

				if (end > begin)
				{
					Color* pSpan = pRow + (begin - columnBeg);

					m_pRastermapTints[color - 1].generate(begin, row, 1, 0, end - begin, pSpan);

					if (m_bRastermapDeviceColor)
						multiply(pSpan, end - begin);
				}

				m_rastermapRows[color] = pRow - columnBeg;
			}
		};

		RastermapStrips strips;

		strips.colBeg = columnBeg;
		strips.colEnd = columnEnd;
		strips.pixelPitch = columnPitch;
		strips.stripPitch = rowPitch;
		strips.pColors = m_rastermapColors.data();
		strips.pColorFlags = m_rastermapFlags.data();
		strips.pColorRows = pColorRows;
		strips.pDeviceRow = m_bRastermapDeviceRow ? m_rastermapRowBuffer.data() + m_nRastermapRowSlots * width - columnBeg : nullptr;

		for (int row = rowBeg; row < rowEnd; )
		{
			const int nRows = m_bRastermapPerStrip ? 1 : std::min(pRastermap->sameRows(row), rowEnd - row);

			const int nBands = pRastermap->rowBands(row);

			if (nBands > 0)
			{
				int nEdges = 0;

				for (int b = 0; b < nBands; b++)
				{
					const Rastermap::Band from = pRastermap->band(row, b);
					RastermapBand& band = pBands[b];

					band.weight = from.height;
					band.pEdges = pEdges + nEdges;

					const int n = from.nEdges;

					for (int i = 0; i < n; i++)
					{
						const spx xTop = from.pTop[i], xBottom = from.pBottom[i];
						RastermapEdge& edge = pEdges[nEdges++];

						edge.begin = std::min(xTop, xBottom) * 4;
						edge.end = std::max(xTop, xBottom) * 4;
						edge.pixelBegin = edge.begin >> 8;
						edge.pixelEnd = (edge.end + 255) >> 8;

						// Most edges are less than four pixels wide, many of them upright, so no
						// branch on that and no division.

						const int width = edge.end - edge.begin;

						edge.inc = width < 1024 ? int(s_recip24[width]) : width <= 4096 ? (1 << 24) / width : 0;
						edge.color = from.pColors[i] <= nColors ? from.pColors[i] : 0;
					}

					band.pEdgesEnd = pEdges + nEdges;

					// The colors of the band that are to be made for this row, each with the
					// pixels from its edge to the end of the next one.

					if (bDynamic)
					{
						for (const RastermapEdge* pEdge = band.pEdges; pEdge < band.pEdgesEnd; pEdge++)
						{
							if (m_rastermapKinds[pEdge->color] != c_rastermapFixed && m_rastermapStamps[pEdge->color] != INT_MAX)
								touch(pEdge->color, row, pEdge->pixelBegin, pEdge + 1 < band.pEdgesEnd ? pEdge[1].pixelEnd : columnEnd);
						}
					}
				}

				if (bDynamic)
				{
					for (int color : m_rastermapTouched)
						makeColor(color, row);

					m_rastermapTouched.clear();
				}

				if (m_bRastermapDeviceRow && (!bDeviceRowMade || m_bRastermapDeviceRowPerStrip))
				{
					const CoordI at = canvasOf(columnBeg, row);

					m_softTint.generate(at.x, at.y, xx, yx, width, m_rastermapRowBuffer.data() + m_nRastermapRowSlots * width);
					bDeviceRowMade = true;
				}

				m_pRastermapOp(strips, pFirst + ptrdiff_t(row) * rowPitch, nRows, nBands, pBands, m_colTrans);
			}

			row += nRows;
		}
	}

	//____ _setupShapeSegment() ________________________________________________

	void SoftBackend::_setupShapeSegment(ShapeSegment& seg, bool bActive, Color color, bool bTint, const uint16_t*& pTintWords, const Color*& pTintColors)
	{
		seg.bActive = bActive;
		if (!bActive)
			return;

		Color linear = color.toLinear();

		if (bTint)
		{
			TintTools::DecodedTint tint;
			pTintWords = TintTools::decodeTint(pTintWords, pTintColors, tint);
			seg.tint.set(tint, linear);
		}
		else
			seg.tint.setFlat(linear);

		seg.bFlat = seg.tint.isFlat() && m_softTint.isFlat();

		if (seg.bFlat)
		{
			const Color c = seg.tint.flatColor() * m_softTint.flatColor();

			seg.mix[0] = int16_t((c.b * c.a) >> 12);
			seg.mix[1] = int16_t((c.g * c.a) >> 12);
			seg.mix[2] = int16_t((c.r * c.a) >> 12);
			seg.mix[3] = c.a;
		}

		// Kernel for fully covered runs, device tint applied by the kernel as for fills.

		seg.pFillOp = nullptr;
		seg.bFillRuns = false;

		if (seg.tint.isFlat())
		{
			auto pKernels = m_pKernels[(int)m_canvasSoftFormat];

			Color color = seg.tint.flatColor();

			BlendMode mode = m_blendMode;
			if (mode == BlendMode::Blend && color.a == 4096 && m_colTrans.bTintOpaque)
				mode = BlendMode::Replace;

			seg.fillColor = color;
			seg.pFillOp = pKernels->pFillKernels[(int)m_colTrans.mode][(int)mode];

			if (!seg.pFillOp && m_colTrans.mode == TintMode::GradientX)
			{
				seg.pFillOp = pKernels->pFillKernels[(int)TintMode::Flat][(int)mode];
				seg.bFillRuns = true;
			}
		}
	}

	//____ ShapeSink::segmentColors() ___________________________________________
	// Colors of a segment for coverage pixels, the same everywhere if flat, otherwise
	// for each pixel of the row.

	const int16_t* SoftBackend::ShapeSink::segmentColors(int segment, int y, int begin, int end, bool& bFlat)
	{
		SoftBackend* pB = pBackend;
		ShapeSegment& seg = pB->m_shapeSegments[segment];

		if (!seg.bActive)
			return nullptr;

		bFlat = seg.bFlat;
		if (seg.bFlat)
			return seg.mix;

		const int length = end - begin;
		Color* pColors = pB->_shapeBuffer(0, length);
		pB->_shapeSegmentColors(segment, begin, y, length, pColors);

		if ((int)pB->m_shapeMixBuffers.size() <= segment)
			pB->m_shapeMixBuffers.resize(segment + 1);

		auto& buffer = pB->m_shapeMixBuffers[segment];
		if ((int)buffer.size() < length * 4)
			buffer.resize(length * 4);

		int16_t* p = buffer.data();

		for (int i = 0; i < length; i++)
		{
			const Color& c = pColors[i];
			p[0] = int16_t((c.b * c.a) >> 12);
			p[1] = int16_t((c.g * c.a) >> 12);
			p[2] = int16_t((c.r * c.a) >> 12);
			p[3] = c.a;
			p += 4;
		}

		return buffer.data();
	}

	//____ ShapeSink::row() ____________________________________________________

	void SoftBackend::ShapeSink::row(int y, int nRuns, const SoftShapes::Run* pRuns, const CoveragePixel* pPixels)
	{
		pBackend->_drawShapeRuns(pOrigin, pitch, y, y + 1, nRuns, pRuns, pPixels, y + 1 < rowEnd ? y + 1 : -1);
	}

	//____ ShapeSink::rows() ___________________________________________________

	void SoftBackend::ShapeSink::rows(int yBeg, int yEnd, int nRuns, const SoftShapes::Run* pRuns, const CoveragePixel* pPixels)
	{
		pBackend->_drawShapeRuns(pOrigin, pitch, yBeg, yEnd, nRuns, pRuns, pPixels, yEnd < rowEnd ? yEnd : -1);
	}

	//____ _drawShapeRuns() ____________________________________________________
	/*
		Draws the same runs on rows yBeg up to yEnd. Fully covered runs are drawn with
		the fill kernels, tinted like fills. Partly covered pixels, with colors already
		mixed, are drawn with the coverage kernels.

		The span of the runs on prefetchRow, the row likely drawn next, is then prefetched,
		unless -1, to arrive while that row is rasterized. Without it, shapes drawn where
		the canvas isn't in cache spend much of their time waiting for it.
	*/

	void SoftBackend::_drawShapeRuns(uint8_t* pOrigin, int pitch, int yBeg, int yEnd, int nRuns, const SoftShapes::Run* pRuns, const CoveragePixel* pPixels, int prefetchRow)
	{
		auto pKernels = m_pKernels[(int)m_canvasSoftFormat];
		const int pixelBytes = m_canvasPixelBytes;
		const int nRows = yEnd - yBeg;

		for (int i = 0; i < nRuns; i++)
		{
			const SoftShapes::Run& run = pRuns[i];
			const int length = run.end - run.begin;

			if (run.segment >= 0)
			{
				// Run of fully covered pixels.

				ShapeSegment& seg = m_shapeSegments[run.segment];

				if (seg.tint.isFlat())
				{
					// Flat segment color, device tint applied by the kernel as for fills.

					FillOp_p pOp = seg.pFillOp;

					if (!pOp)
						continue;

					if (m_tintLayout == TintLayout::None)
					{
						uint8_t* pDst = pOrigin + yBeg * pitch + run.begin * pixelBytes;
						pOp(pDst, pixelBytes, pitch - length * pixelBytes, yEnd - yBeg, length, seg.fillColor, m_colTrans, { run.begin, yBeg });
					}
					else
					{
						_forTintSpans(RectI(run.begin, yBeg, length, yEnd - yBeg), seg.bFillRuns, [&](const RectI& sub)
						{
							uint8_t* pDst = pOrigin + sub.y * pitch + sub.x * pixelBytes;
							pOp(pDst, pixelBytes, pitch - sub.w * pixelBytes, sub.h, sub.w, seg.fillColor, m_colTrans, sub.pos());
						});
					}
				}
				else
				{
					// Segment tint varies, colors for each pixel.

					for (int y = yBeg; y < yEnd; y++)
					{
						Color* pColors = _shapeBuffer(0, length);
						_shapeSegmentColors(run.segment, run.begin, y, length, pColors);

						uint8_t* pDst = pOrigin + y * pitch + run.begin * pixelBytes;

						TintMode	savedMode = m_colTrans.mode;
						const Color* pSavedAxisX = m_colTrans.pTintAxisX;
						int			savedTintX = m_colTrans.tintRect.x;
						Color		savedFlatTint = m_colTrans.flatTintColor;

						FillOp_p pOp = pKernels->pFillKernels[(int)TintMode::GradientX][(int)m_blendMode];

						if (pOp)
						{
							m_colTrans.mode = TintMode::GradientX;
							m_colTrans.pTintAxisX = pColors;
							m_colTrans.tintRect.x = run.begin;

							pOp(pDst, pixelBytes, 0, 1, length, Color::White, m_colTrans, { run.begin, y });
						}
						else
						{
							// No GradientX kernels, draw runs of same color with Flat kernels.

							pOp = pKernels->pFillKernels[(int)TintMode::Flat][(int)m_blendMode];
							m_colTrans.mode = TintMode::Flat;

							int beg = 0;
							while (beg < length)
							{
								int end = beg + 1;
								while (end < length && pColors[end] == pColors[beg])
									end++;

								m_colTrans.flatTintColor = pColors[beg];
								pOp(pDst + beg * pixelBytes, pixelBytes, 0, 1, end - beg, Color::White, m_colTrans, { run.begin + beg, y });
								beg = end;
							}
						}

						m_colTrans.mode = savedMode;
						m_colTrans.pTintAxisX = pSavedAxisX;
						m_colTrans.tintRect.x = savedTintX;
						m_colTrans.flatTintColor = savedFlatTint;
					}
				}
			}
			else
			{
				// Partly covered pixels. A few pixels repeated on many rows, like the sides
				// of a box, are drawn column by column.

				const CoveragePixel* pMixed = pPixels;
				pPixels += length;

				if (nRows > 1 && length <= 4)
				{
					if ((int)m_coverageColumn.size() < nRows)
						m_coverageColumn.resize(nRows);

					for (int x = 0; x < length; x++)
					{
						std::fill(m_coverageColumn.begin(), m_coverageColumn.begin() + nRows, pMixed[x]);

						uint8_t* pDst = pOrigin + yBeg * pitch + (run.begin + x) * pixelBytes;
						m_pShapeCoverageOp(pDst, pitch, nRows, m_coverageColumn.data(), m_colTrans);
					}
				}
				else
				{
					for (int y = yBeg; y < yEnd; y++)
					{
						uint8_t* pDst = pOrigin + y * pitch + run.begin * pixelBytes;
						m_pShapeCoverageOp(pDst, pixelBytes, length, pMixed, m_colTrans);
					}
				}
			}
		}

		if (prefetchRow >= 0 && nRuns > 0)
		{
			const uint8_t* pRow = pOrigin + prefetchRow * pitch;
			const int beg = pRuns[0].begin * pixelBytes;
			const int end = pRuns[nRuns - 1].end * pixelBytes;

			for (int ofs = beg; ofs < end; ofs += int(kCacheLineSize))
				WAX_PREFETCH_FOR_WRITE(pRow + ofs);

			WAX_PREFETCH_FOR_WRITE(pRow + end - 1);
		}
	}

	//____ _shapeSegmentColors() _______________________________________________
	// Colors of a segment that isn't flat, including the device tint, for a row of pixels.

	void SoftBackend::_shapeSegmentColors(int segment, int x, int y, int length, Color* pOutput)
	{
		ShapeSegment& seg = m_shapeSegments[segment];

		seg.tint.generate(x, y, 1, 0, length, pOutput);

		if (!m_softTint.isFlat())
		{
			Color* pDevice = _shapeBuffer(1, length);
			m_softTint.generate(x, y, 1, 0, length, pDevice);

			for (int i = 0; i < length; i++)
				pOutput[i] = pOutput[i] * pDevice[i];
		}
		else if (!m_softTint.flatColor().isOpaqueWhite())
		{
			Color device = m_softTint.flatColor();

			for (int i = 0; i < length; i++)
				pOutput[i] = pOutput[i] * device;
		}
	}

	//____ _fadeByCoverage() _____________________________________________________
	// Tells if a partly covered pixel can be drawn by fading the source by its coverage, which
	// the fill kernels can do. Otherwise the coverage kernel draws it.
	//
	// Paint modes give the pixel the average of what they give the covered part and the original
	// pixel for the rest. That is the same as fading the source for Blend and for Replace with an
	// opaque color, which then is Blend. Effect modes are applied with a strength scaled by the
	// coverage, which is fading the source, except on alpha-only canvases where Multiply and Min
	// fade it towards 1 instead, as the alpha of the source is the value.

	bool SoftBackend::_fadeByCoverage(BlendMode mode, bool bOpaqueSource) const
	{
		switch (mode)
		{
			case BlendMode::Replace:
				return bOpaqueSource || !SoftFormatInfo::hasAlpha(m_canvasSoftFormat);	// Result is opaque on canvases without alpha.
			case BlendMode::Multiply:
			case BlendMode::Min:
				return m_canvasSoftFormat != SoftFormat::Alpha_8;
			case BlendMode::Morph:
				return false;
			default:
				return true;
		}
	}

	//____ _coveragePixel() _____________________________________________________
	// A pixel for the coverage kernel, covered by coverage (0 -> 4096) of color.

	SoftBackend::CoveragePixel SoftBackend::_coveragePixel(const Color& color, int coverage)
	{
		int alpha = (color.a * coverage) >> 12;

		CoveragePixel pixel;
		pixel.b = int16_t((color.b * alpha) >> 12);
		pixel.g = int16_t((color.g * alpha) >> 12);
		pixel.r = int16_t((color.r * alpha) >> 12);
		pixel.a = int16_t(alpha);
		pixel.coverage = int16_t(coverage);
		return pixel;
	}

	//____ _drawCoverageEdge() __________________________________________________
	// Draws a row or column of pixels, all covered by coverage (0 -> 4096) of color, with the
	// coverage kernel. The tint is applied as the fill kernels do. Pixel (x,y) is at
	// pOrigin + y * pitch + x * m_canvasPixelBytes.

	void SoftBackend::_drawCoverageEdge(CoverageOp_p pOp, const RectI& rect, int coverage, Color color, uint8_t* pOrigin, int pitch)
	{
		if (rect.w <= 0 || rect.h <= 0)
			return;

		bool bRow = rect.h == 1;
		int length = bRow ? rect.w : rect.h;

		if ((int)m_coverageEdge.size() < length)
			m_coverageEdge.resize(length);

		CoveragePixel* pPixels = m_coverageEdge.data();

		if (m_softTint.isFlat())
		{
			CoveragePixel pixel = _coveragePixel(color * m_softTint.flatColor(), coverage);
			for (int i = 0; i < length; i++)
				pPixels[i] = pixel;
		}
		else
		{
			Color* pColors = _shapeBuffer(0, length);
			m_softTint.generate(rect.x, rect.y, bRow ? 1 : 0, bRow ? 0 : 1, length, pColors);

			for (int i = 0; i < length; i++)
				pPixels[i] = _coveragePixel(pColors[i] * color, coverage);
		}

		uint8_t* pDst = pOrigin + rect.y * pitch + rect.x * m_canvasPixelBytes;
		pOp(pDst, bRow ? m_canvasPixelBytes : pitch, length, pPixels, m_colTrans);
	}

	//____ _drawTintedLine() ____________________________________________________
	// Draws a line with a Tint, which the line kernels don't support, with the coverage kernel.
	// It steps along the line as the line kernels do and draws the span of pixels across it at
	// each step with the colors of the tint. The parameters are those of the line kernels, with
	// majorBeg the coordinate of the first step along the main axis, which is x if bHorizontal,
	// and positions in canvas coordinates. Pixel (x,y) is at pOrigin + y * pitch + x * m_canvasPixelBytes.

	void SoftBackend::_drawTintedLine(CoverageOp_p pOp, bool bHorizontal, int majorBeg, int length, int width, int pos, int slope,
									  int clipStart, int clipEnd, Color color, uint8_t* pOrigin, int pitch)
	{
		for (int i = 0; i < length; i++, pos += slope)
		{
			int beg = std::max(pos, clipStart);
			int end = std::min(pos + width, clipEnd);
			if (beg >= end)
				continue;

			int first = beg >> 16;
			int nPixels = ((end - 1) >> 16) - first + 1;
			int major = majorBeg + i;

			Color* pColors = _shapeBuffer(0, nPixels);

			if (bHorizontal)
				m_softTint.generate(major, first, 0, 1, nPixels, pColors);
			else
				m_softTint.generate(first, major, 1, 0, nPixels, pColors);

			if ((int)m_coverageEdge.size() < nPixels)
				m_coverageEdge.resize(nPixels);

			CoveragePixel* pPixels = m_coverageEdge.data();

			for (int k = 0; k < nPixels; k++)
			{
				int pixelBeg = (first + k) << 16;
				int coverage = (std::min(end, pixelBeg + 65536) - std::max(beg, pixelBeg)) >> 4;

				pPixels[k] = _coveragePixel(color * pColors[k], coverage);
			}

			uint8_t* pDst = bHorizontal ? pOrigin + first * pitch + major * m_canvasPixelBytes
										: pOrigin + major * pitch + first * m_canvasPixelBytes;

			pOp(pDst, bHorizontal ? pitch : m_canvasPixelBytes, nPixels, pPixels, m_colTrans);
		}
	}

	//____ _beginCappedLine() __________________________________________________
	/*
		Prepares a line with caps for _drawCappedLine(). Returns false if nothing should be drawn.
	*/

	bool SoftBackend::_beginCappedLine(CoordSPX begin, CoordSPX end, spx thickness, LineCaps caps, Color color)
	{
		if (m_blendMode == BlendMode::Ignore)
			return false;

		auto pKernels = m_pKernels[(int)m_canvasSoftFormat];

		if (!pKernels || !pKernels->pClipLineKernels[(int)m_blendMode] || !pKernels->pCoverageKernels[(int)m_blendMode] ||
			!pKernels->pFillKernels[(int)TintMode::Flat][(int)m_blendMode])
		{
			char errorMsg[1024];

			snprintf(errorMsg, 1024, "Failed drawLine operation. SoftBackend is missing clipLine, fill or coverage kernel for BlendMode::%s onto surface of format %s.",
				toString(m_blendMode),
				toString(m_canvasSoftFormat));

			Base::throwError(ErrorLevel::SilentError, ErrorCode::RenderFailure, errorMsg, this, &TYPEINFO, __func__, __FILE__, __LINE__);
			return false;
		}

		if (!m_shapes.prepareLine({ begin, end, thickness, caps }, m_lineParts))
			return false;

		// Body, colored as lines without caps.

		m_pLineOp = pKernels->pClipLineKernels[(int)m_blendMode];
		m_pTintedLineOp = m_softTint.isFlat() ? nullptr : pKernels->pCoverageKernels[(int)m_blendMode];

		m_tintedLineColor = color.toLinear();
		m_lineColor = m_tintColor != Color::White ? m_tintedLineColor * m_tintColor : m_tintedLineColor;

		// Ends, as shapes of one segment.

		m_pShapeCoverageOp = pKernels->pCoverageKernels[(int)m_blendMode];

		if (m_shapeSegments.empty())
			m_shapeSegments.resize(1);

		const uint16_t* pNoTint = nullptr;
		const Color* pNoTintColors = nullptr;
		_setupShapeSegment(m_shapeSegments[0], true, color, false, pNoTint, pNoTintColors);

		return true;
	}

	//____ _drawCappedLine() ___________________________________________________

	void SoftBackend::_drawCappedLine(const RectI& clip, uint8_t* pOrigin, int pitch)
	{
		const SoftShapes::LineParts& parts = m_lineParts;

		if (parts.bodyBeg < parts.bodyEnd)
		{
			const bool bAlongX = parts.bAlongX;

			const int majorBeg = std::max(parts.bodyBeg, bAlongX ? clip.x : clip.y);
			const int majorEnd = std::min(parts.bodyEnd, bAlongX ? clip.x + clip.w : clip.y + clip.h);
			const int clipStart = (bAlongX ? clip.y : clip.x) << 16;
			const int clipEnd = (bAlongX ? clip.y + clip.h : clip.x + clip.w) << 16;

			if (majorBeg < majorEnd)
			{
				// Skipped if outside the clip rectangle, also so that pos fits.

				const int64_t pos = parts.bodyPos + ((int64_t(majorBeg - parts.bodyBeg) * parts.bodySlope24 + 128) >> 8);
				const int64_t posLast = pos + int64_t(parts.bodySlope) * (majorEnd - majorBeg - 1);

				if (std::max(pos, posLast) + parts.bodyWidth > clipStart && std::min(pos, posLast) < clipEnd)
				{
					const int length = majorEnd - majorBeg;

					if (m_pTintedLineOp)
						_drawTintedLine(m_pTintedLineOp, bAlongX, majorBeg, length, parts.bodyWidth, int(pos), parts.bodySlope,
										clipStart, clipEnd, m_tintedLineColor, pOrigin, pitch);
					else
					{
						const int rowInc = bAlongX ? m_canvasPixelBytes : pitch;
						const int pixelInc = bAlongX ? pitch : m_canvasPixelBytes;

						m_pLineOp(clipStart, clipEnd, pOrigin + majorBeg * rowInc, rowInc, pixelInc, length, parts.bodyWidth, int(pos),
								  parts.bodySlope, m_lineColor, m_colTrans, { 0,0 });
					}
				}
			}
		}

		ShapeSink sink;
		sink.pBackend = this;
		sink.pOrigin = pOrigin;
		sink.pitch = pitch;
		sink.rowEnd = clip.y + clip.h;

		for (int i = 0; i < parts.nParts; i++)
			m_shapes.rasterizeLinePart(i, clip, &sink);
	}

	//____ _shapeBuffer() ______________________________________________________

	Color* SoftBackend::_shapeBuffer(int index, int length)
	{
		auto& buffer = m_shapeBuffers[index];
		if ((int)buffer.size() < length)
			buffer.resize(length);
		return buffer.data();
	}

} // namespace wax
