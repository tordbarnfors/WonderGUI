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
#include <vector>

namespace wax
{

	class	Font;
	typedef	StrongPtr<Font>		Font_p;
	typedef	WeakPtr<Font>		Font_wp;

	//____ GlyphId ____________________________________________________________

	/**
		A glyph of a font or of one of its backup fonts. The low 24 bits are the glyph in its
		own font, the high 8 bits which font: 0 for the font itself, 1 for the first of its
		backup fonts, 2 for the second and so on. A glyph only means something to the font
		that gave it, and the calls of that font find the backup font themselves.

		0 is the missing glyph, which may draw nothing, of whichever font.
	*/

	typedef uint32_t	GlyphId;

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
		Where Font::shape() goes on in its next call. Starts at the beginning when
		default constructed. Only valid for the same ShapeSpec, with its text unchanged,
		and the same font.
	*/

	struct ShapeCursor
	{
		int			segmentBegin = -1;		///< Characters of one font being shaped, -1 before the first call.
		int			segmentEnd = -1;
		Font *		pFont = nullptr;		///< Font of those characters, null for characters no font has.
		Font *		pPrevFont = nullptr;	///< Font of the last character before them that has one.
		int			glyphsDone = 0;			///< Glyphs of those characters written so far.
		int			segmentGlyphs = -1;		///< Glyphs of those characters, -1 if not known yet.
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
	 * A font can have backup fonts, a list given when it is created, of up to 16. Glyphs
	 * of the backup fonts are the glyphs of the font too, with the backup font told in
	 * their GlyphId, so text is shaped and drawn with the one font: shape() takes each
	 * character from the first of the font and its backup fonts that has it, and
	 * advance(), kerning() and glyphBitmap() ask the font the glyph is from.
	 * lineMetrics() makes room for the glyphs of all of them. The backup fonts of a
	 * backup font are not used: a font has the backup fonts it lists.
	 *
	 * Text goes through shape(), which also gives the glyphs that have no character
	 * of their own: ligatures, the forms of Arabic letters and emoji sequences. Fonts
	 * that don't shape, like BitmapFont, map characters to glyphs one to one and add
	 * kerning. nominalGlyph() gives the glyph the character map of a font gives a single
	 * character, which is what it covers, not always what text shows.
	 *
	 * Shaping writes glyphs to a buffer of the caller and allocates nothing. What
	 * doesn't fit is had in more calls, so a buffer on the stack does for any text:
	 *
	 *		ShapedGlyph	glyphs[64];
	 *		ShapeCursor	cursor;
	 *		int			nbGlyphs;
	 *		while( (nbGlyphs = pFont->shape( spec, cursor, glyphs, 64 )) > 0 )
	 *			...draw nbGlyphs glyphs with pFont, left to right...
	 *
	 * The glyphs come in display order, left to right, also for right-to-left text.
	 * They come in whole clusters, unless a single cluster has more glyphs than fit.
	 *
	 * A font of its own implements metrics() and the protected calls for its own
	 * glyphs: _nominalGlyph(), _advance(), _kerning(), _glyphBitmap() and, if it
	 * shapes, _shapeGlyphs(). Its glyphs must be below 2^24.
	 */

	class Font : public Object
	{
	public:
		//.____ Identification __________________________________________

		const TypeInfo&		typeInfo(void) const override;
		const static TypeInfo	TYPEINFO;

		//.____ Metrics ______________________________________________________

		virtual FontMetrics		metrics( spx size ) = 0;			///< @brief Measures of this font itself, its underline among them.
		FontMetrics				lineMetrics( spx size );			///< @brief Measures for lines: the largest ascend and descend of this font and its backup fonts.

		//.____ Glyphs ________________________________________________________

		GlyphId					nominalGlyph( char32_t character );	///< @brief The glyph the character maps of the font and its backup fonts give a character, 0 if none.
		spx						advance( GlyphId glyph, spx size );
		spx						kerning( GlyphId left, GlyphId right, spx size );		///< @brief 0 between glyphs of different fonts.
		bool					glyphBitmap( GlyphId glyph, spx size, GlyphBitmap& bitmap );	///< @brief False if the glyph draws nothing.

		Font *					glyphFont( GlyphId glyph );			///< @brief The font a glyph is from, this or one of its backup fonts.

		Surface_p				glyphAsSurface( GlyphId glyph, spx size, const Surface::Blueprint& blueprint = Surface::Blueprint(), SurfaceFactory * pFactory = nullptr );

		//.____ Shaping _______________________________________________________

		// Shapes with this font and its backup fonts. Writes the next glyphs that fit in maxGlyphs
		// to pGlyphs and returns how many, 0 when all are written.

		int						shape( const ShapeSpec& spec, ShapeCursor& cursor, ShapedGlyph * pGlyphs, int maxGlyphs );

		//.____ Misc ___________________________________________________________

		virtual int				nbGlyphs() = 0;					///< @brief Number of glyphs in the font.
		virtual bool			isMonospace() = 0;				///< @brief Check if font is monospaced.
		virtual bool			isMonochrome();					///< @brief Check if font is monochrome or multi-colored.

		inline int				nbBackupFonts() const { return m_nbBackupFonts; }
		inline Font_p			backupFont( int index ) const { return index >= 0 && index < m_nbBackupFonts ? m_backupFonts[index] : nullptr; }	///< @brief A font for characters this font has no glyphs for, tried in order.

		static const char32_t	c_missingGlyphChar = 0x25A1;	///< WHITE SQUARE, shown for characters that no font has.
		static const int		c_maxBackupFonts = 16;

	protected:
		friend class FontInternals;

		Font( const std::vector<Font_p>& backupFonts );
		virtual ~Font() {}

		static GlyphId	_ownGlyph( GlyphId glyph ) { return glyph & 0x00FFFFFF; }
		static int		_fontIndex( GlyphId glyph ) { return int(glyph >> 24); }
		Font *			_font( int index ) { return index == 0 ? this : index <= m_nbBackupFonts ? m_backupFonts[index-1].rawPtr() : nullptr; }

		// What a font of its own implements, for its own glyphs only, below 2^24.

		virtual GlyphId	_nominalGlyph( char32_t character ) = 0;	// 0 if the font has none.
		virtual spx		_advance( GlyphId glyph, spx size ) = 0;
		virtual spx		_kerning( GlyphId left, GlyphId right, spx size ) = 0;
		virtual bool	_glyphBitmap( GlyphId glyph, spx size, GlyphBitmap& bitmap ) = 0;

		// Shapes the characters from spec.begin to spec.end with this font only, glyph 0 for those it
		// has none for, and writes the glyphs from number firstGlyph on, as many whole clusters as fit
		// in maxGlyphs, or part of one if none fits and bSplitCluster is set. Returns the number
		// written and sets totalGlyphs to the number of all. A call with firstGlyph above 0 goes on
		// from the previous one, which the font may have kept, so the text has not changed. The
		// default maps characters to glyphs one to one.

		virtual int		_shapeGlyphs( const ShapeSpec& spec, int firstGlyph, ShapedGlyph * pGlyphs, int maxGlyphs, bool bSplitCluster, int& totalGlyphs );

		Font *			_clusterFont( std::string_view text, int begin, int end, Font * pPrevFont );
		int				_segmentEnd( const ShapeSpec& spec, int begin, int limit, Font * pPrevFont, Font *& pFont );
		int				_backupIndex( Font * pFont );

		Font_p			m_backupFonts[c_maxBackupFonts];
		int				m_nbBackupFonts = 0;
	};

	//____ FontInternals ______________________________________________________
	/**
		Reaches a font without its backup fonts, for code that passes it on, like the
		plugin interface, whose plugins do the fallback on their side. Not for
		applications, which use the calls of Font.
	*/

	class FontInternals
	{
	public:
		static GlyphId	nominalGlyph( Font * pFont, char32_t character ) { return pFont->_nominalGlyph(character); }

		static int		shapeGlyphs( Font * pFont, const ShapeSpec& spec, int firstGlyph, ShapedGlyph * pGlyphs, int maxGlyphs, bool bSplitCluster, int& totalGlyphs )
		{
			return pFont->_shapeGlyphs( spec, firstGlyph, pGlyphs, maxGlyphs, bSplitCluster, totalGlyphs );
		}
	};

} // namespace wax
#endif // WAX_FONT_DOT_H
