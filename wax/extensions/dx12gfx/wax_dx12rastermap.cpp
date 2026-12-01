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


#include <wax_dx12rastermap.h>
#include <wax_dx12backend.h>
#include <wax_tinttools.h>
#include <wax_base.h>

#include <cstring>
#include <cwchar>
#include <algorithm>
#include <utility>

namespace wax
{

	const TypeInfo DX12Rastermap::TYPEINFO = { "DX12Rastermap", &GpuRastermap::TYPEINFO };

	DX12Rastermap *  DX12Rastermap::s_pFirstLive = nullptr;


	//____ create() ______________________________________________________________

	DX12Rastermap_p	DX12Rastermap::create(const Blueprint& blueprint)
	{
		if (!_validateBlueprint(blueprint))
			return nullptr;

		return DX12Rastermap_p(new DX12Rastermap(blueprint));
	}

	//____ constructor ___________________________________________________________

	DX12Rastermap::DX12Rastermap(const Blueprint& bp) : GpuRastermap(bp)
	{
		_link();

		// Nothing can be created on a lost device. The rastermap is left without a
		// buffer, as when creating one fails, and DX12Backend draws nothing for it
		// until a new device is set, which gives it one, see _migrateAll().

		if( DX12Backend::isDeviceLost() )
			return;

		if( !DX12Backend::device() )
		{
			Base::throwError(ErrorLevel::Error, ErrorCode::FailedPrerequisite,
				"No D3D12 device set. DX12Backend must be created before any rastermap.",
				this, &TYPEINFO, __func__, __FILE__, __LINE__);
			return;
		}

		_createContent();
	}

	//____ destructor ____________________________________________________________

	DX12Rastermap::~DX12Rastermap()
	{
		_unlink();

		DX12BufferPool::free(m_newBuffer);
		DX12BufferPool::free(m_buffer);
	}

	//____ _evacuateAll() ________________________________________________________

	void DX12Rastermap::_evacuateAll()
	{
		// Everything in the buffer is worked out from what Rastermap keeps in memory,
		// so nothing is lost.

		for( DX12Rastermap * p = s_pFirstLive; p; p = p->m_pNextLive )
		{
			DX12BufferPool::free(p->m_newBuffer);
			DX12BufferPool::free(p->m_buffer);
			p->m_pGpuData = nullptr;
		}
	}

	//____ _migrateAll() _________________________________________________________

	void DX12Rastermap::_migrateAll()
	{
		if( !DX12Backend::device() )
			return;

		for( DX12Rastermap * p = s_pFirstLive; p; p = p->m_pNextLive )
		{
			if( !DX12BufferPool::isValid(p->m_buffer) )
				p->_createContent();
		}
	}

	//____ _link() _______________________________________________________________

	void DX12Rastermap::_link()
	{
		m_pNextLive = s_pFirstLive;

		if( s_pFirstLive )
			s_pFirstLive->m_pPrevLive = this;

		s_pFirstLive = this;
	}

	//____ _unlink() _____________________________________________________________

	void DX12Rastermap::_unlink()
	{
		if( m_pPrevLive )
			m_pPrevLive->m_pNextLive = m_pNextLive;
		else
			s_pFirstLive = m_pNextLive;

		if( m_pNextLive )
			m_pNextLive->m_pPrevLive = m_pPrevLive;

		m_pPrevLive = nullptr;
		m_pNextLive = nullptr;
	}

	//____ typeInfo() ____________________________________________________________

	const TypeInfo& DX12Rastermap::typeInfo(void) const
	{
		return TYPEINFO;
	}

	//____ _allocBuffer() ________________________________________________________
	//
	//TODO: There is one buffer and two frames in flight, so importing samples can
	// change what the GPU is still reading for the previous frame.
	//
	// Nothing can be created on a lost device, or without one. The rastermap is then
	// left with the buffer it has, or without one, as when creating one fails, and
	// DX12Backend draws nothing for it.

	float * DX12Rastermap::_allocBuffer( size_t bytes )
	{
		DX12BufferPool::free(m_newBuffer);

		if( !DX12BufferPool::alloc(int(bytes), m_newBuffer) )
			return nullptr;

		return (float*) m_newBuffer.pData;
	}

	//____ _commitBuffer() _______________________________________________________
	//
	// The GPU may still be reading the buffer we had, which the pool waits for before
	// it hands out its memory again.

	void DX12Rastermap::_commitBuffer()
	{
		DX12BufferPool::free(m_buffer);

		m_buffer = m_newBuffer;
		m_newBuffer = DX12BufferPool::Buffer();
	}

} // namespace wax
