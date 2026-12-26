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
#ifndef	WG_BASICNUMBERLAYOUT_DOT_H
#define WG_BASICNUMBERLAYOUT_DOT_H
#pragma once

#include <wg_numberlayout.h>
#include <wg_textstyle.h>

#include <vector>

namespace wg
{


	class BasicNumberLayout;
	typedef	StrongPtr<BasicNumberLayout>	BasicNumberLayout_p;
	typedef	WeakPtr<BasicNumberLayout>		BasicNumberLayout_wp;

	//____ BasicNumberLayout __________________________________________________________
	/**
	 * @brief Displays a number in digits, with prefix, suffix, decimals and grouping.
	 *
	 * An infinite value is displayed as "inf" and NaN as "nan" in the place of the digits. They
	 * get prefix and suffix like any other value, so silence in dB may be displayed as "-inf dB".
	 */

	class BasicNumberLayout : public NumberLayout
	{
	public:

		//____ Blueprint __________________________________________

		struct Blueprint
		{
			int			base = 10;						///< Numeric base used. Any value between 2 and 16 is accepted. Default is 10 (normal decimal values).

			int			decimalMax = 6;					///< Maximum number of decimals to display. Last digit is rounded. Default is 6.
			int			decimalMin = 0;					///< Minimum number of decimals to display. Default is 0.
			char32_t	decimalSign = '.';				///< Character to use for decimal sign. Default is a dot/period character.

			int			integerGrouping = 3;			///< Number of integers displayed before an integerGroupSeparator is inserted. Default is 3.
			char32_t	integerGroupSeparator = ' ';	///< Character used to separate groups of integers. Default is whitespace.
			int			integerMin = 1;					///< Minimum number of integers displayed. Default is 1. Valid range is 0-32.

			Placement	placement = Placement::East;	///< Placement of displayed value. Default is East, i.e. right aligned and vertically centered.

			std::string	prefix;							///< A prefix (UTF-8) to be displayed left of the value e.g. '$' or '£'. Negative values display the minus sign before this prefix unless prefixNegative is set. 
			std::string	prefixNegative;					///< A separate prefix to display for negative values only, should include the minus sign.
			TextStyle_p	prefixStyle;					///< TextStyle for prefix (and minus sign added to it). Default is to use the base style.

			TextStyle_p	style;							///< TextStyle for the number, including decimal sign, group separator and (if prefixNegative not set) the minus sign.
			TextStyle_p	styleDecimals;					///< A separate TextStyle, overriding .style for the decimal sign and decimals of the value. 
			TextStyle_p	styleNegative;					///< A separate TextStyle to use for negative numbers. Overrides .style and .styleDecimals.
			TextStyle_p	styleNegativeDecimals;			///< A separate TextStyle to use for decimal sign and decimals of negative values, overrides .style and .styleNegative.

			std::string	suffix;							///< A suffix (UTF-8) to be displayed right of the value e.g. " cm" or " km". 
			std::string	suffixNegative;					///< A separate suffix to be displayed for negative values only.
			TextStyle_p	suffixStyle;					///< TextStyle for suffix. Default is to use the base style.
		};

		//.____ Creation __________________________________________

		static BasicNumberLayout_p	create( const Blueprint& blueprint ) { return BasicNumberLayout_p(new BasicNumberLayout( blueprint )); }

		//.____ Identification __________________________________________

		const TypeInfo&		typeInfo(void) const override;
		const static TypeInfo	TYPEINFO;

		//.____ Misc __________________________________________________

		void 	render(GfxDevice* pDevice, const RectSPX& canvas, double value, int scale, State state) override;
		SizeSPX	defaultSize(double value, int scale, State state) const override;
		bool	stateChangeNeedsRender(State newState, State oldState) const override;

		Blueprint blueprint() const;

	protected:
		BasicNumberLayout( const Blueprint& descriptor );
		~BasicNumberLayout();

		static const int c_maxSegments = 4;				// Prefix, integers, decimals and suffix.
		static const int c_bufferSize = 512;			// Room for the digits of any value.

		int						_valueToSegments(double value, char * pBuffer, Segment * pSegments ) const;


		Blueprint	m_blueprint;

		bool		m_bStatesIdentical[State::NbStates][State::NbStates];
		bool		m_bHadNegativePrefix = false;
	};


} // namespace wg
#endif //WG_BASICNUMBERLAYOUT_DOT_H
