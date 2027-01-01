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
		Decompressed into a Blob of the size the header says, with room for the margin of the
		Decompressor, which the Blob then doesn't have.
	*/

	Blob_p EdgemapFileInspector::extraData() const
	{
		const EdgemapFileSection& section = m_header.extraData;

		if( section.entries == 0 )
			return nullptr;

		const uint8_t * pBegin = m_pFile + sectionOffset( Section::ExtraData );
		const uint8_t * pEnd = pBegin + sectionBytes( Section::ExtraData );

		if( section.compression == EdgemapFile::c_tokenNone )
		{
			Blob_p pBlob = Blob::create( section.entries );
			std::memcpy( pBlob->data(), pBegin, section.entries );
			return pBlob;
		}

		Decompressor_p pDecompressor = Base::getDecompressor( section.compression );

		if( !pDecompressor )
		{
			char message[] = "Don't know how to decompress 'XXXX'.";
			std::memcpy( &message[30], &section.compression, 4 );
			Base::throwError( ErrorLevel::Error, ErrorCode::FailedPrerequisite, message, this, &TYPEINFO, __func__, __FILE__, __LINE__ );
			return nullptr;
		}

		char * pBuffer = Base::memStackAlloc( section.entries + section.decompressMargin );
		const int bytes = pDecompressor->decompress( pBuffer, pBegin, pEnd );

		Blob_p pBlob;

		if( bytes == section.entries )
		{
			pBlob = Blob::create( section.entries );
			std::memcpy( pBlob->data(), pBuffer, section.entries );
		}
		else
			Base::throwError( ErrorLevel::Error, ErrorCode::InvalidParam, "Extra data of the edgemap file decompresses to another size than it should.", this, &TYPEINFO, __func__, __FILE__, __LINE__ );

		Base::memStackFree( section.entries + section.decompressMargin );
		return pBlob;
	}

} // namespace wax
