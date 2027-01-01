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
#include <wax_softkernels_bgr565srgb_extras.h>
#include <wax_c_softkernels_bgr565srgb_extras.h>
#include <wax_c_softgfx.h>

#include <cstring>

using namespace wax;

//____ _pack565() _____________________________________________________________
// Packs 8-bit channels into a BGR_565 pixel, rounding each to the nearest step.

static inline uint16_t _pack565(int b, int g, int r)
{
	return (SoftBackend::s_round_channel_5[b] >> 3) | (uint16_t(SoftBackend::s_round_channel_6[g]) << 3) | (uint16_t(SoftBackend::s_round_channel_5[r]) << 8);
}

//____ _fill_bgr565srgb_noblend_notint() ____________________________________________________________

static void _fill_bgr565srgb_noblend_notint(uint8_t* pDst, int pitchX, int pitchY, int nLines, int lineLength, Color col, const SoftBackend::ColTrans& tint, CoordI patchPos)
{
	// Generate our 32-bit double-pixel.

	const uint8_t* pPackTab = Color::packSRGBTab;

	int16_t b = pPackTab[col.b];
	int16_t g = pPackTab[col.g];
	int16_t r = pPackTab[col.r];


	uint16_t pixel = _pack565(b, g, r);

	uint8_t higherByte = uint8_t(pixel >> 8);
	uint8_t lowerByte = uint8_t(pixel);

	uint32_t doublePixel = lowerByte | (uint32_t(higherByte) << 8);
	doublePixel |= doublePixel << 16;

	// Fill loop
	//
	// Alignment is checked for each line since the line pitch does not have to
	// be a multiple of four (odd canvas width), which makes every other line
	// start on an address that is not aligned for the 32-bit writes.

	for (int y = 0; y < nLines; y++)
	{
		int pixels = lineLength;

		if( (intptr_t(pDst) & 0x3) != 0 && pixels > 0 )
		{
			* ((uint16_t*)pDst) = (uint16_t) doublePixel;
			pDst += 2;
			pixels--;
		}

		for (int x = 0; x < pixels/2; x++)
		{
			* ((uint32_t*)pDst) = doublePixel;
			pDst += 4;
		}

		if( pixels & 0x1 )
		{
			* ((uint16_t*)pDst) = (uint16_t) doublePixel;
			pDst += 2;
		}

		pDst += pitchY;
	}
}

//____ _straight_blit_bgr565srgb_to_same_notint_noblend() ____________________________________________________________

static void _straight_blit_bgr565srgb_to_same_notint_noblend(const uint8_t* pSrc, uint8_t* pDst, const SoftSurface* pSrcSurf, const SoftBackend::Pitches& pitches, int nLines, int lineLength, const SoftBackend::ColTrans& tint, CoordI patchPos, const Transform * pMatrix)
{
	if( pitches.srcX == 2 && pitches.dstX == 2 )
	{
		// Straight copy of whole lines. We leave alignment to memcpy since neither
		// source nor destination are guaranteed to be 32-bit aligned on every line.

		const int lineBytes = lineLength * 2;

		for (int y = 0; y < nLines; y++)
		{
			std::memcpy(pDst, pSrc, lineBytes);

			pSrc += lineBytes + pitches.srcY;
			pDst += lineBytes + pitches.dstY;
		}
	}
	else
	{
		for (int y = 0; y < nLines; y++)
		{
			for (int x = 0; x < lineLength; x++)
			{
				* ((uint16_t*)pDst) = * ((uint16_t*) pSrc);
				pSrc += pitches.srcX;
				pDst += pitches.dstX;
			}

			pSrc += pitches.srcY;
			pDst += pitches.dstY;
		}
	}
}

//____ _straight_blit_index8srgb_to_bgr565srgb_notint_noblend() ____________________________________________________________

static void _straight_blit_index8srgb_to_bgr565srgb_notint_noblend(const uint8_t* pSrc, uint8_t* pDst, const SoftSurface* pSrcSurf, const SoftBackend::Pitches& pitches, int nLines, int lineLength, const SoftBackend::ColTrans& tint, CoordI patchPos, const Transform * pMatrix)
{
	auto pPalette = pSrcSurf->palette();

	// Copy loop

	for (int y = 0; y < nLines; y++)
	{
		for (int x = 0; x < lineLength; x++)
		{
			uint32_t col = ((uint32_t*)pPalette)[*pSrc];

			uint16_t out = _pack565(col & 0xFF, (col >> 8) & 0xFF, (col >> 16) & 0xFF);
			* (uint16_t*)pDst = out;
			pSrc += pitches.srcX;
			pDst += pitches.dstX;
		}

		pSrc += pitches.srcY;
		pDst += pitches.dstY;
	}
}

//____ _straight_blit_index8srgb_to_bgr565srgb_notint_blend() ____________________________________________________________
/*
static void _straight_blit_index8srgb_to_bgr565srgb_notint_blend(const uint8_t* pSrc, uint8_t* pDst, const SoftSurface* pSrcSurf, const SoftBackend::Pitches& pitches, int nLines, int lineLength, const SoftBackend::ColTrans& tint, CoordI patchPos, const Transform * pMatrix)
{
	auto pPalette = pSrcSurf->palette();

	// Copy loop

	for (int y = 0; y < nLines; y++)
	{
		for (int x = 0; x < lineLength; x++)
		{
			Color8 col = pPalette[*pSrc];

			int alpha = SoftBackend::s_mulTab[col.a];
			int invAlpha = 65536 - alpha;

			uint16_t back = * ((uint16_t*)pDst);

			int backR = (back >> 11);
			int backG = (back >> 5) & 0x3F;
			int backB = back & 0x1F;

			int outB = (backB * invAlpha + col.b * (alpha>>3)) >> 16;
			int outG = (backG * invAlpha + col.g * (alpha>>2)) >> 16;
			int outR = (backR * invAlpha + col.r * (alpha>>3)) >> 16;

			uint16_t out = outB | (outG << 5) | (outR << 11 );

			* (uint16_t*)pDst = out;
			pSrc += pitches.srcX;
			pDst += pitches.dstX;
		}

		pSrc += pitches.srcY;
		pDst += pitches.dstY;
	}
}
*/


//____ _straight_blit_alpha8_to_bgr565srgb_notint_blend() ____________________________________________________________
/*
static void _straight_blit_alpha8_to_bgr565srgb_notint_blend(const uint8_t* pSrc, uint8_t* pDst, const SoftSurface* pSrcSurf, const SoftBackend::Pitches& pitches, int nLines, int lineLength, const SoftBackend::ColTrans& tint, CoordI patchPos, const Transform * pMatrix)
{
	// Copy loop

	for (int y = 0; y < nLines; y++)
	{
		for (int x = 0; x < lineLength; x++)
		{
			int alpha = SoftBackend::s_mulTab[* pSrc];
			int invAlpha = 65536 - alpha;

			uint16_t back = * ((uint16_t*)pDst);

			int backR = (back >> 11);
			int backG = (back >> 5) & 0x3F;
			int backB = back & 0x1F;

			int outB = (backB * invAlpha + 31 * alpha) >> 16;
			int outG = (backG * invAlpha + 63 * alpha) >> 16;
			int outR = (backR * invAlpha + 31 * alpha) >> 16;

			uint16_t out = outB | (outG << 5) | (outR << 11 );

			* (uint16_t*)pDst = out;
			pSrc += pitches.srcX;
			pDst += pitches.dstX;
		}

		pSrc += pitches.srcY;
		pDst += pitches.dstY;
	}
}
*/



//____ _straight_blit_alpha8_to_bgr565srgb_flattint_blend() ____________________________________________________________
/*
static void _straight_blit_alpha8_to_bgr565srgb_flattint_blend(const uint8_t* pSrc, uint8_t* pDst, const SoftSurface* pSrcSurf, const SoftBackend::Pitches& pitches, int nLines, int lineLength, const SoftBackend::ColTrans& tint, CoordI patchPos, const Transform * pMatrix)
{

	uint8_t srcR = Color::packLinearTab[tint.flatTintColor.r] >> 3;
	uint8_t srcG = Color::packLinearTab[tint.flatTintColor.g] >> 2;
	uint8_t srcB = Color::packLinearTab[tint.flatTintColor.b] >> 3;

	// Copy loop

	for (int y = 0; y < nLines; y++)
	{
		for (int x = 0; x < lineLength; x++)
		{
			int alpha = (SoftBackend::s_mulTab[* pSrc] * tint.flatTintColor.a) >> 12;
			int invAlpha = 65536 - alpha;

			uint16_t back = * ((uint16_t*)pDst);

			int backR = (back >> 11);
			int backG = (back >> 5) & 0x3F;
			int backB = back & 0x1F;

			int outB = (backB * invAlpha + srcB * alpha) >> 16;
			int outG = (backG * invAlpha + srcG * alpha) >> 16;
			int outR = (backR * invAlpha + srcR * alpha) >> 16;

			uint16_t out = outB | (outG << 5) | (outR << 11 );

			* (uint16_t*)pDst = out;
			pSrc += pitches.srcX;
			pDst += pitches.dstX;
		}

		pSrc += pitches.srcY;
		pDst += pitches.dstY;
	}
}
*/

//____ _straight_blit_bgrxa8srgb_to_bgr565srgb_notint_noblend() ____________________________________________________________

static void _straight_blit_bgrxa8srgb_to_bgr565srgb_notint_noblend(const uint8_t* pSrc, uint8_t* pDst, const SoftSurface* pSrcSurf, const SoftBackend::Pitches& pitches, int nLines, int lineLength, const SoftBackend::ColTrans& tint, CoordI patchPos, const Transform * pMatrix)
{

	// Copy loop

	for (int y = 0; y < nLines; y++)
	{
		for (int x = 0; x < lineLength; x++)
		{
			uint32_t col = *((uint32_t*)pSrc);

			uint16_t out = _pack565(col & 0xFF, (col >> 8) & 0xFF, (col >> 16) & 0xFF);
			* (uint16_t*)pDst = out;

			pSrc += pitches.srcX;
			pDst += pitches.dstX;
		}

		pSrc += pitches.srcY;
		pDst += pitches.dstY;
	}
}

//____ _straight_blit_bgra8srgb_to_bgr565srgb_notint_blend() ____________________________________________________________
/*
static void _straight_blit_bgra8srgb_to_bgr565srgb_notint_blend(const uint8_t* pSrc, uint8_t* pDst, const SoftSurface* pSrcSurf, const SoftBackend::Pitches& pitches, int nLines, int lineLength, const SoftBackend::ColTrans& tint, CoordI patchPos, const Transform * pMatrix)
{

	// Copy loop

	for (int y = 0; y < nLines; y++)
	{
		for (int x = 0; x < lineLength; x++)
		{
			Color8 col = * (Color8*) pSrc;

			int alpha = SoftBackend::s_mulTab[col.a];
			int invAlpha = 65536 - alpha;

			uint16_t back = * ((uint16_t*)pDst);

			int backR = (back >> 11);
			int backG = (back >> 5) & 0x3F;
			int backB = back & 0x1F;

			int outB = (backB * invAlpha + col.b * (alpha>>3)) >> 16;
			int outG = (backG * invAlpha + col.g * (alpha>>2)) >> 16;
			int outR = (backR * invAlpha + col.r * (alpha>>3)) >> 16;

			uint16_t out = outB | (outG << 5) | (outR << 11 );

			* (uint16_t*)pDst = out;
			pSrc += pitches.srcX;
			pDst += pitches.dstX;
		}

		pSrc += pitches.srcY;
		pDst += pitches.dstY;
	}
}
*/

//____ _blit_alpha8_to_bgr565srgb_blend() ______________________________________
//
// Blends one color onto the canvas through an Alpha_8 surface, which is how text
// and tinted glyphs are drawn. Gives the same pixels as the generic kernels, but
// in one pass and without touching the canvas where the source is transparent or
// converting it where the result is the plain color.

static inline void _blit_alpha8_to_bgr565srgb_blend(const uint8_t* pSrc, uint8_t* pDst, const SoftBackend::Pitches& pitches, int nLines, int lineLength, Color color)
{
	const int srcPitchX = pitches.srcX;
	const int srcPitchY = pitches.srcY;
	const int dstPitchX = pitches.dstX;
	const int dstPitchY = pitches.dstY;

	const int colB = color.b;
	const int colG = color.g;
	const int colR = color.r;
	const int colA = color.a;

	const int16_t* pUnpackAlpha = Color::unpackLinearTab;
	const uint8_t* pPack = Color::packSRGBTab;
	const int16_t* pChannel5 = SoftBackend::s_channel_5_sRGB;
	const int16_t* pChannel6 = SoftBackend::s_channel_6_sRGB;

	const uint16_t solidPixel = _pack565(pPack[colB], pPack[colG], pPack[colR]);

	// Transparent pixels are skipped four at a time when both surfaces are read in order.

	const bool bSkipRuns = (srcPitchX == 1 && dstPitchX == 2);

	for (int y = 0; y < nLines; y++)
	{
		int x = 0;

		while (x < lineLength)
		{
			if (bSkipRuns)
			{
				while (x + 4 <= lineLength)
				{
					uint32_t four;
					std::memcpy(&four, pSrc, 4);
					if (four != 0)
						break;

					pSrc += 4;
					pDst += 8;
					x += 4;
				}

				if (x == lineLength)
					break;
			}

			int coverage = *pSrc;

			if (coverage != 0)
			{
				int alpha = (pUnpackAlpha[coverage] * colA) >> 12;

				if (alpha == 4096)
				{
					*(uint16_t*)pDst = solidPixel;
				}
				else
				{
					int invAlpha = 4096 - alpha;

					uint16_t back = *(uint16_t*)pDst;

					int backR = pChannel5[back >> 11];
					int backG = pChannel6[(back >> 5) & 0x3F];
					int backB = pChannel5[back & 0x1F];

					int outB = (backB * invAlpha + colB * alpha) >> 12;
					int outG = (backG * invAlpha + colG * alpha) >> 12;
					int outR = (backR * invAlpha + colR * alpha) >> 12;

					*(uint16_t*)pDst = _pack565(pPack[outB], pPack[outG], pPack[outR]);
				}
			}

			pSrc += srcPitchX;
			pDst += dstPitchX;
			x++;
		}

		pSrc += srcPitchY;
		pDst += dstPitchY;
	}
}

//____ _straight_blit_alpha8_to_bgr565srgb_notint_blend() ______________________

static void _straight_blit_alpha8_to_bgr565srgb_notint_blend(const uint8_t* pSrc, uint8_t* pDst, const SoftSurface* pSrcSurf, const SoftBackend::Pitches& pitches, int nLines, int lineLength, const SoftBackend::ColTrans& tint, CoordI patchPos, const Transform * pMatrix)
{
	_blit_alpha8_to_bgr565srgb_blend(pSrc, pDst, pitches, nLines, lineLength, Color::White);
}

//____ _straight_blit_alpha8_to_bgr565srgb_flattint_blend() ____________________

static void _straight_blit_alpha8_to_bgr565srgb_flattint_blend(const uint8_t* pSrc, uint8_t* pDst, const SoftSurface* pSrcSurf, const SoftBackend::Pitches& pitches, int nLines, int lineLength, const SoftBackend::ColTrans& tint, CoordI patchPos, const Transform * pMatrix)
{
	_blit_alpha8_to_bgr565srgb_blend(pSrc, pDst, pitches, nLines, lineLength, tint.flatTintColor);
}

static uint16_t s_fixedBlendCache[256];
static Color	s_fixedBlendCacheFgColor = Color::Undefined;
static Color	s_fixedBlendCacheBgColor = Color::Undefined;

//____ updateFixedBlendCache() ___________________________________________

static void updateFixedBlendCache( Color bgCol, Color fgCol )
{
	s_fixedBlendCacheBgColor = bgCol;
	s_fixedBlendCacheFgColor = bgCol;

	int backB = bgCol.b;
	int backG = bgCol.g;
	int backR = bgCol.r;

	int frontB = fgCol.b;
	int frontG = fgCol.g;
	int frontR = fgCol.r;

	for( int i = 0 ; i < 256 ; i++ )
	{
		int alpha = (fgCol.a * i) / 255;
		int invAlpha = 4096 - alpha;

		uint16_t out = _pack565(Color::packSRGBTab[(backB * invAlpha + frontB * alpha)/4096],
								Color::packSRGBTab[(backG * invAlpha + frontG * alpha)/4096],
								Color::packSRGBTab[(backR * invAlpha + frontR * alpha)/4096]);
		s_fixedBlendCache[i] = out;
	}
}



//____ _straight_blit_alpha8_to_bgr565srgb_no_or_flat_tint_fixedblend() ____________________________________________________________

static void _straight_blit_alpha8_to_bgr565srgb_no_or_flat_tint_fixedblend(const uint8_t* pSrc, uint8_t* pDst, const SoftSurface* pSrcSurf, const SoftBackend::Pitches& pitches, int nLines, int lineLength, const SoftBackend::ColTrans& tint, CoordI patchPos, const Transform * pMatrix)
{
	// Setup conversion table

	if( s_fixedBlendCacheBgColor != tint.fixedBlendColor || s_fixedBlendCacheFgColor != tint.flatTintColor )
		updateFixedBlendCache(tint.fixedBlendColor, tint.flatTintColor );

	// Copy loop

	for (int y = 0; y < nLines; y++)
	{
		for (int x = 0; x < lineLength; x++)
		{
			* (uint16_t*)pDst = s_fixedBlendCache[* pSrc];
			pSrc += pitches.srcX;
			pDst += pitches.dstX;
		}

		pSrc += pitches.srcY;
		pDst += pitches.dstY;
	}
}


//____ wax_addExtraSoftKernelsForBGR565sRGBCanvas() __________________________________

#ifdef __cplusplus
extern "C" {
#endif
WAX_EXPORT int	wax_addExtraSoftKernelsForBGR565sRGBCanvas( wax_obj backend )
{
	auto pBackend = static_cast<SoftBackend*>(reinterpret_cast<Object*>(backend));

	return addExtraSoftKernelsForBGR565sRGBCanvas(pBackend);
}
#ifdef __cplusplus
}
#endif

//____ addExtraSoftKernelsForBGR565sRGBCanvas() __________________________________

bool wax::addExtraSoftKernelsForBGR565sRGBCanvas( SoftBackend * pBackend )
{
	pBackend->setFillKernel( TintMode::None, BlendMode::Replace, SoftFormat::RGB_565_sRGB, &_fill_bgr565srgb_noblend_notint );

	pBackend->setStraightBlitKernel( SoftFormat::RGB_565_sRGB, SoftBackend::ReadOp::Normal, TintMode::None, BlendMode::Replace, SoftFormat::RGB_565_sRGB, _straight_blit_bgr565srgb_to_same_notint_noblend );


	pBackend->setStraightBlitKernel( SoftFormat::Index_8_sRGB, SoftBackend::ReadOp::Normal, TintMode::None, BlendMode::Replace, SoftFormat::RGB_565_sRGB, _straight_blit_index8srgb_to_bgr565srgb_notint_noblend );
/*
	pBackend->setStraightBlitKernel( SoftFormat::Index_8_sRGB, SoftBackend::ReadOp::Normal, TintMode::None, BlendMode::Blend, SoftFormat::RGB_565_sRGB, _straight_blit_index8sRGB_to_bgr565srgb_notint_blend );


	pBackend->setStraightBlitKernel( SoftFormat::Alpha_8, SoftBackend::ReadOp::Normal, TintMode::None, BlendMode::Blend, SoftFormat::RGB_565_sRGB, _straight_blit_alpha8_to_bgr565srgb_notint_blend );

	pBackend->setStraightBlitKernel( SoftFormat::Alpha_8, SoftBackend::ReadOp::Normal, TintMode::Flat, BlendMode::Blend, SoftFormat::RGB_565_sRGB, _straight_blit_alpha8_to_bgr565srgb_flattint_blend );
 */

	pBackend->setStraightBlitKernel( SoftFormat::Alpha_8, SoftBackend::ReadOp::Normal, TintMode::None, BlendMode::Blend, SoftFormat::RGB_565_sRGB, _straight_blit_alpha8_to_bgr565srgb_notint_blend );

	pBackend->setStraightBlitKernel( SoftFormat::Alpha_8, SoftBackend::ReadOp::Normal, TintMode::Flat, BlendMode::Blend, SoftFormat::RGB_565_sRGB, _straight_blit_alpha8_to_bgr565srgb_flattint_blend );

	pBackend->setStraightBlitKernel( SoftFormat::Alpha_8, SoftBackend::ReadOp::Normal, TintMode::None, BlendMode::BlendFixedColor, SoftFormat::RGB_565_sRGB, _straight_blit_alpha8_to_bgr565srgb_no_or_flat_tint_fixedblend );

	pBackend->setStraightBlitKernel( SoftFormat::Alpha_8, SoftBackend::ReadOp::Normal, TintMode::Flat, BlendMode::BlendFixedColor, SoftFormat::RGB_565_sRGB, _straight_blit_alpha8_to_bgr565srgb_no_or_flat_tint_fixedblend );


	pBackend->setStraightBlitKernel( SoftFormat::ARGB_8_sRGB, SoftBackend::ReadOp::Normal, TintMode::None, BlendMode::Replace, SoftFormat::RGB_565_sRGB, _straight_blit_bgrxa8srgb_to_bgr565srgb_notint_noblend );
/*
	pBackend->setStraightBlitKernel( SoftFormat::XRGB_8_sRGB, SoftBackend::ReadOp::Normal, TintMode::None, BlendMode::Replace, SoftFormat::RGB_565_sRGB, _straight_blit_bgrxa8srgb_to_bgr565srgb_notint_noblend );

	pBackend->setStraightBlitKernel( SoftFormat::ARGB_8_sRGB, SoftBackend::ReadOp::Normal, TintMode::None, BlendMode::Blend, SoftFormat::RGB_565_sRGB, _straight_blit_bgra8srgb_to_bgr565srgb_notint_blend );
*/

	return true;
};

