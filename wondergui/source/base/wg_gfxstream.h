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

#ifndef WG_GFXSTREAM_DOT_H
#define WG_GFXSTREAM_DOT_H
#pragma once

#include <wax_gfxstream.h>
#include <wax_mirrorsurface.h>
#include <wax_mirrorsurfacefactory.h>
#include <wax_remotesurface.h>
#include <wax_remotesurfacefactory.h>
#include <wax_streambackend.h>
#include <wax_streambuffer.h>
#include <wax_streamdecoder.h>
#include <wax_streamdevicefactory.h>
#include <wax_streamedgemap.h>
#include <wax_streamedgemapfactory.h>
#include <wax_streamencoder.h>
#include <wax_streamlogger.h>
#include <wax_streamloopwrapper.h>
#include <wax_streammerger.h>
#include <wax_streamplayer.h>
#include <wax_streampump.h>
#include <wax_streamreader.h>
#include <wax_streamsink.h>
#include <wax_streamsource.h>
#include <wax_streamsplitter.h>
#include <wax_streamtrimbackend.h>
#include <wax_streamwarpmap.h>
#include <wax_streamwarpmapfactory.h>
#include <wax_streamwrapper.h>
#include <wax_streamwriter.h>

#include <wg_wax.h>

//____ gfxstream _____________________________________________________________
//
// Brings the Wax extension gfxstream (streaming of graphics) into the wg namespace,
// so its classes can be used as wg::GfxStreamEncoder etc.
//
// The Stream classes are prefixed Gfx in wg: wax::StreamEncoder is
// wg::GfxStreamEncoder. GfxStream, MirrorSurface and RemoteSurface keep
// their names.
//
// The project must also link the extension and have its folder among its
// include paths. Internal helpers of the extension are left out.

namespace wg
{

	//____ wax_gfxstream.h _______________________________________________________

	using wax::GfxStream;
	using wax::toString;				// Again, for the overloads declared here.

	//____ wax_mirrorsurface.h ___________________________________________________

	using wax::MirrorSurface_p;
	using wax::MirrorSurface_wp;
	using wax::MirrorSurface;

	//____ wax_mirrorsurfacefactory.h ____________________________________________

	using wax::MirrorSurfaceFactory_p;
	using wax::MirrorSurfaceFactory_wp;
	using wax::MirrorSurfaceFactory;

	//____ wax_remotesurface.h ___________________________________________________

	using wax::RemoteSurface_p;
	using wax::RemoteSurface_wp;
	using wax::RemoteSurface;

	//____ wax_remotesurfacefactory.h ____________________________________________

	using wax::RemoteSurfaceFactory_p;
	using wax::RemoteSurfaceFactory_wp;
	using wax::RemoteSurfaceFactory;

	//____ wax_streambackend.h ___________________________________________________

	using GfxStreamBackend_p = wax::StreamBackend_p;
	using GfxStreamBackend_wp = wax::StreamBackend_wp;
	using GfxStreamBackend = wax::StreamBackend;

	//____ wax_streambuffer.h ____________________________________________________

	using GfxStreamBuffer_p = wax::StreamBuffer_p;
	using GfxStreamBuffer_wp = wax::StreamBuffer_wp;
	using GfxStreamBuffer = wax::StreamBuffer;

	//____ wax_streamdecoder.h ___________________________________________________

	using GfxStreamDecoder_p = wax::StreamDecoder_p;
	using GfxStreamDecoder_wp = wax::StreamDecoder_wp;
	using GfxStreamDecoder = wax::StreamDecoder;

	//____ wax_streamdevicefactory.h _____________________________________________

	using GfxStreamDeviceFactory_p = wax::StreamDeviceFactory_p;
	using GfxStreamDeviceFactory_wp = wax::StreamDeviceFactory_wp;
	using GfxStreamDeviceFactory = wax::StreamDeviceFactory;

	//____ wax_streamedgemap.h ___________________________________________________

	using GfxStreamEdgemap_p = wax::StreamEdgemap_p;
	using GfxStreamEdgemap_wp = wax::StreamEdgemap_wp;
	using GfxStreamEdgemap = wax::StreamEdgemap;

	//____ wax_streamedgemapfactory.h ____________________________________________

	using GfxStreamEdgemapFactory_p = wax::StreamEdgemapFactory_p;
	using GfxStreamEdgemapFactory_wp = wax::StreamEdgemapFactory_wp;
	using GfxStreamEdgemapFactory = wax::StreamEdgemapFactory;

	//____ wax_streamencoder.h ___________________________________________________

	using GfxStreamEncoder_p = wax::StreamEncoder_p;
	using GfxStreamEncoder_wp = wax::StreamEncoder_wp;
	using GfxStreamEncoder = wax::StreamEncoder;

	//____ wax_streamlogger.h ____________________________________________________

	using GfxStreamLogger_p = wax::StreamLogger_p;
	using GfxStreamLogger_wp = wax::StreamLogger_wp;
	using GfxStreamLogger = wax::StreamLogger;

	//____ wax_streamloopwrapper.h _______________________________________________

	using GfxStreamLoopWrapper_p = wax::StreamLoopWrapper_p;
	using GfxStreamLoopWrapper_wp = wax::StreamLoopWrapper_wp;
	using GfxStreamLoopWrapper = wax::StreamLoopWrapper;

	//____ wax_streammerger.h ____________________________________________________

	using GfxStreamMerger_p = wax::StreamMerger_p;
	using GfxStreamMerger_wp = wax::StreamMerger_wp;
	using GfxStreamMerger = wax::StreamMerger;

	//____ wax_streamplayer.h ____________________________________________________

	using GfxStreamPlayer_p = wax::StreamPlayer_p;
	using GfxStreamPlayer_wp = wax::StreamPlayer_wp;
	using GfxStreamPlayer = wax::StreamPlayer;

	//____ wax_streampump.h ______________________________________________________

	using GfxStreamPump_p = wax::StreamPump_p;
	using GfxStreamPump_wp = wax::StreamPump_wp;
	using GfxStreamPump = wax::StreamPump;

	//____ wax_streamreader.h ____________________________________________________

	using GfxStreamReader_p = wax::StreamReader_p;
	using GfxStreamReader_wp = wax::StreamReader_wp;
	using GfxStreamReader = wax::StreamReader;

	//____ wax_streamsink.h ______________________________________________________

	using GfxStreamSink_p = wax::StreamSink_p;
	using GfxStreamSink = wax::StreamSink;

	//____ wax_streamsource.h ____________________________________________________

	using GfxStreamSource_p = wax::StreamSource_p;
	using GfxStreamSource = wax::StreamSource;

	//____ wax_streamsplitter.h __________________________________________________

	using GfxStreamSplitter_p = wax::StreamSplitter_p;
	using GfxStreamSplitter_wp = wax::StreamSplitter_wp;
	using GfxStreamSplitter = wax::StreamSplitter;

	//____ wax_streamtrimbackend.h _______________________________________________

	using GfxStreamTrimBackend_p = wax::StreamTrimBackend_p;
	using GfxStreamTrimBackend_wp = wax::StreamTrimBackend_wp;
	using GfxStreamTrimBackend = wax::StreamTrimBackend;

	//____ wax_streamwarpmap.h ___________________________________________________

	using GfxStreamWarpmap_p = wax::StreamWarpmap_p;
	using GfxStreamWarpmap_wp = wax::StreamWarpmap_wp;
	using GfxStreamWarpmap = wax::StreamWarpmap;

	//____ wax_streamwarpmapfactory.h ____________________________________________

	using GfxStreamWarpmapFactory_p = wax::StreamWarpmapFactory_p;
	using GfxStreamWarpmapFactory_wp = wax::StreamWarpmapFactory_wp;
	using GfxStreamWarpmapFactory = wax::StreamWarpmapFactory;

	//____ wax_streamwrapper.h ___________________________________________________

	using GfxStreamWrapper_p = wax::StreamWrapper_p;
	using GfxStreamWrapper_wp = wax::StreamWrapper_wp;
	using GfxStreamWrapper = wax::StreamWrapper;

	//____ wax_streamwriter.h ____________________________________________________

	using GfxStreamWriter_p = wax::StreamWriter_p;
	using GfxStreamWriter_wp = wax::StreamWriter_wp;
	using GfxStreamWriter = wax::StreamWriter;
}

#endif //WG_GFXSTREAM_DOT_H
