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
#include <wax_c_edgemap.h>
#include <wax_c_internal.h>
#include <wax_edgemap.h>
#include <wax_tint.h>

#include <vector>


using namespace wax;


inline Edgemap* getPtr(wax_obj obj) {
	return static_cast<Edgemap*>(reinterpret_cast<Object*>(obj));
}


wax_axis wax_edgemapAxis(wax_obj edgemap)
{
	return (wax_axis) getPtr(edgemap)->axis();
}

wax_sizeI wax_edgemapContentSize(wax_obj edgemap)
{
	SizeI sz = getPtr(edgemap)->contentSize();
	return { sz.w, sz.h };
}

wax_sizeI wax_edgemapPixelSize(wax_obj edgemap)
{
	SizeI sz = getPtr(edgemap)->pixelSize();
	return { sz.w,sz.h };
}

int wax_edgemapIsTiling(wax_obj edgemap)
{
	return getPtr(edgemap)->isTiling();
}

int wax_edgemapNbColors(wax_obj edgemap)
{
	return getPtr(edgemap)->nbColors();
}

const wax_color* wax_edgemapColors(wax_obj edgemap)
{
	return (const wax_color*) getPtr(edgemap)->colors();
}

int wax_setEdgemapColors(wax_obj edgemap, int begin, int end, const wax_color* pColors)
{
	return getPtr(edgemap)->setColors(begin, end, reinterpret_cast<const Color*>(pColors));
}

int wax_setEdgemapTints(wax_obj edgemap, int begin, int end, const wax_obj* pTints)
{
	if (end < begin || end - begin > Edgemap::maxColors())
		return 0;

	std::vector<Tint_p> pointers(end - begin);

	for (int i = 0; i < end - begin; i++)
		pointers[i] = static_cast<Tint*>(reinterpret_cast<Object*>(pTints[i]));

	return getPtr(edgemap)->setTints(begin, end, pointers.data());
}

wax_obj wax_edgemapTint(wax_obj edgemap, int color)
{
	auto pEdgemap = getPtr(edgemap);
	if (color < 0 || color >= pEdgemap->nbColors())
		return nullptr;

	return static_cast<Object*>(pEdgemap->tints()[color].rawPtr());
}

wax_edgemapLayout wax_edgemapGetLayout(wax_obj edgemap)
{
	return (wax_edgemapLayout) getPtr(edgemap)->layout();
}

void wax_beginEdgemapContent(wax_obj edgemap)
{
	getPtr(edgemap)->beginContent();
}

void wax_beginEdgemapRow(wax_obj edgemap)
{
	getPtr(edgemap)->beginRow();
}

void wax_addEdgemapBand(wax_obj edgemap, int height)
{
	getPtr(edgemap)->addBand(height);
}

void wax_addEdgemapEdge(wax_obj edgemap, wax_spx xTop, wax_spx xBottom, int color)
{
	getPtr(edgemap)->addEdge(xTop, xBottom, color);
}

int wax_endEdgemapContent(wax_obj edgemap)
{
	return getPtr(edgemap)->endContent();
}

int wax_edgemapRowEdges(wax_obj edgemap)
{
	return getPtr(edgemap)->rowEdges();
}

int wax_edgemapNbSamples(wax_obj edgemap)
{
	return getPtr(edgemap)->nbSamples();
}

int wax_importEdgemapSpxSamples(wax_obj edgemap, const wax_spx* pSource, int edgeBegin, int edgeEnd,
	int sampleBegin, int sampleEnd, int edgePitch, int samplePitch)
{
	return getPtr(edgemap)->importSamples((const spx*) pSource, edgeBegin, edgeEnd, sampleBegin, sampleEnd, edgePitch, samplePitch);
}

int wax_importEdgemapFloatSamples(wax_obj edgemap, const float* pSource, int edgeBegin, int edgeEnd,
	int sampleBegin, int sampleEnd, int edgePitch, int samplePitch)
{
	return getPtr(edgemap)->importSamples(pSource, edgeBegin, edgeEnd, sampleBegin, sampleEnd, edgePitch, samplePitch);
}

const wax_spx* wax_edgemapSamples(wax_obj edgemap, int sample)
{
	auto pEdgemap = getPtr(edgemap);
	if (sample < 0 || sample >= pEdgemap->nbSamples())
		return nullptr;

	return (const wax_spx*) pEdgemap->samples(sample);
}

void wax_exportEdgemapBounds(wax_obj edgemap, wax_spx* pMinMaxOutput, int nSections, int sectionWidth,
	int firstEdge, int lastEdge, int mapOffset, int minMaxPitch)
{
	getPtr(edgemap)->exportBounds((spx*) pMinMaxOutput, nSections, sectionWidth, firstEdge, lastEdge, mapOffset, minMaxPitch);
}

int wax_setEdgemapEdgeColor(wax_obj edgemap, int edge, int color)
{
	return getPtr(edgemap)->setEdgeColor(edge, color);
}

int wax_setRenderEdges(wax_obj edgemap, int nEdges)
{
	return getPtr(edgemap)->setRenderEdges(nEdges);
}

int wax_getRenderEdges(wax_obj edgemap)
{
	return getPtr(edgemap)->renderEdges();
}

int wax_edgemapRowBands(wax_obj edgemap, int y)
{
	auto pEdgemap = getPtr(edgemap);
	if (y < 0 || y >= pEdgemap->contentSize().h)
		return 0;

	return pEdgemap->rowBands(y);
}

wax_edgemapBand wax_edgemapGetBand(wax_obj edgemap, int y, int index)
{
	auto pEdgemap = getPtr(edgemap);
	if (y < 0 || y >= pEdgemap->contentSize().h || index < 0 || index >= pEdgemap->rowBands(y))
		return { 0, 0, nullptr, nullptr, nullptr };

	const Edgemap::Band band = pEdgemap->band(y, index);
	return { band.height, band.nEdges, (const wax_spx*) band.pTop, (const wax_spx*) band.pBottom, band.pColors };
}

int wax_edgemapSameRows(wax_obj edgemap, int y)
{
	auto pEdgemap = getPtr(edgemap);
	if (y < 0 || y >= pEdgemap->contentSize().h)
		return 0;

	return pEdgemap->sameRows(y);
}

wax_edgemapContent wax_edgemapGetContent(wax_obj edgemap)
{
	const Edgemap::Content content = getPtr(edgemap)->content();

	return { content.pRows, content.nRows, content.pBands, content.nBands, (const wax_spx*) content.pPositions, content.nPositions, content.pEdgeColors, content.nEdgeColors };
}

int wax_importEdgemapContent(wax_obj edgemap, const wax_edgemapContent* pContent)
{
	if (!pContent)
		return 0;

	Edgemap::Content content;

	content.pRows = pContent->pRows;
	content.nRows = pContent->nRows;
	content.pBands = pContent->pBands;
	content.nBands = pContent->nBands;
	content.pPositions = (const spx*) pContent->pPositions;
	content.nPositions = pContent->nPositions;
	content.pEdgeColors = pContent->pEdgeColors;
	content.nEdgeColors = pContent->nEdgeColors;

	return getPtr(edgemap)->importContent(content);
}

int wax_edgemapContentBytes(wax_obj edgemap)
{
	return getPtr(edgemap)->contentBytes();
}

int wax_edgemapNbBands(wax_obj edgemap)
{
	return getPtr(edgemap)->nbBands();
}

int wax_edgemapNbEdges(wax_obj edgemap)
{
	return getPtr(edgemap)->nbEdges();
}

int wax_edgemapMaxBands(wax_obj edgemap)
{
	return getPtr(edgemap)->maxBands();
}

int wax_edgemapMaxEdges(wax_obj edgemap)
{
	return getPtr(edgemap)->maxEdges();
}
