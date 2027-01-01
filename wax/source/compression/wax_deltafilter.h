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
#ifndef	WAX_DELTAFILTER_DOT_H
#define	WAX_DELTAFILTER_DOT_H
#pragma once

#include <wax_filter.h>


/*
*  Stores values as how far each is from one before it, which makes data compress better where
*  values are close to those a fixed number of steps back, such as coordinates, samples, indexes
*  and pixels.
*
*	The data is seen as primitives: little-endian integers of 1, 2 or 4 bytes. They are taken in
*	blocks of 32, each with a lag: how many primitives back those of the block are predicted from.
*	The filter picks the lag from 1 to 255 that gives the smallest differences.
*
*	Filtered data:
*
*	- A byte with the size of the primitives: 1, 2 or 4.
*	- A byte with flags. Bit 0: bytes are grouped. Others are 0.
*	- A byte for each block: its lag, 1-255. The last block can have fewer primitives.
*	- The difference of each primitive, zigzag coded (0, -1, 1, -2, 2...) so that small ones have
*	  zeros in their high bytes. If bytes are grouped, the lowest byte of all of them comes first,
*	  then the next byte of all of them and so on, otherwise each is little-endian.
*	- Bytes after the last whole primitive, as they are.
*
*	A primitive that doesn't have as many before it as the lag is predicted from the one right
*	before it, the very first from 0. Differences wrap around.
*/


namespace wax
{

	class DeltaFilter;
	typedef StrongPtr<DeltaFilter>		DeltaFilter_p;
	typedef WeakPtr<DeltaFilter>		DeltaFilter_wp;

	class DeltaUnfilter;
	typedef StrongPtr<DeltaUnfilter>	DeltaUnfilter_p;
	typedef WeakPtr<DeltaUnfilter>		DeltaUnfilter_wp;

	//____ DeltaFilter ____________________________________________________________

	class DeltaFilter : public Filter
	{
	public:

		//.____ Blueprint ___________________________________________________________

		struct Blueprint
		{
			Finalizer_p		finalizer = nullptr;
			bool			groupBytes = true;			// Best for LZCompressor and other compressors of bytes. Turn off for one that works on whole primitives.
			int				primSize = 4;				// Size in bytes of the primitives. Must be 1, 2 or 4.
		};

		//.____ Creation __________________________________________________________

		static DeltaFilter_p		create();
		static DeltaFilter_p		create( const Blueprint& blueprint );

		//.____ Identification __________________________________________

		const TypeInfo& typeInfo(void) const override;
		const static TypeInfo	TYPEINFO;

		uint32_t idToken() const override;

		const static uint32_t	ID_TOKEN;

		//.____ Misc ____________________________________________________

		int		maxFilteredSize( int unfilteredSize ) override;

		int		filter( void * pDest, const void * pSrcBegin, const void * pSrcEnd ) override;

		int		primSize() const { return m_primSize; }
		bool	isGroupingBytes() const { return m_bGroupBytes; }

	protected:
		DeltaFilter( const Blueprint& blueprint );
		virtual ~DeltaFilter() {};

		int		m_primSize;
		bool	m_bGroupBytes;
	};

	//____ DeltaUnfilter __________________________________________________________

	class DeltaUnfilter : public Unfilter
	{
	public:

		//.____ Creation __________________________________________________________

		static DeltaUnfilter_p		create();

		//.____ Identification __________________________________________

		const TypeInfo& typeInfo(void) const override;
		const static TypeInfo	TYPEINFO;

		uint32_t idToken() const override;

		const static uint32_t	ID_TOKEN;

		//.____ Misc ____________________________________________________

		int		maxFilteredSize( int unfilteredSize ) override;

		int		unfilter( void * pDest, int destSize, const void * pSrcBegin, const void * pSrcEnd ) override;

	protected:
		DeltaUnfilter() {};
		virtual ~DeltaUnfilter() {};
	};

}

#endif //WAX_DELTAFILTER_DOT_H
