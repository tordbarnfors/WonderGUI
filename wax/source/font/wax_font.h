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
#ifndef	WAX_FONT_DOT_H
#define	WAX_FONT_DOT_H
#pragma once

#include <wax_geo.h>
#include <wax_pointers.h>
#include <wax_surface.h>
#include <wax_surfacefactory.h>

#include <string_view>

namespace wax
{

	class	Font;
	typedef	StrongPtr<Font>		Font_p;
	typedef	WeakPtr<Font>		Font_wp;

	//____ GlyphId ____________________________________________________________

	typedef uint32_t	GlyphId;			///< Index of a glyph in its font. 0 is the glyph of missing characters, which may draw nothing.

	//____ FontMetrics ________________________________________________________

	/**
		Measures of a font at one size, in spx.

		Positions are relative to the baseline, positive downwards.
	*/

	struct FontMetrics
	{
		spx		ascend = 0;					///< Height above the baseline that the glyphs reach (positive).
		spx		descend = 0;				///< Depth below the baseline that the glyphs reach (positive).
		spx		lineGap = 0;				///< Space between the descend of a line and the ascend of the next.
		spx		maxAdvance = 0;				///< Largest advance of a glyph.
		spx		strikethroughPos = 0;		///< Top of a line through the text (negative, above the baseline).
		spx		strikethroughThickness = 0;
		spx		underlinePos = 0;			///< Top of an underline (positive, below the baseline).
		spx		underlineThickness = 0;
		spx		whitespaceAdvance = 0;		///< Advance of a space.
	};

	//____ GlyphBitmap ________________________________________________________

	/**
		Where the pixels of a glyph are and how to place them.

		Glyphs of most fonts are in Alpha_8 surfaces and are drawn in the color of the
		text. A glyph with bColor set has colors of its own, like an emoji, and is
		drawn with only the alpha of the color of the text.
	*/

	struct GlyphBitmap
	{
		bool		bColor = false;			///< Glyph has colors of its own.
		spx			bearingX = 0;			///< Offset from the pen position to the left edge of the glyph.
		spx			bearingY = 0;			///< Offset from the baseline to the top edge of the glyph (negative above it).
		Surface_p	pSurface;				///< Surface with the glyph, null if it draws nothing.
		RectSPX		rect;					///< Area of the surface with the glyph.
	};

	//____ FontFeature ________________________________________________________

	/**
		An OpenType feature of a font, like tabular numbers or ligatures, and its value:
		0 turns it off, 1 on, and higher values pick one of the alternatives of features
		with more than one. The tag is the four letters of the feature, made with fontTag().
	*/

	struct FontFeature
	{
		uint32_t	tag = 0;
		int			value = 1;
	};

	/// @brief Tag of an OpenType feature, script or axis from its four letters, like fontTag("tnum").

	constexpr uint32_t fontTag( const char (&tag)[5] )
	{
		return uint32_t(uint8_t(tag[0])) << 24 | uint32_t(uint8_t(tag[1])) << 16 | uint32_t(uint8_t(tag[2])) << 8 | uint32_t(uint8_t(tag[3]));
	}

	//____ FontVariation ______________________________________________________

	/**
		The setting of an axis of a variable font, like weight or width, in the units of
		the axis: { fontTag("wght"), 600 } for semibold.
	*/

	struct FontVariation
	{
		uint32_t	axis = 0;
		float		value = 0.f;
	};

	//____ ShapeSpec __________________________________________________________

	/**
		A run of text to shape, see Font::shape().

		The whole paragraph is given as text, so that shaping can look at the
		characters around the run, as Arabic does to choose the form of a letter.
		Only the characters from begin to end are shaped.
	*/

	struct ShapeSpec
	{
		int					begin = 0;			///< Byte offset of the first character to shape.
		bool				bRightToLeft = false;
		int					end = 0;			///< Byte offset following the last character to shape.
		const char *		language = nullptr;	///< BCP 47 tag, like "sr" or "ar-EG", or null if not known.
		int					nbFeatures = 0;
		const FontFeature *	pFeatures = nullptr;	///< Features to turn on or off, on top of those the font uses by default.
		uint32_t			script = 0;			///< ISO 15924 tag in big endian, like ('A'<<24 | 'r'<<16 | 'a'<<8 | 'b'), or 0 to have it guessed.
		spx					size = 0;			///< Size of the font.
		std::string_view	text;				///< UTF-8 text of the whole paragraph.
	};

	//____ ShapedGlyph ________________________________________________________

	/**
		A glyph positioned by shaping.

		Characters that are shaped together into one or more glyphs, like a letter
		with its marks or a ligature, form a cluster. All glyphs of a cluster have
		the byte offset of the first character of the cluster.
	*/

	struct ShapedGlyph
	{
		GlyphId		id = 0;
		int			cluster = 0;			///< Byte offset in the text of the first character of the cluster.
		spx			advance = 0;			///< Distance to move the pen after the glyph, kerning included.
		spx			offsetX = 0;			///< Offset of the glyph from the pen position.
		spx			offsetY = 0;			///< Offset of the glyph from the baseline, positive downwards.
	};

	//____ ShapeCursor ______________________________________________________
	/**
		Where Font::shape() goes on in its next call. Starts at the
		beginning when default constructed. Only valid for the same ShapeSpec, with
		its text unchanged, and the same font.
	*/

	struct ShapeCursor
	{
		int			segmentBegin = -1;		///< Characters of the font being delivered, -1 before the first call.
		int			segmentEnd = -1;
		Font *		pFont = nullptr;		///< Font of those characters, null for characters no font has.
		Font *		pPrevFont = nullptr;	///< Font of the last character before them that has one.
		int			glyphsDone = 0;			///< Glyphs of those characters delivered so far.
		int			segmentGlyphs = -1;		///< Glyphs of those characters, -1 if not known yet.
	};

	//____ GlyphChunk _________________________________________________________
	/**
		Glyphs of one font that Font::shape() wrote to the buffer of the caller.

		The glyphs of the characters from begin to end can come in more than one chunk
		if they don't fit in the buffer.
	*/

	struct GlyphChunk
	{
		Font *		pFont = nullptr;		///< The font of the glyphs, the shaped font or one of its backup fonts.
		int			begin = 0;				///< Byte offsets in ShapeSpec::text of the characters shaped with pFont.
		int			end = 0;
		int			nbGlyphs = 0;			///< Glyphs written to the buffer.
	};

	//____ Font _____________________________________________________________
	/**
	 * @class Font
	 * @file wax_font.h
	 * @brief Base class for various types of fonts.
	 *
	 * A font gives metrics, glyphs and their bitmaps at any size. Sizes are in spx
	 * and given in each call, so a font can be shared freely and has no state of
	 * its own apart from caches.
	 *
	 * Glyphs are found by their GlyphId. glyphId() gives the glyph of a character,
	 * but text is meant to go through shape(), which also gives the glyphs that
	 * have no character of their own: ligatures, the forms of Arabic letters and
	 * emoji sequences. Fonts that don't shape, like BitmapFont, map characters to
	 * glyphs one to one and add kerning.
	 *
	 * A font can have a backup font, which has a backup font of its own and so on.
	 * shape() and fontFor() look for glyphs in the backup fonts when
	 * the font itself has none for a character. The other methods only look in
	 * the font itself.
	 *
	 * Shaping writes glyphs to a buffer of the caller and allocates nothing. What
	 * doesn't fit is had in more calls, so a buffer on the stack does for any text:
	 *
	 *		ShapedGlyph	glyphs[64];
	 *		ShapeCursor	cursor;
	 *		GlyphChunk	chunk;
	 *		while( pFont->shape( spec, cursor, glyphs, 64, chunk ) )
	 *			...draw chunk.nbGlyphs glyphs with chunk.pFont, left to right...
	 *
	 * The glyphs come in display order, left to right, also for right-to-left text.
	 * They come in whole clusters, unless a single cluster has more glyphs than fit.
	 */

	class Font : public Object
	{
	public:
		//.____ Identification __________________________________________

		const TypeInfo&		typeInfo(void) const override;
		const static TypeInfo	TYPEINFO;

		//.____ Metrics ______________________________________________________

		virtual FontMetrics		metrics( spx size ) = 0;

		//.____ Glyphs ________________________________________________________

		virtual GlyphId			glyphId( char32_t character ) = 0;			///< @brief Glyph of a character, 0 if the font has none.
		virtual spx				advance( GlyphId glyph, spx size ) = 0;
		virtual spx				kerning( GlyphId left, GlyphId right, spx size ) = 0;
		virtual bool			glyphBitmap( GlyphId glyph, spx size, GlyphBitmap& bitmap ) = 0;	///< @brief False if the glyph draws nothing.

		Surface_p				glyphAsSurface( GlyphId glyph, spx size, const Surface::Blueprint& blueprint = Surface::Blueprint(), SurfaceFactory * pFactory = nullptr );

		//.____ Shaping _______________________________________________________

		// Shapes with this font and its backup fonts. Writes the next glyphs of one font that fit
		// in maxGlyphs to pGlyphs and tells which in chunk. Returns false when all are written.

		bool					shape( const ShapeSpec& spec, ShapeCursor& cursor, ShapedGlyph * pGlyphs, int maxGlyphs, GlyphChunk& chunk );

		Font *					fontFor( char32_t character, GlyphId& glyph );	///< @brief First of the font and its backup fonts with a glyph for character, or null.

		//.____ Misc ___________________________________________________________

		virtual int				nbGlyphs() = 0;					///< @brief Number of glyphs in the font.
		virtual bool			isMonospace() = 0;				///< @brief Check if font is monospaced.
		virtual bool			isMonochrome();					///< @brief Check if font is monochrome or multi-colored.

		inline Font_p			backupFont() const { return m_pBackupFont; }	///< @brief Font used when a glyph can't be found in this font.

		static const char32_t	c_missingGlyphChar = 0x25A1;	///< WHITE SQUARE, shown for characters that no font has.

	protected:
		friend class FontShaping;

		Font( Font * pBackupFont ) : m_pBackupFont(pBackupFont) {}
		virtual ~Font() {}

		// What a font of its own implements for shape(). Shapes the characters from spec.begin to
		// spec.end with this font only, glyph 0 for those it has none for, and writes the glyphs from
		// number firstGlyph on, as many whole clusters as fit in maxGlyphs, or part of a cluster if
		// not even one fits. Returns the number written and sets totalGlyphs to the number of all.
		// A call with firstGlyph above 0 goes on from the previous one, which the font may have
		// kept, so the text has not changed. The default maps characters to glyphs one to one.

		virtual int		_shapeGlyphs( const ShapeSpec& spec, int firstGlyph, ShapedGlyph * pGlyphs, int maxGlyphs, int& totalGlyphs );

		Font *			_clusterFont( std::string_view text, int begin, int end, Font * pPrevFont );
		int				_segmentEnd( const ShapeSpec& spec, int begin, int limit, Font * pPrevFont, Font *& pFont );
		Font *			_missingGlyph( GlyphId& glyph );

		Font_p			m_pBackupFont;
	};

	//____ FontShaping ________________________________________________________
	/**
		Reaches the shaping of a font without its backup fonts, for code that passes it on,
		like the plugin interface, whose plugins do the fallback on their side. Not for
		applications, which use Font::shape().
	*/

	class FontShaping
	{
	public:
		static int	shapeGlyphs( Font * pFont, const ShapeSpec& spec, int firstGlyph, ShapedGlyph * pGlyphs, int maxGlyphs, int& totalGlyphs )
		{
			return pFont->_shapeGlyphs( spec, firstGlyph, pGlyphs, maxGlyphs, totalGlyphs );
		}
	};

} // namespace wax
#endif // WAX_FONT_DOT_H
