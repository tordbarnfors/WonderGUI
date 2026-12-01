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
#ifndef	WAX_SOFTBACKEND_DOT_H
#define WAX_SOFTBACKEND_DOT_H
#pragma once

#include <wax_backend.h>
#include <wax_tinttools.h>
#include <wax_softtint.h>
#include <wax_softsurface.h>
#include <wax_softformat.h>
#include <wax_softshapes.h>
#include <wax_softwarpmap.h>

namespace wax
{
#if defined(__ARM_ARCH) && defined(__APPLE__)
	// Apple Silicon (M1/M2/M3)
	static constexpr size_t kCacheLineSize = 128;
#elif defined(__ARM_ARCH)
	// Cortex-M7 and most other ARM (Cortex-A typically 64)
	static constexpr size_t kCacheLineSize = 32;
#else
	// x86/x64
	static constexpr size_t kCacheLineSize = 64;
#endif

	class SoftBackend;
	class SoftEdgemap;
	class SoftRastermap;
	typedef	StrongPtr<SoftBackend>	SoftBackend_p;
	typedef	WeakPtr<SoftBackend>	SoftBackend_wp;


	//____ SoftBackend __________________________________________________________

	class SoftBackend : public Backend
	{
		friend class LinearBackend;
	public:

		//.____ Blueprint __________________________________________

		struct Blueprint
		{
			Finalizer_p	finalizer = nullptr;

			// Buffer for rows of shapes symmetric upside down, kept to draw their lower half
			// mirrored, see SoftShapes::setMirrorBuffer(). Allocated to mirrorBuffer bytes on
			// creation and later as needed up to maxMirrorBuffer. Make them the same to
			// allocate it once.

			int			mirrorBuffer = 0;
			int			maxMirrorBuffer = SoftShapes::c_defaultMaxMirrorBuffer;
		};

		//.____ Creation __________________________________________

		static SoftBackend_p	create();
		static SoftBackend_p	create( const Blueprint& blueprint );

		//.____ Identification __________________________________________

		const TypeInfo& typeInfo(void) const override;
		const static TypeInfo	TYPEINFO;

		//.____ Rendering ________________________________________________

		void	beginRender() override;
		void	endRender() override;
	
		void	beginSession( CanvasRef canvasRef, Surface * pCanvas, int nUpdateRects, const RectSPX * pUpdateRects, const SessionInfo * pInfo = nullptr ) override;
		void	endSession() override;

		void	setCanvas( Surface * pSurface ) override;
		void	setCanvas( CanvasRef ref ) override;

		void	setObjects(Object* const * pBeg, Object* const * pEnd) override;

		void	setRects(const RectSPX * pBeg, const RectSPX * pEnd) override;
		void	setColors(const Color * pBeg, const Color * pEnd) override;
		void	setTransforms(const Transform * pBeg, const Transform * pEnd) override;

		void	processCommands( const uint16_t* pBeg, const uint16_t * pEnd, int version) override;


		//.____ Misc _________________________________________________________

		bool	defineCanvas(CanvasRef ref, SoftSurface* pSurface);

		const CanvasInfo *	canvasInfo(CanvasRef ref) const override;

		SurfaceFactory_p	surfaceFactory() override;
		EdgemapFactory_p	edgemapFactory() override;
		RastermapFactory_p	rastermapFactory() override;
		WarpmapFactory_p	warpmapFactory() override;


		int		maxEdges() const override;

		bool	canBeBlitSource(const TypeInfo& type) const override;
		bool	canBeCanvas(const TypeInfo& type) const override;

		void	waitForCompletion() override;

		//.____ Internal _____________________________________________________

		struct Pitches
		{
			int srcX;			// Pitch in bytes for each pixel read.
			int srcY;			// Pitch in bytes from end of line to beginning of next for each line read.
			int dstX;			// Pitch in bytes for each pixel written.
			int dstY;			// Pitch in bytes from end of line to beginning of next for each line written.
		};

		enum ReadOp
		{
			Normal,
			Tile,
			Clip,
			Blur
		};

		const static int             ReadOp_size = 4;

		struct ColTrans
		{
			TintMode	mode;

			Color		flatTintColor;	// Used in TintMode::Color

			bool		bTintOpaque;	// Set if the tint is opaque.

			// Following used in TintMode GradientX, GradientY and GradientXY.

			RectI		tintRect;

			const Color*	pTintAxisX;
			const Color*	pTintAxisY;

			// Other values we also store here

			int			morphFactor;	// Scale: 0 -> 4096

			Color		fixedBlendColor;

			int			blurMtxR[9];
			int			blurMtxG[9];
			int			blurMtxB[9];

			CoordSPX	blurOfsSPX[9];
			CoordI		blurOfsPixel[9];
		};

		struct SegmentEdge
		{
			int			begin;				// Pixeloffset, 24.8 format.
			int			end;				// Pixeloffset, 24.8 format. First pixel after edge (segment after the edge has 100% coverage)
			int			coverage;			// 0-65536
			int			coverageInc;		// Increment of coverage for each full pixel we progress
		};
		
		// A row of a rastermap for the rastermap strip kernels: its bands, each with its height
		// and its edges in order along the row. Positions are pixels along the row in 24.8.

		struct RastermapEdge
		{
			int			begin;				// Where the edge is at one end of its band and at the other,
			int			end;				// the lower one first.
			int			pixelBegin;			// Pixels the edge passes through: the first one...
			int			pixelEnd;			// ...and the one after the last. The same for an edge between two pixels.
			int			inc;				// 2^24 / (end - begin), 0 if they are the same or more than 16 pixels apart.
			int			color;				// After the edge, 0 for none.
		};

		struct RastermapBand
		{
			int						weight;		// Height, 0 -> 64 for a whole row.
			int						color;		// For the kernel: the color before the next edge not passed...
			const RastermapEdge*	pNext;		// ...and that edge.
			const RastermapEdge*	pEdges;
			const RastermapEdge*	pEdgesEnd;
		};

		static constexpr uint8_t	c_rastermapTransparent = 1;		// Color has no effect, pixels all in it are skipped.
		static constexpr uint8_t	c_rastermapOpaque = 2;			// Color replaces what was there, pixels all in it are written.

		enum class StripSource
		{
			Colors,
			Tintmaps,
			ColorsAndTintmaps,
		};

		// A pixel only partly covered by a shape, for coverage kernels, see SoftShapes::CoveragePixel.
		// Colors are weighted by coverage and alpha, as premultiplied colors:
		//
		//   b,g,r = sum( coverage * alpha * color ), a = sum( coverage * alpha )

		using CoveragePixel = SoftShapes::CoveragePixel;

		typedef	void(*LineOp_p)(uint8_t* pRow, int rowInc, int pixelInc, int length, int width, int pos, int slope, Color color, const ColTrans& tint, CoordI patchPos);
		typedef	void(*ClipLineOp_p)(int clipStart, int clipEnd, uint8_t* pRow, int rowInc, int pixelInc, int length, int width, int pos, int slope, Color color, const ColTrans& tint, CoordI patchPos);
		typedef	void(*FillOp_p)(uint8_t* pDst, int pitchX, int pitchY, int nLines, int lineLength, Color col, const ColTrans& tint, CoordI patchPos);
		typedef	void(*StraightBlitOp_p)(const uint8_t* pSrc, uint8_t* pDst, const SoftSurface* pSrcSurf, const Pitches& pitches, int nLines, int lineLength, const ColTrans& tint, CoordI patchPos, const Transform * pMatrix);
		typedef	void(*TransformBlitOp_p)(const SoftSurface* pSrcSurf, BinalCoord pos, const binalInt matrix[2][2], uint8_t* pDst, int dstPitchX, int dstPitchY, int nLines, int lineLength, const ColTrans& tint, CoordI patchPos);
		typedef void(*SegmentOp_p)(int clipBeg, int clipEnd, uint8_t* pStripStart, int pixelPitch, int nEdges, SegmentEdge* pEdges, const int16_t* pSegmentColors, const Color * pSegmentTintmap, int segmentTintmapPitch, const bool* pTransparentSegments, const bool* pOpaqueSegments, const ColTrans& tint);
		typedef void(*CoverageOp_p)(uint8_t* pDst, int pixelPitch, int length, const CoveragePixel* pPixels, const ColTrans& tint);
		// What is the same for all rows of a rastermap being drawn, for the rastermap strip kernels.

		struct RastermapStrips
		{
			int						colBeg, colEnd;			// Pixels of each strip to draw.
			int						pixelPitch;				// Bytes from a pixel of a strip to the next...
			int						stripPitch;				// ...and from a strip to the next, where rows that are the same are drawn together.
			const int16_t*			pColors;				// Eight values for each color, none first.
			const uint8_t*			pColorFlags;			// c_rastermapTransparent, c_rastermapOpaque.
			const Color* const*		pColorRows;				// For each color its row of colors for each pixel, or null. Null if no color has.
			const Color*			pDeviceRow;				// The tint of the device for each pixel, or null.
		};

		typedef void(*RastermapOp_p)(const RastermapStrips& strips, uint8_t* pStripStart, int nStrips, int nBands, RastermapBand* pBands, const ColTrans& tint);

		alignas(kCacheLineSize) static const int16_t s_channel_5_linear[32];
		alignas(kCacheLineSize) static const int16_t s_channel_6_linear[64];
		alignas(kCacheLineSize) static const int16_t s_channel_5_sRGB[32];
		alignas(kCacheLineSize) static const int16_t s_channel_6_sRGB[64];
		alignas(kCacheLineSize) static const uint8_t s_fast8_channel_5[32];
		alignas(kCacheLineSize) static const uint8_t s_fast8_channel_6[64];

		// 8-bit channel values rounded to 5 and 6 bits, left in the high bits so that
		// the bits to pack can be shifted and masked out as from the 8-bit value.

		alignas(kCacheLineSize) static uint8_t s_round_channel_5[256];
		alignas(kCacheLineSize) static uint8_t s_round_channel_6[256];

		alignas(kCacheLineSize) static int s_mulTab[256];
		alignas(kCacheLineSize) static int16_t s_limit4096Tab[4097 * 3];
		alignas(kCacheLineSize) static uint32_t s_reciprocalTab[4097];	// (2^32 - 1) / i for 12-bit values, 0 for 0.

		const static int	c_maxSegments = 16;


		//.____ Control ______________________________________________________

		// Kernels are set for SoftFormats, which combine pixel format, color space and byte order.

		bool	setFillKernel( TintMode tintMode, BlendMode blendMode, SoftFormat destFormat, FillOp_p pKernel);

		bool	setStraightBlitKernel(	SoftFormat sourceFormat, ReadOp readOp, TintMode tintMode,
										BlendMode blendMode, SoftFormat destFormat, StraightBlitOp_p pKernel);

		bool	setLineKernel(BlendMode blendMode, SoftFormat destFormat, LineOp_p pKernel);
		bool	setClipLineKernel(BlendMode blendMode, SoftFormat destFormat, ClipLineOp_p pKernel);

		bool	setSegmentStripKernel(SoftBackend::StripSource, BlendMode blendMode, SoftFormat destFormat, SegmentOp_p pKernel);
		bool	setRastermapStripKernel(bool bPerPixel, BlendMode blendMode, SoftFormat destFormat, RastermapOp_p pKernel);		// bPerPixel for the kernel that takes colors for each pixel, see _draw_rastermap_strip().

		bool	setCoverageKernel(BlendMode blendMode, SoftFormat destFormat, CoverageOp_p pKernel);

		bool	setTransformBlitKernel(SoftFormat sourceFormat, SampleMethod sampleMethod, ReadOp readOp,
			TintMode tintMode, BlendMode blendMode, SoftFormat destFormat, TransformBlitOp_p pKernel);



	protected:
		SoftBackend();
		SoftBackend( const Blueprint& blueprint );
		virtual ~SoftBackend();

		void _initTables();
		bool _setupDestFormatKernels(SoftFormat format);

		void	_resetStates();
		void	_updateBlitFunctions();
		void	_selectBlitFunctions(TintMode tintMode);

		// Tint handling, shared with LinearBackend.

		enum class TintLayout
		{
			None,			// No tint or flat tint, use m_colTrans.flatTintColor (TintMode None or Flat).
			Vertical,		// Tint only varies vertically. Drawn row by row with TintMode::Flat.
			Horizontal,		// Tint only varies horizontally. One row of tint colors, TintMode::GradientX.
			General			// Tint varies in both directions. Drawn row by row with TintMode::GradientX.
		};

		void	_setTintColor(Color color);
		const uint16_t* _setTint(const uint16_t* p, const Color*& pColors);
		void	_updateTint();
		inline void	_generateTintRow(int x, int y, int length, Color* pOutput) { m_softTint.generate(x, y, 1, 0, length, pOutput); }
		Color* _tintRowBuffer(int length);

		// Edgemap tinting, shared with LinearBackend.

		struct EdgemapTinting
		{
			bool		bPerPixel;					// Colors per pixel (StripSource::Tintmaps), otherwise flat colors per segment (StripSource::Colors).
			Color*	pColumns;					// Per segment: one column of colors, indexed by edgemap row.
			Color*	pGlobal;					// One column of device tint colors.
			int			pitch;						// Colors between segments in pColumns.
			int			bufferBytes;				// Allocated from memStack.
			bool		bColumnInvariant;			// Colors are the same for every column, pColumns only needs to be generated once.
			bool		bColumnsDone;				// pColumns generated for all rows, if bColumnInvariant.
			bool		bColorPerColumn;			// Colors are the same along each column: flat colors (not bPerPixel), updated per column.
			int16_t		colors[c_maxSegments][4];	// Flat colors, BGRA, tint included.
			bool		transparent[c_maxSegments];
			bool		opaque[c_maxSegments];
		};

		void	_beginEdgemapTinting(SoftEdgemap* pEdgemap, int nSegments, EdgemapTinting& tinting, const int simpleTransform[2][2]);
		void	_tintEdgemapColumn(SoftEdgemap* pEdgemap, int nSegments, EdgemapTinting& tinting, int column, int rowBeg, int rowEnd,
								   const int* pEdgeStrips, CoordI canvasStart, const int simpleTransform[2][2]);
		void	_tintEdgemapRows(SoftEdgemap* pEdgemap, int nSegments, EdgemapTinting& tinting, int column, int rowBeg, int rowEnd,
								 const int* pEdgeStrips, CoordI canvasStart, const int simpleTransform[2][2]);
		void	_endEdgemapTinting(EdgemapTinting& tinting);
		void	_flattenEdgemapTinting(SoftEdgemap* pEdgemap, int nSegments, EdgemapTinting& tinting, CoordI canvasCenter);

		void	_drawEdgemapPatch(SoftEdgemap* pEdgemap, bool bTile, const RectI& patch, const RectI& dest, CoordI start,
								  const int simpleTransform[2][2], uint8_t* pBase, CoordI baseCoord, int xPitch, int yPitch,
								  int nSegments, EdgemapTinting& tinting, SegmentOp_p pOp);

		/**
		 * Calls draw(const RectI& subRect) for subrectangles of rect as needed for the current tint,
		 * with m_colTrans prepared for each call. bRuns: use Flat kernels, split into runs of same color
		 * (fallback for kernel sets without GradientX kernels).
		 */
		template<class DrawFunc> void _forTintSpans(const RectI& rect, bool bRuns, DrawFunc&& draw);
		void	_updateBlurRadius(spx radius);

		// Shapes (Command::DrawShape), shared with LinearBackend. _beginShape() decodes a shape
		// and prepares its segments, _drawShape() draws it within one clip rectangle onto
		// pixels where pixel (x,y) is at pOrigin + y * pitch + x * m_canvasPixelBytes.

		struct ShapeSegment
		{
			bool		bActive;				// Segment is drawn.
			bool		bFlat;					// Same color everywhere, including device tint.
			SoftTint	tint;					// Color and tint of segment, without device tint.

			// Prepared for drawing.

			FillOp_p	pFillOp;				// Fully covered runs, if tint is flat. Device tint applied by kernel.
			bool		bFillRuns;				// pFillOp draws runs of device tint colors.
			Color		fillColor;				// Color for pFillOp.
			int16_t		mix[4];					// Color with tints as b, g, r, a for coverage pixels, colors weighted by alpha. If bFlat.
		};

		class ShapeSink : public SoftShapes::RowSink
		{
		public:
			const int16_t*	segmentColors(int segment, int y, int begin, int end, bool& bFlat) override;
			void	row(int y, int nRuns, const SoftShapes::Run* pRuns, const CoveragePixel* pPixels) override;
			void	rows(int yBeg, int yEnd, int nRuns, const SoftShapes::Run* pRuns, const CoveragePixel* pPixels) override;

			SoftBackend*	pBackend;
			uint8_t*		pOrigin;
			int				pitch;
			int				rowEnd;				// Row below the clip rectangle.
		};

		bool	_beginShape(Backend::ShapeKind kind, const uint16_t* pPayload, const Color* pColors);
		void	_setupShapeSegment(ShapeSegment& seg, bool bActive, Color color, bool bTint, const uint16_t*& pTintWords, const Color*& pTintColors);
		void	_drawShape(const RectI& clip, uint8_t* pOrigin, int pitch);

		// Rastermaps (Command::DrawRastermap), shared with LinearBackend. _beginRastermap()
		// prepares the colors, _drawRastermap() draws within one clip rectangle onto pixels
		// where pixel (x,y) of the canvas is at pOrigin + y * pitch + x * pixel bytes.
		//
		// They are drawn by the rastermap strip kernels, a row of the rastermap at a time,
		// along rows or columns of the canvas as flip has it, and nothing is drawn without one.
		//
		// A color of the rastermap is flat or a Tint over the rastermap, and the tint of the
		// device is over the canvas. Each color is of one kind for a draw, by how it comes out
		// along the strips: the same for all of them (Fixed), the same along a strip but not
		// from one to the next (PerStrip), or different along a strip, as a row of colors that
		// is the same for all strips (Row) or made for each (RowPerStrip). Only colors that
		// are in the row being drawn are made for it. The tint of the device, where it is not
		// one color, is a row of its own if it varies along the strips or any color has a
		// row, and otherwise part of each color, which are PerStrip then.

		static constexpr uint8_t	c_rastermapFixed = 0;
		static constexpr uint8_t	c_rastermapPerStrip = 1;
		static constexpr uint8_t	c_rastermapRow = 2;
		static constexpr uint8_t	c_rastermapRowPerStrip = 3;

		void	_setRastermapColor(int index, Color color);
		bool	_missingRastermapKernel();
		bool	_beginRastermap(Rastermap* pRastermap, CoordI dest, GfxFlip flip);
		void	_drawRastermap(Rastermap* pRastermap, CoordI dest, GfxFlip flip, const RectI& clip, uint8_t* pOrigin, int pitch);
		void	_tileRastermap(Rastermap* pRastermap, CoordI origo, GfxFlip flip, const RectI& clip, uint8_t* pOrigin, int pitch);
		void	_drawShapeRuns(uint8_t* pOrigin, int pitch, int yBeg, int yEnd, int nRuns, const SoftShapes::Run* pRuns, const CoveragePixel* pPixels, int prefetchRow);
		void	_shapeSegmentColors(int segment, int x, int y, int length, Color* pOutput);
		Color* _shapeBuffer(int index, int length);

		bool	_fadeByCoverage(BlendMode mode, bool bOpaqueSource) const;
		static CoveragePixel _coveragePixel(const Color& color, int coverage);
		static binalInt	_transformStep(float step);
		void	_drawCoverageEdge(CoverageOp_p pOp, const RectI& rect, int coverage, Color color, uint8_t* pOrigin, int pitch);
		void	_drawTintedLine(CoverageOp_p pOp, bool bHorizontal, int majorBeg, int length, int width, int pos, int slope,
								int clipStart, int clipEnd, Color color, uint8_t* pOrigin, int pitch);

		int		_scaleLineThickness(float thickness, int slope);

		// Lines with caps (Command::Line), shared with LinearBackend. _beginCappedLine() prepares a
		// line, _drawCappedLine() draws it within one clip rectangle onto pixels where pixel (x,y)
		// is at pOrigin + y * pitch + x * m_canvasPixelBytes. Whole columns between the ends are
		// drawn by the line kernels, the parts around the ends as shapes, see SoftShapes::prepareLine().

		bool	_beginCappedLine(CoordSPX begin, CoordSPX end, spx thickness, LineCaps caps, Color color);
		void	_drawCappedLine(const RectI& clip, uint8_t* pOrigin, int pitch);

		// Warps (Command::WarpBlit and WarpDrawEdgemap), shared with LinearBackend. _beginWarp()
		// prepares a command, _drawWarp() draws it within one clip rectangle onto pixels where
		// pixel (x,y) is at pOrigin + y * pitch + x * m_canvasPixelBytes. See wax_softbackend_warp.cpp.

		static const int c_warpOutside = -2;	// WarpSpan::kind: Nothing of the source in the span.
		static const int c_warpMixed = -1;		// WarpSpan::kind: Coverage or segment varies over the span.

		// Pixels of a row of the canvas drawn by one triangle, with linear positions, see _drawWarpRow().
		// Positions in the source are in pixels with 16 binals, source offset applied.

		struct WarpSpan
		{
			int			x;				// First pixel column of the span on the canvas.
			int			w;				// Width of span in pixels.
			int			kind;			// c_warpOutside, c_warpMixed or segment (0 for WarpBlit) fully covering the span.

			int64_t		pos[2];			// Position at the center of the first pixel.
			int64_t		step[2];		// Change of position from one pixel to the next along the row.
			int64_t		dx[2];			// Derivatives of the position along x and y, at the first pixel, for coverage.
			int64_t		dy[2];			// The same as step and 0 below without perspective.
			int64_t		dxStep[2];		// Change of dx and dy along the row.
			int64_t		dyStep[2];

			// Coverage of the vertices at the center of the first pixel and its change along the row,
			// with 28 binals of full coverage, when it isn't full all along the span.

			bool		bFade;
			int64_t		fade;
			int64_t		fadeStep;
		};

		// A triangle on the rows being drawn, its edges stepped from row to row as the Edges of its
		// Setup describe.

		struct WarpTriangle
		{
			const SoftWarpmap::Setup*		pSetup;
			const SoftWarpmap::Perspective*	pPerspective;		// nullptr without perspective.
			const SoftWarpmap::Fade*		pFade;				// nullptr for all corners at full coverage.
			int			kind;			// Of all of it, c_warpMixed if it varies or with perspective.
			int			xBeg, xEnd;		// Pixels inside on the current row, relative to the Warpmap.
			int64_t		col[3];			// Of the edges of the Setup, on the current row.
			int32_t		rem[3];
			int64_t		step[2];		// Without perspective: change of position along the row and from
			int64_t		dy[2];			// row to row, rounded and limited once for the triangle.
		};

		struct WarpColor
		{
			bool		bTinted;			// Colors from its tint, otherwise mix.
			bool		bSkip;				// Transparent, or none, and can be skipped.
			int16_t		mix[4];				// Flat color as b, g, r, a weighted by alpha. Device tint included if flat.
			Color		flat;				// Flat color, without device tint.
		};

		struct WarpSetup
		{
			SoftWarpmap*	pWarpmap;
			SoftEdgemap*	pEdgemap;			// nullptr unless WarpDrawEdgemap.
			SoftRastermap*	pRastermap;			// nullptr unless WarpDrawRastermap.
			CoordI			dest;				// Top-left pixel of the Warpmap.

			// Per axis (x, y), in pixels of the source with 16 binals.

			int64_t			size[2];			// Size of source.
			int64_t			period[2];			// 0 if not periodic.
			int64_t			inside[2];			// Part of each period inside the source.
			int64_t			colorLow[2];		// Colors are read at positions wrapped into colorLow -> colorLow + period,
												// which puts a center in the gap between copies in the nearest one.
			bool			bAlwaysInside[2];	// Periodic with period <= size, always inside.
			int64_t			offset[2];			// Source offset, wrapped into period.

			// WarpDrawEdgemap and WarpDrawRastermap

			int				nSegments;			// Of the edgemap, 1 for a blit.
			WarpColor*		pColors;			// For each segment of the edgemap, or for none (0) and each color of the
												// rastermap, in m_warpColors. One for a blit.

			// WarpDrawRastermap. The source is the rastermap as flipped.

			int				mapFlip[4];			// xx, xy, yx, yy of the flip: a step in the source as a step in the rastermap.
			int64_t			mapCorner[2];		// Where in the rastermap the source begins.
			int				mapAxis[2];			// Axis of the source that x and y of the rastermap is along...
			int				mapSign[2];			// ...and whether the same way (1) or the other (-1).
			int64_t			mapLo[2];			// Part of the rastermap inside the source, along its x and y.
			int64_t			mapHi[2];
			bool			bMapSimple;			// Layout::Simple.

			bool			bOpaquePaint;		// Replace or Morph onto canvas without alpha, see _beginWarp().
			int				opaqueMorph;		// Morph factor for bOpaquePaint, 4096 for Replace.

			// WarpBlit

			int64_t			sourcePos[2];		// Source rectangle position in surface.
			int64_t			readMin[2];			// Range of positions read from a non-tiling surface, which stays within the
			int64_t			readMax[2];			// source rectangle, in kernel positions (relative to pixel centers if bilinear).
			bool			bBilinear;
			bool			bTileRead;			// Surface is tiling, read with ReadOp::Tile.
			TransformBlitOp_p	pReadOp;		// Reads into a Color buffer.
			TransformBlitOp_p	pDirectOp;		// Draws straight onto the canvas, for cells inside the source. Null if not usable, see _beginWarp().
		};

		bool	_beginWarp(const WarpParams& params, SoftWarpmap* pWarpmap, SoftEdgemap* pEdgemap, Rastermap* pRastermap = nullptr);
		void	_drawWarp(const RectI& clip, uint8_t* pOrigin, int pitch);
		void	_beginWarpTriangle(WarpTriangle& triangle, int row);
		void	_warpTriangleRow(WarpTriangle& triangle);
		void	_addWarpSpans(const WarpTriangle& triangle, int row);
		int		_addWarpSpan(int kind, int x, int length, const int64_t pos[2], const int64_t step[2], const int64_t dx[2], const int64_t dy[2],
							 const int64_t dxStep[2], const int64_t dyStep[2], int64_t marginEighths, bool bAddMixed = true);
		int		_addLinearWarpSpan(int kind, int x, int length, const int64_t pos[2], const int64_t step[2], const int64_t dy[2]);
		WarpSpan& _newWarpSpan();
		int		_warpClassify(const int64_t lo[2], const int64_t hi[2]) const;
		int		_warpSolidSegment(const int64_t lo[2], const int64_t hi[2], const int64_t copy[2]) const;
		int		_warpSolidColor(const int64_t lo[2], const int64_t hi[2], const int64_t copy[2]) const;
		int		_warpRastermapSolid(int64_t xlo, int64_t xhi, int64_t ylo, int64_t yhi, int maxRows) const;
		int		_warpRastermapCoverage(int64_t sx, int64_t sy, int64_t ax, int64_t bx, int64_t ay, int64_t by, int& solidColor);
		const SoftTint& _warpColorTint(int index) const;
		void	_drawWarpRow(int y, int xBeg, int xEnd, uint8_t* pOrigin, int pitch, int prefetchRow);
		int		_warpAxisCoverage(int axis, int64_t s, int64_t gx, int64_t gy) const;
		void			_warpInsideRange( const WarpSpan& span, const int64_t * pos, int length, int& insideBeg, int& insideEnd ) const;
		int		_warpEdgemapCoverage(int64_t sx, int64_t sy, int64_t ax, int64_t bx, int64_t ay, int64_t by, int* pCoverage, int& solidSegment) const;
		void	_warpTintSpan(const SoftTint& tint, int64_t x, int64_t y, int64_t dx, int64_t dy, int length, Color* pOutput);
		bool	_warpReadSpan(int64_t x, int64_t y, int64_t dx, int64_t dy, int length, Color* pOutput, const int* pCoverage,
								  uint8_t* pDirect = nullptr, CoordI directPos = { 0,0 }, uint8_t* pDrawn = nullptr);
		int		_warpOpaqueAlpha(int a) const;
		Color* _warpBuffer(int index, int length);




		std::vector<CanvasInfo>	m_definedCanvases;

		SurfaceFactory_p	m_pSurfaceFactory;
		EdgemapFactory_p	m_pEdgemapFactory;
		RastermapFactory_p	m_pRastermapFactory;
		WarpmapFactory_p	m_pWarpmapFactory;

		Object * const *	m_pObjectsBeg = nullptr;		// Object table, commands refer to objects by index.
		Object * const *	m_pObjectsEnd = nullptr;

		const RectSPX *		m_pRectsBeg = nullptr;
		const RectSPX *		m_pRectsEnd = nullptr;
		const RectSPX *		m_pRectsPtr = nullptr;

		const Color*		m_pColorsBeg = nullptr;
		const Color*		m_pColorsEnd = nullptr;
		const Color*		m_pColorsPtr = nullptr;

		const Transform *	m_pTransformsBeg = nullptr;
		const Transform *	m_pTransformsEnd = nullptr;

		// Canvas related

		SoftSurface_p		m_pCanvas;
		PixelBuffer			m_buffer;
		uint8_t*			m_pCanvasPixels;	// Pixels of render layer surface
		int					m_canvasPixelBytes = 0;			// Bytes per pixel of render layer surface
		SoftFormat			m_canvasSoftFormat = SoftFormat::Undefined;
		int					m_canvasPitch = 0;

		// Current state

		BlendMode			m_blendMode = BlendMode::Blend;
//		TintMode			m_tintMode = TintMode::None;

		ColTrans			m_colTrans;

		SoftSurface_p		m_pBlitSource;

		bool				m_bBlitFunctionNeedsUpdate = true;

		// Tint

		Color				m_tintColor = Color::White;		// Flat tint color (StateChange::TintColor).
		TintTools::DecodedTint	m_tint;							// Current Tint (StateChange::Tint), nLayers == 0 if none.
		SoftTint			m_softTint;							// Tint and tint color combined, prepared for rendering.
		TintLayout			m_tintLayout = TintLayout::None;
		std::vector<Color>	m_tintRow;
		bool				m_bBlitTintRuns = false;			// Blits need to use runs with Flat kernels, GradientX kernels missing.

		// Shapes

		SoftShapes					m_shapes;

		RastermapOp_p				m_pRastermapOp = nullptr;		// Kernel for the rastermap being drawn.
		std::vector<int16_t>		m_rastermapColors;				// Eight values for each color, see the rastermap strip kernels, none first.
		std::vector<uint8_t>		m_rastermapFlags;
		std::vector<uint8_t>		m_rastermapKinds;				// c_rastermapFixed etc for each color.
		std::vector<Color>			m_rastermapBase;				// Flat colors, linear.
		const SoftTint*				m_pRastermapTints = nullptr;	// Those of the rastermap being drawn, for the colors that have one.
		Color						m_rastermapDeviceColor;			// The tint of the device where it is one color, which colors made from a Tint are multiplied by...
		bool						m_bRastermapDeviceColor = false;	// ...if it is not white.
		std::vector<int>			m_rastermapSlots;				// Which row of m_rastermapRowBuffer a color with a row has, or which column of m_rastermapColumnBuffer.
		std::vector<int>			m_rastermapStamps;				// Row of the rastermap each color was last made for.
		std::vector<int>			m_rastermapSpans;				// First pixel and the one after the last that each color has in the row being set up.
		std::vector<int>			m_rastermapTouched;				// Colors to make for the row being set up.
		std::vector<const Color*>	m_rastermapRows;				// For the kernel: the row of each color, null if it has none.
		std::vector<Color>			m_rastermapRowBuffer;			// The rows, and last that of the tint of the device.
		std::vector<Color>			m_rastermapColumnBuffer;		// For colors that are the same along a strip: what each is for each row drawn, and last the tint of the device.
		int							m_nRastermapColumnSlots = 0;
		int							m_nRastermapRowSlots = 0;
		bool						m_bRastermapSkipTransparent = false;
		bool						m_bRastermapPerPixel = false;			// Drawn by the kernel for colors for each pixel.
		bool						m_bRastermapDynamic = false;			// Some color is not Fixed.
		bool						m_bRastermapPerStrip = false;			// Something is made for each strip, so rows are drawn one at a time.
		bool						m_bRastermapDeviceRow = false;			// The tint of the device as a row...
		bool						m_bRastermapDeviceRowPerStrip = false;	// ...made for each strip.
		bool						m_bRastermapDevicePerStrip = false;		// The tint of the device as part of each color, for each strip.
		std::vector<RastermapBand>	m_rastermapBands;
		std::vector<RastermapEdge>	m_rastermapEdges;
		SoftShapes::RoundedBox		m_roundedBox;
		SoftShapes::Ring			m_ring;
		std::vector<uint32_t>		m_ringSliceSizes;
		Backend::ShapeKind		m_shapeKind;
		std::vector<ShapeSegment>	m_shapeSegments;
		std::vector<Color>		m_shapeBuffers[2];				// Colors of a segment (0) and the device tint (1) along a row.
		std::vector<std::vector<int16_t>>	m_shapeMixBuffers;		// Colors of segments that aren't flat, for coverage pixels.
		std::vector<CoveragePixel>	m_coverageColumn;
		std::vector<CoveragePixel>	m_coverageEdge;					// Edge of a fill or span of a tinted line, see _drawCoverageEdge().
		CoverageOp_p				m_pShapeCoverageOp = nullptr;

		// Lines with caps

		SoftShapes::LineParts		m_lineParts;
		ClipLineOp_p				m_pLineOp = nullptr;			// Body of line, unless tinted...
		CoverageOp_p				m_pTintedLineOp = nullptr;		// ...by a Tint.
		Color						m_lineColor;					// Linear, with tint color for m_pLineOp.
		Color						m_tintedLineColor;				// Linear, for m_pTintedLineOp.

		// Warps

		WarpSetup					m_warp;
		struct WarpRowFade				// Coverage of the vertices of the triangle being made into spans, see _addWarpSpans().
		{
			bool		bActive = false;
			int64_t		row;			// At canvas column 0 of the row.
			int64_t		step;			// From one column to the next.
		};

		WarpRowFade					m_warpRowFade;
		std::vector<WarpTriangle>	m_warpTriangles;					// Triangles on the rows being drawn, and free entries.
		std::vector<int>			m_warpFree;							// Entries of m_warpTriangles of triangles that have ended.
		std::vector<int>			m_warpRowOrder;						// Triangles on the current row, by first pixel.
		std::vector<int>			m_warpRowX;							// Their first pixels, in the same order, for sorting.
		std::vector<int>			m_warpMerge;						// Room for merging them.
		std::vector<WarpSpan>		m_warpSpans;						// Spans of the current row, the first m_nWarpSpans of them,
		int							m_nWarpSpans = 0;					// the rest kept from earlier rows.
		std::vector<SoftShapes::Run>	m_warpRuns;
		std::vector<CoveragePixel>	m_warpPixels;
		std::vector<int>			m_warpCoverage;
		std::vector<WarpColor>		m_warpColors;						// WarpSetup::pColors.
		std::vector<int>			m_warpMapCoverage;					// Of each color of a rastermap in a pixel, see _warpRastermapCoverage()...
		std::vector<int>			m_warpMapTouched;					// ...and the colors that have any.
		int							m_nWarpMapTouched = 0;
		std::vector<uint8_t>		m_warpDrawn;						// Pixels of a span drawn by WarpSetup::pDirectOp.
		std::vector<Color>		m_warpBuffers[c_maxSegments + 2];	// Colors of segments, then source or device tint.


//		PixelBuffer		m_canvasPixelBuffer;
//		uint8_t* m_pCanvasPixels;	// Pixels of render layer surface

		static int				s_lineThicknessTable[17];


		static bool				s_bTablesInitialized;




		//

		typedef void(SoftBackend::* StraightBlitProxy_Op)(const RectI& dest, CoordI src, const Transform& matrix, CoordI patchPos, StraightBlitOp_p pPassOneOp);
		typedef void(SoftBackend::* TransformBlitProxy_Op)(const RectI& dest, BinalCoord pos, const binalInt transformMatrix[2][2], CoordI patchPos, TransformBlitOp_p pPassOneOp, Command cmd);


		void	_onePassStraightBlit(const RectI& dest, CoordI pos, const Transform& matrix, CoordI patchPos, StraightBlitOp_p pPassOneOp);
		void	_twoPassStraightBlit(const RectI& dest, CoordI pos, const Transform& matrix, CoordI patchPos, StraightBlitOp_p pPassOneOp);

		void	_onePassTransformBlit(const RectI& dest, BinalCoord pos, const binalInt transformMatrix[2][2], CoordI patchPos, TransformBlitOp_p pPassOneOp, Command cmd);
		void	_twoPassTransformBlit(const RectI& dest, BinalCoord pos, const binalInt transformMatrix[2][2], CoordI patchPos, TransformBlitOp_p pPassOneOp, Command cmd);

		void	_dummyStraightBlit(const RectI& dest, CoordI pos, const Transform& matrix, CoordI patchPos, StraightBlitOp_p pPassOneOp);
		void	_dummyTransformBlit(const RectI& dest, BinalCoord pos, const binalInt transformMatrix[2][2], CoordI patchPos, TransformBlitOp_p pPassOneOp, Command cmd);

		//

		struct SinglePassStraightBlitKernels // 80 bytes on 32-bit system
		{
			StraightBlitOp_p	pKernels[ReadOp_size][TintMode_size];
		};

		struct SinglePassTransformBlitKernels // 240 bytes on 32-bit system
		{
			TransformBlitOp_p	pKernels[SampleMethod_size][ReadOp_size][TintMode_size];		// Optimization opportunity: Only 2 sample methods used
		};

		struct SinglePassBlitKernels	// 44 bytes on all systems
		{
			SinglePassBlitKernels();

			uint16_t	straightBlitKernels[BlendMode_size];	// Offset into m_singlePassStraightBlitKernels
			uint16_t	transformBlitKernels[BlendMode_size];	// Offset into m_singlePassTransformBlitKernels
		};

		struct DestFormatKernels	// 752 bytes on 32-bit system
		{
			DestFormatKernels();

			LineOp_p 				pLineKernels[BlendMode_size];
			ClipLineOp_p			pClipLineKernels[BlendMode_size];
			FillOp_p				pFillKernels[TintMode_size][BlendMode_size];
			SegmentOp_p				pSegmentKernels[3][BlendMode_size];
			CoverageOp_p			pCoverageKernels[BlendMode_size];
			RastermapOp_p			pRastermapKernels[2][BlendMode_size];		// Colors that are the same along a strip, and for each pixel.

			StraightBlitOp_p		pStraightBlitFromHiColorKernels[TintMode_size][BlendMode_size];
			StraightBlitOp_p		pStraightBlitFromBGRA8Kernels[TintMode_size][BlendMode_size];

			uint16_t				singlePassBlitKernels[SoftFormat_size];		// SoftFormat of blit source. Offset into m_singlePassBlitKernels +1.
		};

		StraightBlitOp_p	m_pStraightMoveToBGRA8Kernels[SoftFormat_size][ReadOp_size];
		StraightBlitOp_p	m_pStraightMoveToHiColorKernels[SoftFormat_size][ReadOp_size];

		TransformBlitOp_p	m_pTransformMoveToBGRA8Kernels[SoftFormat_size][SampleMethod_size][ReadOp_size];
		TransformBlitOp_p	m_pTransformMoveToHiColorKernels[SoftFormat_size][SampleMethod_size][ReadOp_size];

		DestFormatKernels* m_pKernels[SoftFormat_size];

		std::vector<SinglePassBlitKernels>			m_singlePassBlitKernels;
		std::vector<SinglePassStraightBlitKernels>	m_singlePassStraightBlitKernels;
		std::vector<SinglePassTransformBlitKernels>	m_singlePassTransformBlitKernels;

		// These are called to perform blit/tile operations

		StraightBlitProxy_Op	m_pStraightBlitOp = nullptr;		// Function called to perform a straight blit.
		StraightBlitProxy_Op	m_pStraightTileOp = nullptr;		// Function called to perform a straight tile.
		StraightBlitProxy_Op	m_pStraightBlurOp = nullptr;		// Function called to perform a straight blur.

		TransformBlitProxy_Op m_pTransformBlitOp = nullptr;		// Function called to perform a transform blit.
		TransformBlitProxy_Op m_pTransformClipBlitOp = nullptr;	// Function called to perform a transform clip blit.
		TransformBlitProxy_Op m_pTransformTileOp = nullptr;		// Function called to perform a transform tile.
		TransformBlitProxy_Op m_pTransformBlurOp = nullptr;		// Function called to perform a transform blur.


		// These need to be provided to calls to StraightBlitProxy_Op and TransformBlitProxy_Op.

		StraightBlitOp_p		m_pStraightBlitFirstPassOp = nullptr;
		StraightBlitOp_p		m_pStraightTileFirstPassOp = nullptr;
		StraightBlitOp_p		m_pStraightBlurFirstPassOp = nullptr;
		TransformBlitOp_p		m_pTransformBlitFirstPassOp = nullptr;
		TransformBlitOp_p		m_pTransformClipBlitFirstPassOp = nullptr;
		TransformBlitOp_p		m_pTransformTileFirstPassOp = nullptr;
		TransformBlitOp_p		m_pTransformBlurFirstPassOp = nullptr;

		StraightBlitOp_p		m_pBlitSecondPassOp = nullptr;		// Second pass is same for straight and transform blits and tiles (always a simple blit).
		StraightBlitOp_p		m_pClipBlitSecondPassOp = nullptr;	// Same for transform clip blits, but without BlendMode optimized for opaque sources.



		//



	};


	//____ _forTintSpans() ____________________________________________________

	template<class DrawFunc>
	void SoftBackend::_forTintSpans(const RectI& rect, bool bRuns, DrawFunc&& draw)
	{
		if (rect.w <= 0 || rect.h <= 0)
			return;

		// Draws one row of tint colors (already in buffer) as runs of same color with Flat kernels.

		auto drawRuns = [&](const Color* pRow, int y, int h)
		{
			int i = 0;
			while (i < rect.w)
			{
				int j = i + 1;
				while (j < rect.w && pRow[j] == pRow[i])
					j++;

				m_colTrans.flatTintColor = pRow[i];
				draw(RectI(rect.x + i, y, j - i, h));
				i = j;
			}
		};

		switch (m_tintLayout)
		{
			case TintLayout::None:
				draw(rect);
				break;

			case TintLayout::Horizontal:
			{
				Color* pRow = _tintRowBuffer(rect.w);
				_generateTintRow(rect.x, rect.y, rect.w, pRow);

				if (bRuns)
					drawRuns(pRow, rect.y, rect.h);
				else
				{
					m_colTrans.pTintAxisX = pRow;
					m_colTrans.tintRect.x = rect.x;
					draw(rect);
				}
				break;
			}

			case TintLayout::Vertical:
			{
				// Rows with same color are drawn together.

				Color* pCol = _tintRowBuffer(rect.h);
				for (int i = 0; i < rect.h; i++)
					_generateTintRow(rect.x, rect.y + i, 1, pCol + i);

				int i = 0;
				while (i < rect.h)
				{
					int j = i + 1;
					while (j < rect.h && pCol[j] == pCol[i])
						j++;

					m_colTrans.flatTintColor = pCol[i];
					draw(RectI(rect.x, rect.y + i, rect.w, j - i));
					i = j;
				}
				break;
			}

			case TintLayout::General:
			{
				Color* pRow = _tintRowBuffer(rect.w);

				for (int y = rect.y; y < rect.y + rect.h; y++)
				{
					_generateTintRow(rect.x, y, rect.w, pRow);

					if (bRuns)
						drawRuns(pRow, y, 1);
					else
					{
						m_colTrans.pTintAxisX = pRow;
						m_colTrans.tintRect.x = rect.x;
						draw(RectI(rect.x, y, rect.w, 1));
					}
				}
				break;
			}
		}
	}

} // namespace wax
#endif	// WAX_SOFTBACKEND_DOT_H

