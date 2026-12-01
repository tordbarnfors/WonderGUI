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
#include <wax_c_internal.h>
#include <wax_base.h>

using namespace wax;

void convertSurfaceBlueprint(Surface::Blueprint* pDest, const wax_surfaceBP* pSource)
{
	if( pSource->byteOrder != WAX_BYTEORDER_NATIVE )
		pDest->bigEndian = (pSource->byteOrder == WAX_BYTEORDER_BIG_ENDIAN);
	pDest->canvas = pSource->canvas;
	pDest->colorSpace = (ColorSpace)pSource->colorSpace;
	pDest->fillColor = pSource->useFillColor ? Color(pSource->fillColor.r, pSource->fillColor.g, pSource->fillColor.b, pSource->fillColor.a) : Color::Undefined;
	pDest->palette = (Color8*)pSource->palette;
	pDest->paletteCapacity = pSource->paletteCapacity;
	pDest->paletteSize = pSource->paletteSize;
	pDest->palette = (Color8*)pSource->palette;
	pDest->dynamic = pSource->dynamic;
	pDest->format = (PixelFormat)pSource->format;
	pDest->identity = pSource->identity;
	pDest->mipmap = pSource->mipmap;

	if( pSource->restorer )
	{
		wax_restorer_func pFunc = pSource->restorer;
		void * pData = pSource->restorerData;

		pDest->restorer = [pFunc,pData](Surface * pSurface) { return pFunc( static_cast<Object*>(pSurface), pData ) != 0; };
	}

	pDest->sampleMethod = (SampleMethod)pSource->sampleMethod;
	pDest->scale = pSource->scale;
	pDest->size.w = pSource->size.w;
	pDest->size.h = pSource->size.h;
	pDest->tiling = pSource->tiling;
}

void convertEdgemapBlueprint(Edgemap::Blueprint* pDest, const wax_edgemapBP* pSource, Tint_p * pSpaceForTints )
{
	pDest->colors		= (Color*) pSource->colors;
	pDest->segments		= pSource->segments;
	pDest->size			= { pSource->size.w, pSource->size.h };
	pDest->tiling		= pSource->tiling != 0;

	if( pSource->tints != nullptr )
	{
		for( int i = 0 ; i < pSource->segments ; i++ )
			pSpaceForTints[i] = static_cast<Tint*>(reinterpret_cast<Object*>(pSource->tints[i]));

		pDest->tints = pSpaceForTints;
	}
	else
		pDest->tints		= nullptr;
}

void convertRastermapBlueprint(Rastermap::Blueprint* pDest, const wax_rastermapBP* pSource)
{
	pDest->colors		= pSource->colors;
	pDest->edges		= pSource->edges;
	pDest->layout		= (Rastermap::Layout) pSource->layout;
	pDest->size			= { pSource->size.w, pSource->size.h };
	pDest->tiling		= pSource->tiling != 0;
}

void convertWarpmapBlueprint(Warpmap::Blueprint* pDest, const wax_warpmapBP* pSource)
{
	pDest->size			= { pSource->size.w, pSource->size.h };
	if( pSource->triangles > 0 )
		pDest->triangles	= pSource->triangles;
	pDest->uPeriod		= pSource->uPeriod;
	if( pSource->vertices > 0 )
		pDest->vertices		= pSource->vertices;
	pDest->vPeriod		= pSource->vPeriod;
}
