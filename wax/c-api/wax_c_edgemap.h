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
#ifndef WAX_C_EDGEMAP_DOT_H
#define WAX_C_EDGEMAP_DOT_H
#pragma once

#include <wax_c_types.h>
#include <wax_c_geo.h>
#include <wax_c_color.h>

#ifdef __cplusplus
extern "C" {
#endif


	//____ wax_edgemapLayout ____________________________________________________

	typedef enum
	{
		WAX_EDGEMAPLAYOUT_COMPLEX = 0,		// Bands and edges as written.
		WAX_EDGEMAPLAYOUT_SIMPLE = 1			// A band for each row with the same edges in all, their positions as samples that can be set.
	} wax_edgemapLayout;


	//____ wax_edgemapBP ________________________________________________________

	typedef struct wax_edgemapBP_struct			// NOT BINARY EQUIVALENT!
	{
		wax_axis			axis;					// Mandatory. Which way rows go: WAX_AXIS_X or, for rows that are columns of pixels, WAX_AXIS_Y.
		int					colors;					// Number of colors.
		int					edges;					// WAX_EDGEMAPLAYOUT_SIMPLE only: edges in every row.
		wax_edgemapLayout	layout;
		wax_sizeI			size;
		int					tiling;					// WAX_EDGEMAPLAYOUT_SIMPLE only.

	} wax_edgemapBP;


	//____ wax_edgemapBand ______________________________________________________

	typedef struct wax_edgemapBand_struct			// NOT BINARY EQUIVALENT!
	{
		int					height;					// 1 to 64, which is a whole row.
		int					nEdges;
		const wax_spx*		pTop;					// Where the edges are at the top of the band, from the left of the edgemap...
		const wax_spx*		pBottom;				// ...and at its bottom.
		const uint8_t*		pColors;				// Right of each edge: 0 for none, otherwise 1 + index of color.

	} wax_edgemapBand;


	//____ wax_edgemapContent ___________________________________________________

	// The content of an edgemap as it is kept, see Edgemap::Content.

	typedef struct wax_edgemapContent_struct		// NOT BINARY EQUIVALENT!
	{
		const uint32_t*		pRows;					// For each row: its first band (upper 24 bits) and how many it has (low 8).
		int					nRows;
		const uint32_t*		pBands;					// Two words a band: where its lists are in pPositions, and colors, edges and height packed.
		int					nBands;
		const wax_spx*		pPositions;
		int					nPositions;
		const uint8_t*		pEdgeColors;
		int					nEdgeColors;

	} wax_edgemapContent;


	//.____ Geometry ______________________________________________________

	WAX_EXPORT wax_sizeI	wax_edgemapPixelSize(wax_obj edgemap);
	WAX_EXPORT wax_axis		wax_edgemapAxis(wax_obj edgemap);
	WAX_EXPORT wax_sizeI	wax_edgemapContentSize(wax_obj edgemap);		// Length of a row and number of rows.
	WAX_EXPORT int			wax_edgemapIsTiling(wax_obj edgemap);

	//.____ Appearance ____________________________________________________

	WAX_EXPORT int			wax_edgemapNbColors(wax_obj edgemap);
	WAX_EXPORT const wax_color*	wax_edgemapColors(wax_obj edgemap);
	WAX_EXPORT int			wax_setEdgemapColors(wax_obj edgemap, int begin, int end, const wax_color* pColors);
	WAX_EXPORT int			wax_setEdgemapTints(wax_obj edgemap, int begin, int end, const wax_obj* pTints);
	WAX_EXPORT wax_obj		wax_edgemapTint(wax_obj edgemap, int color);		// Null if the color is flat.

	//.____ Content _______________________________________________________

	WAX_EXPORT wax_edgemapLayout	wax_edgemapGetLayout(wax_obj edgemap);

	// Writing with WAX_EDGEMAPLAYOUT_COMPLEX.

	WAX_EXPORT void			wax_beginEdgemapContent(wax_obj edgemap);
	WAX_EXPORT void			wax_beginEdgemapRow(wax_obj edgemap);
	WAX_EXPORT void			wax_addEdgemapBand(wax_obj edgemap, int height);
	WAX_EXPORT void			wax_addEdgemapEdge(wax_obj edgemap, wax_spx xTop, wax_spx xBottom, int color);
	WAX_EXPORT int			wax_endEdgemapContent(wax_obj edgemap);

	// Writing with WAX_EDGEMAPLAYOUT_SIMPLE.

	WAX_EXPORT int			wax_edgemapRowEdges(wax_obj edgemap);
	WAX_EXPORT int			wax_edgemapNbSamples(wax_obj edgemap);

	WAX_EXPORT int			wax_importEdgemapSpxSamples(wax_obj edgemap, const wax_spx* pSource, int edgeBegin, int edgeEnd,
														  int sampleBegin, int sampleEnd, int edgePitch, int samplePitch);

	WAX_EXPORT int			wax_importEdgemapFloatSamples(wax_obj edgemap, const float* pSource, int edgeBegin, int edgeEnd,
															int sampleBegin, int sampleEnd, int edgePitch, int samplePitch);

	WAX_EXPORT const wax_spx*	wax_edgemapSamples(wax_obj edgemap, int sample);

	WAX_EXPORT void			wax_exportEdgemapBounds(wax_obj edgemap, wax_spx* pMinMaxOutput, int nSections, int sectionWidth,
													  int firstEdge, int lastEdge, int mapOffset, int minMaxPitch);

	WAX_EXPORT int			wax_setEdgemapEdgeColor(wax_obj edgemap, int edge, int color);

	WAX_EXPORT int			wax_setRenderEdges(wax_obj edgemap, int nEdges);
	WAX_EXPORT int			wax_getRenderEdges(wax_obj edgemap);

	// Reading, the same whatever the layout.

	WAX_EXPORT int			wax_edgemapRowBands(wax_obj edgemap, int y);
	WAX_EXPORT wax_edgemapBand	wax_edgemapGetBand(wax_obj edgemap, int y, int index);
	WAX_EXPORT int			wax_edgemapSameRows(wax_obj edgemap, int y);

	// All of the content at once: as it is kept, valid until it is next written, and taken
	// from that of an edgemap of the same size, checked. For WAX_EDGEMAPLAYOUT_COMPLEX.

	WAX_EXPORT wax_edgemapContent	wax_edgemapGetContent(wax_obj edgemap);
	WAX_EXPORT int			wax_importEdgemapContent(wax_obj edgemap, const wax_edgemapContent* pContent);

	WAX_EXPORT int			wax_edgemapContentBytes(wax_obj edgemap);
	WAX_EXPORT int			wax_edgemapNbBands(wax_obj edgemap);
	WAX_EXPORT int			wax_edgemapNbEdges(wax_obj edgemap);
	WAX_EXPORT int			wax_edgemapMaxBands(wax_obj edgemap);
	WAX_EXPORT int			wax_edgemapMaxEdges(wax_obj edgemap);


#ifdef __cplusplus
}
#endif

#endif
