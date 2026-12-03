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
#include <wax_bitmapcache.h>
#include <wax_device.h>
#include <wax_base.h>

#include <algorithm>
#include <climits>
#include <cstdint>

namespace wax
{

	const TypeInfo BitmapCache::TYPEINFO = { "BitmapCache", &Object::TYPEINFO };

	const uint8_t		BitmapCache::s_categoryHeight[9] = { 8, 12, 16, 24, 32, 48, 64, 96, 128 };

	const uint8_t		BitmapCache::s_sizeToCategory[129] = { 0,0,0,0,0,0,0,0,0,
																1,1,1,1,
																2,2,2,2,
																3,3,3,3,3,3,3,3,
																4,4,4,4,4,4,4,4,
																5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,
																6,6,6,6,6,6,6,6,6,6,6,6,6,6,6,6,
																7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,
																8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8 };


	//____ Create _________________________________________________________________

	BitmapCache_p BitmapCache::create( int maxSize, SurfaceFactory * pFactory )
	{
		auto * pCache = new BitmapCache( maxSize, pFactory );
		return BitmapCache_p(pCache);
	}

	//____ constructor ____________________________________________________________

	BitmapCache::BitmapCache( int size, SurfaceFactory * pFactory )
	{
		m_cacheLimit	= size;
		m_pFactory		= pFactory;
	}

	//____ Destructor _____________________________________________________________

	BitmapCache::~BitmapCache()
	{
	}

	//____ typeInfo() _________________________________________________________

	const TypeInfo& BitmapCache::typeInfo(void) const
	{
		return TYPEINFO;
	}

	//____ setLimit() ____________________________________________________________

	void BitmapCache::setLimit(int maxBytes)
	{
		if (maxBytes < 0)
		{
			Base::throwError(ErrorLevel::SilentError, ErrorCode::InvalidParam, "You can not set cache to a negative size!", nullptr, &TYPEINFO, __func__, __FILE__, __LINE__);
			return;
		}

		m_cacheLimit = maxBytes;

		if (m_cacheLimit > 0 && m_cacheSize > m_cacheLimit)
			_truncateCache(m_cacheLimit);
	}

	//____ clear() _______________________________________________________________

	void BitmapCache::clear()
	{
		// Forget all cache references

		for (auto pListener : m_listeners)
			pListener->_cacheCleared();

		// Clear cache

		for (int kind = 0; kind < 2; kind++)
			for (int i = 0; i < 10; i++)
				m_cacheSurfaces[kind][i].clear();

		m_cacheSize = 0;
	}

	//____ addListener() ______________________________________________________

	void BitmapCache::addListener( BitmapCacheListener * pListener )
	{
		m_listeners.push_back(pListener);
	}

	//____ removeListener() ___________________________________________________

	void BitmapCache::removeListener( BitmapCacheListener * pListener )
	{
		if( pListener )
		{
			m_listeners.erase(std::remove(m_listeners.begin(), m_listeners.end(), pListener));
			if( m_listeners.empty() )
				clear();
		}
	}

	//____ getCacheSlot() _________________________________________________________
	/*
		Gives an area of the given size in a cache surface of the given format, Alpha_8
		for glyphs drawn in the color of the text or ARGB_8 for glyphs with colors of
		their own. If the cache grows beyond its limit, the oldest surfaces are removed.
	*/

	std::tuple<Surface_p, CoordI> BitmapCache::getCacheSlot( SizeI size, PixelFormat format )
	{
		int kind = format == PixelFormat::ARGB_8 ? 1 : 0;
		int category = size.h > 128 ? 9 : s_sizeToCategory[size.h];

		auto& surfaces = m_cacheSurfaces[kind][category];
		CacheSurf * pCacheSurf;

		if( category == 9  )
			pCacheSurf = _addCacheSurface( kind, category, size.w, size.h );
		else if( surfaces.empty() || surfaces.back().capacity - surfaces.back().used < size.w )
			pCacheSurf = _addCacheSurface( kind, category, std::max(1024, size.w), s_categoryHeight[category]);
		else
			pCacheSurf = &surfaces.back();

		int ofs = pCacheSurf->used;
		pCacheSurf->used += size.w;

		std::tuple<Surface_p, CoordI> slot = std::make_tuple(pCacheSurf->pSurface, CoordI(ofs,0));

		// Keep to the limit. The surface we just gave from is the newest, so it stays unless
		// it is all the cache has.

		if( m_cacheLimit > 0 && m_cacheSize > m_cacheLimit )
			_truncateCache(m_cacheLimit);

		return slot;
	}

	//____ nbSurfaces() __________________________________________________________

	int BitmapCache::nbSurfaces() const
	{
		int nb = 0;
		for( auto& kind : m_cacheSurfaces )
			for( auto& vec : kind )
				nb += int(vec.size());
		return nb;
	}

	//____ getSurfaces() _________________________________________________________

	std::vector<Surface_p> BitmapCache::getSurfaces() const
	{
		std::vector<Surface_p>	output;
		
		for( auto& kind : m_cacheSurfaces )
			for( const std::vector<CacheSurf>& vec : kind )
			{
				for( auto& entry : vec )
					output.push_back(entry.pSurface);
			}
		
		return output;
	}

	//____ _addCacheSurface() __________________________________________________

	BitmapCache::CacheSurf * BitmapCache::_addCacheSurface( int kind, int category, int width, int height )
	{
		auto pFactory = m_pFactory ? m_pFactory : Base::defaultSurfaceFactory();
		PixelFormat format = kind == 1 ? PixelFormat::ARGB_8 : PixelFormat::Alpha_8;

		Surface_p pSurf = pFactory->createSurface( WAXBP(Surface, _.format = format, _.size = {width,height}) );

		m_cacheSize += width * height * (kind == 1 ? 4 : 1);

		auto& surfaces = m_cacheSurfaces[kind][category];
		surfaces.emplace_back(pSurf,width,m_surfacesCreated++);

		for (auto pListener : m_listeners)
			pListener->_cacheSurfaceAdded(pSurf);

		return &surfaces.back();
	}

	//____ _truncateCache() ___________________________________________________

	void BitmapCache::_truncateCache(int maxSize)
	{
		Surface*	removedSurfaces[32];
		int			nRemovedSurfaces = 0;

		// Remove the oldest surfaces, but never the last one of the cache.

		while (m_cacheSize > maxSize && nRemovedSurfaces < 32 && nbSurfaces() > 1 )
		{
			uint32_t lowestCreationNb = UINT32_MAX;
			std::vector<CacheSurf> * pOldest = nullptr;

			for (auto& kind : m_cacheSurfaces)
				for (auto& vec : kind)
				{
					if (!vec.empty() && vec.front().creationNb < lowestCreationNb)
					{
						lowestCreationNb = vec.front().creationNb;
						pOldest = &vec;
					}
				}

			auto& toRemove = pOldest->front();

			SizeI pixels = toRemove.pSurface->pixelSize();
			m_cacheSize -= pixels.w * pixels.h * (toRemove.pSurface->pixelFormat() == PixelFormat::ARGB_8 ? 4 : 1);

			removedSurfaces[nRemovedSurfaces++] = toRemove.pSurface;
			pOldest->erase(pOldest->begin());
		}

		// Remove references to bitmaps in removed cache surfaces

		if( nRemovedSurfaces > 0 )
		{
			for (auto pListener : m_listeners)
				pListener->_cacheSurfacesRemoved(nRemovedSurfaces, removedSurfaces);
		}

		// Continue if we need to remove more than we could in this round.

		if (m_cacheSize > maxSize && nRemovedSurfaces == 32)
			_truncateCache(maxSize);
	}

} // namespace wax
