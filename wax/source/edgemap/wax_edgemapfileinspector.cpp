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
#include <wax_edgemapfileinspector.h>
#include <wax_compression.h>
#include <wax_filter.h>
#include <wax_base.h>

#include <cstring>

namespace wax
{
	const TypeInfo EdgemapFileInspector::TYPEINFO = { "EdgemapFileInspector", &Object::TYPEINFO };

	//____ create() ___________________________________________________________

	EdgemapFileInspector_p EdgemapFileInspector::create( const void * pEdgemapFileInMemory, int nBytes )
	{
		return _create( pEdgemapFileInMemory, nBytes, nullptr );
	}

	EdgemapFileInspector_p EdgemapFileInspector::create( const Blob * pBlob )
	{
		if( !pBlob )
		{
			Base::throwError( ErrorLevel::Error, ErrorCode::InvalidParam, "No blob to inspect.", nullptr, &TYPEINFO, __func__, __FILE__, __LINE__ );
			return nullptr;
		}

		return _create( pBlob->data(), int(pBlob->size()), pBlob );
	}

	//____ _create() __________________________________________________________

	EdgemapFileInspector_p EdgemapFileInspector::_create( const void * pFile, int nBytes, const Blob * pBlob )
	{
		EdgemapFileHeader header;
		char message[EdgemapFile::c_messageRoom];

		const char * pError = EdgemapFile::readHeader( pFile, nBytes, header );

		if( !pError )
			pError = EdgemapFile::checkHeader( header, nBytes - header.headerBytes, false, message );

		if( pError )
		{
			Base::throwError( ErrorLevel::Error, ErrorCode::InvalidParam, pError, nullptr, &TYPEINFO, __func__, __FILE__, __LINE__ );
			return nullptr;
		}

		return EdgemapFileInspector_p( new EdgemapFileInspector( (const uint8_t*) pFile, header, pBlob ) );
	}

	//____ constructor ________________________________________________________

	EdgemapFileInspector::EdgemapFileInspector( const uint8_t * pFile, const EdgemapFileHeader& header, const Blob * pBlob )
	{
		m_header = header;
		m_pFile = pFile;
		m_pBlob = const_cast<Blob*>(pBlob);
	}

	//____ typeInfo() _________________________________________________________

	const TypeInfo& EdgemapFileInspector::typeInfo(void) const
	{
		return TYPEINFO;
	}

	//____ edgemapBlueprint() _________________________________________________

	Edgemap::Blueprint EdgemapFileInspector::edgemapBlueprint() const
	{
		const bool bSimple = m_header.layout == uint8_t(Edgemap::Layout::Simple);

		Edgemap::Blueprint bp;
		bp.axis = EdgemapFile::axis(m_header);
		bp.colors = m_header.palette.entries;
		bp.edges = bSimple ? m_header.maxEdges : 0;
		bp.layout = Edgemap::Layout(m_header.layout);
		bp.size = { m_header.width, m_header.height };
		bp.tiling = EdgemapFile::isTiling(m_header);
		return bp;
	}

	//____ fileBytes() ________________________________________________________

	int EdgemapFileInspector::fileBytes() const
	{
		return EdgemapFile::sectionOffset( m_header, EdgemapFile::c_nbSections );
	}

	//____ sectionOffset() ____________________________________________________

	int EdgemapFileInspector::sectionOffset( Section section ) const
	{
		return EdgemapFile::sectionOffset( m_header, int(section) );
	}

	//____ sectionBytes() _____________________________________________________

	int EdgemapFileInspector::sectionBytes( Section section ) const
	{
		return EdgemapFile::sectionBytes(m_header)[int(section)] - EdgemapFile::sections(m_header)[int(section)].paddingBytes;
	}

	//____ sectionEntries() ___________________________________________________

	int EdgemapFileInspector::sectionEntries( Section section ) const
	{
		return EdgemapFile::sections(m_header)[int(section)].entries;
	}

	//____ isSectionFiltered() ________________________________________________

	bool EdgemapFileInspector::isSectionFiltered( Section section ) const
	{
		return EdgemapFile::sections(m_header)[int(section)].filter != EdgemapFile::c_tokenNone;
	}

	//____ isSectionCompressed() ______________________________________________

	bool EdgemapFileInspector::isSectionCompressed( Section section ) const
	{
		return EdgemapFile::sections(m_header)[int(section)].compression != EdgemapFile::c_tokenNone;
	}

	//____ extraData() ________________________________________________________
	/*
		Decompressed into a buffer, if it is compressed, and then unfiltered or copied into a Blob
		of the size the header says.
	*/

	Blob_p EdgemapFileInspector::extraData() const
	{
		const EdgemapFileSection& section = m_header.extraData;

		if( section.entries == 0 )
			return nullptr;

		const bool bFiltered = section.filter != EdgemapFile::c_tokenNone;
		const bool bCompressed = section.compression != EdgemapFile::c_tokenNone;

		Unfilter_p pUnfilter = bFiltered ? Base::getUnfilter( section.filter ) : nullptr;
		Decompressor_p pDecompressor = bCompressed ? Base::getDecompressor( section.compression ) : nullptr;

		if( (bFiltered && !pUnfilter) || (bCompressed && !pDecompressor) )
		{
			char message[EdgemapFile::c_messageRoom];

			if( bFiltered && !pUnfilter )
				EdgemapFile::unknownToken( message, "unfilter", section.filter );
			else
				EdgemapFile::unknownToken( message, "decompress", section.compression );

			Base::throwError( ErrorLevel::Error, ErrorCode::FailedPrerequisite, message, this, &TYPEINFO, __func__, __FILE__, __LINE__ );
			return nullptr;
		}

		const uint8_t * pBegin = m_pFile + sectionOffset( Section::ExtraData );
		int bytes = sectionBytes( Section::ExtraData );

		const int maxBytes = bFiltered ? pUnfilter->maxFilteredSize( section.entries ) : section.entries;		// Decompressed.
		const int bufferBytes = bCompressed ? maxBytes + section.decompressMargin : 0;
		char * pBuffer = bCompressed ? Base::memStackAlloc( bufferBytes ) : nullptr;

		if( bCompressed )
		{
			bytes = pDecompressor->decompress( pBuffer, pBegin, pBegin + bytes );
			pBegin = (const uint8_t*) pBuffer;
		}

		Blob_p pBlob;

		if( bytes >= 0 && bytes <= maxBytes )
		{
			pBlob = Blob::create( section.entries );

			if( bFiltered )
				bytes = pUnfilter->unfilter( pBlob->data(), section.entries, pBegin, pBegin + bytes );
			else if( bytes == section.entries )
				std::memcpy( pBlob->data(), pBegin, bytes );
		}

		if( bCompressed )
			Base::memStackFree( bufferBytes );

		if( bytes != section.entries )
		{
			Base::throwError( ErrorLevel::Error, ErrorCode::InvalidParam, "Extra data of the edgemap file decodes to another size than it should.", this, &TYPEINFO, __func__, __FILE__, __LINE__ );
			return nullptr;
		}

		return pBlob;
	}

} // namespace wax
