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

#ifndef WG_METALGFX_DOT_H
#define WG_METALGFX_DOT_H
#pragma once

#include <wax_metalbackend.h>
#include <wax_metaldevicefactory.h>
#include <wax_metaledgemap.h>
#include <wax_metaledgemapfactory.h>
#include <wax_metalsurface.h>
#include <wax_metalsurfacefactory.h>
#include <wax_metalwarpmap.h>
#include <wax_metalwarpmapfactory.h>

#include <wg_wax.h>

//____ metalgfx ______________________________________________________________
//
// Brings the Wax extension metalgfx (Metal) into the wg namespace,
// so its classes can be used as wg::MetalBackend etc.
//
// The project must also link the extension and have its folder among its
// include paths. Internal helpers of the extension are left out.

namespace wg
{

	//____ wax_metalbackend.h ____________________________________________________

	using wax::MetalBackend_p;
	using wax::MetalBackend_wp;
	using wax::MetalBackend;

	//____ wax_metaldevicefactory.h ______________________________________________

	using wax::MetalDeviceFactory_p;
	using wax::MetalDeviceFactory_wp;
	using wax::MetalDeviceFactory;

	//____ wax_metaledgemap.h ____________________________________________________

	using wax::MetalEdgemap_p;
	using wax::MetalEdgemap_wp;
	using wax::MetalEdgemap;

	//____ wax_metaledgemapfactory.h _____________________________________________

	using wax::MetalEdgemapFactory_p;
	using wax::MetalEdgemapFactory_wp;
	using wax::MetalEdgemapFactory;

	//____ wax_metalsurface.h ____________________________________________________

	using wax::MetalSurface_p;
	using wax::MetalSurface_wp;
	using wax::MetalSurface;

	//____ wax_metalsurfacefactory.h _____________________________________________

	using wax::MetalSurfaceFactory_p;
	using wax::MetalSurfaceFactory_wp;
	using wax::MetalSurfaceFactory;

	//____ wax_metalwarpmap.h ____________________________________________________

	using wax::MetalWarpmap_p;
	using wax::MetalWarpmap_wp;
	using wax::MetalWarpmap;

	//____ wax_metalwarpmapfactory.h _____________________________________________

	using wax::MetalWarpmapFactory_p;
	using wax::MetalWarpmapFactory_wp;
	using wax::MetalWarpmapFactory;
}

#endif //WG_METALGFX_DOT_H
