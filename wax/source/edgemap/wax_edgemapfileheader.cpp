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
#include <wax_edgemapfileheader.h>
#include <wax_edgemap.h>
#include <wax_tint.h>
#include <wax_tinttools.h>
#include <wax_base.h>
#include <wax_enumextras.h>

#include <cstring>
#include <climits>

namespace wax
{
namespace EdgemapFile
{
	//____ swap16() ___________________________________________________________

	void swap16( void * pData, int nEntries )
	{
		uint8_t * p = (uint8_t*) pData;

		for( int i = 0 ; i < nEntries ; i++, p += 2 )
		{
			uint8_t a = p[0];
			p[0] = p[1];
			p[1] = a;
		}
	}

	//____ swap32() ___________________________________________________________

	void swap32( void * pData, int nEntries )
	{
		uint8_t * p = (uint8_t*) pData;

		for( int i = 0 ; i < nEntries ; i++, p += 4 )
		{
			uint8_t a = p[0], b = p[1];
			p[0] = p[3];
			p[1] = p[2];
			p[2] = b;
			p[3] = a;
		}
	}

	//____ swapHeader() _______________________________________________________

	void swapHeader( EdgemapFileHeader& header )
	{
		swap16( &header.versionNumber, 1 );
		swap16( &header.headerBytes, 1 );
		swap32( &header.positionBytes, c_nbSections );
		swap32( &header.width, 1 );
		swap32( &header.height, 1 );

		EdgemapFileSection * pSections = sections(header);

		for( int i = 0 ; i < c_nbSections ; i++ )
		{
			swap32( &pSections[i].entries, 1 );
			swap16( &pSections[i].decompressMargin, 1 );
		}
	}

	//____ tintBytes() ________________________________________________________
	/*
		See TintTools::serializeTint() for what a Tint is like: a word with the number of
		components, then for each its weight, four bytes, eight floats and a word with its
		number of stops, then for each stop a float and a color of four int16.
	*/

	int tintBytes( uint8_t * pTint, const uint8_t * pEnd, bool bSwap )
	{
		if( pEnd - pTint < 4 )
			return -1;

		const int nComponents = pTint[0];

		if( nComponents > Tint::c_maxMixComponents )
			return -1;

		uint8_t * p = pTint + 4;

		for( int c = 0 ; c < nComponents ; c++ )
		{
			if( pEnd - p < 44 )
				return -1;

			const int nStops = p[40];

			if( nStops > Tint::c_maxStops || pEnd - (p + 44) < nStops * 12 )
				return -1;

			if( bSwap )
			{
				swap32( p, 1 );					// Weight.
				swap32( p + 8, 8 );				// Begin, end, center and radius.
			}

			p += 44;

			for( int i = 0 ; i < nStops ; i++, p += 12 )
			{
				if( bSwap )
				{
					swap32( p, 1 );				// Position.
					swap16( p + 4, 4 );			// Color.
				}
			}
		}

		return int(p - pTint);
	}

	//____ readHeader() _____________________________________________________
	/*
		The header as stored, nBytes of it, little-endian, into a header that has the default
		values of what is not stored, in the byte order of the machine.
	*/

	const char* readHeader( const void * pFile, int nBytes, EdgemapFileHeader& header )
	{
		const uint8_t * pData = (const uint8_t*) pFile;

		if( !pData || nBytes < 8 )
			return "Too little data for an edgemap file.";

		uint32_t identifier;
		std::memcpy( &identifier, pData, 4 );

		if( identifier != Util::makeEndianSpecificToken( 'W','E','D','G' ) )
			return "Not an edgemap file.";

		const int headerBytes = uint8_t(pData[6]) | (uint8_t(pData[7]) << 8);

		if( headerBytes < c_minHeaderBytes || headerBytes > int(sizeof(EdgemapFileHeader)) ||
			(headerBytes - c_sectionsOffset) % int(sizeof(EdgemapFileSection)) != 0 )
			return "Edgemap file has a header of a size it can't have.";

		if( nBytes < headerBytes )
			return "Edgemap file ends before its header does.";

		header = EdgemapFileHeader();
		std::memcpy( &header, pData, headerBytes );

		if( WAX_IS_BIG_ENDIAN )
			swapHeader( header );

		return nullptr;
	}

	//____ checkHeader() ____________________________________________________
	/*
		That the header is one we read, that its sections are as their entries say, as far as can
		be told without decoding them, and that dataBytes holds them.
	*/

	const char* checkHeader( const EdgemapFileHeader& header, int dataBytes, bool bDecompressors, char * pMessage )
	{
		if( header.versionNumber != 1 )
			return "Unsupported version of edgemap file.";

		if( header.layout > uint8_t(Edgemap::Layout::Simple) )
			return "Edgemap file has a layout that edgemaps don't have.";

		if( (header.flags & c_unusedFlags) != 0 || (header.flags >> c_flipShift) >= GfxFlip_size )
			return "Edgemap file has flags or a flip that there are none of.";

		const bool bSimple = header.layout == uint8_t(Edgemap::Layout::Simple);
		const int storedSections = (header.headerBytes - c_sectionsOffset) / int(sizeof(EdgemapFileSection));

		const EdgemapFileSection * pSections = sections(header);
		const int32_t * pSectionBytes = sectionBytes(header);

		int64_t totalBytes = 0;

		for( int i = 0 ; i < c_nbSections ; i++ )
		{
			const EdgemapFileSection& section = pSections[i];
			const int bytes = pSectionBytes[i];

			if( i >= storedSections && bytes != 0 )
				return "Edgemap file has data for a section that its header leaves out.";

			if( bytes < 0 || (bytes & 3) != 0 || section.paddingBytes < 0 || section.paddingBytes > 3 || section.paddingBytes > bytes ||
				section.entries < 0 || section.decompressMargin < 0 || (section.entries == 0) != (bytes == 0) )
				return "Edgemap file has a section that doesn't add up.";

			if( section.filter != c_tokenNone && !(i == Positions && section.filter == c_tokenPositionFilter) )
				return "Edgemap file has a section with a filter it can't have.";

			if( bDecompressors && section.compression != c_tokenNone && !Base::getDecompressor( section.compression ) )
			{
				const char msg[] = "Don't know how to decompress 'XXXX'.";
				std::memcpy( pMessage, msg, sizeof(msg) );
				std::memcpy( &pMessage[30], &section.compression, 4 );
				return pMessage;
			}

			if( section.compression == c_tokenNone && section.filter == c_tokenNone && c_entryBytes[i] > 0 &&
				int64_t(section.entries) * c_entryBytes[i] != bytes - section.paddingBytes )
				return "Edgemap file has a section with another number of bytes than its entries take.";

			if( section.filter == c_tokenPositionFilter && section.compression == c_tokenNone && section.entries > bytes - section.paddingBytes )
				return "Edgemap file has fewer bytes of filtered positions than positions.";

			if( int64_t(section.entries) * (c_entryBytes[i] > 0 ? c_entryBytes[i] : TintTools::c_maxSerializedTintBytes) > INT_MAX / 2 )
				return "Edgemap file has a section with more entries than can be read.";

			totalBytes += bytes;
		}

		if( totalBytes > dataBytes )
			return "Edgemap file ends before its data does.";

		const int nColors = pSections[Palette].entries;

		if( nColors < 1 || nColors > Edgemap::maxColors() )
			return "Edgemap file has a palette of more colors than an edgemap can have, or none.";

		if( pSections[Tints].entries != 0 && pSections[Tints].entries != nColors )
			return "Edgemap file has another number of Tints than colors.";

		if( bSimple )
		{
			const int64_t nSamples = isTiling(header) ? int64_t(header.height) : int64_t(header.height) + 1;

			if( header.maxEdges < 1 || pSections[Rows].entries != 0 || pSections[Bands].entries != 0 ||
				pSections[ColorIndex].entries != header.maxEdges || int64_t(pSections[Positions].entries) != nSamples * header.maxEdges )
				return "Edgemap file with Layout::Simple doesn't have one color and a sample of each row for each of its edges.";
		}
		else if( pSections[Rows].entries != header.height )
			return "Edgemap file doesn't have an entry for each row.";

		return nullptr;
	}

	//____ sectionOffset() __________________________________________________

	int sectionOffset( const EdgemapFileHeader& header, int section )
	{
		int offset = header.headerBytes;
		const int32_t * pBytes = sectionBytes(header);

		for( int i = 0 ; i < section ; i++ )
			offset += pBytes[i];

		return offset;
	}

	//____ _walkPositions() ___________________________________________________
	/*
		Goes through the positions in the order the 'EDGD' filter has them, see
		wax_edgemapfileheader.h, calling visit(index, predictor) for each, where predictor is the
		index of the position that predicts it, or -1 for 0. A predictor is always visited before
		what it predicts. Stops and returns false if visit() does or a band has its lists outside
		the positions.
	*/

	template<class Visit>
	static bool _walkPositions( int nPositions, const uint32_t * pBands, int nBands, int simpleEdges, uint8_t * pVisited, Visit&& visit )
	{
		if( !pBands )
		{
			for( int i = 0 ; i < nPositions ; i++ )
			{
				if( !visit( i, i >= simpleEdges ? i - simpleEdges : i - 1 ) )
					return false;
			}

			return true;
		}

		std::memset( pVisited, 0, nPositions );

		int prevBottom = -1;					// Bottom list of the last band with edges...
		int prevEdges = 0;						// ...and how many edges it has.

		for( int b = 0 ; b < nBands ; b++ )
		{
			const int64_t top = pBands[b * 2];
			const int nEdges = int((pBands[b * 2 + 1] >> 18) & 0xFF);

			if( nEdges == 0 )
				continue;

			if( top + nEdges * 2 > nPositions )
				return false;

			for( int i = 0 ; i < nEdges ; i++ )
			{
				const int index = int(top) + i;

				if( pVisited[index] )
					continue;

				int predictor;
				if( prevEdges == nEdges )
					predictor = prevBottom + i;
				else if( i == 0 )
					predictor = prevBottom;
				else
					predictor = index - 1;

				if( !visit( index, predictor ) )
					return false;

				pVisited[index] = 1;
			}

			for( int i = 0 ; i < nEdges ; i++ )
			{
				const int index = int(top) + nEdges + i;

				if( pVisited[index] )
					continue;

				if( !visit( index, int(top) + i ) )
					return false;

				pVisited[index] = 1;
			}

			prevBottom = int(top) + nEdges;
			prevEdges = nEdges;
		}

		for( int i = 0 ; i < nPositions ; i++ )
		{
			if( !pVisited[i] && !visit( i, i - 1 ) )
				return false;
		}

		return true;
	}

	//____ encodePositions() __________________________________________________

	int encodePositions( uint8_t * pDest, const spx * pPositions, int nPositions, const uint32_t * pBands, int nBands, int simpleEdges, uint8_t * pVisited )
	{
		uint8_t * p = pDest;

		_walkPositions( nPositions, pBands, nBands, simpleEdges, pVisited, [&]( int index, int predictor )
		{
			const uint32_t diff = uint32_t(pPositions[index]) - (predictor >= 0 ? uint32_t(pPositions[predictor]) : 0u);
			uint32_t zigzag = (diff << 1) ^ (0u - (diff >> 31));

			while( zigzag >= 0x80 )
			{
				*p++ = uint8_t(zigzag | 0x80);
				zigzag >>= 7;
			}

			*p++ = uint8_t(zigzag);
			return true;
		});

		return int(p - pDest);
	}

	//____ decodePositions() __________________________________________________

	bool decodePositions( spx * pDest, int nPositions, const uint8_t * pSource, const uint8_t * pSourceEnd, const uint32_t * pBands, int nBands, int simpleEdges, uint8_t * pVisited )
	{
		const uint8_t * p = pSource;

		bool bOk = _walkPositions( nPositions, pBands, nBands, simpleEdges, pVisited, [&]( int index, int predictor )
		{
			uint32_t zigzag = 0;

			for( int shift = 0 ; ; shift += 7 )
			{
				if( p == pSourceEnd || shift > 28 )
					return false;

				const uint32_t byte = *p++;
				zigzag |= (byte & 0x7F) << shift;

				if( (byte & 0x80) == 0 )
					break;
			}

			const uint32_t diff = (zigzag >> 1) ^ (0u - (zigzag & 1));
			pDest[index] = spx( (predictor >= 0 ? uint32_t(pDest[predictor]) : 0u) + diff );
			return true;
		});

		return bOk && p == pSourceEnd;
	}

} // namespace EdgemapFile
} // namespace wax
