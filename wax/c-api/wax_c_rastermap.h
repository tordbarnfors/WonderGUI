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
#ifndef WAX_C_RASTERMAP_DOT_H
#define WAX_C_RASTERMAP_DOT_H
#pragma once

#include <wax_c_types.h>
#include <wax_c_geo.h>
#include <wax_c_color.h>

#ifdef __cplusplus
extern "C" {
#endif


	//____ wax_rastermapLayout ____________________________________________________

	typedef enum
	{
		WAX_RASTERMAPLAYOUT_COMPLEX = 0,		// Bands and edges as written.
		WAX_RASTERMAPLAYOUT_SIMPLE = 1			// A band for each row with the same edges in all, their positions as samples that can be set.
	} wax_rastermapLayout;


	//____ wax_rastermapBP ________________________________________________________

	typedef struct wax_rastermapBP_struct			// NOT BINARY EQUIVALENT!
	{
		int					colors;					// Number of colors.
		int					edges;					// WAX_RASTERMAPLAYOUT_SIMPLE only: edges in every row.
		wax_rastermapLayout	layout;
		wax_sizeI			size;
		int					tiling;					// WAX_RASTERMAPLAYOUT_SIMPLE only.

	} wax_rastermapBP;


	//____ wax_rastermapBand ______________________________________________________

	typedef struct wax_rastermapBand_struct			// NOT BINARY EQUIVALENT!
	{
		int					height;					// 1 to 64, which is a whole row.
		int					nEdges;
		const wax_spx*		pTop;					// Where the edges are at the top of the band, from the left of the rastermap...
		const wax_spx*		pBottom;				// ...and at its bottom.
		const uint8_t*		pColors;				// Right of each edge: 0 for none, otherwise 1 + index of color.

	} wax_rastermapBand;


	//____ wax_rastermapContent ___________________________________________________

	// The content of a rastermap as it is kept, see Rastermap::Content.

	typedef struct wax_rastermapContent_struct		// NOT BINARY EQUIVALENT!
	{
		const uint32_t*		pRows;					// For each row: its first band (upper 24 bits) and how many it has (low 8).
		int					nRows;
		const uint32_t*		pBands;					// Two words a band: where its lists are in pPositions, and colors, edges and height packed.
		int					nBands;
		const wax_spx*		pPositions;
		int					nPositions;
		const uint8_t*		pEdgeColors;
		int					nEdgeColors;

	} wax_rastermapContent;


	//.____ Geometry ______________________________________________________

	WAX_EXPORT wax_sizeI	wax_rastermapPixelSize(wax_obj rastermap);
	WAX_EXPORT int			wax_rastermapIsTiling(wax_obj rastermap);

	//.____ Appearance ____________________________________________________

	WAX_EXPORT int			wax_rastermapNbColors(wax_obj rastermap);
	WAX_EXPORT const wax_color*	wax_rastermapColors(wax_obj rastermap);
	WAX_EXPORT int			wax_setRastermapColors(wax_obj rastermap, int begin, int end, const wax_color* pColors);
	WAX_EXPORT int			wax_setRastermapTints(wax_obj rastermap, int begin, int end, const wax_obj* pTints);
	WAX_EXPORT wax_obj		wax_rastermapTint(wax_obj rastermap, int color);		// Null if the color is flat.

	//.____ Content _______________________________________________________

	WAX_EXPORT wax_rastermapLayout	wax_rastermapGetLayout(wax_obj rastermap);

	// Writing with WAX_RASTERMAPLAYOUT_COMPLEX.

	WAX_EXPORT void			wax_beginRastermapContent(wax_obj rastermap);
	WAX_EXPORT void			wax_beginRastermapRow(wax_obj rastermap);
	WAX_EXPORT void			wax_addRastermapBand(wax_obj rastermap, int height);
	WAX_EXPORT void			wax_addRastermapEdge(wax_obj rastermap, wax_spx xTop, wax_spx xBottom, int color);
	WAX_EXPORT int			wax_endRastermapContent(wax_obj rastermap);

	// Writing with WAX_RASTERMAPLAYOUT_SIMPLE.

	WAX_EXPORT int			wax_rastermapRowEdges(wax_obj rastermap);
	WAX_EXPORT int			wax_rastermapNbSamples(wax_obj rastermap);

	WAX_EXPORT int			wax_importRastermapSpxSamples(wax_obj rastermap, const wax_spx* pSource, int edgeBegin, int edgeEnd,
														  int sampleBegin, int sampleEnd, int edgePitch, int samplePitch);

	WAX_EXPORT int			wax_importRastermapFloatSamples(wax_obj rastermap, const float* pSource, int edgeBegin, int edgeEnd,
															int sampleBegin, int sampleEnd, int edgePitch, int samplePitch);

	WAX_EXPORT const wax_spx*	wax_rastermapSamples(wax_obj rastermap, int sample);

	WAX_EXPORT void			wax_exportRastermapBounds(wax_obj rastermap, wax_spx* pMinMaxOutput, int nSections, int sectionWidth,
													  int firstEdge, int lastEdge, int mapOffset, int minMaxPitch);

	WAX_EXPORT int			wax_setRastermapEdgeColor(wax_obj rastermap, int edge, int color);

	WAX_EXPORT int			wax_setRenderEdges(wax_obj rastermap, int nEdges);
	WAX_EXPORT int			wax_getRenderEdges(wax_obj rastermap);

	// Reading, the same whatever the layout.

	WAX_EXPORT int			wax_rastermapRowBands(wax_obj rastermap, int y);
	WAX_EXPORT wax_rastermapBand	wax_rastermapGetBand(wax_obj rastermap, int y, int index);
	WAX_EXPORT int			wax_rastermapSameRows(wax_obj rastermap, int y);

	// All of the content at once: as it is kept, valid until it is next written, and taken
	// from that of a rastermap of the same size, checked. For WAX_RASTERMAPLAYOUT_COMPLEX.

	WAX_EXPORT wax_rastermapContent	wax_rastermapGetContent(wax_obj rastermap);
	WAX_EXPORT int			wax_importRastermapContent(wax_obj rastermap, const wax_rastermapContent* pContent);

	WAX_EXPORT int			wax_rastermapContentBytes(wax_obj rastermap);
	WAX_EXPORT int			wax_rastermapNbBands(wax_obj rastermap);
	WAX_EXPORT int			wax_rastermapNbEdges(wax_obj rastermap);
	WAX_EXPORT int			wax_rastermapMaxBands(wax_obj rastermap);
	WAX_EXPORT int			wax_rastermapMaxEdges(wax_obj rastermap);


#ifdef __cplusplus
}
#endif

#endif
