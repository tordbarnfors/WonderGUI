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

#ifndef WG_SDLGPUGFX_DOT_H
#define WG_SDLGPUGFX_DOT_H
#pragma once

#include <wax_sdlgpubackend.h>
#include <wax_sdlgpucontext.h>
#include <wax_sdlgpuedgemap.h>
#include <wax_sdlgpuedgemapfactory.h>
#include <wax_sdlgpusurface.h>
#include <wax_sdlgpusurfacefactory.h>
#include <wax_sdlgpuwarpmap.h>
#include <wax_sdlgpuwarpmapfactory.h>

#include <wg_wax.h>

//____ sdlgpugfx _____________________________________________________________
//
// Brings the Wax extension sdlgpugfx (SDL GPU) into the wg namespace,
// so its classes can be used as wg::SdlGpuBackend etc.
//
// The project must also link the extension and have its folder among its
// include paths. Internal helpers of the extension are left out.

namespace wg
{

	//____ wax_sdlgpubackend.h ___________________________________________________

	using wax::SdlGpuBackend_p;
	using wax::SdlGpuBackend_wp;
	using wax::SdlGpuBackend;

	//____ wax_sdlgpucontext.h ___________________________________________________

	using wax::SdlGpuContext;

	//____ wax_sdlgpuedgemap.h ___________________________________________________

	using wax::SdlGpuEdgemap_p;
	using wax::SdlGpuEdgemap_wp;
	using wax::SdlGpuEdgemap;

	//____ wax_sdlgpuedgemapfactory.h ____________________________________________

	using wax::SdlGpuEdgemapFactory_p;
	using wax::SdlGpuEdgemapFactory_wp;
	using wax::SdlGpuEdgemapFactory;

	//____ wax_sdlgpusurface.h ___________________________________________________

	using wax::SdlGpuSurface_p;
	using wax::SdlGpuSurface_wp;
	using wax::SdlGpuSurface;

	//____ wax_sdlgpusurfacefactory.h ____________________________________________

	using wax::SdlGpuSurfaceFactory_p;
	using wax::SdlGpuSurfaceFactory_wp;
	using wax::SdlGpuSurfaceFactory;

	//____ wax_sdlgpuwarpmap.h ___________________________________________________

	using wax::SdlGpuWarpmap_p;
	using wax::SdlGpuWarpmap_wp;
	using wax::SdlGpuWarpmap;

	//____ wax_sdlgpuwarpmapfactory.h ____________________________________________

	using wax::SdlGpuWarpmapFactory_p;
	using wax::SdlGpuWarpmapFactory_wp;
	using wax::SdlGpuWarpmapFactory;
}

#endif //WG_SDLGPUGFX_DOT_H
