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
#ifndef WAX_METALRASTERMAP_DOT_H
#define WAX_METALRASTERMAP_DOT_H
#pragma once

#import "MetalKit/MetalKit.h"

#include <wax_gpurastermap.h>

namespace wax
{

	class MetalRastermap;
	typedef StrongPtr<MetalRastermap> MetalRastermap_p;
	typedef WeakPtr<MetalRastermap> MetalRastermap_wp;

	//____ MetalRastermap _____________________________________________________
	/**
	 * @brief Rastermap for MetalBackend.
	 *
	 * GpuRastermap fills in the buffer the shader reads, this class only creates it, as a
	 * shared buffer the CPU writes to directly.
	 */

	class MetalRastermap : public GpuRastermap
	{
		friend class MetalBackend;

	public:

		//.____ Creation __________________________________________

		static MetalRastermap_p	create( const Blueprint& blueprint );

		//.____ Identification __________________________________________

		const TypeInfo&     typeInfo(void) const override;
		const static TypeInfo   TYPEINFO;

	protected:

		MetalRastermap(const Blueprint& bp);
		~MetalRastermap();

		float *	_allocBuffer( size_t bytes ) override;
		void	_commitBuffer() override;

		id<MTLBuffer>   m_buffer = nil;			// What the shader reads.
		id<MTLBuffer>   m_newBuffer = nil;		// Made by _allocBuffer(), until _commitBuffer().
	};

} // namespace wax
#endif // WAX_METALRASTERMAP_DOT_H
