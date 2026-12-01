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
#include <wax_c_rastermap.h>
#include <wax_c_internal.h>
#include <wax_rastermap.h>
#include <wax_tint.h>

#include <vector>


using namespace wax;


inline Rastermap* getPtr(wax_obj obj) {
	return static_cast<Rastermap*>(reinterpret_cast<Object*>(obj));
}


wax_sizeI wax_rastermapPixelSize(wax_obj rastermap)
{
	SizeI sz = getPtr(rastermap)->pixelSize();
	return { sz.w,sz.h };
}

int wax_rastermapIsTiling(wax_obj rastermap)
{
	return getPtr(rastermap)->isTiling();
}

int wax_rastermapNbColors(wax_obj rastermap)
{
	return getPtr(rastermap)->nbColors();
}

const wax_color* wax_rastermapColors(wax_obj rastermap)
{
	return (const wax_color*) getPtr(rastermap)->colors();
}

int wax_setRastermapColors(wax_obj rastermap, int begin, int end, const wax_color* pColors)
{
	return getPtr(rastermap)->setColors(begin, end, reinterpret_cast<const Color*>(pColors));
}

int wax_setRastermapTints(wax_obj rastermap, int begin, int end, const wax_obj* pTints)
{
	if (end < begin || end - begin > Rastermap::maxColors())
		return 0;

	std::vector<Tint_p> pointers(end - begin);

	for (int i = 0; i < end - begin; i++)
		pointers[i] = static_cast<Tint*>(reinterpret_cast<Object*>(pTints[i]));

	return getPtr(rastermap)->setTints(begin, end, pointers.data());
}

wax_obj wax_rastermapTint(wax_obj rastermap, int color)
{
	auto pRastermap = getPtr(rastermap);
	if (color < 0 || color >= pRastermap->nbColors())
		return nullptr;

	return static_cast<Object*>(pRastermap->tints()[color].rawPtr());
}

wax_rastermapLayout wax_rastermapGetLayout(wax_obj rastermap)
{
	return (wax_rastermapLayout) getPtr(rastermap)->layout();
}

void wax_beginRastermapContent(wax_obj rastermap)
{
	getPtr(rastermap)->beginContent();
}

void wax_beginRastermapRow(wax_obj rastermap)
{
	getPtr(rastermap)->beginRow();
}

void wax_addRastermapBand(wax_obj rastermap, int height)
{
	getPtr(rastermap)->addBand(height);
}

void wax_addRastermapEdge(wax_obj rastermap, wax_spx xTop, wax_spx xBottom, int color)
{
	getPtr(rastermap)->addEdge(xTop, xBottom, color);
}

int wax_endRastermapContent(wax_obj rastermap)
{
	return getPtr(rastermap)->endContent();
}

int wax_rastermapRowEdges(wax_obj rastermap)
{
	return getPtr(rastermap)->rowEdges();
}

int wax_rastermapNbSamples(wax_obj rastermap)
{
	return getPtr(rastermap)->nbSamples();
}

int wax_importRastermapSpxSamples(wax_obj rastermap, const wax_spx* pSource, int edgeBegin, int edgeEnd,
	int sampleBegin, int sampleEnd, int edgePitch, int samplePitch)
{
	return getPtr(rastermap)->importSamples((const spx*) pSource, edgeBegin, edgeEnd, sampleBegin, sampleEnd, edgePitch, samplePitch);
}

int wax_importRastermapFloatSamples(wax_obj rastermap, const float* pSource, int edgeBegin, int edgeEnd,
	int sampleBegin, int sampleEnd, int edgePitch, int samplePitch)
{
	return getPtr(rastermap)->importSamples(pSource, edgeBegin, edgeEnd, sampleBegin, sampleEnd, edgePitch, samplePitch);
}

const wax_spx* wax_rastermapSamples(wax_obj rastermap, int sample)
{
	auto pRastermap = getPtr(rastermap);
	if (sample < 0 || sample >= pRastermap->nbSamples())
		return nullptr;

	return (const wax_spx*) pRastermap->samples(sample);
}

void wax_exportRastermapBounds(wax_obj rastermap, wax_spx* pMinMaxOutput, int nSections, int sectionWidth,
	int firstEdge, int lastEdge, int mapOffset, int minMaxPitch)
{
	getPtr(rastermap)->exportBounds((spx*) pMinMaxOutput, nSections, sectionWidth, firstEdge, lastEdge, mapOffset, minMaxPitch);
}

int wax_setRastermapEdgeColor(wax_obj rastermap, int edge, int color)
{
	return getPtr(rastermap)->setEdgeColor(edge, color);
}

int wax_setRenderEdges(wax_obj rastermap, int nEdges)
{
	return getPtr(rastermap)->setRenderEdges(nEdges);
}

int wax_getRenderEdges(wax_obj rastermap)
{
	return getPtr(rastermap)->renderEdges();
}

int wax_rastermapRowBands(wax_obj rastermap, int y)
{
	auto pRastermap = getPtr(rastermap);
	if (y < 0 || y >= pRastermap->pixelSize().h)
		return 0;

	return pRastermap->rowBands(y);
}

wax_rastermapBand wax_rastermapGetBand(wax_obj rastermap, int y, int index)
{
	auto pRastermap = getPtr(rastermap);
	if (y < 0 || y >= pRastermap->pixelSize().h || index < 0 || index >= pRastermap->rowBands(y))
		return { 0, 0, nullptr, nullptr, nullptr };

	const Rastermap::Band band = pRastermap->band(y, index);
	return { band.height, band.nEdges, (const wax_spx*) band.pTop, (const wax_spx*) band.pBottom, band.pColors };
}

int wax_rastermapSameRows(wax_obj rastermap, int y)
{
	auto pRastermap = getPtr(rastermap);
	if (y < 0 || y >= pRastermap->pixelSize().h)
		return 0;

	return pRastermap->sameRows(y);
}

wax_rastermapContent wax_rastermapGetContent(wax_obj rastermap)
{
	const Rastermap::Content content = getPtr(rastermap)->content();

	return { content.pRows, content.nRows, content.pBands, content.nBands, (const wax_spx*) content.pPositions, content.nPositions, content.pEdgeColors, content.nEdgeColors };
}

int wax_importRastermapContent(wax_obj rastermap, const wax_rastermapContent* pContent)
{
	if (!pContent)
		return 0;

	Rastermap::Content content;

	content.pRows = pContent->pRows;
	content.nRows = pContent->nRows;
	content.pBands = pContent->pBands;
	content.nBands = pContent->nBands;
	content.pPositions = (const spx*) pContent->pPositions;
	content.nPositions = pContent->nPositions;
	content.pEdgeColors = pContent->pEdgeColors;
	content.nEdgeColors = pContent->nEdgeColors;

	return getPtr(rastermap)->importContent(content);
}

int wax_rastermapContentBytes(wax_obj rastermap)
{
	return getPtr(rastermap)->contentBytes();
}

int wax_rastermapNbBands(wax_obj rastermap)
{
	return getPtr(rastermap)->nbBands();
}

int wax_rastermapNbEdges(wax_obj rastermap)
{
	return getPtr(rastermap)->nbEdges();
}

int wax_rastermapMaxBands(wax_obj rastermap)
{
	return getPtr(rastermap)->maxBands();
}

int wax_rastermapMaxEdges(wax_obj rastermap)
{
	return getPtr(rastermap)->maxEdges();
}
