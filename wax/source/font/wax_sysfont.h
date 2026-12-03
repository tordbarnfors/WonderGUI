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
#ifndef	WAX_SYSFONT_DOT_H
#define	WAX_SYSFONT_DOT_H
#pragma once

#include <wax_geo.h>
#include <wax_font.h>
#include <wax_surfacefactory.h>

namespace wax
{

	class SysFont;
	typedef	StrongPtr<SysFont>	SysFont_p;
	typedef	WeakPtr<SysFont>	SysFont_wp;

	//____ SysFont _____________________________________________________________

	class SysFont : public Font
	{
	public:
		//.____ Creation __________________________________________

		static SysFont_p	create( SurfaceFactory * pFactory, Font * pBackupFont = nullptr );

		//.____ Identification __________________________________________

		const TypeInfo& typeInfo(void) const override;
		const static TypeInfo	TYPEINFO;

		//.____ Metrics ______________________________________________________

		FontMetrics		metrics( spx size ) override;

		//.____ Glyphs ________________________________________________________

		GlyphId			glyphId( char32_t character ) override;
		spx				advance( GlyphId glyph, spx size ) override;
		spx				kerning( GlyphId left, GlyphId right, spx size ) override;
		bool			glyphBitmap( GlyphId glyph, spx size, GlyphBitmap& bitmap ) override;

		//.____ Misc ___________________________________________________________

		inline int		nbGlyphs() override { return 32*3; }
		inline bool		isMonospace() override { return true; }
		inline bool		isMonochrome() override { return true; }

	protected:
		SysFont(SurfaceFactory * pFactory, Font * pBackupFont);
		~SysFont();

		Surface_p		m_pSurface;
	};



} // namespace wax
#endif // WAX_SYSFONT_DOT_H
