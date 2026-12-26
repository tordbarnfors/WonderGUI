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

#ifndef WG_SOFTGFX_DOT_H
#define WG_SOFTGFX_DOT_H
#pragma once

#include <wax_linearbackend.h>
#include <wax_referencebackend.h>
#include <wax_softbackend.h>
#include <wax_softdevicefactory.h>
#include <wax_softedgemap.h>
#include <wax_softedgemapfactory.h>
#include <wax_softformat.h>
#include <wax_softkernels_bgr565linear_base.h>
#include <wax_softkernels_bgr565linear_extras.h>
#include <wax_softkernels_bgr565srgb_base.h>
#include <wax_softkernels_bgr565srgb_extras.h>
#include <wax_softkernels_default.h>
#include <wax_softkernels_rgb555be_base.h>
#include <wax_softkernels_rgb555be_extras.h>
#include <wax_softkernels_tinylinear.h>
#include <wax_softkernelspec.h>
#include <wax_softsurface.h>
#include <wax_softsurfacefactory.h>
#include <wax_softwarpmap.h>
#include <wax_softwarpmapfactory.h>

#include <wg_wax.h>

//____ softgfx _______________________________________________________________
//
// Brings the Wax extension softgfx (software rendering) into the wg namespace,
// so its classes can be used as wg::SoftSurface etc.
//
// The project must also link the extension and have its folder among its
// include paths. Internal helpers of the extension are left out.

namespace wg
{

	//____ wax_linearbackend.h ___________________________________________________

	using wax::LinearBackend_p;
	using wax::LinearBackend_wp;
	using wax::LinearBackend;

	//____ wax_referencebackend.h ________________________________________________

	using wax::ReferenceBackend_p;
	using wax::ReferenceBackend_wp;
	using wax::ReferenceBackend;

	//____ wax_softbackend.h _____________________________________________________

	using wax::SoftBackend_p;
	using wax::SoftBackend_wp;
	using wax::SoftBackend;

	//____ wax_softdevicefactory.h _______________________________________________

	using wax::SoftDeviceFactory_p;
	using wax::SoftDeviceFactory_wp;
	using wax::SoftDeviceFactory;

	//____ wax_softedgemap.h _____________________________________________________

	using wax::SoftEdgemap_p;
	using wax::SoftEdgemap_wp;
	using wax::SoftEdgemap;

	//____ wax_softedgemapfactory.h ______________________________________________

	using wax::SoftEdgemapFactory_p;
	using wax::SoftEdgemapFactory_wp;
	using wax::SoftEdgemapFactory;

	//____ wax_softformat.h ______________________________________________________

	using wax::SoftFormat;
	using wax::toString;				// Again, for the overloads declared here.

	//____ wax_softkernels_bgr565linear_base.h ___________________________________

	using wax::addBaseSoftKernelsForBGR565LinearCanvas;

	//____ wax_softkernels_bgr565linear_extras.h _________________________________

	using wax::addExtraSoftKernelsForBGR565LinearCanvas;

	//____ wax_softkernels_bgr565srgb_base.h _____________________________________

	using wax::addBaseSoftKernelsForBGR565sRGBCanvas;

	//____ wax_softkernels_bgr565srgb_extras.h ___________________________________

	using wax::addExtraSoftKernelsForBGR565sRGBCanvas;

	//____ wax_softkernels_default.h _____________________________________________

	using wax::addDefaultSoftKernels;

	//____ wax_softkernels_rgb555be_base.h _______________________________________

	using wax::addBaseSoftKernelsForRGB555BECanvas;

	//____ wax_softkernels_rgb555be_extras.h _____________________________________

	using wax::addExtraSoftKernelsForRGB555BECanvas;

	//____ wax_softkernels_tinylinear.h __________________________________________

	using wax::addLinearTinySoftKernels;

	//____ wax_softkernelspec.h __________________________________________________

	using wax::CustomSoftBlitSpec;
	using wax::SoftKernelSpec;
	using wax::SoftBlitType;

	//____ wax_softsurface.h _____________________________________________________

	using wax::SoftSurface_p;
	using wax::SoftSurface_wp;
	using wax::SoftSurface;

	//____ wax_softsurfacefactory.h ______________________________________________

	using wax::SoftSurfaceFactory_p;
	using wax::SoftSurfaceFactory_wp;
	using wax::SoftSurfaceFactory;

	//____ wax_softwarpmap.h _____________________________________________________

	using wax::SoftWarpmap_p;
	using wax::SoftWarpmap_wp;
	using wax::SoftWarpmap;

	//____ wax_softwarpmapfactory.h ______________________________________________

	using wax::SoftWarpmapFactory_p;
	using wax::SoftWarpmapFactory_wp;
	using wax::SoftWarpmapFactory;
}

#endif //WG_SOFTGFX_DOT_H
