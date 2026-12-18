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
#ifndef	WAX_TYPES_DOT_H
#define WAX_TYPES_DOT_H
#pragma once

#include <cstdint>

namespace wax
{

#if defined(_WIN32)
#	if defined(_M_X64) || defined(_M_IX86)
#		define WAX_IS_BIG_ENDIAN 0
#		define WAX_IS_LITTLE_ENDIAN 1
#	endif
#else
	#if defined(__BYTE_ORDER__) && defined(__ORDER_BIG_ENDIAN__) && defined(__ORDER_LITTLE_ENDIAN__)
	#	 if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
	#		define WAX_IS_BIG_ENDIAN 1
	#		define WAX_IS_LITTLE_ENDIAN 0
	#	elif __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
	#		define WAX_IS_BIG_ENDIAN 0
	#		define WAX_IS_LITTLE_ENDIAN 1
	#	endif
	#else
	#	ifdef __BIG_ENDIAN__
	#		if __BIG_ENDIAN__
	#			define WAX_IS_BIG_ENDIAN 1
	#			define WAX_IS_LITTLE_ENDIAN 0
	#		endif
	#	endif

	#	ifdef __LITTLE_ENDIAN__
	#		if __LITTLE_ENDIAN__
	#			define WAX_IS_BIG_ENDIAN 0
	#			define WAX_IS_LITTLE_ENDIAN 1
	#		endif
	#	endif
	#endif
#endif


	#ifndef WAX_IS_BIG_ENDIAN
	#error Could not detect endianness. You need to define WAX_IS_BIG_ENDIAN and WAX_IS_LITTLE_ENDIAN in wax_types.h
	#define WAX_IS_BIG_ENDIAN 0
	#define WAX_IS_LITTLE_ENDIAN 0
	#endif


	#if INTPTR_MAX == INT64_MAX
	#		define	WAX_IS_64_BITS 1
	#elif INTPTR_MAX == INT32_MAX
	#		define WAX_IS_64_BITS 0	
	#else
	#error Could not detect if target is 32 or 64 bits. You need to manually set WAX_IS_64_BITS in wax_types.h
	#endif



//-----------------------------------------------------------------------------


// A floating point value that is NaN becomes min.

template<typename T, typename T2, typename T3> inline void limit(T& x, T2 min, T3 max) { if( !(x >= min) ) x = min; if( x > max) x = max; }

#define WAXBP(T, ...)\
	([&]{ wax::T::Blueprint _{}; __VA_ARGS__; return _; }())

#define WAXOVR(T, ...)\
([&]{ auto _ = T; __VA_ARGS__; return _; }())

#define WAXCREATE(T, ...)\
	wax::T::create([&]{ wax::T::Blueprint _{}; __VA_ARGS__; return _; }())



#define WAXTRACK(pObj) wax::Base::_trackObj(pObj, __FILE__, __LINE__ ) 


	//____ ErrorLevel ________________________________________________

	enum class ErrorLevel		//. autoExtras
	{
		Warning,
		SilentError,
		Error,
		Critical
	};

	//____ ErrorCode ____________________________________________________

	enum class ErrorCode			//. autoExtras
	{
		OutOfRange,
		InvalidIterator,
		InvalidParam,
		FailedPrerequisite,
		OpenGL,						// OpenGL has issued a GLerror
		Internal,
		SystemIntegrity,
		IllegalCall,
		ResourceExhausted,			// A limited internal resource has been exhausted
		RenderFailure,
		Performance,				// Only used with ErrorLevel::Warning for performance warnings.
		Other
	};



	//____ Bitmask ____________________________________________________

	template<typename T> class Bitmask
	{
	public:
	  Bitmask() { m_mask = 0; }
		Bitmask(T v) { m_mask = v; }

		inline void setBit(int index) { m_mask |= (T(1) << index); }
		inline void setBit(int index, bool value) { m_mask &= ~(T(1) << index); m_mask |= (T(value) << index); }
		inline bool bit(int index) const { return ((m_mask & (T(1) << index)) != 0); }
		inline void clearBit(int index) { m_mask &= ~(T(1) << index); }
		inline bool isEmpty() const { return m_mask == 0; }
		inline void flipBit(int index) { m_mask ^= (T(1) << index);  }

		inline Bitmask<T> operator=(const Bitmask<T>& r) { m_mask = r.m_mask; return *this; }
		inline Bitmask<T> operator=(T r) { m_mask = r; return *this; }

		inline Bitmask<T> operator&(const Bitmask<T>& r) { return Bitmask<T>(m_mask & r.m_mask); }
		inline Bitmask<T> operator|(const Bitmask<T>& r) { return Bitmask<T>(m_mask | r.m_mask); }
		inline Bitmask<T> operator^(const Bitmask<T>& r) { return Bitmask<T>(m_mask ^ r.m_mask); }
		inline Bitmask<T> operator~() { return Bitmask<T>(~m_mask); }

		inline Bitmask<T> operator&=(const Bitmask<T>& r) { m_mask &= r.m_mask; return *this; }
		inline Bitmask<T> operator|=(const Bitmask<T>& r) { m_mask |= r.m_mask; return *this; }
		inline Bitmask<T> operator^=(const Bitmask<T>& r) { m_mask ^= r.m_mask; return *this; }


		inline operator T() const { return m_mask; }

		T	 mask() const { return m_mask; }

	private:
		T	m_mask;
	};


	//____ TypeInfo __________________________________________________________

	struct TypeInfo
	{
		const char * className;
		const TypeInfo * pSuperClass;

		inline bool operator==(const TypeInfo& other) const { return (this == &other); }		// Same address is same structure.
		inline bool operator!=(const TypeInfo& other) const { return (this != &other); }		// Same address is same structure.
	};




//-----------------------------------------------------------------------------
// Defining the internal type "binalInt" which is a 32 or 64 bit integer with
// 15 and 24 binals respetively depending on if architecture is 32 or 64 bits.
// This is used internally for high-precision integer operations.

#if WAX_IS_64_BITS

	typedef int64_t binalInt;
/*
	const int64_t BINAL_MUL = 32768;
	const int64_t BINAL_SHIFT = 15;
	const int64_t BINAL_MASK = 0x7FFF;
*/
	const int64_t BINAL_MUL = 16777216;
	const int64_t BINAL_SHIFT = 24;
	const int64_t BINAL_MASK = 0xFFFFFF;

#else

	typedef int32_t binalInt;
	const int32_t BINAL_MUL = 32768;
	const int32_t BINAL_SHIFT = 15;
	const int32_t BINAL_MASK = 0x7FFF;

#endif

//-----------------------------------------------------------------------------

	typedef	float	pts;
	typedef int		spx;		// Measurement in 1/64th of a pixel, e.g. pixels with 6 binals.


	static const int spx_max = 0x70FFFFC0;	// On pixel boundary with margin for rounding operation.

	//____ TintMode ___________________________________________________________

	// DEPRECATED!!!

	enum class TintMode : uint8_t //.autoExtras
	{
		None = 0,
		Flat,
		GradientX,
		GradientY,
		GradientXY
	};

	//____ TintShape ___________________________________________________________

	// Shape of a Tint, e.g. how the position along the gradient is calculated for each pixel.

	enum class TintShape : uint8_t //.autoExtras
	{
		Linear = 0,		// Straight gradient from 'begin' to 'end', at any angle.
		Radial			// Round or elliptical gradient from 'center' out to 'radius'.
	};

	//____ TintSpread ___________________________________________________________

	// What a Tint does outside its 0.0 -> 1.0 range.

	enum class TintSpread : uint8_t //.autoExtras
	{
		Pad = 0,		// Continue with the color of the first/last stop.
		Repeat,			// Start over from the first stop.
		Reflect			// Go back and forth.
	};

	//____ TintRadius ___________________________________________________________

	// How the radius of a radial Tint relates to the rectangle it is placed in.

	enum class TintRadius : uint8_t //.autoExtras
	{
		Fit = 0,		// radius.w is relative to rect width and radius.h to rect height, giving an ellipse that follows the rect.
		Circle			// radius.w is relative to the shorter side of the rect and used for both axes, giving a circle. radius.h is ignored.
	};

	//____ BlendMode ____________________________________________________________

	// BlendModes control how blits and fills are blended against their backgrounds and how colors are blended against each other.
	// There are two groups of BlendModes.
	// The first one is for combining two surfaces into one and consists of Replace, Morph and Blend.
	// The second one is for manipulating RGB values of destination and therefore does not update the
	// destinations alpha channel (if any), unless the destination lacks RGB values, in which case the
	// alpha is manipulated instead.


	enum class BlendMode : uint8_t	//. autoExtras
	{
		Undefined,			///< Blitting: Defaults to Blend
							///< Color Blending: Defaults to ignore
							///< This value is used internally to distinguish undefined values from an explicitly set ignore,
		Ignore,				///< Blitting: No blitting performed.
							///< Color Blending: DstRGBA = DstRGBA
		Replace,			///< Blitting: Replaces destination with source, alpha included.
							///< Color Blending: DstRGBA = SrcRGBA
		Blend,				///< Blitting: Normal mode, source is placed over destination (Porter-Duff over).
							///< Color Blending: DstA = SrcA, DstRGB = SrcRGB + ((TintRGB-SrcRGB)*TintA/255)
		Add,				///< Blitting: Adds source RGB to destination RGB. Alpha of source and tint-color controls the strength. Destination alpha is kept.
							///< Color Blending: DstRGBA = SrcRGBA + TintRGBA
		Subtract,			///< Blitting: Subtracts source RGB from destination RGB. Alpha of source and tint-color controls the strength. Destination alpha is kept.
							///< Color Blending: DstRGBA = SrcRGBA - TintRGBA
		Multiply,			///< Blitting: Multiplies destination RGB with source RGB. Alpha of source and tint-color controls the strength. Destination alpha is kept.
							///< Color Blending: DstRGB = SrcRGBA * TintRGBA/255
		Invert,				///< Blitting: Inverts destination RGB, each channel by the amount given by the same channel of source and tint-color. Alpha of source and tint-color controls the strength. Destination alpha is kept.
							///< Color Blending: DstA = SrcA, DstRGB = ((255 - SrcRGB)*TintA + SrcRGB*(255-TintA))/255
		Min,				///< Blitting: Limits each RGB channel of destination to at most source. Alpha of source and tint-color controls the strength. Destination alpha is kept.
							///< Color Blending: DstRGBA = min(SrcRGBA,DstRGBA)
		Max,				///< Blitting: Raises each RGB channel of destination to at least source. Alpha of source and tint-color controls the strength. Destination alpha is kept.
							///< Color Blending: DstRGBA = max(SrcRGBA,DstRGBA)
		Morph,				///< Blitting: Cross-fades destination RGBA into source RGBA by morph factor, as premultiplied colors.
							///< Color Blending: A 50% mix of the two colors.
		BlendFixedColor		///< Blitting: Blend source against fixed color and replace destination with result.
							///< Color Blending: Same as Blend
	};



	//____ Alignment _____________________________________________________________

	enum class Alignment : uint8_t	//. autoExtras
	{
	   Begin,
	   Center,
	   End,
	   Justify
	};


	//____ Placement _____________________________________________________________

	enum class Placement : uint8_t	//. autoExtras
	{
		// Must be this specific order. Clockwise from upper left corner, center last. Must be in range 0-9
		Undefined,
		NorthWest,
		North,
		NorthEast,
		East,
		SouthEast,
		South,
		SouthWest,
		West,
		Center
	};

	//____ Direction ____________________________________________________________

	enum class Direction : uint8_t	//. autoExtras
	{
		Undefined,
		Up,
		Right,
		Down,
		Left
	};

	//____ Axis __________________________________________________________

	enum class Axis : uint8_t	//. autoExtras
	{
		Undefined,
		X,
		Y
	};

	//____ XSections _______________________________________________________

	enum class XSections : uint8_t
	{
		None	= 0,
		Left	= 1 << 0,
		Center	= 1 << 1,
		Right	= 1 << 2,
		All = Left | Center | Right
	};

	inline XSections operator|(XSections lhs, XSections rhs) {
		return static_cast<XSections>( static_cast<uint8_t>(lhs) | static_cast<uint8_t>(rhs) );
	}

	inline XSections operator&(XSections lhs, XSections rhs) {
		return static_cast<XSections>( static_cast<uint8_t>(lhs) & static_cast<uint8_t>(rhs) );
	}

	//____ YSections _______________________________________________________

	enum class YSections : uint8_t
	{
		None = 0,
		Top = 1 << 0,
		Center = 1 << 1,
		Bottom = 1 << 2,
		All = Top | Center | Bottom
	};

	inline YSections operator|(YSections lhs, YSections rhs) {
		return static_cast<YSections>( static_cast<uint8_t>(lhs) | static_cast<uint8_t>(rhs) );
	}

	inline YSections operator&(YSections lhs, YSections rhs) {
		return static_cast<YSections>( static_cast<uint8_t>(lhs) &	static_cast<uint8_t>(rhs) );
	}

	//____ SampleMethod ____________________________________________________________

	enum class SampleMethod : uint8_t	//. autoExtras
	{
		Nearest,
		Bilinear,
		Undefined			// Needs to be last! Default to Bilinear if it is accelerated, otherwise Nearest.
	};

	//____ PixelFormat _____________________________________________________________
	/**
	 * Organization of the channels of a pixel.
	 *
	 * Chunky formats are named after the order of their channels in a register, starting with
	 * the most significant bits. How that register is laid out in memory is decided by the byte
	 * order of the Surface (or PixelBuffer), which by default is the byte order of the system.
	 * ARGB_8 in little endian byte order therefore has its channels in the order B, G, R, A in memory.
	 *
	 * Formats say nothing about color space, that is decided separately by ColorSpace.
	 *
	 * Backends only need to support the formats up to and including BGR_565.
	 */

	enum class PixelFormat : uint8_t	//. autoExtras
	{
		Undefined,			///< Pixelformat is undefined.
		XRGB_8,				///< 8 bits each of padding, red, green and blue.
		ARGB_8,				///< 8 bits each of alpha, red, green and blue.
		Index_8,			///< 8 bits of index into the palette.
		Index_16,			///< 16 bits of index into the palette.
		Alpha_8,			///< 8 bits of alpha only.
		RGB_565,			///< 5 bits of red, 6 bits of green and 5 bits of blue.
		BGR_565,			///< 5 bits of blue, 6 bits of green and 5 bits of red.

		Bitplanes_1,		///< Index into palette, stored as 16 pixels wide words for each bitplane, lowest bitplane first.
		Bitplanes_2,
		Bitplanes_4,
		Bitplanes_5,
		Bitplanes_8,

		Bitplanes_A1_1,		///< Same as Bitplanes_1, preceeded by a one bit alpha plane.
		Bitplanes_A1_2,
		Bitplanes_A1_4,
		Bitplanes_A1_5,
		Bitplanes_A1_8,

		XRGB_16,			///< 16 bits each of padding, red, green and blue.
		ARGB_16				///< 16 bits each of alpha, red, green and blue.
	};

	//____ PixelType _________________________________________________________

	enum class PixelType		//. autoExtras
	{
		Chunky,						///< Normal pixel. All bits for a pixel are packed into same sequence of bytes.
		Index,						///< Pixels are color indexes into a palette.
		Bitplanes					///< Pixels are color indexes into a palette, stored in 16-bit bitplanes. Starting with lowest bitplane.
	};

	//____ ColorSpace ________________________________________________________
	/**
	 * Color space of the color channels of a Surface. Alpha is always linear.
	 *
	 * Colors given to Wax, as Color8 and Color, are always sRGB.
	 * Undefined is only used in blueprints, where it gives the default (sRGB).
	 */

	enum class ColorSpace : uint8_t	//. autoExtras
	{
		Undefined,
		Linear,
		sRGB
	};

	//____ PixelDescription _________________________________________________
	/**
	 * Layout of a pixel in memory.
	 *
	 * Describes pixels of any layout, also ones that don't match any PixelFormat,
	 * such as pixels read from image files.
	 *
	 * Masks are applied to the pixel read as a register of the specified size,
	 * with the specified byte order. For Bitplanes, bigEndian is the byte order of
	 * the 16-bit bitplane words.
	 */

	struct PixelDescription
	{
		// These constructors are needed for Clang to compile Util::pixelDescTab in C++11 setting.

		PixelDescription() {}
		constexpr PixelDescription(int _bits, PixelType _type, uint64_t _R_mask, uint64_t _G_mask, uint64_t _B_mask, uint64_t _A_mask, bool _bigEndian = (WAX_IS_BIG_ENDIAN == 1) ) :
		bits(_bits), type(_type), bigEndian(_bigEndian), R_mask(_R_mask), G_mask(_G_mask), B_mask(_B_mask), A_mask(_A_mask) {}

		bool operator==( const PixelDescription& k ) const
		{
			return ( bits == k.bits && type == k.type && bigEndian == k.bigEndian && R_mask == k.R_mask && G_mask == k.G_mask && B_mask == k.B_mask && A_mask == k.A_mask );
		}


		int			bits = 0;			///< Number of bits for the pixel, includes any non-used padding bits.
		PixelType	type = PixelType::Chunky;
		bool		bigEndian = (WAX_IS_BIG_ENDIAN == 1);	///< Byte order of the pixels. Defaults to the byte order of the system.

		uint64_t	R_mask = 0;			///< bitmask for getting the red bits out of chunky pixel
		uint64_t	G_mask = 0;			///< bitmask for getting the green bits out of chunky pixel
		uint64_t	B_mask = 0;			///< bitmask for getting the blue bits out of chunky pixel
		uint64_t	A_mask = 0;			///< bitmask for getting the alpha bits out of chunky pixel
	};

	//____ GfxFlip ____________________________________________________________

	enum class GfxFlip : uint8_t	//. autoExtras
	{
		None = 0,
		FlipX,
		FlipY,
		Rot90,
		Rot90FlipX,
		Rot90FlipY,
		Rot180,
		Rot180FlipX,
		Rot180FlipY,
		Rot270,
		Rot270FlipX,
		Rot270FlipY,
	};

	//____ Transform _________________________________________________________

	struct Transform
	{
		float	xx, xy;		// Increment of X and Y position in source when increasing destination along X-axis
		float	yx, yy;		// Increment of X and Y position in source when increasing destination along Y-axis
	};

	//____ TransitionCurve ________________________________________________________

	enum class TransitionCurve	//. autoExtras
	{
		Linear,
		EaseIn,
		EaseOut,
		EaseInOut,
		Bezier,
		Parametric

	};


	//____ CanvasRef ____________________________________________________________

	enum class CanvasRef			//.autoExtras
	{
		None,
		Default,
		Canvas_1,
		Canvas_2,
		Canvas_3,
		Canvas_4,
		Canvas_5,
		Canvas_6,
		Canvas_7,
		Canvas_8,
		Canvas_9,
		Canvas_10,
		Canvas_11,
		Canvas_12,
		Canvas_13,
		Canvas_14,
		Canvas_15,
		Canvas_16,
		Canvas_17,
		Canvas_18,
		Canvas_19,
		Canvas_20,
		Canvas_21,
		Canvas_22,
		Canvas_23,
		Canvas_24,
		Canvas_25,
		Canvas_26,
		Canvas_27,
		Canvas_28,
		Canvas_29,
		Canvas_30,
		Canvas_31,
		Canvas_32
	};

	//____ SampleOrigo _____________________________________________________________

	enum class SampleOrigo			//.autoExtras
	{
		Top,				// Origo at top, increasing values goes down.
		MiddleUp,			// Origo at middle, increasing values goes up.
		MiddleDown,			// Origo at middle, increasing values goes down.
		Bottom				// Origo at bottom, increasing values goes up.
	};

	//____ Compression ___________________________________________________________

	enum class Compression			//.autoExtras
	{
		None,
		SpxU8I,
		Spx16B,
		Spx16I
	};

	//____ LineCapShape ___________________________________________________________

	enum class LineCapShape : uint8_t	//. autoExtras
	{
		None,				// No cap: whole-pixel endpoint, cut along the minor axis, see LineCap.
		Flat,				// Cut square to the line at the endpoint.
		Square,				// Cut square to the line, half a thickness beyond the endpoint.
		Round,				// Half disc around the endpoint.
		Vertical,			// Cut along a vertical line through the endpoint.
		Horizontal,			// Cut along a horizontal line through the endpoint.
		Spear				// Pointed tip on the endpoint.
	};

} // namespace wax

#include <wax_enumextras.h>

#endif // WAX_TYPES_DOT_H
