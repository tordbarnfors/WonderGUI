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
#ifndef WAX_STREAMRASTERMAP_DOT_H
#define WAX_STREAMRASTERMAP_DOT_H
#pragma once

#include <wax_rastermap.h>
#include <wax_streamencoder.h>

namespace wax
{
	class StreamRastermap;
	typedef StrongPtr<StreamRastermap>	StreamRastermap_p;
	typedef WeakPtr<StreamRastermap>	StreamRastermap_wp;

	//____ StreamRastermap ____________________________________________________
	/**
	 * @brief Rastermap that is sent through a stream.
	 *
	 * What is set and written here is sent to the receiving end of the stream, which has a
	 * rastermap of its own for this one: colors and Tints as they are set, samples as they are
	 * imported, as they are afterwards, and the content of a rastermap with Layout::Complex as
	 * a whole each time it has been written, as it is kept, see Rastermap::Content.
	 *
	 * The content is kept here as well, for what reads it.
	 */

	class StreamRastermap : public Rastermap
	{
	public:

		//.____ Creation __________________________________________

		static StreamRastermap_p	create( StreamEncoder * pEncoder, const Blueprint& blueprint );

		//.____ Identification __________________________________________

		const TypeInfo&		typeInfo(void) const override;
		const static TypeInfo	TYPEINFO;

		uint16_t		inStreamId() const { return m_inStreamId; }

	protected:

		StreamRastermap( StreamEncoder * pEncoder, const Blueprint& bp );
		~StreamRastermap();

		void	_colorsUpdated(int begin, int end) override;
		void	_contentUpdated() override;
		void	_samplesUpdated(int sampleBegin, int sampleEnd) override;
		void	_edgeColorsUpdated() override;
		void	_renderEdgesUpdated() override;

		StreamEncoder_p		m_pEncoder;
		uint16_t			m_inStreamId = 0;		// Id of this rastermap in the stream.
	};

} // namespace wax
#endif // WAX_STREAMRASTERMAP_DOT_H
