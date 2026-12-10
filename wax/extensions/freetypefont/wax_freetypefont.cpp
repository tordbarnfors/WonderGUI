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
#include <algorithm>
#include <cstring>
#include <assert.h>

#include <wax_freetypefont.h>
#include <wax_surface.h>
#include <wax_surfacefactory.h>
#include <wax_util.h>
#include <wax_unicode.h>
#include <wax_utf8.h>


#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_SIZES_H
#include FT_TRUETYPE_TABLES_H
#include FT_ADVANCES_H
#include FT_MULTIPLE_MASTERS_H

#include <hb.h>


#define SUPPORT_STEM_DARKENING

#ifdef SUPPORT_STEM_DARKENING
#	include FT_PARAMETER_TAGS_H			// If your compiler fails on this line, you likely have an old freetype library that does not support stem darkening. 
										// Comment out define above to compile anyway. Small fonts will look thin/bright and anti-alias won't be as smooth
										// without stem darkening when gamma correction is enabled.
#endif

namespace wax
{
	using namespace Util;

	const TypeInfo FreeTypeFont::TYPEINFO = { "FreeTypeFont", &Font::TYPEINFO };

	int				FreeTypeFont::s_nInstances = 0;

	FT_Library		FreeTypeFont::s_freeTypeLibrary;

	//____ create ______________________________________________________________

	FreeTypeFont_p FreeTypeFont::create( Blob * pTTFBlob )
	{
		return FreeTypeFont_p( new FreeTypeFont(WAXBP(FreeTypeFont, _.blob = pTTFBlob )) );
	}

	FreeTypeFont_p FreeTypeFont::create( const Blueprint& blueprint )
	{
		if( !blueprint.blob )
		{
			Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "Blueprint must contain a blob with the font", nullptr, &FreeTypeFont::TYPEINFO, __func__, __FILE__, __LINE__);
			return nullptr;
		}

		return FreeTypeFont_p(new FreeTypeFont(blueprint));
	}

	//____ constructor ____________________________________________________________

	FreeTypeFont::FreeTypeFont( const Blueprint& bp ) : Font(bp.backupFonts)
	{
		if( s_nInstances == 0 )
        {
            FT_Error err = FT_Init_FreeType(&s_freeTypeLibrary);
            if (err != 0)
            {
				Base::throwError(ErrorLevel::Critical, ErrorCode::Internal, "Failed to init FreeType", this, &FreeTypeFont::TYPEINFO, __func__, __FILE__, __LINE__);
            }
        }
        s_nInstances++;

		m_pFontFile = bp.blob;
		m_pCache 	=  bp.cache ? BitmapCache_p(bp.cache) : Base::defaultBitmapCache();
		m_xDPI		= bp.xDPI;
		m_yDPI		= bp.yDPI;

		FT_Error err = FT_New_Memory_Face(	s_freeTypeLibrary,
											(const FT_Byte *)m_pFontFile->data(),
											m_pFontFile->size(),
											bp.faceIndex,
											&m_ftFace );
		if( err )
		{
			Base::throwError(ErrorLevel::Critical, ErrorCode::InvalidParam, "FreeType failed to initialize font in blob", this, &FreeTypeFont::TYPEINFO, __func__, __FILE__, __LINE__);
		}

		m_renderMode = bp.renderMode;
		_refreshRenderFlags();

		// Darken the stem if we have gammaCorrection enabled.

#ifdef SUPPORT_STEM_DARKENING
		if (bp.stemDarkening)
		{
			FT_Parameter         property1;
			FT_Bool              darken_stems = 1;
			property1.tag = FT_PARAM_TAG_STEM_DARKENING;
			property1.data = &darken_stems;

			FT_Parameter         properties[1] = { property1 };

			FT_Face_Properties(m_ftFace, 1, properties);
		}
#endif

		_createShaper();
		_setVariations(bp);

		m_pCache->addListener(this);

		if (bp.finalizer)
			setFinalizer(bp.finalizer);
	}

	//____ Destructor _____________________________________________________________

	FreeTypeFont::~FreeTypeFont()
	{
		for( auto pSize : m_sizes )
		{
			for( auto pPage : pSize->pages )
				delete [] pPage;
			delete pSize;
		}

		hb_buffer_destroy( m_pHbBuffer );
		hb_font_destroy( m_pHbFont );

		FT_Done_Face( m_ftFace );					// Also frees the FT_Size objects of the face.

		s_nInstances--;
        if( s_nInstances == 0 )
            FT_Done_FreeType(s_freeTypeLibrary);

		m_pCache->removeListener(this);
	}

	//____ typeInfo() _________________________________________________________

	const TypeInfo& FreeTypeFont::typeInfo(void) const
	{
		return TYPEINFO;
	}

	//____ metrics() __________________________________________________________

	FontMetrics FreeTypeFont::metrics( spx size )
	{
		SizeData * pSize = _sizeData(size);
		return pSize ? pSize->metrics : FontMetrics();
	}

	//____ _nominalGlyph() _______________________________________________

	GlyphId FreeTypeFont::_nominalGlyph( char32_t character )
	{
		return FT_Get_Char_Index( m_ftFace, character );
	}

	//____ _advance() ____________________________________________________

	spx FreeTypeFont::_advance( GlyphId glyph, spx size )
	{
		SizeData * pSize = _sizeData(size);
		if( !pSize )
			return 0;

		MyGlyph * pGlyph = _glyph(pSize, glyph);
		return pGlyph ? pGlyph->advance : 0;
	}

	//____ _kerning() ____________________________________________________

	// Kerning of the kern table, for text that isn't shaped. Shaping applies the
	// kerning of both the kern table and GPOS.

	spx FreeTypeFont::_kerning( GlyphId left, GlyphId right, spx size )
	{
		if( left == 0 || right == 0 || !FT_HAS_KERNING(m_ftFace) )
			return 0;

		SizeData * pSize = _sizeData(size);
		if( !pSize )
			return 0;

		_activate(pSize);

		FT_Vector	delta;
		delta.x = 0;
		FT_Get_Kerning( m_ftFace, left, right, FT_KERNING_DEFAULT, &delta );

		return int(delta.x);
	}

	//____ _glyphBitmap() ________________________________________________

	bool FreeTypeFont::_glyphBitmap( GlyphId glyph, spx size, GlyphBitmap& bitmap )
	{
		bitmap.pSurface = nullptr;

		SizeData * pSize = _sizeData(size);
		if( !pSize )
			return false;

		MyGlyph * pGlyph = _glyph(pSize, glyph);
		if( !pGlyph )
			return false;

		if( !pGlyph->bRendered )
			_renderBitmap( pSize, glyph, pGlyph );

		if( !pGlyph->pSurface )
			return false;

		bitmap.bColor	= pGlyph->bColor;
		bitmap.pSurface	= pGlyph->pSurface;
		bitmap.rect		= pGlyph->rect;
		bitmap.bearingX	= pGlyph->bearingX;
		bitmap.bearingY	= pGlyph->bearingY;
		return true;
	}

	//____ _shapeGlyphs() ______________________________________________________

	// Shapes with HarfBuzz into the buffer of the font and copies glyphs from there. A call
	// going on from the previous one copies from what is still in the buffer, if nothing
	// else was shaped with the font since.

	int FreeTypeFont::_shapeGlyphs( const ShapeSpec& spec, int firstGlyph, ShapedGlyph * pGlyphs, int maxGlyphs, bool bSplitCluster, int& totalGlyphs )
	{
		totalGlyphs = 0;
		if( spec.end <= spec.begin )
			return 0;

		SizeData * pSize = _sizeData(spec.size);
		if( !pSize )
			return 0;

		if( firstGlyph == 0 || !m_bShaped || !_isShapedFrom(spec) )
		{
			hb_buffer_clear_contents( m_pHbBuffer );
			hb_buffer_add_utf8( m_pHbBuffer, spec.text.data(), int(spec.text.size()), spec.begin, spec.end - spec.begin );

			hb_buffer_set_direction( m_pHbBuffer, spec.bRightToLeft ? HB_DIRECTION_RTL : HB_DIRECTION_LTR );
			if( spec.script != 0 )
				hb_buffer_set_script( m_pHbBuffer, hb_script_t(spec.script) );
			if( spec.language )
				hb_buffer_set_language( m_pHbBuffer, hb_language_from_string(spec.language, -1) );
			hb_buffer_guess_segment_properties( m_pHbBuffer );

			// Positions in spx at the scale of the size.

			hb_font_set_scale( m_pHbFont, pSize->size, pSize->size );
			hb_font_set_ppem( m_pHbFont, pSize->size / 64, pSize->size / 64 );

			hb_feature_t	features[16];
			int				nbFeatures = std::min( spec.nbFeatures, 16 );
			for( int i = 0 ; i < nbFeatures ; i++ )
			{
				features[i].tag = spec.pFeatures[i].tag;
				features[i].value = uint32_t(spec.pFeatures[i].value);
				features[i].start = HB_FEATURE_GLOBAL_START;
				features[i].end = HB_FEATURE_GLOBAL_END;
			}

			m_pShapingSize = pSize;
			hb_shape( m_pHbFont, m_pHbBuffer, features, nbFeatures );
			m_pShapingSize = nullptr;

			// Remember what it was, unless the language is too long to.

			ShapedFrom& from = m_shapedFrom;
			from.pText			= spec.text.data();
			from.textLength		= spec.text.size();
			from.begin			= spec.begin;
			from.end			= spec.end;
			from.size			= spec.size;
			from.bRightToLeft	= spec.bRightToLeft;
			from.script			= spec.script;
			from.nbFeatures		= nbFeatures;
			for( int i = 0 ; i < nbFeatures ; i++ )
				from.features[i] = spec.pFeatures[i];

			size_t langLen = spec.language ? std::strlen(spec.language) : 0;
			m_bShaped = langLen < sizeof(from.language) && spec.nbFeatures <= 16;
			if( m_bShaped )
			{
				std::memcpy( from.language, spec.language ? spec.language : "", langLen );
				from.language[langLen] = 0;
			}
		}

		unsigned int nbShaped;
		const hb_glyph_info_t * pInfo = hb_buffer_get_glyph_infos( m_pHbBuffer, &nbShaped );
		const hb_glyph_position_t * pPos = hb_buffer_get_glyph_positions( m_pHbBuffer, &nbShaped );

		int total = int(nbShaped);
		totalGlyphs = total;

		// Whole clusters that fit, or part of one that doesn't if asked to.

		int nbGlyphs = std::min( total - firstGlyph, maxGlyphs );
		if( nbGlyphs <= 0 )
			return 0;

		int end = firstGlyph + nbGlyphs;
		if( end < total )
		{
			int fit = nbGlyphs;
			while( fit > 0 && pInfo[firstGlyph + fit - 1].cluster == pInfo[end].cluster )
				fit--;
			if( fit > 0 || !bSplitCluster )
				nbGlyphs = fit;
			if( nbGlyphs == 0 )
				return 0;
		}

		// Glyphs are placed on whole pixels, as their bitmaps are rendered for that.

		for( int i = 0 ; i < nbGlyphs ; i++ )
		{
			const hb_glyph_info_t& info = pInfo[firstGlyph + i];
			const hb_glyph_position_t& pos = pPos[firstGlyph + i];
			ShapedGlyph& out = pGlyphs[i];

			out.id		= info.codepoint;
			out.cluster	= int(info.cluster);
			out.advance	= align( pos.x_advance );
			out.offsetX	= align( pos.x_offset );
			out.offsetY	= align( -pos.y_offset );

			// A space the font has no glyph for, not even through HarfBuzz's fallback for
			// spaces, gets the advance of a space instead of the missing glyph.

			if( out.id == 0 && Unicode::isSpace( Utf8::codepointAt(spec.text, out.cluster) ) )
			{
				out.advance = pSize->metrics.whitespaceAdvance;
				out.offsetX = 0;
				out.offsetY = 0;
			}
		}
		return nbGlyphs;
	}

	//____ _isShapedFrom() _____________________________________________________

	bool FreeTypeFont::_isShapedFrom( const ShapeSpec& spec ) const
	{
		const ShapedFrom& from = m_shapedFrom;

		if( from.pText != spec.text.data() || from.textLength != spec.text.size() || from.begin != spec.begin ||
			from.end != spec.end || from.size != spec.size || from.bRightToLeft != spec.bRightToLeft ||
			from.script != spec.script || from.nbFeatures != spec.nbFeatures )
			return false;

		if( std::strcmp( from.language, spec.language ? spec.language : "" ) != 0 )
			return false;

		for( int i = 0 ; i < from.nbFeatures ; i++ )
			if( from.features[i].tag != spec.pFeatures[i].tag || from.features[i].value != spec.pFeatures[i].value )
				return false;

		return true;
	}

	//____ nbGlyphs() __________________________________________________________

	int FreeTypeFont::nbGlyphs()
	{
		return int(m_ftFace->num_glyphs);
	}

	//____ isMonospace() __________________________________________________________

	bool FreeTypeFont::isMonospace()
	{
		return FT_IS_FIXED_WIDTH( m_ftFace );
	}

	//____ isMonochrome() _________________________________________________________

	bool FreeTypeFont::isMonochrome()
	{
		return !FT_HAS_COLOR( m_ftFace );
	}

	//____ _refreshRenderFlags() _______________________________________________

	void FreeTypeFont::_refreshRenderFlags()
	{
		switch( m_renderMode )
		{
			case RenderMode::Monochrome:
				m_renderFlags = FT_LOAD_MONOCHROME | FT_LOAD_TARGET_MONO;
				break;
			case RenderMode::CrispEdges:
				m_renderFlags = FT_LOAD_TARGET_NORMAL;
				break;
			case RenderMode::BestShapes:
				m_renderFlags = FT_LOAD_TARGET_LIGHT;
				break;

			default:
				break;
		}
	}

	//____ _createShaper() _____________________________________________________

	/*
		HarfBuzz reads the tables of the font itself, but takes the advances from us,
		so they are hinted the same way as the glyphs we render. Kerning and other
		positioning by the font is added on top of them.
	*/

	void FreeTypeFont::_createShaper()
	{
		hb_blob_t * pBlob = hb_blob_create( (const char *) m_pFontFile->data(), (unsigned int) m_pFontFile->size(),
											HB_MEMORY_MODE_READONLY, nullptr, nullptr );
		hb_face_t * pFace = hb_face_create( pBlob, m_ftFace ? (unsigned int) m_ftFace->face_index : 0 );
		hb_blob_destroy( pBlob );

		hb_font_t * pParent = hb_font_create( pFace );
		hb_face_destroy( pFace );

		static hb_font_funcs_t * s_pFuncs = nullptr;
		if( !s_pFuncs )
		{
			s_pFuncs = hb_font_funcs_create();
			hb_font_funcs_set_glyph_h_advances_func( s_pFuncs, (hb_font_get_glyph_h_advances_func_t) &FreeTypeFont::_hbAdvances, nullptr, nullptr );
			hb_font_funcs_make_immutable( s_pFuncs );
		}

		m_pHbFont = hb_font_create_sub_font( pParent );
		hb_font_destroy( pParent );
		hb_font_set_funcs( m_pHbFont, s_pFuncs, this, nullptr );

		m_pHbBuffer = hb_buffer_create();
	}

	//____ _setVariations() ____________________________________________________

	// Sets the axes of a variable font from the variations of the Blueprint, on top of the
	// named instance, and gives HarfBuzz the same coordinates for all axes. The named
	// instance is taken from the font, not opened as a face of its own, as FreeType (2.14)
	// then leaves advances as they are at the default until the coordinates change.

	void FreeTypeFont::_setVariations( const Blueprint& bp )
	{
		if( !FT_HAS_MULTIPLE_MASTERS(m_ftFace) )
			return;

		FT_MM_Var * pMM;
		if( FT_Get_MM_Var( m_ftFace, &pMM ) != 0 )
			return;

		int nbAxes = int(pMM->num_axis);
		std::vector<FT_Fixed> coords( nbAxes );

		if( bp.namedInstance > 0 && bp.namedInstance <= int(pMM->num_namedstyles) )
		{
			for( int i = 0 ; i < nbAxes ; i++ )
				coords[i] = pMM->namedstyle[bp.namedInstance-1].coords[i];
		}
		else
		{
			for( int i = 0 ; i < nbAxes ; i++ )
				coords[i] = pMM->axis[i].def;
		}

		for( auto& variation : bp.variations )
		{
			for( int i = 0 ; i < nbAxes ; i++ )
			{
				if( pMM->axis[i].tag == variation.axis )
				{
					FT_Fixed value = FT_Fixed( variation.value * 65536.f );
					coords[i] = std::min( std::max( value, pMM->axis[i].minimum ), pMM->axis[i].maximum );
				}
			}
		}

		FT_Set_Var_Design_Coordinates( m_ftFace, nbAxes, coords.data() );

		std::vector<float> hbCoords( nbAxes );
		for( int i = 0 ; i < nbAxes ; i++ )
			hbCoords[i] = coords[i] / 65536.f;

		hb_font_set_var_coords_design( hb_font_get_parent(m_pHbFont), hbCoords.data(), nbAxes );
		hb_font_set_var_coords_design( m_pHbFont, hbCoords.data(), nbAxes );

		FT_Done_MM_Var( s_freeTypeLibrary, pMM );
	}

	//____ _hbAdvances() _______________________________________________________

	void FreeTypeFont::_hbAdvances( hb_font_t * pFont, void * pFontData, unsigned int count, const uint32_t * pFirstGlyph,
									unsigned int glyphStride, int32_t * pFirstAdvance, unsigned int advanceStride, void * pUserData )
	{
		auto pThis = static_cast<FreeTypeFont*>(pFontData);
		SizeData * pSize = pThis->m_pShapingSize;

		for( unsigned int i = 0 ; i < count ; i++ )
		{
			MyGlyph * pGlyph = pThis->_glyph( pSize, * pFirstGlyph );
			* pFirstAdvance = pGlyph ? pGlyph->advance : 0;

			pFirstGlyph = (const uint32_t *) ((const char *) pFirstGlyph + glyphStride);
			pFirstAdvance = (int32_t *) ((char *) pFirstAdvance + advanceStride);
		}
	}

	//____ _sizeData() _________________________________________________________

	// Sizes are rounded to whole pixels. Each size has an FT_Size of its own, so that
	// switching between sizes only activates it.

	FreeTypeFont::SizeData * FreeTypeFont::_sizeData( spx _size )
	{
		spx size = align(_size);
		if( size <= 0 )
			return nullptr;

		if( m_pActiveSize && m_pActiveSize->size == size )
			return m_pActiveSize;

		for( auto pSize : m_sizes )
		{
			if( pSize->size == size )
				return pSize;
		}

		FT_Size ftSize;
		if( FT_New_Size( m_ftFace, &ftSize ) != 0 )
			return nullptr;

		FT_Activate_Size( ftSize );
		spx strikeSize = 0;

		if( FT_Set_Char_Size( m_ftFace, size, 0, m_xDPI, m_yDPI ) != 0 )
		{
			// Fonts with bitmaps only, like most emoji fonts, use the bitmap size closest
			// above, and measures and bitmaps are scaled from it.

			int strike = m_ftFace->num_fixed_sizes > 0 ? _bestStrike(size) : -1;
			if( strike < 0 || FT_Select_Size( m_ftFace, strike ) != 0 )
			{
				FT_Done_Size( ftSize );
				if( m_pActiveSize )
					FT_Activate_Size( m_pActiveSize->ftSize );
				return nullptr;
			}
			strikeSize = spx(m_ftFace->available_sizes[strike].y_ppem);
		}

		auto pSize = new SizeData();
		pSize->size = size;
		pSize->ftSize = ftSize;
		pSize->strikeSize = strikeSize;
		m_sizes.push_back(pSize);

		m_pActiveSize = pSize;
		_calcMetrics(pSize);
		return pSize;
	}

	//____ _activate() _________________________________________________________

	void FreeTypeFont::_activate( SizeData * pSize )
	{
		if( pSize != m_pActiveSize )
		{
			FT_Activate_Size( pSize->ftSize );
			m_pActiveSize = pSize;
		}
	}

	//____ _calcMetrics() ______________________________________________________

	void FreeTypeFont::_calcMetrics( SizeData * pSize )
	{
		_activate(pSize);

		const FT_Size_Metrics& sm = m_ftFace->size->metrics;
		FontMetrics& m = pSize->metrics;

		m.ascend		= _fromStrike( int(sm.ascender), pSize );
		m.descend		= _fromStrike( -int(sm.descender), pSize );
		m.lineGap		= align( _fromStrike( int(sm.height - sm.ascender + sm.descender), pSize ) );
		m.maxAdvance	= align( _fromStrike( int(sm.max_advance), pSize ) );

		// Decorations from the font if it has them, else as FlowTextLayout placed them
		// before fonts had them.

		spx size = pSize->size;
		spx thickness = std::max( spx(64), align(size / 16) );

		m.underlineThickness		= thickness;
		m.underlinePos				= std::max( spx(64), align(size / 10) );
		m.strikethroughThickness	= thickness;
		m.strikethroughPos			= -align(size * 3 / 10 + thickness / 2);

		if( FT_IS_SCALABLE(m_ftFace) )
		{
			if( m_ftFace->underline_thickness > 0 )
			{
				spx ulThickness = std::max( spx(64), align(int(FT_MulFix(m_ftFace->underline_thickness, sm.y_scale))) );
				spx ulCenter = -int(FT_MulFix(m_ftFace->underline_position, sm.y_scale));

				m.underlineThickness = ulThickness;
				m.underlinePos = std::max( spx(64), align(ulCenter - ulThickness/2) );
			}

			auto pOS2 = static_cast<TT_OS2*>(FT_Get_Sfnt_Table( m_ftFace, FT_SFNT_OS2 ));
			if( pOS2 && pOS2->version != 0xFFFF && pOS2->yStrikeoutSize > 0 )
			{
				m.strikethroughThickness = std::max( spx(64), align(int(FT_MulFix(pOS2->yStrikeoutSize, sm.y_scale))) );
				m.strikethroughPos = -align(int(FT_MulFix(pOS2->yStrikeoutPosition, sm.y_scale)));
			}
		}

		GlyphId space = FT_Get_Char_Index( m_ftFace, ' ' );
		MyGlyph * pSpace = space != 0 ? _glyph(pSize, space) : nullptr;
		m.whitespaceAdvance = pSpace ? pSpace->advance : m.maxAdvance / 2;
	}

	//____ _glyph() ____________________________________________________________

	// The glyph with its advance, or null if it can't be loaded.

	FreeTypeFont::MyGlyph * FreeTypeFont::_glyph( SizeData * pSize, GlyphId glyph )
	{
		if( glyph >= GlyphId(m_ftFace->num_glyphs) )
			return nullptr;

		int page = glyph / c_glyphsPerPage;
		if( page >= int(pSize->pages.size()) )
			pSize->pages.resize( page + 1, nullptr );

		if( !pSize->pages[page] )
			pSize->pages[page] = new MyGlyph[c_glyphsPerPage];

		MyGlyph * pGlyph = &pSize->pages[page][glyph % c_glyphsPerPage];

		if( !pGlyph->bLoaded && !_loadGlyph( pSize, glyph, pGlyph ) )
			return nullptr;

		return pGlyph;
	}

	//____ _loadGlyph() ________________________________________________________

	bool FreeTypeFont::_loadGlyph( SizeData * pSize, GlyphId glyph, MyGlyph * pGlyph )
	{
		_activate(pSize);

		// Fonts with color glyphs have their advances from the metrics of the font, scaled to
		// the size, as their glyphs can be bitmaps of fixed sizes, scaled too. Other fonts
		// have them hinted, as the glyphs are rendered.

		if( FT_HAS_COLOR(m_ftFace) && m_ftFace->units_per_EM > 0 )
		{
			FT_Fixed units;
			if( FT_Get_Advance( m_ftFace, glyph, FT_LOAD_NO_SCALE, &units ) != 0 )
				return false;

			pGlyph->advance = align( spx( (int64_t(units) * pSize->size + m_ftFace->units_per_EM/2) / m_ftFace->units_per_EM ) );
		}
		else
		{
			if( FT_Load_Glyph( m_ftFace, glyph, m_renderFlags ) != 0 )
				return false;

			pGlyph->advance = align( _fromStrike( int(m_ftFace->glyph->advance.x), pSize ) );
		}

		pGlyph->bLoaded = true;
		return true;
	}

	//____ _renderBitmap() _______________________________________________________

	void FreeTypeFont::_renderBitmap( SizeData * pSize, GlyphId glyph, MyGlyph * pGlyph )
	{
		pGlyph->bRendered = true;
		pGlyph->pSurface = nullptr;

		bool bColorFont = FT_HAS_COLOR(m_ftFace);

		// Color glyphs in bitmaps of fixed sizes (CBDT, sbix) are taken from the size closest
		// above and scaled.

		if( bColorFont && m_ftFace->num_fixed_sizes > 0 )
		{
			// A glyph may lack a bitmap in some sizes, so the others are tried too:
			// larger ones first, from the closest.

			int nbStrikes = m_ftFace->num_fixed_sizes;
			int best = _bestStrike(pSize->size);

			std::vector<int> order;
			order.push_back(best);
			for( int i = 0 ; i < nbStrikes ; i++ )
				if( i != best )
					order.push_back(i);

			auto ppem = [this]( int strike ) { return spx(m_ftFace->available_sizes[strike].y_ppem); };
			spx size = pSize->size;
			std::sort( order.begin() + 1, order.end(), [&]( int a, int b )
			{
				bool aLarger = ppem(a) >= size, bLarger = ppem(b) >= size;
				if( aLarger != bLarger )
					return aLarger;
				return aLarger ? ppem(a) < ppem(b) : ppem(a) > ppem(b);
			});

			for( int strike : order )
			{
				FT_Size ftStrike = _strike(strike);
				if( !ftStrike )
					continue;

				FT_Activate_Size( ftStrike );
				m_pActiveSize = nullptr;

				if( FT_Load_Glyph( m_ftFace, glyph, FT_LOAD_COLOR | FT_LOAD_RENDER ) == 0 &&
					m_ftFace->glyph->bitmap.pixel_mode == FT_PIXEL_MODE_BGRA )
				{
					_storeColorBitmap( pGlyph, &m_ftFace->glyph->bitmap, m_ftFace->glyph->bitmap_left, m_ftFace->glyph->bitmap_top,
									   pSize->size, ppem(strike) );
					return;
				}
			}
		}

		// Outlines, and layered color glyphs (COLRv0), rendered at the size.

		_activate(pSize);

		int flags = FT_LOAD_RENDER | m_renderFlags | (bColorFont ? FT_LOAD_COLOR : 0);
		if( FT_Load_Glyph( m_ftFace, glyph, flags ) != 0 )
		{
			Base::throwError(ErrorLevel::Error, ErrorCode::Internal, "FreeType failed to load glyph for bitmap generation", this, &FreeTypeFont::TYPEINFO, __func__, __FILE__, __LINE__);
			return;
		}

		FT_Bitmap * pBitmap = &m_ftFace->glyph->bitmap;

		if( pBitmap->pixel_mode == FT_PIXEL_MODE_BGRA )
		{
			_storeColorBitmap( pGlyph, pBitmap, m_ftFace->glyph->bitmap_left, m_ftFace->glyph->bitmap_top, pSize->size, pSize->size );
			return;
		}

		int width = pBitmap->width;
		int height = pBitmap->rows;

		if( width == 0 || height == 0 )
			return;

		if( pBitmap->pixel_mode != FT_PIXEL_MODE_MONO && pBitmap->pixel_mode != FT_PIXEL_MODE_GRAY )
			return;

		// Get a cache slot

		Surface_p	pSurface;
		CoordI		ofs;
		std::tie(pSurface,ofs) = m_pCache->getCacheSlot( {width,height} );

		pGlyph->pSurface	= pSurface;
		pGlyph->rect		= RectSPX( ofs.x*64, ofs.y*64, width*64, height*64 );
		pGlyph->bearingX	= m_ftFace->glyph->bitmap_left*64;
		pGlyph->bearingY	= -m_ftFace->glyph->bitmap_top*64;
		pGlyph->bColor		= false;

		_copyBitmap( pBitmap, pGlyph );
	}

	//____ _storeColorBitmap() ___________________________________________________

	// Stores a BGRA bitmap of FreeType, scaled from strikeSize to size, in an ARGB_8 surface
	// of the cache.

	void FreeTypeFont::_storeColorBitmap( MyGlyph * pGlyph, FT_Bitmap * pBitmap, int left, int top, spx size, spx strikeSize )
	{
		int srcWidth = pBitmap->width;
		int srcHeight = pBitmap->rows;
		if( srcWidth == 0 || srcHeight == 0 || strikeSize <= 0 )
			return;

		auto scale = [size,strikeSize]( int64_t value ) { return int( (value * size + strikeSize/2) / strikeSize ); };

		int width = std::max( 1, scale(srcWidth) );
		int height = std::max( 1, scale(srcHeight) );

		Surface_p	pSurface;
		CoordI		ofs;
		std::tie(pSurface,ofs) = m_pCache->getCacheSlot( {width,height}, PixelFormat::ARGB_8 );

		pGlyph->pSurface	= pSurface;
		pGlyph->rect		= RectSPX( ofs.x*64, ofs.y*64, width*64, height*64 );
		pGlyph->bearingX	= scale(left)*64;
		pGlyph->bearingY	= -scale(top)*64;
		pGlyph->bColor		= true;

		auto pixbuf = pSurface->allocPixelBuffer( pGlyph->rect/64 );
		assert( pixbuf.format == PixelFormat::ARGB_8 );

		_scaleBGRA( pBitmap->buffer, srcWidth, srcHeight, pBitmap->pitch, pixbuf.pixels, width, height, pixbuf.pitch );

		pSurface->pullPixels(pixbuf);
		pSurface->freePixelBuffer(pixbuf);
	}

	//____ _scaleBGRA() __________________________________________________________

	// Scales premultiplied BGRA pixels by averaging the pixels each destination pixel covers,
	// and writes them with straight alpha, as surfaces have them. Bytes are in the order of
	// ARGB_8 in memory.

	void FreeTypeFont::_scaleBGRA( const uint8_t * pSrc, int srcWidth, int srcHeight, int srcPitch,
								   uint8_t * pDest, int destWidth, int destHeight, int destPitch )
	{
		for( int dy = 0 ; dy < destHeight ; dy++ )
		{
			int sy0 = dy * srcHeight / destHeight;
			int sy1 = std::max( sy0 + 1, (dy + 1) * srcHeight / destHeight );

			uint8_t * pOut = pDest + dy * destPitch;

			for( int dx = 0 ; dx < destWidth ; dx++ )
			{
				int sx0 = dx * srcWidth / destWidth;
				int sx1 = std::max( sx0 + 1, (dx + 1) * srcWidth / destWidth );

				uint32_t b = 0, g = 0, r = 0, a = 0;
				for( int sy = sy0 ; sy < sy1 ; sy++ )
				{
					const uint8_t * p = pSrc + sy * srcPitch + sx0 * 4;
					for( int sx = sx0 ; sx < sx1 ; sx++ )
					{
						b += p[0];
						g += p[1];
						r += p[2];
						a += p[3];
						p += 4;
					}
				}

				if( a == 0 )
				{
					pOut[0] = pOut[1] = pOut[2] = pOut[3] = 0;
				}
				else
				{
					uint32_t n = uint32_t( (sx1 - sx0) * (sy1 - sy0) );
					pOut[0] = uint8_t( std::min( 255u, (b * 255 + a/2) / a ) );
					pOut[1] = uint8_t( std::min( 255u, (g * 255 + a/2) / a ) );
					pOut[2] = uint8_t( std::min( 255u, (r * 255 + a/2) / a ) );
					pOut[3] = uint8_t( (a + n/2) / n );
				}
				pOut += 4;
			}
		}
	}

	//____ _bestStrike() _________________________________________________________

	// The bitmap size closest above size, or the largest.

	int FreeTypeFont::_bestStrike( spx size ) const
	{
		int best = -1;
		int largest = 0;

		for( int i = 0 ; i < m_ftFace->num_fixed_sizes ; i++ )
		{
			spx ppem = spx(m_ftFace->available_sizes[i].y_ppem);

			if( ppem >= size && (best < 0 || ppem < spx(m_ftFace->available_sizes[best].y_ppem)) )
				best = i;

			if( ppem > spx(m_ftFace->available_sizes[largest].y_ppem) )
				largest = i;
		}

		return best >= 0 ? best : largest;
	}

	//____ _strike() _____________________________________________________________

	FT_Size FreeTypeFont::_strike( int index )
	{
		if( int(m_strikes.size()) < m_ftFace->num_fixed_sizes )
			m_strikes.resize( m_ftFace->num_fixed_sizes, nullptr );

		if( !m_strikes[index] )
		{
			FT_Size ftSize;
			if( FT_New_Size( m_ftFace, &ftSize ) != 0 )
				return nullptr;

			FT_Activate_Size( ftSize );
			m_pActiveSize = nullptr;

			if( FT_Select_Size( m_ftFace, index ) != 0 )
			{
				FT_Done_Size( ftSize );
				return nullptr;
			}
			m_strikes[index] = ftSize;
		}

		return m_strikes[index];
	}

	//____ _copyBitmap() ____________________________________________________________

	void FreeTypeFont::_copyBitmap( FT_Bitmap * pFTBitmap, MyGlyph * pGlyph )
	{
		Surface_p pSurf = pGlyph->pSurface;

		auto pixbuf = pSurf->allocPixelBuffer(pGlyph->rect/64);

		assert( pSurf->pixelFormat() == PixelFormat::Alpha_8);

		switch( pFTBitmap->pixel_mode )
		{
			case (FT_PIXEL_MODE_MONO):
				_copyA1ToA8( pFTBitmap->buffer, pFTBitmap->width, pFTBitmap->rows, pFTBitmap->pitch, pixbuf.pixels, pixbuf.pitch );
				break;
			case (FT_PIXEL_MODE_GRAY):
				_copyA8ToA8( pFTBitmap->buffer, pFTBitmap->width, pFTBitmap->rows, pFTBitmap->pitch, pixbuf.pixels, pixbuf.pitch );
				break;
			default:
				assert( false );
		}

		pSurf->pullPixels(pixbuf);
		pSurf->freePixelBuffer(pixbuf);
	}


	//____ _copyA8ToA8() _____________________________________________________

	void FreeTypeFont::_copyA8ToA8( const uint8_t * pSrc, int src_width, int src_height, int src_pitch,
										uint8_t * pDest, int dest_pitch )
	{
		for( int y = 0 ; y < src_height ; y++ )
		{
			for( int x = 0 ; x < src_width ; x++ )
				pDest[x] = pSrc[x];

			pSrc  += src_pitch;
			pDest += dest_pitch;
		}

	}

	//____ _copyA1ToA8() _____________________________________________________

	void FreeTypeFont::_copyA1ToA8( const uint8_t * pSrc, int src_width, int src_height, int src_pitch,
										uint8_t * pDest, int dest_pitch )
	{
		uint8_t lookup[2] = { 0, 255 };

		for( int y = 0 ; y < src_height ; y++ )
		{
			for( int x = 0 ; x < src_width ; x++ )
				pDest[x] = lookup[(((pSrc[x>>3])<<(x&7))&0xFF)>>7];
		
			pSrc  += src_pitch;
			pDest += dest_pitch;
		}
	}

	//____ _forEachCachedGlyph() _________________________________________________

	template<typename Func>
	void FreeTypeFont::_forEachCachedGlyph( Func func )
	{
		for( auto pSize : m_sizes )
		{
			for( auto pPage : pSize->pages )
			{
				if( pPage )
				{
					for( int i = 0 ; i < c_glyphsPerPage ; i++ )
						func(pPage[i]);
				}
			}
		}
	}

	//____ _cacheCleared() _____________________________________________

	void FreeTypeFont::_cacheCleared()
	{
		_forEachCachedGlyph( [](MyGlyph& glyph) { glyph.bitmapLost(); } );
	}

	//____ _cacheSurfaceAdded() __________________________________________________

	void FreeTypeFont::_cacheSurfaceAdded(Surface* pSurface)
	{
		// Do nothing.
	}

	//____ _cacheSurfacesRemoved() _____________________________________________

	void FreeTypeFont::_cacheSurfacesRemoved( int nRemovedSurfaces, Surface * pRemovedSurfaces[] )
	{
		_forEachCachedGlyph( [nRemovedSurfaces,pRemovedSurfaces](MyGlyph& glyph)
		{
			Surface* pGlyphSurf = glyph.pSurface;
			if (pGlyphSurf)
			{
				for (int i = 0; i < nRemovedSurfaces; i++)
				{
					if (pGlyphSurf == pRemovedSurfaces[i])
					{
						glyph.bitmapLost();
						break;
					}
				}
			}
		});
	}

} // namespace wax
