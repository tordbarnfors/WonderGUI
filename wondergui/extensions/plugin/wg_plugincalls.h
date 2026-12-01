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
#ifndef	WG_PLUGINCALLS_DOT_H
#define	WG_PLUGINCALLS_DOT_H
#pragma once

#include <wg_plugininterface.h>
#include <wax_tint.h>
#include <wg_types.h>

namespace wg
{

	class PluginCalls
	{
	public:

		//.____ Internal __________________________________________
		
		static wg_bitmapcache_calls*	bitmapCache;
		static wg_bitmapfont_calls*		bitmapFont;
		static wg_canvaslayers_calls*	canvasLayers;
		static wg_font_calls*			font;
		static wg_object_calls*			object;
		static wg_gfxdevice_calls*		gfxDevice;
//		static wg_streambuffer_calls*	streamBuffer;
//		static wg_streamplayer_calls*	streamPlayer;
//		static wg_streampump_calls*		streamPump;
//		static wg_streamreader_calls*	streamReader;
		static wg_surface_calls*		surface;
		static wg_surfacefactory_calls* surfaceFactory;
		static wg_edgemap_calls*		edgemap;
		static wg_edgemapfactory_calls*edgemapFactory;
		static wg_hostbridge_calls*		hostBridge;
		static wg_plugincapsule_calls*	pluginCapsule;
		static wg_blurbrush_calls*		blurbrush;
		static wg_tint_calls*			tint;
		static wg_warpmap_calls*		warpmap;
		static wg_warpmapfactory_calls*	warpmapFactory;
		static wg_rastermap_calls*		rastermap;
		static wg_rastermapfactory_calls*	rastermapFactory;

		static bool _init(wg_plugin_interface* pCallsCollection);

		// Tints are objects on both sides. These make a host copy of a plugin Tint
		// and the other way around, through TintTools serialization.

		static wax_obj	_hostTint(Tint* pTint);				// Returns retained object, null for null.
		static Tint_p	_localTint(wax_obj hostTint);		// Null for null.
	};


} // namespace wg
#endif //WG_PLUGINCALLS_DOT_H
