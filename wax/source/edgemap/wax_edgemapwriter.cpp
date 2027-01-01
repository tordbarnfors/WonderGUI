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
#include <wax_edgemapwriter.h>
#include <wax_tinttools.h>
#include <wax_base.h>

#include <cstring>
#include <algorithm>

namespace wax
{
	const TypeInfo EdgemapWriter::TYPEINFO = { "EdgemapWriter", &Object::TYPEINFO };

	//____ create() ___________________________________________________________

	EdgemapWriter_p EdgemapWriter::create( const Blueprint& blueprint )
	{
		return EdgemapWriter_p( new EdgemapWriter(blueprint) );
	}

	//____ constructor ________________________________________________________

	EdgemapWriter::EdgemapWriter( const Blueprint& bp )
	{
		m_pCompressors[0] = bp.positionCompressor;
		m_pCompressors[1] = bp.colorIndexCompressor;
		m_pCompressors[2] = bp.paletteCompressor;
		m_pCompressors[3] = bp.rowCompressor;
		m_pCompressors[4] = bp.bandCompressor;
		m_pCompressors[5] = bp.tintCompressor;
		m_pCompressors[6] = bp.extrasCompressor;

		m_pFilters[0] = bp.positionFilter;
		m_pFilters[1] = bp.colorIndexFilter;
		m_pFilters[2] = bp.paletteFilter;
		m_pFilters[3] = bp.rowFilter;
		m_pFilters[4] = bp.bandFilter;
		m_pFilters[5] = bp.tintFilter;
		m_pFilters[6] = bp.extrasFilter;

		if( bp.finalizer )
			setFinalizer( bp.finalizer );
	}

	//____ typeInfo() _________________________________________________________

	const TypeInfo& EdgemapWriter::typeInfo(void) const
	{
		return TYPEINFO;
	}

	//____ writeEdgemapToStream() _____________________________________________

	bool EdgemapWriter::writeEdgemapToStream( std::ostream& stream, Edgemap * pEdgemap, int extraDataSize, const char * pExtraData )
	{
		int fileBytes, bufferBytes;
		char * pFile = _encode( pEdgemap, extraDataSize, pExtraData, fileBytes, bufferBytes );

		if( !pFile )
			return false;

		stream.write( pFile, fileBytes );

		Base::memStackFree( bufferBytes );
		return stream.good();
	}

	//____ writeEdgemapToBlob() _______________________________________________

	Blob_p EdgemapWriter::writeEdgemapToBlob( Edgemap * pEdgemap, int extraDataSize, const char * pExtraData )
	{
		int fileBytes, bufferBytes;
		char * pFile = _encode( pEdgemap, extraDataSize, pExtraData, fileBytes, bufferBytes );

		if( !pFile )
			return nullptr;

		Blob_p pBlob = Blob::create( fileBytes );
		std::memcpy( pBlob->data(), pFile, fileBytes );

		Base::memStackFree( bufferBytes );
		return pBlob;
	}

	//____ _encode() __________________________________________________________
	/*
		One buffer, in four parts: room for the whole header, the data of the sections after
		it, a scratch area where each section is made little-endian, and one where it is filtered
		if it is to be compressed too. The header is stored last, right before the data, as only
		then is it known how much of it is stored.
	*/

	char * EdgemapWriter::_encode( Edgemap * pEdgemap, int extraDataSize, const char * pExtraData, int& fileBytes, int& bufferBytes )
	{
		if( !pEdgemap )
		{
			Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "No edgemap to write.", this, &TYPEINFO, __func__, __FILE__, __LINE__);
			return nullptr;
		}

		if( extraDataSize < 0 || (extraDataSize > 0 && !pExtraData) )
		{
			Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "Extra data has a negative size or is missing.", this, &TYPEINFO, __func__, __FILE__, __LINE__);
			return nullptr;
		}

		using namespace EdgemapFile;

		const bool bSimple = pEdgemap->layout() == Edgemap::Layout::Simple;
		const Edgemap::Content content = pEdgemap->content();
		const int nColors = pEdgemap->nbColors();

		// What each section is, as kept.

		struct Source
		{
			const void *	pData;
			int				entries;
			int				entryBytes;
		};

		const int nPositions = bSimple ? pEdgemap->nbSamples() * pEdgemap->rowEdges() : content.nPositions;
		const spx * pPositions = bSimple ? pEdgemap->samples(0) : content.pPositions;

		Source sources[c_nbSections] =
		{
			{ pPositions, nPositions, 4 },
			{ content.pEdgeColors, content.nEdgeColors, 1 },
			{ pEdgemap->colors(), nColors, 8 },
			{ content.pRows, bSimple ? 0 : content.nRows, 4 },
			{ content.pBands, bSimple ? 0 : content.nBands, 8 },
			{ nullptr, pEdgemap->hasTints() ? nColors : 0, 0 },			// Serialized in the scratch area.
			{ pExtraData, extraDataSize, 1 }
		};

		// Most each section can take, as it is, filtered and compressed.

		int scratchBytes = 0;
		int filteredBytes = 0;
		int dataBytes = 0;

		for( int i = 0 ; i < c_nbSections ; i++ )
		{
			int bytes;
			if( i == 5 )
				bytes = sources[i].entries * TintTools::c_maxSerializedTintBytes;
			else
				bytes = sources[i].entries * sources[i].entryBytes;

			scratchBytes = std::max( scratchBytes, bytes );

			if( bytes > 0 && m_pFilters[i] )
			{
				bytes = m_pFilters[i]->maxFilteredSize( bytes );

				if( m_pCompressors[i] )
					filteredBytes = std::max( filteredBytes, bytes );
			}

			if( bytes > 0 && m_pCompressors[i] )
				bytes = m_pCompressors[i]->maxCompressedSize( bytes );

			dataBytes += bytes + 3;
		}

		const int headerRoom = int(sizeof(EdgemapFileHeader));
		const int scratchOffset = (headerRoom + dataBytes + 7) & ~7;
		const int filteredOffset = (scratchOffset + scratchBytes + 7) & ~7;
		bufferBytes = filteredOffset + filteredBytes;

		char * pBuffer = Base::memStackAlloc( bufferBytes );
		uint8_t * pScratch = (uint8_t*) pBuffer + scratchOffset;
		uint8_t * pFiltered = (uint8_t*) pBuffer + filteredOffset;

		// The sections.

		EdgemapFileHeader header;
		EdgemapFileSection * pSections = EdgemapFile::sections(header);
		int32_t * pSectionBytes = EdgemapFile::sectionBytes(header);

		uint8_t * pWrite = (uint8_t*) pBuffer + headerRoom;
		int lastSection = 2;										// Positions, ColorIndex and Palette are always there.

		for( int i = 0 ; i < c_nbSections ; i++ )
		{
			const Source& source = sources[i];

			if( source.entries == 0 )
				continue;

			// Little-endian, into the scratch area.

			int rawBytes;

			if( i == 5 )
			{
				uint8_t * p = pScratch;

				for( int c = 0 ; c < nColors ; c++ )
				{
					int bytes = TintTools::serializeTint( pEdgemap->tints()[c], p );

					if( WAX_IS_BIG_ENDIAN )
						tintBytes( p, p + bytes, true );

					p += bytes;
				}

				rawBytes = int(p - pScratch);
			}
			else
			{
				rawBytes = source.entries * source.entryBytes;
				std::memcpy( pScratch, source.pData, rawBytes );

				if( WAX_IS_BIG_ENDIAN )
				{
					if( i == 2 )
						swap16( pScratch, source.entries * 4 );
					else if( i == 0 || i == 3 || i == 4 )
						swap32( pScratch, rawBytes / 4 );
				}
			}

			// Filtered, directly to its place if it isn't to be compressed.

			const uint8_t * pData = pScratch;
			int storedBytes = rawBytes;

			if( m_pFilters[i] )
			{
				uint8_t * pDest = m_pCompressors[i] ? pFiltered : pWrite;

				storedBytes = m_pFilters[i]->filter( pDest, pScratch, pScratch + rawBytes );
				pSections[i].filter = m_pFilters[i]->idToken();
				pData = pDest;

				if( storedBytes < rawBytes )
				{
					Base::memStackFree( bufferBytes );
					Base::throwError(ErrorLevel::Error, ErrorCode::Other, "A filter failed to filter a section of the edgemap, or made it smaller, which filters may not.", this, &TYPEINFO, __func__, __FILE__, __LINE__);
					return nullptr;
				}
			}

			// Compressed or copied to its place.

			if( m_pCompressors[i] )
			{
				storedBytes = m_pCompressors[i]->compress( pWrite, pData, pData + storedBytes );
				pSections[i].compression = m_pCompressors[i]->idToken();

				if( storedBytes <= 0 )
				{
					Base::memStackFree( bufferBytes );
					Base::throwError(ErrorLevel::Error, ErrorCode::Other, "A compressor failed to compress a section of the edgemap.", this, &TYPEINFO, __func__, __FILE__, __LINE__);
					return nullptr;
				}
			}
			else if( pData != pWrite )
				std::memcpy( pWrite, pData, storedBytes );

			const int padding = (4 - (storedBytes & 3)) & 3;

			for( int p = 0 ; p < padding ; p++ )
				pWrite[storedBytes + p] = 0;

			pWrite += storedBytes + padding;

			pSections[i].entries = source.entries;
			pSections[i].paddingBytes = int8_t(padding);
			pSectionBytes[i] = storedBytes + padding;

			lastSection = std::max( lastSection, i );
		}

		// The header, as much of it as is needed, right before the data.

		header.headerBytes = int16_t(c_sectionsOffset + (lastSection + 1) * int(sizeof(EdgemapFileSection)));
		header.width = pEdgemap->pixelSize().w;
		header.height = pEdgemap->pixelSize().h;
		header.layout = uint8_t(pEdgemap->layout());
		header.flags = uint8_t((pEdgemap->isTiling() ? c_flagTiling : 0) | (pEdgemap->axis() == Axis::Y ? c_flagAxisY : 0));
		header.maxEdges = uint8_t(bSimple ? pEdgemap->rowEdges() : std::min( pEdgemap->maxEdges(), 255 ));
		header.renderEdges = uint8_t(std::min( pEdgemap->renderEdges(), 255 ));

		const int headerBytes = header.headerBytes;

		if( WAX_IS_BIG_ENDIAN )
			swapHeader( header );

		char * pFile = pBuffer + headerRoom - headerBytes;
		std::memcpy( pFile, &header, headerBytes );

		fileBytes = int((char*) pWrite - pFile);
		return pFile;
	}

} // namespace wax
