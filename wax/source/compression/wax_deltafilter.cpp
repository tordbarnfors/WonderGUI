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
#include <wax_deltafilter.h>
#include <wax_util.h>
#include <wax_base.h>

#include <algorithm>
#include <climits>
#include <cstring>

namespace wax
{
const TypeInfo DeltaFilter::TYPEINFO = { "DeltaFilter", &Filter::TYPEINFO };
const TypeInfo DeltaUnfilter::TYPEINFO = { "DeltaUnfilter", &Unfilter::TYPEINFO };

const uint32_t DeltaFilter::ID_TOKEN = Util::makeEndianSpecificToken('D', 'L', 'T', 'A');
const uint32_t DeltaUnfilter::ID_TOKEN = Util::makeEndianSpecificToken('D', 'L', 'T', 'A');

namespace
{
	const int c_headerBytes = 2;
	const int c_blockPrims = 32;
	const int c_maxLag = 255;
	const uint8_t c_flagGrouped = 0x01;

	//____ load() / store() ___________________________________________________
	// Little-endian whatever the machine, at any address.

	template<typename T>
	inline T load( const uint8_t * p )
	{
		if( !WAX_IS_BIG_ENDIAN )
		{
			T value;
			std::memcpy( &value, p, sizeof(T) );
			return value;
		}

		uint32_t value = 0;
		for( int k = 0 ; k < int(sizeof(T)) ; k++ )
			value |= uint32_t(p[k]) << (k * 8);
		return T(value);
	}

	template<typename T>
	inline void store( uint8_t * p, T value )
	{
		if( !WAX_IS_BIG_ENDIAN )
		{
			std::memcpy( p, &value, sizeof(T) );
			return;
		}

		for( int k = 0 ; k < int(sizeof(T)) ; k++ )
			p[k] = uint8_t(uint32_t(value) >> (k * 8));
	}

	//____ predict() __________________________________________________________

	template<typename T>
	inline T predict( const uint8_t * pPrims, int i, int lag )
	{
		if( i >= lag )
			return load<T>( pPrims + size_t(i - lag) * sizeof(T) );

		return i > 0 ? load<T>( pPrims + size_t(i - 1) * sizeof(T) ) : T(0);
	}

	//____ zigzag() / unzigzag() ______________________________________________

	template<typename T>
	inline T zigzag( T diff ) { return T( T(diff << 1) ^ T(0u - uint32_t(diff >> (sizeof(T) * 8 - 1))) ); }

	template<typename T>
	inline T unzigzag( T code ) { return T( T(code >> 1) ^ T(0u - uint32_t(code & 1)) ); }

	//____ cost() _____________________________________________________________
	// Roughly how much a difference takes once compressed, for comparing lags: a step for each
	// seven bits.

	inline int cost( uint32_t code )
	{
		return code < (1u << 7) ? 1 : code < (1u << 14) ? 2 : code < (1u << 21) ? 3 : code < (1u << 28) ? 4 : 5;
	}

	//____ filterPrims() ______________________________________________________

	template<typename T>
	void filterPrims( uint8_t * pLags, uint8_t * pDest, const uint8_t * pPrims, int nPrims, bool bGroup )
	{
		int lag = 1;

		for( int beg = 0 ; beg < nPrims ; beg += c_blockPrims )
		{
			const int end = std::min( nPrims, beg + c_blockPrims );

			// The cost of the block with a lag, or anything from limit if it isn't less than that.

			auto blockCost = [&]( int tryLag, int limit )
			{
				int sum = 0;
				for( int i = beg ; i < end && sum < limit ; i++ )
					sum += cost( zigzag<T>( T(load<T>( pPrims + size_t(i) * sizeof(T) ) - predict<T>( pPrims, i, tryLag )) ) );
				return sum;
			};

			// The lag of the block before is kept unless another is better, as lags compress better then.

			int bestCost = blockCost( lag, INT_MAX );

			for( int tryLag = 1 ; tryLag <= c_maxLag && tryLag < end && bestCost > end - beg ; tryLag++ )
			{
				const int c = blockCost( tryLag, bestCost );
				if( c < bestCost )
				{
					bestCost = c;
					lag = tryLag;
				}
			}

			*pLags++ = uint8_t(lag);

			for( int i = beg ; i < end ; i++ )
			{
				const T code = zigzag<T>( T(load<T>( pPrims + size_t(i) * sizeof(T) ) - predict<T>( pPrims, i, lag )) );

				if( bGroup )
				{
					for( int k = 0 ; k < int(sizeof(T)) ; k++ )
						pDest[size_t(k) * nPrims + i] = uint8_t(uint32_t(code) >> (k * 8));
				}
				else
					store<T>( pDest + size_t(i) * sizeof(T), code );
			}
		}
	}

	//____ unfilterPrims() ____________________________________________________

	template<typename T>
	bool unfilterPrims( uint8_t * pDest, const uint8_t * pLags, const uint8_t * pData, int nPrims, bool bGrouped )
	{
		for( int beg = 0 ; beg < nPrims ; beg += c_blockPrims )
		{
			const int end = std::min( nPrims, beg + c_blockPrims );
			const int lag = *pLags++;

			if( lag == 0 )
				return false;

			for( int i = beg ; i < end ; i++ )
			{
				T code;

				if( bGrouped )
				{
					uint32_t value = 0;
					for( int k = 0 ; k < int(sizeof(T)) ; k++ )
						value |= uint32_t(pData[size_t(k) * nPrims + i]) << (k * 8);
					code = T(value);
				}
				else
					code = load<T>( pData + size_t(i) * sizeof(T) );

				store<T>( pDest + size_t(i) * sizeof(T), T(predict<T>( pDest, i, lag ) + unzigzag<T>( code )) );
			}
		}

		return true;
	}

	//____ maxSize() __________________________________________________________
	// With primitives of a byte, which have the most blocks.

	int maxSize( int unfilteredSize )
	{
		const int64_t size = int64_t(c_headerBytes) + unfilteredSize + (int64_t(unfilteredSize) + c_blockPrims - 1) / c_blockPrims;
		return int(std::min( size, int64_t(INT_MAX) ));
	}
}

//____ DeltaFilter::create() __________________________________________________

DeltaFilter_p DeltaFilter::create()
{
	return create( Blueprint() );
}

DeltaFilter_p DeltaFilter::create( const Blueprint& blueprint )
{
	if( blueprint.primSize != 1 && blueprint.primSize != 2 && blueprint.primSize != 4 )
	{
		Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "primSize must be 1, 2 or 4.", nullptr, &TYPEINFO, __func__, __FILE__, __LINE__);
		return nullptr;
	}

	return DeltaFilter_p( new DeltaFilter(blueprint) );
}

//____ DeltaFilter::constructor _______________________________________________

DeltaFilter::DeltaFilter( const Blueprint& blueprint )
{
	m_primSize = blueprint.primSize;
	m_bGroupBytes = blueprint.groupBytes;

	if( blueprint.finalizer )
		setFinalizer(blueprint.finalizer);
}

//____ DeltaFilter::typeInfo() ________________________________________________

const TypeInfo& DeltaFilter::typeInfo(void) const
{
	return TYPEINFO;
}

//____ DeltaFilter::idToken() _________________________________________________

uint32_t DeltaFilter::idToken() const
{
	return ID_TOKEN;
}

//____ DeltaFilter::maxFilteredSize() _________________________________________

int DeltaFilter::maxFilteredSize( int unfilteredSize )
{
	return maxSize( unfilteredSize );
}

//____ DeltaFilter::filter() __________________________________________________

int DeltaFilter::filter( void * _pDest, const void * pBegin, const void * pEnd )
{
	auto pDest = (uint8_t*) _pDest;
	auto pSrc = (const uint8_t*) pBegin;

	const int bytes = int((const uint8_t*) pEnd - pSrc);
	const int nPrims = bytes / m_primSize;
	const int nBlocks = (nPrims + c_blockPrims - 1) / c_blockPrims;
	const int primBytes = nPrims * m_primSize;

	pDest[0] = uint8_t(m_primSize);
	pDest[1] = m_bGroupBytes ? c_flagGrouped : 0;

	uint8_t * pLags = pDest + c_headerBytes;
	uint8_t * pData = pLags + nBlocks;

	if( m_primSize == 1 )
		filterPrims<uint8_t>( pLags, pData, pSrc, nPrims, m_bGroupBytes );
	else if( m_primSize == 2 )
		filterPrims<uint16_t>( pLags, pData, pSrc, nPrims, m_bGroupBytes );
	else
		filterPrims<uint32_t>( pLags, pData, pSrc, nPrims, m_bGroupBytes );

	for( int i = primBytes ; i < bytes ; i++ )
		pData[i] = pSrc[i];

	return c_headerBytes + nBlocks + bytes;
}

//____ DeltaUnfilter::create() ________________________________________________

DeltaUnfilter_p DeltaUnfilter::create()
{
	return DeltaUnfilter_p( new DeltaUnfilter() );
}

//____ DeltaUnfilter::typeInfo() ______________________________________________

const TypeInfo& DeltaUnfilter::typeInfo(void) const
{
	return TYPEINFO;
}

//____ DeltaUnfilter::idToken() _______________________________________________

uint32_t DeltaUnfilter::idToken() const
{
	return ID_TOKEN;
}

//____ DeltaUnfilter::maxFilteredSize() _______________________________________

int DeltaUnfilter::maxFilteredSize( int unfilteredSize )
{
	return maxSize( unfilteredSize );
}

//____ DeltaUnfilter::unfilter() ______________________________________________
/*
	How many primitives there are follows from the number of bytes: after the header each whole
	block takes its primitives and a byte for its lag. What is left is fewer bytes than a
	primitive, or a lag, at least one primitive and then fewer bytes than another.
*/

int DeltaUnfilter::unfilter( void * _pDest, int destSize, const void * pBegin, const void * pEnd )
{
	auto pDest = (uint8_t*) _pDest;
	auto pSrc = (const uint8_t*) pBegin;

	const int srcBytes = int((const uint8_t*) pEnd - pSrc);

	if( srcBytes < c_headerBytes )
		return -1;

	const int primSize = pSrc[0];
	const int flags = pSrc[1];

	if( (primSize != 1 && primSize != 2 && primSize != 4) || (flags & ~c_flagGrouped) != 0 )
		return -1;

	const int blockBytes = c_blockPrims * primSize + 1;
	const int wholeBlocks = (srcBytes - c_headerBytes) / blockBytes;
	const int rest = (srcBytes - c_headerBytes) % blockBytes;

	if( rest == primSize )
		return -1;

	const bool bPartBlock = rest > primSize;
	const int nBlocks = wholeBlocks + (bPartBlock ? 1 : 0);
	const int nPrims = wholeBlocks * c_blockPrims + (bPartBlock ? (rest - 1) / primSize : 0);
	const int bytes = srcBytes - c_headerBytes - nBlocks;

	if( bytes > destSize )
		return -1;

	const uint8_t * pLags = pSrc + c_headerBytes;
	const uint8_t * pData = pLags + nBlocks;
	const bool bGrouped = (flags & c_flagGrouped) != 0;

	bool bOk;

	if( primSize == 1 )
		bOk = unfilterPrims<uint8_t>( pDest, pLags, pData, nPrims, bGrouped );
	else if( primSize == 2 )
		bOk = unfilterPrims<uint16_t>( pDest, pLags, pData, nPrims, bGrouped );
	else
		bOk = unfilterPrims<uint32_t>( pDest, pLags, pData, nPrims, bGrouped );

	if( !bOk )
		return -1;

	for( int i = nPrims * primSize ; i < bytes ; i++ )
		pDest[i] = pData[i];

	return bytes;
}

} // namespace wax
