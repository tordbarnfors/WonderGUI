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
#ifndef WAX_EDGEMAPREADER_DOT_H
#define WAX_EDGEMAPREADER_DOT_H
#pragma once

#include <istream>

#include <wax_edgemapfileheader.h>
#include <wax_edgemapfactory.h>
#include <wax_blob.h>

namespace wax
{
	class EdgemapReader;
	typedef	StrongPtr<EdgemapReader>	EdgemapReader_p;
	typedef	WeakPtr<EdgemapReader>		EdgemapReader_wp;

	//____ EdgemapReader ______________________________________________________
	/**
	 * @brief Reads edgemaps from edgemap files (.wedg), see wax_edgemapfileheader.h.
	 *
	 * The edgemap is made by the factory of the blueprint, or the default edgemap factory of
	 * Base if there is none, and gets the colors, Tints, render edges and content of the file.
	 * Extra data is left for the application to read, see EdgemapFileInspector.
	 *
	 * An edgemap can have been saved with a flip it is to be drawn with, see EdgemapWriter. pFlip,
	 * if given, gets it, GfxFlip::None for a file without one. It is left as it is on failure.
	 *
	 * A file is not trusted. All of it is checked before the edgemap is made, and what is not
	 * as it should be is reported as an error, and nothing is returned. What a Decompressor
	 * writes is not checked until it has written it, see KNOWN_ISSUES.md.
	 */

	class EdgemapReader : public Object
	{
	public:

		//.____ Blueprint _________________________________________________________

		struct Blueprint
		{
			EdgemapFactory_p	factory;
			Finalizer_p			finalizer = nullptr;
		};

		//.____ Creation __________________________________________________________

		static EdgemapReader_p	create() { return create( Blueprint() ); }
		static EdgemapReader_p	create( const Blueprint& blueprint );

		//.____ Identification ____________________________________________________

		const TypeInfo&			typeInfo(void) const override;
		const static TypeInfo	TYPEINFO;

		//.____ Misc ______________________________________________________________

		Edgemap_p		readEdgemapFromStream( std::istream& stream, GfxFlip * pFlip = nullptr );
		Edgemap_p		readEdgemapFromBlob( const Blob * pBlob, GfxFlip * pFlip = nullptr );
		Edgemap_p		readEdgemapFromMemory( const char * pData, int nBytes, GfxFlip * pFlip = nullptr );

	protected:

		EdgemapReader( const Blueprint& bp );
		virtual ~EdgemapReader() {}

		Edgemap_p		_createEdgemap( const EdgemapFileHeader& header, const char * pData, GfxFlip * pFlip );
		bool			_error( const char * pMessage );

		EdgemapFactory_p	m_pFactory;
	};

} // namespace wax

#endif //WAX_EDGEMAPREADER_DOT_H
