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
#ifndef WAX_FREETYPEFONT_DOT_H
#define WAX_FREETYPEFONT_DOT_H
#pragma once

#include <vector>

#include <wax_types.h>
#include <wax_chain.h>


#include <wax_font.h>
#include <wax_blob.h>
#include <wax_bitmapcache.h>
#include <wax_base.h>


typedef struct FT_LibraryRec_  *FT_Library;

struct	FT_FaceRec_;
typedef struct FT_FaceRec_*	FT_Face;
typedef struct FT_SizeRec_*	FT_Size;
typedef struct  FT_Bitmap_ FT_Bitmap;

struct	hb_font_t;
struct	hb_buffer_t;

namespace wax
{
	class FreeTypeFont;
	typedef	StrongPtr<FreeTypeFont>		FreeTypeFont_p;
	typedef	WeakPtr<FreeTypeFont>	FreeTypeFont_wp;

	//____ FreeTypeFont _______________________________________________________
	/**
		A font in any format FreeType reads, like TrueType and OpenType, shaped
		by HarfBuzz.

		A variable font is used with the axes set by the Blueprint, from a named
		instance and variations. For other settings, like another weight, create
		another FreeTypeFont from the same Blob.

		Sizes are rounded to whole pixels. Glyph bitmaps are rendered when first
		needed and kept in the BitmapCache of the font, the default one of Base
		unless the Blueprint gives one. Measures of glyphs are kept for each size
		used, as long as the font lives.
	*/

	class FreeTypeFont : public Font, protected BitmapCacheListener
	{
	public:

		enum class RenderMode
		{
			Monochrome,
			CrispEdges,
			BestShapes
		};

		struct Blueprint
		{
			Font_p			backupFont;
			Blob_p			blob;
			BitmapCache_p	cache;
			int				faceIndex = 0;
			Finalizer_p		finalizer = nullptr;
			int				namedInstance = 0;						// Named instance of a variable font, like "Bold", from 1 in the order of the font. 0 for none.
			RenderMode		renderMode = RenderMode::BestShapes;
			bool			stemDarkening = true;					// Compensates for text looking thin when blended in linear space.
			std::vector<FontVariation> variations;					// Settings of axes of a variable font, on top of the named instance.
			int				xDPI = 72;
			int				yDPI = 72;
		};
		
		
		//.____ Creation __________________________________________

		static FreeTypeFont_p	create( Blob * pTTFBlob );
		static FreeTypeFont_p	create( const Blueprint& blueprint );

		//.____ Identification __________________________________________

		const TypeInfo&		typeInfo(void) const override;
		const static TypeInfo	TYPEINFO;

		//.____ Metrics ______________________________________________________

		FontMetrics	metrics( spx size ) override;

		//.____ Glyphs ________________________________________________________

		GlyphId		glyphId( char32_t character ) override;
		spx			advance( GlyphId glyph, spx size ) override;
		spx			kerning( GlyphId left, GlyphId right, spx size ) override;
		bool		glyphBitmap( GlyphId glyph, spx size, GlyphBitmap& bitmap ) override;

		//.____ Shaping _______________________________________________________


		//.____ Misc ___________________________________________________________

		int			nbGlyphs() override;
		bool		isMonospace() override;
		bool		isMonochrome() override;

		inline BitmapCache_p bitmapCache() { return m_pCache; }
		
		//.____ Appearance ___________________________________________

		inline RenderMode	renderMode() const { return m_renderMode; }


	private:
		FreeTypeFont( const Blueprint& bp );
		~FreeTypeFont();

		struct MyGlyph
		{
			inline void	bitmapLost() { pSurface = nullptr; bRendered = false; }

			bool		bLoaded = false;		// advance is set.
			bool		bRendered = false;		// Bitmap is rendered, pSurface is null if glyph draws nothing.
			bool		bColor = false;
			spx			advance = 0;

			Surface_p 	pSurface;
			RectSPX		rect;
			spx			bearingX = 0;			// x offset when rendering the glyph (negated offset to glyph origo)
			spx			bearingY = 0;			// y offset when rendering the glyph (negated offset to glyph origo)
		};

		static const int c_glyphsPerPage = 128;

		struct SizeData
		{
			spx						size = 0;
			FT_Size					ftSize = nullptr;
			spx						strikeSize = 0;		// Size of the bitmaps used for fonts without outlines, 0 for scalable fonts.
			FontMetrics				metrics;
			std::vector<MyGlyph*>	pages;				// c_glyphsPerPage glyphs each, by GlyphId.
		};

		void 				_cacheSurfaceAdded(Surface* pSurface) override;
		void 				_cacheSurfacesRemoved(int nSurfaces, Surface* pSurfaces[]) override;
		void 				_cacheCleared() override;

		SizeData *			_sizeData( spx size );
		void				_activate( SizeData * pSize );
		void				_calcMetrics( SizeData * pSize );
		MyGlyph *			_glyph( SizeData * pSize, GlyphId glyph );
		bool				_loadGlyph( SizeData * pSize, GlyphId glyph, MyGlyph * pGlyph );

		void				_copyA8ToA8( const uint8_t * pSrc, int src_width, int src_height, int src_pitch, uint8_t * pDest, int dest_pitch );
		void				_copyA1ToA8( const uint8_t * pSrc, int src_width, int src_height, int src_pitch, uint8_t * pDest, int dest_pitch );

		void				_renderBitmap( SizeData * pSize, GlyphId glyph, MyGlyph * pGlyph );
		void				_copyBitmap( FT_Bitmap * pBitmap, MyGlyph * pSlot );
		void				_storeColorBitmap( MyGlyph * pGlyph, FT_Bitmap * pBitmap, int left, int top, spx size, spx strikeSize );
		static void			_scaleBGRA( const uint8_t * pSrc, int srcWidth, int srcHeight, int srcPitch, uint8_t * pDest, int destWidth, int destHeight, int destPitch );

		int					_bestStrike( spx size ) const;
		FT_Size				_strike( int index );
		inline spx			_fromStrike( spx value, const SizeData * pSize ) const { return pSize->strikeSize ? spx( int64_t(value) * pSize->size / pSize->strikeSize ) : value; }

		template<typename Func>
		void				_forEachCachedGlyph( Func func );

		void				_refreshRenderFlags();

		void				_createShaper();
		void				_setVariations( const Blueprint& bp );
		static void			_hbAdvances( hb_font_t * pFont, void * pFontData, unsigned int count, const uint32_t * pFirstGlyph,
										 unsigned int glyphStride, int32_t * pFirstAdvance, unsigned int advanceStride, void * pUserData );

		FT_Face				m_ftFace;
		Blob_p				m_pFontFile;
		
		BitmapCache_p		m_pCache;

		std::vector<SizeData*>	m_sizes;
		std::vector<FT_Size>	m_strikes;					// FT_Size for each bitmap size of the font, created when needed.
		SizeData *			m_pActiveSize = nullptr;		// Size active in m_ftFace.
		SizeData *			m_pShapingSize = nullptr;		// Size being shaped, for _hbAdvances().

		hb_font_t *			m_pHbFont = nullptr;
		hb_buffer_t *		m_pHbBuffer = nullptr;

		// What the glyphs in m_pHbBuffer were shaped from, for calls that go on from the previous one.

		struct ShapedFrom
		{
			const char *	pText = nullptr;
			size_t			textLength = 0;
			int				begin = 0;
			int				end = 0;
			spx				size = 0;
			bool			bRightToLeft = false;
			uint32_t		script = 0;
			char			language[16] = {};
			int				nbFeatures = 0;
			FontFeature		features[16];
		};

		int					_shapeGlyphs( const ShapeSpec& spec, int firstGlyph, ShapedGlyph * pGlyphs, int maxGlyphs, int& totalGlyphs ) override;
		bool				_isShapedFrom( const ShapeSpec& spec ) const;

		ShapedFrom			m_shapedFrom;
		bool				m_bShaped = false;			// m_pHbBuffer has the glyphs of m_shapedFrom.

		int					m_renderFlags;
		RenderMode			m_renderMode;

		int					m_xDPI = 72;
		int					m_yDPI = 72;

		//____ Static stuff __________________________________________________________

		static int 				s_nInstances;		// List of alive FreeTypeFont-objects.

		static FT_Library		s_freeTypeLibrary;
	};

} // namespace wax

#endif //WAX_FREETYPEFONT_DOT_H
