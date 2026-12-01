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

#ifndef WAX_DX12RASTERMAP_DOT_H
#define WAX_DX12RASTERMAP_DOT_H
#pragma once

#define NOMINMAX
#include <wax_gpurastermap.h>
#include <wax_dx12bufferpool.h>

#include <wrl.h>
#include <d3d12.h>

namespace wax
{

	class DX12Rastermap;
	typedef StrongPtr<DX12Rastermap> DX12Rastermap_p;
	typedef WeakPtr<DX12Rastermap> DX12Rastermap_wp;

	//____ DX12Rastermap __________________________________________________________
	/**
	 * @brief Rastermap for DX12Backend.
	 *
	 * GpuRastermap fills in the buffer the shader reads, which this class gets from
	 * DX12BufferPool.
	 */

	class DX12Rastermap : public GpuRastermap
	{
		friend class DX12Backend;

	public:

		//.____ Creation __________________________________________

		static DX12Rastermap_p	create(const Blueprint& blueprint);


		//.____ Identification __________________________________________

		const TypeInfo& typeInfo(void) const override;
		const static TypeInfo   TYPEINFO;

	protected:

		DX12Rastermap(const Blueprint& bp);
		~DX12Rastermap();

		float *	_allocBuffer( size_t bytes ) override;
		void	_commitBuffer() override;

		// Used by DX12Backend::setDevice() to move every rastermap from one device to
		// another. Our buffer only holds what Rastermap already has in memory, so
		// evacuating just lets go of it and migrating builds it anew.

		static void	_evacuateAll();
		static void	_migrateAll();

		void	_link();						// Into the list of live rastermaps.
		void	_unlink();

		// Where DX12Backend finds us.

		D3D12_GPU_VIRTUAL_ADDRESS	_gpuAddress() const { return DX12BufferPool::isValid(m_buffer) ? m_buffer.gpuAddress : 0; }

		DX12BufferPool::Buffer	m_buffer;			// Where m_pGpuData points.
		DX12BufferPool::Buffer	m_newBuffer;		// From _allocBuffer() until _commitBuffer().

		// All live rastermaps, linked through themselves, so they can be found when
		// the device has to be replaced.

		DX12Rastermap *	m_pPrevLive = nullptr;
		DX12Rastermap *	m_pNextLive = nullptr;

		static DX12Rastermap *	s_pFirstLive;
	};



} // namespace wax
#endif // WAX_DX12RASTERMAP_DOT_H
