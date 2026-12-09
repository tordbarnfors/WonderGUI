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

#ifndef WG_OPENGLGFX_DOT_H
#define WG_OPENGLGFX_DOT_H
#pragma once

#include <wax_glbackend.h>
#include <wax_gldevicefactory.h>
#include <wax_gledgemap.h>
#include <wax_gledgemapfactory.h>
#include <wax_glsurface.h>
#include <wax_glsurfacefactory.h>
#include <wax_glwarpmap.h>
#include <wax_glwarpmapfactory.h>

#include <wg_wax.h>

//____ openglgfx _____________________________________________________________
//
// Brings the Wax extension openglgfx (OpenGL) into the wg namespace,
// so its classes can be used as wg::GlBackend etc.
//
// The project must also link the extension and have its folder among its
// include paths. Internal helpers of the extension are left out.

namespace wg
{

	//____ wax_glbackend.h _______________________________________________________

	using wax::GlBackend_p;
	using wax::GlBackend_wp;
	using wax::GlBackend;

	//____ wax_gldevicefactory.h _________________________________________________

	using wax::GlDeviceFactory_p;
	using wax::GlDeviceFactory_wp;
	using wax::GlDeviceFactory;

	//____ wax_gledgemap.h _______________________________________________________

	using wax::GlEdgemap_p;
	using wax::GlEdgemap_wp;
	using wax::GlEdgemap;

	//____ wax_gledgemapfactory.h ________________________________________________

	using wax::GlEdgemapFactory_p;
	using wax::GlEdgemapFactory_wp;
	using wax::GlEdgemapFactory;

	//____ wax_glsurface.h _______________________________________________________

	using wax::GlSurface_p;
	using wax::GlSurface_wp;
	using wax::GlSurface;

	//____ wax_glsurfacefactory.h ________________________________________________

	using wax::GlSurfaceFactory_p;
	using wax::GlSurfaceFactory_wp;
	using wax::GlSurfaceFactory;

	//____ wax_glwarpmap.h _______________________________________________________

	using wax::GlWarpmap_p;
	using wax::GlWarpmap_wp;
	using wax::GlWarpmap;

	//____ wax_glwarpmapfactory.h ________________________________________________

	using wax::GlWarpmapFactory_p;
	using wax::GlWarpmapFactory_wp;
	using wax::GlWarpmapFactory;
}

#endif //WG_OPENGLGFX_DOT_H
