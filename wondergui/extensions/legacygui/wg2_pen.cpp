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
#include <wg2_pen.h>
#include <wg2_text.h>
#include <wax_font.h>
#include <wg2_cursorinstance.h>
#include <wg2_gfxanim.h>
#include <wg2_blockset.h>
#include <wg2_base.h>

WgPen::WgPen()
{
	_init();
}

WgPen::WgPen( wg::GfxDevice * pDevice, const WgCoord& origo )
{
	_init();

	m_pDevice	= pDevice;
	m_origo		= origo;
	m_pos		= origo;
}

//____ WgGetGlyph() __________________________________________________________

void WgGetGlyph( wg::Font * pFont, wg::spx size, Uint32 chr, WgGlyph& glyph, bool bWithBitmap )
{
	glyph = WgGlyph();

	// From the font or one of its backup fonts. The font knows which, and gives no kerning
	// between glyphs of different fonts.

	wg::GlyphId id = pFont->nominalGlyph( chr );
	if( id == 0 )
		return;

	wg::Font * pGlyphFont = pFont;

	glyph.fontRef = pGlyphFont;
	glyph.id = id;
	glyph.advance = pGlyphFont->advance( id, size );

	if( bWithBitmap )
	{
		wg::GlyphBitmap bitmap;
		if( pGlyphFont->glyphBitmap( id, size, bitmap ) )
		{
			glyph.pSurface = bitmap.pSurface;
			glyph.rect = bitmap.rect;
			glyph.bearingX = bitmap.bearingX;
			glyph.bearingY = bitmap.bearingY;
		}
	}
}

//____ _init() _________________________________________________________________

void WgPen::_init()
{
	m_pDevice = 0;

	m_pFont = 0;

	m_size = 0;
	m_wantedSize = 0;

	m_glyph = m_dummyGlyph;
	m_prevGlyph = m_dummyGlyph;
	m_color = 0xFFFFFFFF;

	m_bShowSpace = false;
	m_bShowCRLF = false;

	m_tabWidth = 80;

	m_scale = WG_SCALE_BASE;
}


//____ SetScale() ______________________________________________________________

void WgPen::SetScale( int scale )
{
	m_scale = scale;
	_onAttrChanged();
}


//____ _onAttrChanged() __________________________________________________________

void WgPen::_onAttrChanged()
{
	if( !m_pFont )
	{
		return;
	}

	m_size = m_wantedSize;
}

//____ SetAttributes() ________________________________________________________

bool WgPen::SetAttributes( const wg::TextAttr& attr )
{
	if( attr.size < 0 && attr.size > WG_MAX_FONTSIZE )
		return false;

	if( attr.pFont != m_pFont || attr.size != m_wantedSize )
		m_prevGlyph = m_dummyGlyph;                           // Can't do kerning with character of different font or size.

	m_pFont			= attr.pFont;
	m_wantedSize	= attr.size;
	m_color			= attr.color;
	_onAttrChanged();
	return true;
}

//____ SetSize() ______________________________________________________________

bool WgPen::SetSize( int size )
{
	if( size < 0 && size > WG_MAX_FONTSIZE )
		return false;

	if( size != m_wantedSize )
	{
		m_prevGlyph = m_dummyGlyph;                           // Can't do kerning with character of different font or size.
		m_wantedSize = size;
		_onAttrChanged();
	}
	return true;
}

//____ SetFont() ______________________________________________________________

void WgPen::SetFont( wg::Font * pFont )
{
	if( pFont != m_pFont )
	{
		m_prevGlyph = m_dummyGlyph;                           // Can't do kerning with character of different font or size.
		m_pFont = pFont;
		_onAttrChanged();
	}
}

//____ SetColor() _____________________________________________________________

void WgPen::SetColor( WgColor color )
{
	m_color = color;
//	_onAttrChanged();
}


//____ SetChar() _____________________________________________________________

bool WgPen::SetChar( Uint32 chr )
{
	m_prevGlyph = m_glyph;

	// Special handling of some characters

	if( chr <= 32 )
	{
		if( chr == ' ' && !m_bShowSpace )
		{
			m_glyph = m_dummyGlyph;
			if(m_pFont)
                m_glyph.advance = m_pFont->metrics(m_size).whitespaceAdvance;
			return false;
		}

		if( chr == '\n' && !m_bShowCRLF )
		{
			m_glyph = m_dummyGlyph;
			return false;
		}

		if( chr == 0 )
		{
			m_glyph = m_dummyGlyph;
			return false;
		}

		if( chr == '\t' )
		{
			int newPos = m_origo.x + ((m_pos.x - m_origo.x + m_tabWidth) / m_tabWidth) * m_tabWidth;
			m_glyph = m_dummyGlyph;
			m_glyph.advance = (newPos - m_pos.x)*64;
			return false;
		}
	}

	if( chr == int(WgExtChar::BreakPermitted) || chr == int(WgExtChar::HyphenBreakPermitted) )
	{
		m_glyph = m_dummyGlyph;
		return false;
	}

	// Get the glyph from our Glyphset.

	if( !m_pFont )
	{
		m_glyph = m_dummyGlyph;
		return false;
	}

	// First we try to get the glyph from our Glyphset.

	WgGlyph glyph;
	
	WgGetGlyph( m_pFont, m_size, chr, glyph, true );
	if( !glyph.pSurface )
	{
		// The glyph doesn't exist in this font, try to get the unicode
		// WHITE_BOX as a replacement glyph.

		WgGetGlyph( m_pFont, m_size, 0xFFFD, glyph, true );
		if( !glyph.pSurface )
		{
			// We don't have the white box, try with the most suitable
			// common ascii character instead...

			WgGetGlyph( m_pFont, m_size, '*', glyph, true );
			if( !glyph.pSurface )
			{
				// Total failure, nothing to render...

				m_glyph = m_dummyGlyph;
				return false;
			}
		}
	}

	m_glyph = glyph;
	return true;
}

//____ BlitChar() _____________________________________________________________

void WgPen::BlitChar() const
{
	if( m_glyph.pSurface )
	{
        int x = m_pos.x + m_glyph.bearingX/64;
        int y = m_pos.y + m_glyph.bearingY/64;

		m_pDevice->setBlitSource(m_glyph.pSurface);            //TODO: Optimize!!!!

		m_pDevice->blit( wg::CoordSPX(x*64,y*64), m_glyph.rect);
	}
}

//____ BlitCursor() ___________________________________________________________

bool WgPen::BlitCursor( const WgCursorInstance& instance ) const
{
	WgCursor * pCursor = _getCursor(instance.m_pText);
	if( pCursor == 0 )
		return false;

	WgCursor::Mode mode = instance.cursorMode();

	WgGfxAnim * pAnim	= pCursor->Anim( mode );
	if( pAnim == 0 )
		return false;

	WgBlock	block =	pAnim->GetBlock( instance.time(), 0 );

	WgSize	size = block.Size();
	WgCoord  bearing = pCursor->Bearing( mode );

	float	scaleValue = (pCursor->SizeRatio(mode)*GetLineHeight())/ size.h;

	if( block.IsScaled() )
	{
		size		*= scaleValue;
		bearing		*= scaleValue;
		size.w += 1;				// So that scaled size won't be limited by width truncation.
	}
	else if( !block.IsFixedSize() )
	{
		size.h		= (int) (size.h * scaleValue);
		bearing.y	= (int) (bearing.y * scaleValue);
	}

	// Set tintcolor/blendmode. Save original modes so we can restore them.

	WgColor		tintColor;
	WgBlendMode blendMode;
	switch( pCursor->GetBlitMode() )
	{
		case WgCursor::NORMAL:
			break;
		case WgCursor::TINTED:
			tintColor = m_pDevice->tintColor();
			m_pDevice->setTintColor( tintColor * instance.text()->getColor() );
			break;
		case WgCursor::INVERT_BG:
			blendMode = m_pDevice->blendMode();
			m_pDevice->setBlendMode(WgBlendMode::Invert);
			break;
	}

	//

	WgGfxDevice::BlitBlock(m_pDevice, block, WgRect(m_pos + bearing, size), 4096);

	// Restore tintcolor/blendmode.

	switch( pCursor->GetBlitMode() )
	{
		case WgCursor::NORMAL:
			break;
		case WgCursor::TINTED:
			m_pDevice->setTintColor( tintColor );
			break;
		case WgCursor::INVERT_BG:
			m_pDevice->setBlendMode( blendMode );
			break;
	}

	return true;
}



//____ AdvancePosCursor() _____________________________________________________

void WgPen::AdvancePosCursor( const WgCursorInstance& instance )
{
	WgCursor * pCursor = _getCursor( instance.m_pText );
	if( pCursor == 0 )
		return;

	WgCursor::Mode mode = instance.cursorMode();

	WgGfxAnim * pAnim	= pCursor->Anim( mode );
	if( !pAnim )
		return;

	int advance = pCursor->Advance(mode);

	if( pAnim->BlockFlags() & WG2_SCALE_CENTER )
	{
		float	scaleValue = (pCursor->SizeRatio(mode) * GetLineSpacing())/pAnim->Size(WG_SCALE_BASE).h;
		advance = (int) (advance * scaleValue);
	}

	m_pos.x += advance;
}

//____ _getCursor() _____________________________________________________

WgCursor * WgPen::_getCursor(const WgText * pText) const
{
	WgCursor * p = pText->getCursorStyle();
	if(p)
		return p;
	return WgBase::GetDefaultCursor();
}

