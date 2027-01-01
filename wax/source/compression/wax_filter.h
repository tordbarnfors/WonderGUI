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
#ifndef	WAX_FILTER_DOT_H
#define	WAX_FILTER_DOT_H
#pragma once

#include <wax_object.h>


namespace wax
{

	class Filter;
	typedef StrongPtr<Filter>		Filter_p;
 	typedef WeakPtr<Filter>			Filter_wp;

	class Unfilter;
	typedef StrongPtr<Unfilter>		Unfilter_p;
	typedef WeakPtr<Unfilter>		Unfilter_wp;


	//____ Filter _________________________________________________________________
	/**
	 * @brief Rearranges data so that it compresses better.
	 *
	 * A filter doesn't make data smaller, that is what a Compressor does afterwards: filtered
	 * data is never fewer bytes than the data was. An Unfilter with the same idToken() makes the
	 * data what it was again. What the Unfilter needs to know, such as settings of the filter,
	 * is part of the filtered data.
	 *
	 * Filters of your own are subclasses of Filter and Unfilter with an idToken() of their own.
	 * Give the Unfilter to Base::addUnfilter() so that files with it can be read.
	 */

	class Filter : public Object
	{
	public:

		//.____ Identification __________________________________________

		const TypeInfo& typeInfo(void) const override;
		const static TypeInfo	TYPEINFO;

		virtual uint32_t idToken() const = 0;

		//.____ Misc ____________________________________________________

		// Most bytes that data of unfilteredSize bytes takes filtered.

		virtual int		maxFilteredSize( int unfilteredSize ) = 0;

		// Returns the number of bytes written to pDest, or -1 if the data can't be filtered.
		// pDest needs room for maxFilteredSize() and may not overlap the source.

		virtual int		filter( void * pDest, const void * pSrcBegin, const void * pSrcEnd ) = 0;

	protected:
		Filter() {};
		virtual ~Filter() {};
	};


	//____ Unfilter _______________________________________________________________

	class Unfilter : public Object
	{
	public:

		//.____ Identification __________________________________________

		const TypeInfo& typeInfo(void) const override;
		const static TypeInfo	TYPEINFO;

		virtual uint32_t idToken() const = 0;

		//.____ Misc ____________________________________________________

		// Most bytes that data of unfilteredSize bytes takes filtered, whatever the settings
		// of the Filter.

		virtual int		maxFilteredSize( int unfilteredSize ) = 0;

		// Returns the number of bytes written to pDest, which has room for destSize bytes and may
		// not overlap the source. The source may be damaged: returns -1 if it isn't filtered data
		// or unfilters to more than destSize, and never writes more than that.

		virtual int		unfilter( void * pDest, int destSize, const void * pSrcBegin, const void * pSrcEnd ) = 0;

	protected:
		Unfilter() {};
		virtual ~Unfilter() {};
	};

}

#endif //WAX_FILTER_DOT_H
