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
#ifndef WG_TEXTSTYLE_DOT_H
#define WG_TEXTSTYLE_DOT_H
#pragma once

#include <vector>
#include <string>

#include <wax_pointers.h>
#include <wax_color.h>
#include <wg_util.h>
#include <wax_font.h>
#include <wg_textlink.h>
#include <wg_state.h>

class WgBase;					// Legacy GUI also uses modern TextStyle.

namespace wg
{

	class TextStyle;
	typedef	StrongPtr<TextStyle>	TextStyle_p;
	typedef	WeakPtr<TextStyle>		TextStyle_wp;

	struct TextAttr
	{
		public:

			//.____ Properties ___________________________________________________________

			Font_p			pFont;
			spx				size = 0;
			Color			color;
			BlendMode		blendMode = BlendMode::Blend;
			Color			backColor;
			BlendMode		backBlendMode = BlendMode::Blend;
			TextDecoration	decoration = TextDecoration::None;
			TextLink_p		pLink;
			const static int c_maxFeatures = 8;

			int				nbFeatures = 0;
			FontFeature		features[c_maxFeatures];		// OpenType features, on top of those the font uses by default.
			std::string		language;						// BCP 47 tag, like "sr" or "ja", empty if not set.


			// TODO: Add flags for showing linespace, tab, CR, NBSP and both BREAK PERMITTED CHARACTERS.
	};


	//TODO: Add support for subscript and superscript font-modifiers.
	//TODO: Add support for extra spacing between characters.

	class TextStyle : public Object
	{
		friend class Char;
		friend class CharBuffer;
		friend class TextTool;
		friend class Base;
		friend class ::WgBase;
		friend class TextStyleManager;
		 
	public:

		//____ Blueprint ______________________________________________________

		struct StateData
		{
			Color			backColor = Color::Undefined;
			Color			color = Color::Undefined;
			TextDecoration	decoration = TextDecoration::Undefined;
			pts				size = -1;
		};

		struct StateBP
		{
			StateBP() {}
			StateBP( State state, StateData data ) : state(state), data(data) {}
			StateBP( State state, Color color ) : state(state) { data.color = color; }
			StateBP( State state, pts size ) : state(state)	{ data.size = size; }
			StateBP( State state, TextDecoration decoration ) : state(state)	{ data.decoration = decoration; }

			StateBP( State state, Color color, Color backColor ) : state(state)
			{
				data.color = color;
				data.backColor = backColor;
			}

			
			State			state = State::Default;
			StateData		data;
		};

		struct Blueprint
		{
			Color			backColor = Color::Transparent;
			BlendMode		backBlendMode = BlendMode::Undefined;
			BlendMode		blendMode = BlendMode::Undefined;
			Color			color = Color::Undefined;
			TextDecoration	decoration = TextDecoration::Undefined;
			std::vector<FontFeature> features;		///< OpenType features, like { fontTag("tnum"), 1 }. Set on inner styles of a text they override the same features of outer ones.
			Finalizer_p		finalizer = nullptr;
			Font_p			font = nullptr;
			std::string		language;				///< BCP 47 tag of the language of the text, like "sr" or "ja", for letter forms and line breaks. Inherited if empty.
			TextLink_p		link = nullptr;
			pts				size = -1;
			float			sizeScale = 1.f;			///< Scales inherited size when size isn't set, e.g. 1.5 for a heading 50% larger than surrounding text.

			std::vector<StateBP>	states;
			
			void 			modifyState( State state, const StateData& data );
		};

		//.____ Creation __________________________________________

        static TextStyle_p	create( const Blueprint& blueprint );

		//.____ Identification __________________________________________

		const TypeInfo&		typeInfo(void) const override;
		const static TypeInfo	TYPEINFO;

		//.____ Content _______________________________________________

		inline Font_p			font() const;
		inline TextLink_p		link() const;
		inline BlendMode		blendMode() const;
		inline BlendMode		backBlendMode() const;
		inline Color			color( State state ) const;
		inline Color			backColor( State state ) const;
		inline pts				size( State state ) const;
		inline float			sizeScale() const { return m_sizeScale; }
		inline TextDecoration 	decoration( State state ) const;
		inline const std::vector<FontFeature>& features() const { return m_features; }
		inline const std::string& language() const { return m_language; }

		inline bool             isColorStatic() const { return m_bStaticColor; }
		inline bool             isBackColorStatic() const { return m_bStaticBgColor; }
		inline bool             isSizeStatic() const { return m_bStaticSize; }
		inline bool             isDecorationStatic() const { return m_bStaticDecoration; }


		//.____ Misc __________________________________________________________

		inline TextStyle_h	handle() { return m_handle; }

		void			exportAttr( State state, TextAttr * pDest, int scale ) const;
		void			addToAttr( State state, TextAttr * pDest, int scale ) const;

        bool            isStateIdentical( State state1, State state2 ) const;
		bool			isIdentical( TextStyle * pOther );
		bool			isIdenticalForState( TextStyle * pOther, State state );

		Blueprint		blueprint() const;

	protected:
		TextStyle( const Blueprint& blueprint );
		virtual ~TextStyle();

		int _findOrAddState(State searchFor, State * pStates, int& nbStates)
		{
			int index = 0;
			while( index < nbStates && pStates[index] != searchFor )
				index++;

			if( index == nbStates )
				nbStates++;

			return index;
		}

		const pts		_getSize(State state) const
		{
						int idxTabEntry = (state.index() & m_sizeIndexMask) >> m_sizeIndexShift;
						int entry = m_pSizeIndexTab[idxTabEntry];
						return m_pSizes[entry];
		}

		const Color&	_getColor(State state) const
		{
						int idxTabEntry = (state.index() & m_colorIndexMask) >> m_colorIndexShift;
						int entry = m_pColorIndexTab[idxTabEntry];
						return m_pColors[entry];
		}

		const Color&	_getBackColor(State state) const
		{
						int idxTabEntry = (state.index() & m_backColorIndexMask) >> m_backColorIndexShift;
						int entry = m_pBackColorIndexTab[idxTabEntry];
						return m_pBackColors[entry];
		}

		const TextDecoration _getDecoration(State state) const
		{
						int idxTabEntry = (state.index() & m_decorationIndexMask) >> m_decorationIndexShift;
						int entry = m_pDecorationIndexTab[idxTabEntry];
						return m_pDecorations[entry];
		}

		void *				m_pStateData;

		Font_p				m_pFont;
		TextLink_p			m_pLink;
		std::vector<FontFeature>	m_features;
		std::string			m_language;
		BlendMode			m_blendMode = BlendMode::Blend;
		BlendMode			m_backBlendMode = BlendMode::Blend;
		float				m_sizeScale = 1.f;

		uint8_t				m_sizeIndexMask;
		uint8_t				m_sizeIndexShift;
		uint8_t*			m_pSizeIndexTab;			// Table with index values into m_pSizes for each mode (72) or less.
		pts*				m_pSizes;					// Contains sizes for states.

		uint8_t				m_colorIndexMask;
		uint8_t				m_colorIndexShift;
		uint8_t*			m_pColorIndexTab;			// Table with index values into m_pColors for each mode (72) or less.
		Color*			m_pColors;					// Contains colors for states.

		uint8_t				m_backColorIndexMask;
		uint8_t				m_backColorIndexShift;
		uint8_t*			m_pBackColorIndexTab;		// Table with index values into m_pBackColors for each mode (72) or less.
		Color*			m_pBackColors;				// Contains back colors for states.

		uint8_t				m_decorationIndexMask;
		uint8_t				m_decorationIndexShift;
		uint8_t*			m_pDecorationIndexTab;		// Table with index values into m_pDecorations for each mode (72) or less.
		TextDecoration*		m_pDecorations;				// Contains decorations for states.

		int 				m_nUniqueStates;			// States specified in blueprint. Saved so we easier can recreate blueprint.
		State *				m_pUniqueStates;

		bool				m_bStaticColor = true;      // Combined color is identical in all states.
		bool				m_bStaticBgColor = true;    // Combined background color is identical in all states.
		bool				m_bStaticSize = true;       // Combined size is identical in all states.
		bool				m_bStaticDecoration = true; // Combined decoration is identical in all states.

		TextStyle_h			m_handle;

		static TextStyle_p	s_pDefaultStyle;

	};


	//______________________________________________________________________________
	inline Font_p TextStyle::font() const
	{
		return m_pFont;
	}

	//______________________________________________________________________________
	inline TextLink_p TextStyle::link() const
	{
		return m_pLink;
	}

	//______________________________________________________________________________
	inline Color TextStyle::color( State state ) const
	{
		return _getColor(state);
	}

	//______________________________________________________________________________
	inline 	Color TextStyle::backColor( State state ) const
	{
		return _getBackColor(state);
	}

	//______________________________________________________________________________
	inline pts TextStyle::size( State state ) const
	{
		return _getSize(state);
	}

	//______________________________________________________________________________
	inline TextDecoration TextStyle::decoration( State state ) const
	{
		return _getDecoration(state);
	}

	//______________________________________________________________________________
	inline BlendMode TextStyle::blendMode() const
	{
		return m_blendMode;
	}

	//______________________________________________________________________________
	inline BlendMode TextStyle::backBlendMode() const
	{
		return m_backBlendMode;
	}


} // namespace wg
#endif //WG_TEXTSTYLE_DOT_H
