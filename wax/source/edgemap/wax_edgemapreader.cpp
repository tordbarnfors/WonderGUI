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
#include <wax_edgemapreader.h>
#include <wax_edgemap.h>
#include <wax_tinttools.h>
#include <wax_compression.h>
#include <wax_base.h>

#include <cstring>
#include <climits>
#include <algorithm>

namespace wax
{
	const TypeInfo EdgemapReader::TYPEINFO = { "EdgemapReader", &Object::TYPEINFO };

	namespace
	{
		// Bytes of an entry of each section decoded, 0 where entries differ.

		const int c_entryBytes[EdgemapFile::c_nbSections] = { 4, 1, 8, 4, 8, 0, 1 };

		enum Section { Positions, ColorIndex, Palette, Rows, Bands, Tints, ExtraData };

		// Bytes taken on the MemStack of Base, given back when it goes out of scope.

		struct MemStackBytes
		{
			MemStackBytes( int bytes ) : nBytes(bytes), pBytes( Base::memStackAlloc(bytes) ) {}
			~MemStackBytes() { Base::memStackFree(nBytes); }

			int		nBytes;
			char *	pBytes;
		};
	}

	//____ create() ___________________________________________________________

	EdgemapReader_p EdgemapReader::create( const Blueprint& blueprint )
	{
		return EdgemapReader_p( new EdgemapReader(blueprint) );
	}

	//____ constructor ________________________________________________________

	EdgemapReader::EdgemapReader( const Blueprint& bp )
	{
		m_pFactory = bp.factory;

		if( bp.finalizer )
			setFinalizer( bp.finalizer );
	}

	//____ typeInfo() _________________________________________________________

	const TypeInfo& EdgemapReader::typeInfo(void) const
	{
		return TYPEINFO;
	}

	//____ readEdgemapFromStream() ____________________________________________

	Edgemap_p EdgemapReader::readEdgemapFromStream( std::istream& stream )
	{
		char headerData[sizeof(EdgemapFileHeader)];

		stream.read( headerData, 8 );
		if( stream.gcount() != 8 )
		{
			_error( "Stream ended before the header of the edgemap file." );
			return nullptr;
		}

		const int headerBytes = uint8_t(headerData[6]) | (uint8_t(headerData[7]) << 8);

		if( headerBytes > 8 && headerBytes <= int(sizeof(EdgemapFileHeader)) )
		{
			stream.read( headerData + 8, headerBytes - 8 );
			if( stream.gcount() != headerBytes - 8 )
			{
				_error( "Stream ended before the header of the edgemap file." );
				return nullptr;
			}
		}

		EdgemapFileHeader header;
		if( !_readHeader( headerData, headerBytes, header ) )
			return nullptr;

		int64_t dataBytes = 0;
		const int32_t * pSectionBytes = EdgemapFile::sectionBytes(header);

		for( int i = 0 ; i < EdgemapFile::c_nbSections ; i++ )
		{
			if( pSectionBytes[i] < 0 )
			{
				_error( "Edgemap file has a section with a negative number of bytes." );
				return nullptr;
			}

			dataBytes += pSectionBytes[i];
		}

		if( dataBytes > INT_MAX - 8 )
		{
			_error( "Edgemap file has more data than can be read." );
			return nullptr;
		}

		MemStackBytes data( static_cast<int>(dataBytes) );

		stream.read( data.pBytes, dataBytes );
		if( stream.gcount() != dataBytes )
		{
			_error( "Stream ended before the data of the edgemap file." );
			return nullptr;
		}

		if( !_checkHeader( header, int(dataBytes) ) )
			return nullptr;

		return _createEdgemap( header, data.pBytes );
	}

	//____ readEdgemapFromBlob() ______________________________________________

	Edgemap_p EdgemapReader::readEdgemapFromBlob( const Blob * pBlob )
	{
		if( !pBlob )
		{
			_error( "No blob to read an edgemap from." );
			return nullptr;
		}

		return readEdgemapFromMemory( (const char*) pBlob->data(), int(pBlob->size()) );
	}

	//____ readEdgemapFromMemory() ____________________________________________

	Edgemap_p EdgemapReader::readEdgemapFromMemory( const char * pData, int nBytes )
	{
		if( !pData || nBytes < 8 )
		{
			_error( "Too little data for an edgemap file." );
			return nullptr;
		}

		const int headerBytes = uint8_t(pData[6]) | (uint8_t(pData[7]) << 8);

		EdgemapFileHeader header;
		if( !_readHeader( pData, std::min( headerBytes, nBytes ), header ) || !_checkHeader( header, nBytes - headerBytes ) )
			return nullptr;

		return _createEdgemap( header, pData + headerBytes );
	}

	//____ _readHeader() ______________________________________________________
	/*
		The header as stored, nBytes of it, little-endian, into a header that has the default
		values of what is not stored, in the byte order of the machine.
	*/

	bool EdgemapReader::_readHeader( const char * pData, int nBytes, EdgemapFileHeader& header )
	{
		uint32_t identifier;
		std::memcpy( &identifier, pData, 4 );

		if( identifier != Util::makeEndianSpecificToken( 'W','E','D','G' ) )
			return _error( "Not an edgemap file." );

		const int headerBytes = uint8_t(pData[6]) | (uint8_t(pData[7]) << 8);

		if( headerBytes < EdgemapFile::c_minHeaderBytes || headerBytes > int(sizeof(EdgemapFileHeader)) ||
			(headerBytes - EdgemapFile::c_sectionsOffset) % int(sizeof(EdgemapFileSection)) != 0 )
			return _error( "Edgemap file has a header of a size it can't have." );

		if( nBytes < headerBytes )
			return _error( "Edgemap file ends before its header does." );

		header = EdgemapFileHeader();
		std::memcpy( &header, pData, headerBytes );

		if( WAX_IS_BIG_ENDIAN )
			EdgemapFile::swapHeader( header );

		return true;
	}

	//____ _checkHeader() _____________________________________________________
	/*
		That the header is one we read, that its sections are as their entries say, as far as can
		be told without decoding them, and that dataBytes holds them.
	*/

	bool EdgemapReader::_checkHeader( const EdgemapFileHeader& header, int dataBytes )
	{
		using namespace EdgemapFile;

		if( header.versionNumber != 1 )
			return _error( "Unsupported version of edgemap file." );

		if( header.layout > uint8_t(Edgemap::Layout::Simple) )
			return _error( "Edgemap file has a layout that edgemaps don't have." );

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
				return _error( "Edgemap file has data for a section that its header leaves out." );

			if( bytes < 0 || (bytes & 3) != 0 || section.paddingBytes < 0 || section.paddingBytes > 3 || section.paddingBytes > bytes ||
				section.entries < 0 || section.decompressMargin < 0 || (section.entries == 0) != (bytes == 0) )
				return _error( "Edgemap file has a section that doesn't add up." );

			if( section.filter != c_tokenNone && !(i == Positions && section.filter == c_tokenPositionFilter) )
				return _error( "Edgemap file has a section with a filter it can't have." );

			if( section.compression != c_tokenNone && !Base::getDecompressor( section.compression ) )
			{
				char msg[] = "Don't know how to decompress 'XXXX'.";
				std::memcpy( &msg[30], &section.compression, 4 );
				return _error( msg );
			}

			if( section.compression == c_tokenNone && section.filter == c_tokenNone && c_entryBytes[i] > 0 &&
				int64_t(section.entries) * c_entryBytes[i] != bytes - section.paddingBytes )
				return _error( "Edgemap file has a section with another number of bytes than its entries take." );

			if( section.filter == c_tokenPositionFilter && section.compression == c_tokenNone && section.entries > bytes - section.paddingBytes )
				return _error( "Edgemap file has fewer bytes of filtered positions than positions." );

			if( int64_t(section.entries) * (c_entryBytes[i] > 0 ? c_entryBytes[i] : TintTools::c_maxSerializedTintBytes) > INT_MAX / 2 )
				return _error( "Edgemap file has a section with more entries than can be read." );

			totalBytes += bytes;
		}

		if( totalBytes > dataBytes )
			return _error( "Edgemap file ends before its data does." );

		const int nColors = pSections[Palette].entries;

		if( nColors < 1 || nColors > Edgemap::maxColors() )
			return _error( "Edgemap file has a palette of more colors than an edgemap can have, or none." );

		if( pSections[Tints].entries != 0 && pSections[Tints].entries != nColors )
			return _error( "Edgemap file has another number of Tints than colors." );

		if( bSimple )
		{
			const int64_t nSamples = header.tiling ? int64_t(header.height) : int64_t(header.height) + 1;

			if( header.maxEdges < 1 || pSections[Rows].entries != 0 || pSections[Bands].entries != 0 ||
				pSections[ColorIndex].entries != header.maxEdges || int64_t(pSections[Positions].entries) != nSamples * header.maxEdges )
				return _error( "Edgemap file with Layout::Simple doesn't have one color and a sample of each row for each of its edges." );
		}
		else if( pSections[Rows].entries != header.height )
			return _error( "Edgemap file doesn't have an entry for each row." );

		return true;
	}

	//____ _createEdgemap() ___________________________________________________
	/*
		Sections are decoded into one buffer, each made the byte order of the machine, bands
		before positions, as the filter of the positions needs them. pData is not changed.
	*/

	Edgemap_p EdgemapReader::_createEdgemap( const EdgemapFileHeader& header, const char * pData )
	{
		using namespace EdgemapFile;

		const EdgemapFileSection * pSections = sections(header);
		const int32_t * pSectionBytes = sectionBytes(header);

		const bool bSimple = header.layout == uint8_t(Edgemap::Layout::Simple);
		const bool bFiltered = pSections[Positions].filter == c_tokenPositionFilter;

		// Where each section is in the file, how much it decodes to at most and where it goes.

		const uint8_t *	pStored[c_nbSections];
		int				storedBytes[c_nbSections];
		int				decodedBytes[c_nbSections];
		int				decodedOffset[c_nbSections];

		const uint8_t * p = (const uint8_t*) pData;
		int64_t bufferBytes = 0;

		for( int i = 0 ; i < c_nbSections ; i++ )
		{
			const EdgemapFileSection& section = pSections[i];

			pStored[i] = p;
			storedBytes[i] = pSectionBytes[i] - section.paddingBytes;
			p += pSectionBytes[i];

			if( i == ExtraData )
				decodedBytes[i] = 0;
			else if( i == Tints )
				decodedBytes[i] = section.compression == c_tokenNone ? storedBytes[i] : section.entries * TintTools::c_maxSerializedTintBytes;
			else
				decodedBytes[i] = section.entries * c_entryBytes[i];

			decodedOffset[i] = int(bufferBytes);
			bufferBytes += (decodedBytes[i] + section.decompressMargin + 7) & ~7;
		}

		// The filtered positions, if they are compressed, and a byte for each position for the filter.

		const int filteredBytes = pSections[Positions].entries * 5;
		const int filteredOffset = int(bufferBytes);

		if( bFiltered && pSections[Positions].compression != c_tokenNone )
			bufferBytes += (int64_t(filteredBytes) + pSections[Positions].decompressMargin + 7) & ~7;

		const int visitedOffset = int(bufferBytes);

		if( bFiltered )
			bufferBytes += pSections[Positions].entries;

		if( bufferBytes > INT_MAX - 8 )
		{
			_error( "Edgemap file decodes to more than can be read." );
			return nullptr;
		}

		MemStackBytes buffer( int(bufferBytes) + 8 );
		uint8_t * pBuffer = (uint8_t*) buffer.pBytes;

		// Decompressed or copied, in the order positions need.

		const uint8_t * pFilteredBegin = nullptr;
		const uint8_t * pFilteredEnd = nullptr;

		const int order[c_nbSections - 1] = { ColorIndex, Palette, Rows, Bands, Tints, Positions };

		for( int i : order )
		{
			const EdgemapFileSection& section = pSections[i];

			if( section.entries == 0 )
				continue;

			const bool bFilteredHere = (i == Positions && bFiltered);
			uint8_t * pDest = bFilteredHere ? pBuffer + filteredOffset : pBuffer + decodedOffset[i];
			const int maxBytes = bFilteredHere ? filteredBytes : decodedBytes[i];

			int bytes;

			if( section.compression != c_tokenNone )
			{
				Decompressor_p pDecompressor = Base::getDecompressor( section.compression );
				bytes = pDecompressor->decompress( pDest, pStored[i], pStored[i] + storedBytes[i] );

				if( bytes > maxBytes + section.decompressMargin )
				{
					_error( "Edgemap file has a section that decompresses to more than it should." );
					return nullptr;
				}
			}
			else if( bFilteredHere )
			{
				pDest = (uint8_t*) pStored[i];			// Read where it is.
				bytes = storedBytes[i];
			}
			else
			{
				std::memcpy( pDest, pStored[i], storedBytes[i] );
				bytes = storedBytes[i];
			}

			if( bFilteredHere )
			{
				pFilteredBegin = pDest;
				pFilteredEnd = pDest + bytes;
			}
			else if( i == Tints ? bytes > maxBytes : bytes != maxBytes )
			{
				_error( "Edgemap file has a section that decompresses to another size than it should." );
				return nullptr;
			}

			decodedBytes[i] = bytes;
		}

		spx * pPositions = (spx*) (pBuffer + decodedOffset[Positions]);
		const uint8_t * pColorIndex = pBuffer + decodedOffset[ColorIndex];
		Color * pPalette = (Color*) (pBuffer + decodedOffset[Palette]);
		uint32_t * pRows = (uint32_t*) (pBuffer + decodedOffset[Rows]);
		uint32_t * pBands = (uint32_t*) (pBuffer + decodedOffset[Bands]);
		uint8_t * pTints = pBuffer + decodedOffset[Tints];

		const int nPositions = pSections[Positions].entries;
		const int nColors = pSections[Palette].entries;
		const int nBands = pSections[Bands].entries;

		// In the byte order of the machine, positions last as their filter needs the bands.

		if( WAX_IS_BIG_ENDIAN )
		{
			swap16( pPalette, nColors * 4 );
			swap32( pRows, pSections[Rows].entries );
			swap32( pBands, nBands * 2 );
		}

		if( bFiltered )
		{
			if( !decodePositions( pPositions, nPositions, pFilteredBegin, pFilteredEnd, bSimple ? nullptr : pBands, nBands,
								  bSimple ? header.maxEdges : 0, pBuffer + visitedOffset ) )
			{
				_error( "Edgemap file has positions that the filter can't make out." );
				return nullptr;
			}
		}
		else if( WAX_IS_BIG_ENDIAN )
			swap32( pPositions, nPositions );

		// Colors and Tints.

		for( int i = 0 ; i < nColors ; i++ )
		{
			if( !pPalette[i].isValid() )
			{
				_error( "Edgemap file has a color with a channel outside 0 to 4096." );
				return nullptr;
			}
		}

		Tint_p tints[Edgemap::maxColors()];

		if( pSections[Tints].entries > 0 )
		{
			uint8_t * pTint = pTints;
			const uint8_t * pEnd = pTints + decodedBytes[Tints];

			for( int i = 0 ; i < nColors ; i++ )
			{
				const int bytes = tintBytes( pTint, pEnd, WAX_IS_BIG_ENDIAN );

				if( bytes < 0 )
				{
					_error( "Edgemap file has a Tint that isn't one." );
					return nullptr;
				}

				if( pTint[0] != 0 )
				{
					int bytesRead = 0;
					tints[i] = TintTools::deserializeTint( pTint, bytesRead );

					if( !tints[i] )
					{
						_error( "Edgemap file has a Tint that can't be made." );
						return nullptr;
					}
				}

				pTint += bytes;
			}

			if( pTint != pEnd )
			{
				_error( "Edgemap file has more in its Tints than the Tints." );
				return nullptr;
			}
		}

		// The edgemap.

		Edgemap::Blueprint bp;
		bp.colors = nColors;
		bp.edges = bSimple ? header.maxEdges : 0;
		bp.layout = Edgemap::Layout(header.layout);
		bp.size = { header.width, header.height };
		bp.tiling = header.tiling != 0;

		EdgemapFactory_p pFactory = m_pFactory ? m_pFactory : Base::defaultEdgemapFactory();

		if( !pFactory )
		{
			_error( "No edgemap factory to make the edgemap with: the blueprint has none and Base has no default one." );
			return nullptr;
		}

		Edgemap_p pEdgemap = pFactory->createEdgemap( bp );

		if( !pEdgemap )
			return nullptr;

		pEdgemap->setColors( 0, nColors, pPalette );

		if( pSections[Tints].entries > 0 )
			pEdgemap->setTints( 0, nColors, tints );

		if( bSimple )
		{
			const int nEdges = header.maxEdges;

			for( int i = 0 ; i < nEdges ; i++ )
			{
				if( pColorIndex[i] > nColors )
				{
					_error( "Edgemap file has an edge with a color its palette doesn't have." );
					return nullptr;
				}

				pEdgemap->setEdgeColor( i, pColorIndex[i] );
			}

			pEdgemap->importSamples( pPositions, 0, nEdges, 0, pEdgemap->nbSamples(), 1, nEdges );
		}
		else
		{
			Edgemap::Content content;

			content.pRows = pRows;
			content.nRows = pSections[Rows].entries;
			content.pBands = pBands;
			content.nBands = nBands;
			content.pPositions = pPositions;
			content.nPositions = nPositions;
			content.pEdgeColors = pColorIndex;
			content.nEdgeColors = pSections[ColorIndex].entries;

			if( !pEdgemap->importContent( content ) )
				return nullptr;
		}

		pEdgemap->setRenderEdges( header.renderEdges );

		return pEdgemap;
	}

	//____ _error() ___________________________________________________________

	bool EdgemapReader::_error( const char * pMessage )
	{
		Base::throwError( ErrorLevel::Error, ErrorCode::InvalidParam, pMessage, this, &TYPEINFO, __func__, __FILE__, __LINE__ );
		return false;
	}

} // namespace wax
