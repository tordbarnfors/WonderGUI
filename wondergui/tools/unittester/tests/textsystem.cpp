#include <string.h>

#include "textsystem.h"

#include <wondergui.h>
#include <wax_freetypefont.h>
#include <wax_device_gen2.h>
#include <wax_softbackend.h>
#include <wax_softkernels_default.h>
#include <wax_softsurface.h>
#include <wax_softsurfacefactory.h>
#include <wax_c_font.h>

#include <vector>
#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <new>

using namespace wg;
using namespace wax;

//____ Counting allocations ___________________________________________________
//
// Replaces the global operator new of the test program, to count allocations while
// g_bCountAllocations is set. Only C++ allocations are seen, not those by malloc in
// C libraries.

static std::atomic<int>		g_allocations{0};
static std::atomic<bool>	g_bCountAllocations{false};

// On Linux, allocations by the device are left out, as it records each frame into new
// vectors, so that what text allocates while drawing can be seen.

#if defined(__GLIBC__)
#	include <execinfo.h>
#	define WG_TEST_SEES_DEVICE 1

static bool isFromDevice()
{
	void * frames[32];
	int n = backtrace( frames, 32 );
	char ** pSymbols = backtrace_symbols( frames, n );		// Allocated by malloc, not counted.
	bool bDevice = false;
	for( int i = 0 ; pSymbols && i < n && !bDevice ; i++ )
		bDevice = std::strstr( pSymbols[i], "DeviceGen2" ) != nullptr;
	std::free( pSymbols );
	return bDevice;
}
#else
#	define WG_TEST_SEES_DEVICE 0
static bool isFromDevice() { return false; }
#endif

static bool	g_bSkipDevice = false;

static void countAllocation()
{
	if( !g_bCountAllocations )
		return;

	g_bCountAllocations = false;
	if( !g_bSkipDevice || !isFromDevice() )
		g_allocations++;
	g_bCountAllocations = true;
}

void * operator new( std::size_t size )
{
	countAllocation();
	void * p = std::malloc( size ? size : 1 );
	if( !p )
		throw std::bad_alloc();
	return p;
}

void * operator new[]( std::size_t size )
{
	countAllocation();
	void * p = std::malloc( size ? size : 1 );
	if( !p )
		throw std::bad_alloc();
	return p;
}

void operator delete( void * p ) noexcept { std::free(p); }
void operator delete[]( void * p ) noexcept { std::free(p); }
void operator delete( void * p, std::size_t ) noexcept { std::free(p); }
void operator delete[]( void * p, std::size_t ) noexcept { std::free(p); }

template<class F>
static int allocationsIn( F&& f )
{
	g_allocations = 0;
	g_bCountAllocations = true;
	f();
	g_bCountAllocations = false;
	return g_allocations;
}


//____ TestText _______________________________________________________________
//
// Minimal TextItem so tests can drive a TextLayout directly.

//____ Shaping into vectors ___________________________________________________

// The tests look at all glyphs of a text at once, so they shape into vectors, a few
// glyphs at a time to also try the shaping that goes on in more calls. shapeAll() shapes
// with the font and its backup fonts and makes runs of the glyphs of each font,
// shapeGlyphsAll() shapes with the font alone.

struct GlyphRun
{
	Font *	pFont = nullptr;
	int		begin = 0;					// Glyphs of the run in the vector.
	int		end = 0;
};

template<class F>
static void shapeGlyphsAll( F pFont, const ShapeSpec& spec, std::vector<ShapedGlyph>& glyphs, int bufferSize = 7 )
{
	std::vector<ShapedGlyph> buffer( bufferSize );
	int done = 0;
	int total = 0;
	do
	{
		int n = FontInternals::shapeGlyphs( &*pFont, spec, done, buffer.data(), bufferSize, true, total );
		glyphs.insert( glyphs.end(), buffer.begin(), buffer.begin() + n );
		done += n;
		if( n == 0 )
			break;
	} while( done < total );
}

template<class F>
static void shapeAll( F pFont, const ShapeSpec& spec, std::vector<ShapedGlyph>& glyphs, std::vector<GlyphRun>& runs, int bufferSize = 7 )
{
	std::vector<ShapedGlyph> buffer( bufferSize );
	ShapeCursor	cursor;
	int			nbGlyphs;
	while( (nbGlyphs = pFont->shape( spec, cursor, buffer.data(), bufferSize )) > 0 )
	{
		for( int i = 0 ; i < nbGlyphs ; i++ )
		{
			Font * pGlyphFont = pFont->glyphFont( buffer[i].id );
			int index = int(glyphs.size());
			glyphs.push_back( buffer[i] );

			if( !runs.empty() && runs.back().pFont == pGlyphFont && runs.back().end == index )
				runs.back().end++;
			else
				runs.push_back( { pGlyphFont, index, index + 1 } );
		}
	}
}

class TestText : public TextItem
{
public:
	TestText( TextLayout * pLayout, TextStyle * pStyle, std::string_view text, SizeSPX size = { 10000*64, 1000*64 } )
		: m_pLayout(pLayout), m_pStyle(pStyle), m_text(text), m_size(size)
	{
		m_pLayout->addText(this);
	}

	~TestText()
	{
		m_pLayout->removeText(this);
	}

	void setText( std::string_view text )
	{
		int removed = int(m_text.size());
		m_text = text;
		m_pLayout->onTextModified(this, 0, removed, int(m_text.size()));
	}

	void replace( int ofs, int nRemove, std::string_view text )
	{
		m_text.replace( ofs, nRemove, text );
		m_pLayout->onTextModified(this, ofs, nRemove, int(text.size()));
	}

	const std::string& text() const { return m_text; }

	void setSize( SizeSPX size )
	{
		SizeSPX oldSize = m_size;
		m_size = size;
		m_pLayout->onResized(this, size, oldSize, 64, 64);
	}

	int	nbLines() const
	{
		int lines = 0;
		while( m_pLayout->lineBegin(this, lines) >= 0 )
			lines++;
		return lines;
	}

	TextLayout *	m_pLayout;

	bool		bCaret = false;
	int			caretOfs = 0;
	CaretSide	caretSide = CaretSide::Auto;

private:
	SizeSPX		_textSize() const override { return m_size; }
	State		_textState() const override { return State::Default; }
	TextStyle * _textStyle() const override { return m_pStyle; }

	const std::string& _text() const override { return m_text; }

	bool		_caretVisible() const override { return bCaret; }
	int			_caretOffset() const override { return caretOfs; }
	CaretSide	_caretSide() const override { return caretSide; }
	std::tuple<int, int>	_selectedText() const override { return std::make_tuple(0,0); }

	void		_mapperRequestRender() override {}
	void		_mapperRequestRender(const RectSPX& rect) override {}
	void		_mapperRequestResize() override {}

	int			_scale() const override { return 64; }

	TextStyle *	m_pStyle;
	std::string	m_text;
	SizeSPX		m_size;
};



TextSystemTest::TextSystemTest()
{
	ADD_TEST(utf8Test);
	ADD_TEST(caretNavigationTest);
	ADD_TEST(lineBreakTest);
	ADD_TEST(wrapTest);
	ADD_TEST(hitTestTest);
	ADD_TEST(wordNavigationTest);
	ADD_TEST(renderTest);
	ADD_TEST(componentEditTest);
	ADD_TEST(numberLayoutTest);
	ADD_TEST(markdownMarkersTest);
	ADD_TEST(markdownBlocksTest);
	ADD_TEST(markdownLinksTest);
	ADD_TEST(markdownSourceModeTest);
	ADD_TEST(markdownRenderTest);
	ADD_TEST(sizeScaleTest);
	ADD_TEST(decorationTest);
	ADD_TEST(graphemeTest);
	ADD_TEST(shapingTest);
	ADD_TEST(fallbackTest);
	ADD_TEST(shapedLayoutTest);
	ADD_TEST(graphemeCaretTest);
	ADD_TEST(unicodeWordTest);
	ADD_TEST(unicodeLineBreakTest);
	ADD_TEST(bidiTest);
	ADD_TEST(colorGlyphTest);
	ADD_TEST(bitmapCacheTest);
	ADD_TEST(fontFeatureTest);
	ADD_TEST(variableFontTest);
	ADD_TEST(compositionTest);
	ADD_TEST(spaceTest);
	ADD_TEST(bidiEditTest);
	ADD_TEST(editConsistencyTest);
	ADD_TEST(alignmentTest);
	ADD_TEST(lineMeasureTest);
	ADD_TEST(chunkedShapingTest);
	ADD_TEST(simpleRulesTest);
	ADD_TEST(numberFormatTest);
	ADD_TEST(allocationTest);
}

TextSystemTest::~TextSystemTest()
{
}

bool TextSystemTest::init(std::ostream& output)
{
	return true;
}

//____ _createStyle() _________________________________________________________

TextStyle_p TextSystemTest::_createStyle( int size )
{
	auto pBlob = loadBlob("resources/NotoSans-Regular.ttf");
	if( !pBlob )
		return nullptr;

	auto pFont = FreeTypeFont::create(pBlob);
	return WGCREATE(TextStyle, _.color = Color::White, _.font = pFont, _.size = size);
}

//____ _loadFont() ___________________________________________________________

Font_p TextSystemTest::_loadFont( const char * pPath, const std::vector<Font_p>& backupFonts )
{
	auto pBlob = loadBlob(pPath);
	if( !pBlob )
		return nullptr;

	return FreeTypeFont::create( WAXBP(FreeTypeFont, _.backupFonts = backupFonts, _.blob = pBlob) );
}

//____ utf8Test() _____________________________________________________________

bool TextSystemTest::utf8Test(std::ostream& output)
{
	std::string s = "a\xC3\x85\xE2\x82\xAC\xF0\x9F\x98\x80";		// "aÅ€😀", 1, 2, 3 and 4 bytes.

	TEST_ASSERT(s.size() == 10);
	TEST_ASSERT(Utf8::isValid(s));
	TEST_ASSERT(Utf8::countCodepoints(s) == 4);

	int ofs = 0;
	TEST_ASSERT(Utf8::decode(s, ofs) == 'a' && ofs == 1);
	TEST_ASSERT(Utf8::decode(s, ofs) == 0xC5 && ofs == 3);
	TEST_ASSERT(Utf8::decode(s, ofs) == 0x20AC && ofs == 6);
	TEST_ASSERT(Utf8::decode(s, ofs) == 0x1F600 && ofs == 10);

	TEST_ASSERT(Utf8::next(s, 1) == 3 && Utf8::next(s, 6) == 10 && Utf8::next(s, 10) == 10);
	TEST_ASSERT(Utf8::prev(s, 10) == 6 && Utf8::prev(s, 3) == 1 && Utf8::prev(s, 0) == 0);
	TEST_ASSERT(Utf8::alignToCodepoint(s, 2) == 1 && Utf8::alignToCodepoint(s, 9) == 6);
	TEST_ASSERT(Utf8::offsetOfCodepoint(s, 3) == 6);

	TEST_ASSERT(Utf8::fromUtf32(Utf8::toUtf32(s)) == s);
	TEST_ASSERT(Utf8::fromUtf16(Utf8::toUtf16(s)) == s);
	TEST_ASSERT(Utf8::toUtf16(s).size() == 5);					// Emoji needs a surrogate pair.

	// Broken, overlong, surrogate and out of range sequences.

	std::string bad = "a\xC3" "b\xE2\x82" "\xC0\xAF" "\xED\xA0\x80" "\xF4\x90\x80\x80" "c";
	TEST_ASSERT(!Utf8::isValid(bad));

	std::string clean = Utf8::sanitize(std::string_view(bad));
	TEST_ASSERT(Utf8::isValid(clean));

	// Stepping back and forth through invalid text must agree.

	int nbCodepoints = 0;
	for( int i = 0 ; i < int(bad.size()) ; i = Utf8::next(bad, i) )
	{
		TEST_ASSERT(Utf8::prev(bad, Utf8::next(bad, i)) == i);
		nbCodepoints++;
	}
	TEST_ASSERT(nbCodepoints == Utf8::countCodepoints(bad));

	return true;
}

//____ caretNavigationTest() __________________________________________________

bool TextSystemTest::caretNavigationTest(std::ostream& output)
{
	auto pStyle = _createStyle();
	TEST_ASSERT(pStyle != nullptr);

	auto pLayout = PlainTextLayout::create();

	// "Hå 😀\nrad två"
	//  H(0) å(1-2) space(3) 😀(4-7) \n(8) r(9) a(10) d(11) space(12) t(13) v(14) å(15-16) length 17

	TestText text( pLayout, pStyle, "H\xC3\xA5 \xF0\x9F\x98\x80\nrad tv\xC3\xA5" );

	std::vector<int> positions = { 0, 1, 3, 4, 8, 9, 10, 11, 12, 13, 14, 15, 17 };

	spx wanted = -1;
	int ofs = 0;
	for( size_t i = 1 ; i < positions.size() ; i++ )
	{
		ofs = pLayout->caretRight(&text, ofs, wanted);
		TEST_ASSERT(ofs == positions[i]);
	}
	TEST_ASSERT(pLayout->caretRight(&text, ofs, wanted) == 17);

	for( int i = int(positions.size()) - 2 ; i >= 0 ; i-- )
	{
		ofs = pLayout->caretLeft(&text, ofs, wanted);
		TEST_ASSERT(ofs == positions[i]);
	}
	TEST_ASSERT(pLayout->caretLeft(&text, 0, wanted) == 0);

	// Lines

	TEST_ASSERT(text.nbLines() == 2);
	TEST_ASSERT(pLayout->charLine(&text, 0) == 0);
	TEST_ASSERT(pLayout->charLine(&text, 8) == 0);
	TEST_ASSERT(pLayout->charLine(&text, 9) == 1);
	TEST_ASSERT(pLayout->charLine(&text, 17) == 1);			// Virtual terminator belongs to last line.
	TEST_ASSERT(pLayout->lineBegin(&text, 1) == 9);
	TEST_ASSERT(pLayout->lineEnd(&text, 0) == 9);
	TEST_ASSERT(pLayout->lineEnd(&text, 1) == 18);

	TEST_ASSERT(pLayout->caretHome(&text, 12, wanted) == 9);
	TEST_ASSERT(pLayout->caretEnd(&text, 2, wanted) == 8);
	TEST_ASSERT(pLayout->caretEnd(&text, 10, wanted) == 17);

	// Up and down keep column as good as possible.

	int down = pLayout->caretDown(&text, 1, wanted);
	TEST_ASSERT(pLayout->charLine(&text, down) == 1);
	int up = pLayout->caretUp(&text, down, wanted);
	TEST_ASSERT(up == 1);

	return true;
}

//____ lineBreakTest() ________________________________________________________

bool TextSystemTest::lineBreakTest(std::ostream& output)
{
	auto pStyle = _createStyle();
	TEST_ASSERT(pStyle != nullptr);

	auto pLayout = PlainTextLayout::create();

	TestText text( pLayout, pStyle, "" );
	TEST_ASSERT(text.nbLines() == 1);
	TEST_ASSERT(pLayout->lineEnd(&text, 0) == 1);

	SizeSPX emptySize = pLayout->defaultSize(&text, 64);
	TEST_ASSERT(emptySize.h > 0);

	text.setText("a\n\nb");
	TEST_ASSERT(text.nbLines() == 3);
	TEST_ASSERT(pLayout->lineBegin(&text, 1) == 2 && pLayout->lineEnd(&text, 1) == 3);
	TEST_ASSERT(pLayout->lineBegin(&text, 2) == 3 && pLayout->lineEnd(&text, 2) == 5);

	SizeSPX threeLines = pLayout->defaultSize(&text, 64);
	TEST_ASSERT(threeLines.h > emptySize.h * 2);

	text.setText("a\n");
	TEST_ASSERT(text.nbLines() == 2);
	TEST_ASSERT(pLayout->lineBegin(&text, 1) == 2);

	text.setText("a");
	spx narrow = pLayout->defaultSize(&text, 64).w;
	text.setText("aaaa");
	spx wide = pLayout->defaultSize(&text, 64).w;
	TEST_ASSERT(wide > narrow);

	// Trailing whitespace counts, as labels are padded with spaces.

	text.setText("aaaa  ");
	TEST_ASSERT(pLayout->defaultSize(&text, 64).w > wide);
	text.setText("aaaa  \na");
	TEST_ASSERT(pLayout->defaultSize(&text, 64).w > wide);
	text.setText("aaaa");

	// Default size scales with scale.

	SizeSPX doubleSize = pLayout->defaultSize(&text, 128);
	TEST_ASSERT(doubleSize.w > wide);

	return true;
}

//____ wrapTest() _____________________________________________________________

bool TextSystemTest::wrapTest(std::ostream& output)
{
	auto pStyle = _createStyle();
	TEST_ASSERT(pStyle != nullptr);

	auto pPlainLayout = PlainTextLayout::create();
	auto pWrapLayout = PlainTextLayout::create( WGBP(PlainTextLayout, _.wrap = true) );

	// Measure two first words without wrap.

	spx twoWordsWidth;
	{
		TestText measure( pPlainLayout, pStyle, "aaaa bbbb" );
		twoWordsWidth = pPlainLayout->defaultSize(&measure, 64).w;
	}

	TestText text( pWrapLayout, pStyle, "aaaa bbbb cccc" );

	SizeSPX unwrapped = pWrapLayout->defaultSize(&text, 64);
	TEST_ASSERT(unwrapped.w > twoWordsWidth);

	text.setSize( { twoWordsWidth, 1000*64 } );
	TEST_ASSERT(text.nbLines() == 2);
	TEST_ASSERT(pWrapLayout->lineBegin(&text, 1) == 10);

	// Trailing whitespace counts in the default size, but doesn't wrap the line.

	text.setText("aaaa bbbb   ");
	TEST_ASSERT(pWrapLayout->defaultSize(&text, 64).w > twoWordsWidth);
	TEST_ASSERT(text.nbLines() == 1);
	text.setText("aaaa bbbb cccc");

	spx oneLineHeight = pWrapLayout->matchingHeight(&text, unwrapped.w, 64);
	spx twoLinesHeight = pWrapLayout->matchingHeight(&text, twoWordsWidth, 64);
	TEST_ASSERT(twoLinesHeight > oneLineHeight);

	// Line narrower than any glyph must still make progress, one glyph per line.

	text.setSize( { 64, 1000*64 } );
	TEST_ASSERT(text.nbLines() == 12);

	// Multibyte characters are never split.

	text.setText("\xC3\xA5\xC3\xA5\xC3\xA5");
	TEST_ASSERT(text.nbLines() == 3);
	TEST_ASSERT(pWrapLayout->lineBegin(&text, 1) == 2);
	TEST_ASSERT(pWrapLayout->lineBegin(&text, 2) == 4);

	return true;
}

//____ hitTestTest() __________________________________________________________

bool TextSystemTest::hitTestTest(std::ostream& output)
{
	auto pStyle = _createStyle();
	TEST_ASSERT(pStyle != nullptr);

	auto pLayout = PlainTextLayout::create();

	std::string str = "Hello w\xC3\xB6rld\nline two";
	TestText text( pLayout, pStyle, str );

	spx wanted = -1;
	int ofs = 0;
	int len = int(str.size());
	int nbTested = 0;

	while( ofs < len )
	{
		int next = pLayout->caretRight(&text, ofs, wanted);
		TEST_ASSERT(next > ofs);

		RectSPX rect = pLayout->charRect(&text, ofs);
		CoordSPX pos = pLayout->charPos(&text, ofs);

		TEST_ASSERT(pos.x == rect.x);

		if( rect.w > 0 )
		{
			CoordSPX center( rect.x + rect.w/2, rect.y + rect.h/2 );
			TEST_ASSERT(pLayout->charAtPos(&text, center) == ofs);

			CoordSPX leftEdge( rect.x + 1, rect.y + rect.h/2 );
			TEST_ASSERT(pLayout->caretToPos(&text, leftEdge, wanted) == ofs);
			nbTested++;
		}

		ofs = next;
	}

	TEST_ASSERT(nbTested >= 19);

	// Outside of text

	TEST_ASSERT(pLayout->charAtPos(&text, { -100, 10 }) == -1);
	TEST_ASSERT(pLayout->caretToPos(&text, { 100000*64, 0 }, wanted) == 12);	// End of first line, before \n.

	return true;
}

//____ wordNavigationTest() ___________________________________________________

bool TextSystemTest::wordNavigationTest(std::ostream& output)
{
	auto pStyle = _createStyle();
	TEST_ASSERT(pStyle != nullptr);

	auto pLayout = PlainTextLayout::create();

	TestText text( pLayout, pStyle, "one  two\nthree" );

	TEST_ASSERT(pLayout->caretNextWord(&text, 0) == 5);
	TEST_ASSERT(pLayout->caretNextWord(&text, 5) == 8);
	TEST_ASSERT(pLayout->caretNextWord(&text, 8) == 9);
	TEST_ASSERT(pLayout->caretNextWord(&text, 9) == 14);

	TEST_ASSERT(pLayout->caretPrevWord(&text, 14) == 9);
	TEST_ASSERT(pLayout->caretPrevWord(&text, 9) == 8);
	TEST_ASSERT(pLayout->caretPrevWord(&text, 8) == 5);
	TEST_ASSERT(pLayout->caretPrevWord(&text, 5) == 0);

	TEST_ASSERT(pLayout->wordBegin(&text, 6) == 5);
	TEST_ASSERT(pLayout->wordEnd(&text, 5) == 8);

	text.setText("d\xC3\xA5 d\xC3\xA5");
	TEST_ASSERT(pLayout->caretNextWord(&text, 0) == 4);
	TEST_ASSERT(pLayout->wordEnd(&text, 0) == 3);

	return true;
}

//____ renderTest() ___________________________________________________________

bool TextSystemTest::renderTest(std::ostream& output)
{
	wg::Base::setDefaultSurfaceFactory( SoftSurfaceFactory::create() );

	auto pStyle = _createStyle(20);
	TEST_ASSERT(pStyle != nullptr);

	SizeI canvasSize(160, 40);

	auto pBackend = SoftBackend::create();
	addDefaultSoftKernels(pBackend);
	auto pDevice = GfxDeviceGen2::create(pBackend);

	auto pCanvas = SoftSurface::create(WGBP(Surface, _.size = canvasSize, _.format = PixelFormat::ARGB_8, _.canvas = true));

	auto countLitPixels = [&]( TextLayout * pLayout, std::string_view str )
	{
		TestText text( pLayout, pStyle, str, canvasSize*64 );

		pDevice->beginRender();
		pDevice->beginCanvasUpdate(pCanvas);
		pDevice->setBlendMode(BlendMode::Replace);
		pDevice->fill(Color::Black);
		pDevice->setBlendMode(BlendMode::Blend);

		pLayout->render(&text, pDevice, RectSPX(0, 0, canvasSize.w*64, canvasSize.h*64));

		pDevice->endCanvasUpdate();
		pDevice->endRender();

		auto buffer = pCanvas->allocPixelBuffer();
		pCanvas->pushPixels(buffer);

		int lit = 0;
		for( int y = 0 ; y < canvasSize.h ; y++ )
		{
			uint32_t * pLine = (uint32_t*) (buffer.pixels + y * buffer.pitch);
			for( int x = 0 ; x < canvasSize.w ; x++ )
				if( (pLine[x] & 0xFF) > 128 )
					lit++;
		}

		pCanvas->freePixelBuffer(buffer);
		return lit;
	};

	auto pLayout = PlainTextLayout::create();

	int empty = countLitPixels(pLayout, "");
	int hello = countLitPixels(pLayout, "Hello");
	int helloWorld = countLitPixels(pLayout, "Hello\nWorld");
	int unicode = countLitPixels(pLayout, "\xC3\x85\xC3\x84\xC3\x96 \xE2\x82\xAC \xF0\x9F\x98\x80");	// ÅÄÖ € and an emoji not in font.

	TEST_ASSERT(empty == 0);
	TEST_ASSERT(hello > 0);
	TEST_ASSERT(helloWorld > hello);
	TEST_ASSERT(unicode > 0);

	// Text not fitting gets an ellipsis and is clipped.

	int overflow = countLitPixels(pLayout, "This text is far too long to fit in the canvas");
	TEST_ASSERT(overflow > 0);

	return true;
}

//____ componentEditTest() ____________________________________________________

bool TextSystemTest::componentEditTest(std::ostream& output)
{
	auto pDisplay = TextDisplay::create();
	auto& text = pDisplay->display;

	text.setText("abc");
	TEST_ASSERT(text.text() == "abc");
	TEST_ASSERT(text.length() == 3);

	TEST_ASSERT(text.insert(2, "\xC3\xA5") == 2);					// "abåc"
	TEST_ASSERT(text.text() == "ab\xC3\xA5" "c");

	TEST_ASSERT(text.erase(3, 1) == 2);							// Offset within 'å' erases whole codepoint.
	TEST_ASSERT(text.text() == "abc");

	text.insert(10, "d");										// Offset beyond end appends.
	TEST_ASSERT(text.text() == "abcd");

	text.replace(1, 2, "\xE2\x82\xAC");							// "a€d"
	TEST_ASSERT(text.text() == "a\xE2\x82\xAC" "d");

	text.setText("a\xFF" "b");									// Invalid UTF-8 is replaced.
	TEST_ASSERT(text.text() == "a\xEF\xBF\xBD" "b");

	text.append("!");
	TEST_ASSERT(text.text() == "a\xEF\xBF\xBD" "b!");

	text.clear();
	TEST_ASSERT(text.isEmpty());

	// Selection in an editor never splits codepoints.

	auto pEditor = TextEditor::create();
	pEditor->editor.setText("x\xC3\xA5y");
	TEST_ASSERT(pEditor->editor.select(0, 2));
	TEST_ASSERT(pEditor->editor.getSelection() == "x");
	TEST_ASSERT(pEditor->editor.select(0, 3));
	TEST_ASSERT(pEditor->editor.getSelection() == "x\xC3\xA5");

	// Tooltips are plain strings.

	pDisplay->setTooltip("Tip \xE2\x82\xAC");
	TEST_ASSERT(pDisplay->tooltip() == "Tip \xE2\x82\xAC");

	return true;
}

//____ numberLayoutTest() _____________________________________________________

bool TextSystemTest::numberLayoutTest(std::ostream& output)
{
	auto pStyle = _createStyle();
	TEST_ASSERT(pStyle != nullptr);

	TextStyle_p pOldDefault = wg::Base::defaultStyle();
	wg::Base::setDefaultStyle(pStyle);

	auto pLayout = BasicNumberLayout::create( WGBP(BasicNumberLayout,
		_.decimalMax = 2,
		_.decimalSign = 0xB7,
		_.prefix = "\xE2\x82\xAC",
		_.style = pStyle ) );

	SizeSPX small = pLayout->defaultSize(1.0, 64, State::Default);
	SizeSPX large = pLayout->defaultSize(-123456.75, 64, State::Default);

	TEST_ASSERT(small.w > 0 && small.h > 0);
	TEST_ASSERT(large.w > small.w);

	wg::Base::setDefaultStyle(pOldDefault);
	return true;
}

//____ markdownMarkersTest() __________________________________________________

bool TextSystemTest::markdownMarkersTest(std::ostream& output)
{
	auto pStyle = _createStyle();
	TEST_ASSERT(pStyle != nullptr);

	auto pPlain = PlainTextLayout::create();
	auto pMarkdown = MarkdownTextLayout::create();

	auto widthOf = [&]( TextLayout * pLayout, std::string_view str )
	{
		TestText text( pLayout, pStyle, str );
		return pLayout->defaultSize(&text, 64).w;
	};

	// Hidden markers take no space.

	TEST_ASSERT(widthOf(pMarkdown, "**ab**") == widthOf(pPlain, "ab"));
	TEST_ASSERT(widthOf(pMarkdown, "*a* _b_ `c` ~~d~~") == widthOf(pPlain, "a b c d"));
	TEST_ASSERT(widthOf(pMarkdown, "# Title") == widthOf(pPlain, "Title"));
	TEST_ASSERT(widthOf(pMarkdown, "\\*not emphasis\\*") == widthOf(pPlain, "*not emphasis*"));

	// Escaped text displays as it is.

	std::string tricky = "1. *Stars*, _under_ [brackets] & <tags> # hash";
	TEST_ASSERT(widthOf(pMarkdown, MarkdownTextLayout::escape(tricky)) == widthOf(pPlain, tricky));

	// Caret steps over hidden markers, one visible character per step.

	TestText text( pMarkdown, pStyle, "**ab**" );

	std::vector<int> positions = { 0, 3, 6 };
	spx wanted = -1;
	int ofs = 0;
	for( size_t i = 1 ; i < positions.size() ; i++ )
	{
		ofs = pMarkdown->caretRight(&text, ofs, wanted);
		TEST_ASSERT(ofs == positions[i]);
	}
	for( int i = int(positions.size()) - 2 ; i >= 0 ; i-- )
	{
		ofs = pMarkdown->caretLeft(&text, ofs, wanted);
		TEST_ASSERT(ofs == positions[i]);
	}

	TEST_ASSERT(pMarkdown->charRect(&text, 0).w == 0);
	TEST_ASSERT(pMarkdown->charRect(&text, 2).w > 0);

	// Entities are displayed as one character, caret steps over them.

	text.setText("a&amp;b");
	TEST_ASSERT(pMarkdown->caretRight(&text, 1, wanted) == 6);
	TEST_ASSERT(pMarkdown->caretLeft(&text, 6, wanted) == 1);
	TEST_ASSERT(widthOf(pMarkdown, "a&amp;b") == widthOf(pPlain, "a&b"));

	// Single newlines in a paragraph are spaces, blank line separates paragraphs.

	text.setText("a\nb");
	TEST_ASSERT(text.nbLines() == 1);
	TEST_ASSERT(widthOf(pMarkdown, "a\nb") == widthOf(pPlain, "a b"));

	text.setText("a\n\nb");
	TEST_ASSERT(text.nbLines() == 3);

	text.setText("a  \nb");								// Hard line break.
	TEST_ASSERT(text.nbLines() == 2);

	return true;
}

//____ markdownBlocksTest() ___________________________________________________

bool TextSystemTest::markdownBlocksTest(std::ostream& output)
{
	auto pStyle = _createStyle();
	TEST_ASSERT(pStyle != nullptr);

	auto pMarkdown = MarkdownTextLayout::create( WGBP(MarkdownTextLayout, _.indentation = 16) );
	spx step = 16*64;

	// Lists get bullets, nested lists are indented.

	TestText text( pMarkdown, pStyle, "- a\n  - b\n- c" );
	//  '-'0 ' '1 'a'2 '\n'3 ' '4 ' '5 '-'6 ' '7 'b'8 '\n'9 '-'10 ' '11 'c'12

	TEST_ASSERT(text.nbLines() == 3);
	TEST_ASSERT(pMarkdown->charRect(&text, 0).w > 0);			// Bullet is displayed.
	TEST_ASSERT(pMarkdown->charPos(&text, 0).x == 0);
	TEST_ASSERT(pMarkdown->charPos(&text, 6).x == step);
	TEST_ASSERT(pMarkdown->charPos(&text, 10).x == 0);

	spx wanted = -1;
	TEST_ASSERT(pMarkdown->caretRight(&text, 3, wanted) == 6);	// Hidden indentation is skipped.

	// Ordered lists keep their numbers.

	text.setText("1. one\n2. two");
	TEST_ASSERT(text.nbLines() == 2);
	TEST_ASSERT(pMarkdown->charRect(&text, 0).w > 0);
	TEST_ASSERT(pMarkdown->charRect(&text, 1).w > 0);

	// Quotes are indented.

	text.setText("> q");
	TEST_ASSERT(pMarkdown->charPos(&text, 2).x == step);
	TEST_ASSERT(pMarkdown->charRect(&text, 0).w == 0);

	// Code blocks keep their indentation.

	text.setText("```\n  x\n```");
	TEST_ASSERT(pMarkdown->charRect(&text, 4).w > 0);
	TEST_ASSERT(pMarkdown->charRect(&text, 0).w == 0);

	// Wrapped lines of list items are indented to the text.

	auto pWrapping = MarkdownTextLayout::create( WGBP(MarkdownTextLayout, _.indentation = 16, _.wrap = true) );
	TestText wrapped( pWrapping, pStyle, "- aaaa bbbb cccc dddd" );
	wrapped.setSize( { pWrapping->defaultSize(&wrapped, 64).w / 2, 1000*64 } );

	TEST_ASSERT(wrapped.nbLines() >= 2);
	int line1 = pWrapping->lineBegin(&wrapped, 1);
	TEST_ASSERT(pWrapping->charPos(&wrapped, line1).x == step);

	return true;
}

//____ markdownLinksTest() ____________________________________________________

bool TextSystemTest::markdownLinksTest(std::ostream& output)
{
	auto pStyle = _createStyle();
	TEST_ASSERT(pStyle != nullptr);

	auto pLinkStyle = WGCREATE(TextStyle, _.color = Color::Blue, _.decoration = TextDecoration::Underline);
	auto pMarkdown = MarkdownTextLayout::create( WGBP(MarkdownTextLayout, _.link = pLinkStyle) );

	TestText text( pMarkdown, pStyle, "See [docs](https://example.com \"Tip\") now" );
	//  'S'0 ... '['4 'd'5 'o'6 'c'7 's'8 ']'9 ...

	TextLink_p pLink = pMarkdown->linkAt(&text, 6);
	TEST_ASSERT(pLink != nullptr);
	TEST_ASSERT(pLink->link() == "https://example.com");
	TEST_ASSERT(pLink->tooltip() == "Tip");

	TEST_ASSERT(pMarkdown->linkAt(&text, 1) == nullptr);
	TEST_ASSERT(pMarkdown->linkAt(&text, 5) == pMarkdown->linkAt(&text, 8));

	text.setText("<https://auto.link>");
	pLink = pMarkdown->linkAt(&text, 5);
	TEST_ASSERT(pLink != nullptr && pLink->link() == "https://auto.link");

	return true;
}

//____ markdownSourceModeTest() _______________________________________________

bool TextSystemTest::markdownSourceModeTest(std::ostream& output)
{
	auto pStyle = _createStyle();
	TEST_ASSERT(pStyle != nullptr);

	auto pMarkupStyle = WGCREATE(TextStyle, _.color = Color::Gray);
	auto pPlain = PlainTextLayout::create();
	auto pSource = MarkdownTextLayout::create( WGBP(MarkdownTextLayout, _.markup = pMarkupStyle, _.showMarkup = true) );

	std::string md = "# Head\n\n- **bold** &amp; *em*\n> quote\nsoft\nbreak";

	TestText plain( pPlain, pStyle, md );
	TestText source( pSource, pStyle, md );

	// Everything is displayed exactly as plain text, just styled.

	TEST_ASSERT(pSource->defaultSize(&source, 64) == pPlain->defaultSize(&plain, 64));
	TEST_ASSERT(source.nbLines() == plain.nbLines());

	spx wanted = -1;
	for( int ofs = 0 ; ofs < int(md.size()) ; ofs++ )
	{
		TEST_ASSERT(pSource->caretRight(&source, ofs, wanted) == pPlain->caretRight(&plain, ofs, wanted));
		TEST_ASSERT(pSource->charRect(&source, ofs) == pPlain->charRect(&plain, ofs));
	}

	return true;
}

//____ markdownRenderTest() ___________________________________________________

bool TextSystemTest::markdownRenderTest(std::ostream& output)
{
	wg::Base::setDefaultSurfaceFactory( SoftSurfaceFactory::create() );

	auto pStyle = _createStyle();
	TEST_ASSERT(pStyle != nullptr);

	auto pBigStyle = WGCREATE(TextStyle, _.sizeScale = 1.5f);
	auto pCodeStyle = WGCREATE(TextStyle, _.backColor = Color(1024,1024,1024,4096));
	auto pLinkStyle = WGCREATE(TextStyle, _.color = Color::Blue, _.decoration = TextDecoration::Underline);

	auto pMarkdown = MarkdownTextLayout::create( WGBP(MarkdownTextLayout,
		_.code = pCodeStyle,
		_.codeBlock = pCodeStyle,
		_.heading[0] = pBigStyle,
		_.link = pLinkStyle,
		_.wrap = true ) );

	SizeI canvasSize(200, 300);

	auto pBackend = SoftBackend::create();
	addDefaultSoftKernels(pBackend);
	auto pDevice = GfxDeviceGen2::create(pBackend);
	auto pCanvas = SoftSurface::create(WGBP(Surface, _.size = canvasSize, _.format = PixelFormat::ARGB_8, _.canvas = true));

	std::string md = "# Heading\n\nSome *emphasis*, **strong** and `code` with a [link](http://x).\n\n"
					 "- one\n- two\n  1. nested\n\n> quoted\n> text\n\n```\ncode block\n  indented\n```\n"
					 "&copy; &#x1F600; &unknown; \xC3\xA5\xC3\xA4\xC3\xB6";

	TestText text( pMarkdown, pStyle, md, canvasSize*64 );

	pDevice->beginRender();
	pDevice->beginCanvasUpdate(pCanvas);
	pDevice->setBlendMode(BlendMode::Replace);
	pDevice->fill(Color::Black);
	pDevice->setBlendMode(BlendMode::Blend);

	pMarkdown->render(&text, pDevice, RectSPX(0, 0, canvasSize.w*64, canvasSize.h*64));

	pDevice->endCanvasUpdate();
	pDevice->endRender();

	auto buffer = pCanvas->allocPixelBuffer();
	pCanvas->pushPixels(buffer);

	int lit = 0;
	for( int y = 0 ; y < canvasSize.h ; y++ )
	{
		uint32_t * pLine = (uint32_t*) (buffer.pixels + y * buffer.pitch);
		for( int x = 0 ; x < canvasSize.w ; x++ )
			if( (pLine[x] & 0xFFFFFF) != 0 )
				lit++;
	}
	pCanvas->freePixelBuffer(buffer);

	TEST_ASSERT(lit > 0);

	// Walking the whole text with caret and hit tests must stay within bounds.

	spx wanted = -1;
	int ofs = 0;
	int steps = 0;
	while( ofs < int(md.size()) && steps < 1000 )
	{
		RectSPX r = pMarkdown->charRect(&text, ofs);
		pMarkdown->charAtPos(&text, { r.x + r.w/2, r.y + r.h/2 });
		pMarkdown->caretDown(&text, ofs, wanted);
		wanted = -1;

		int next = pMarkdown->caretRight(&text, ofs, wanted);
		TEST_ASSERT(next > ofs);
		ofs = next;
		steps++;
	}
	TEST_ASSERT(ofs == int(md.size()));

	return true;
}

//____ sizeScaleTest() ________________________________________________________

bool TextSystemTest::sizeScaleTest(std::ostream& output)
{
	auto pStyle = _createStyle(20);
	TEST_ASSERT(pStyle != nullptr);

	auto pDouble = WGCREATE(TextStyle, _.sizeScale = 2.f);

	TextAttr attr;
	pStyle->exportAttr(State::Default, &attr, 64);
	spx baseSize = attr.size;

	pDouble->addToAttr(State::Default, &attr, 64);
	TEST_ASSERT(attr.size == baseSize * 2);

	// Absolute size wins over scale.

	auto pAbsolute = WGCREATE(TextStyle, _.size = 10, _.sizeScale = 2.f);
	pAbsolute->addToAttr(State::Default, &attr, 64);
	TEST_ASSERT(attr.size == 10*64);

	TEST_ASSERT(pDouble->blueprint().sizeScale == 2.f);

	// Headings with sizeScale are taller.

	auto pMarkdown = MarkdownTextLayout::create( WGBP(MarkdownTextLayout, _.heading[0] = pDouble) );
	TestText heading( pMarkdown, pStyle, "# Big" );
	TestText normal( pMarkdown, pStyle, "Big" );

	TEST_ASSERT(pMarkdown->defaultSize(&heading, 64).h > pMarkdown->defaultSize(&normal, 64).h * 3 / 2);

	return true;
}

//____ decorationTest() _______________________________________________________

bool TextSystemTest::decorationTest(std::ostream& output)
{
	wg::Base::setDefaultSurfaceFactory( SoftSurfaceFactory::create() );

	auto pStyle = _createStyle(20);
	TEST_ASSERT(pStyle != nullptr);

	SizeI canvasSize(160, 40);

	auto pBackend = SoftBackend::create();
	addDefaultSoftKernels(pBackend);
	auto pDevice = GfxDeviceGen2::create(pBackend);
	auto pCanvas = SoftSurface::create(WGBP(Surface, _.size = canvasSize, _.format = PixelFormat::ARGB_8, _.canvas = true));

	auto pLayout = PlainTextLayout::create();
	int baseline = 0;

	// Renders text and returns number of lit pixels per row.

	auto renderRows = [&]( TextDecoration decoration )
	{
		auto pDecorated = WGCREATE(TextStyle, _.color = Color::White, _.decoration = decoration, _.font = pStyle->font(), _.size = 20);

		TestText text( pLayout, pDecorated, "xxxxxxxx", canvasSize*64 );
		baseline = pLayout->charPos(&text, 0).y / 64;

		pDevice->beginRender();
		pDevice->beginCanvasUpdate(pCanvas);
		pDevice->setBlendMode(BlendMode::Replace);
		pDevice->fill(Color::Black);
		pDevice->setBlendMode(BlendMode::Blend);
		pLayout->render(&text, pDevice, RectSPX(0, 0, canvasSize.w*64, canvasSize.h*64));
		pDevice->endCanvasUpdate();
		pDevice->endRender();

		auto buffer = pCanvas->allocPixelBuffer();
		pCanvas->pushPixels(buffer);

		std::vector<int> rows(canvasSize.h, 0);
		for( int y = 0 ; y < canvasSize.h ; y++ )
		{
			uint32_t * pLine = (uint32_t*) (buffer.pixels + y * buffer.pitch);
			for( int x = 0 ; x < canvasSize.w ; x++ )
				if( (pLine[x] & 0xFF) > 128 )
					rows[y]++;
		}

		pCanvas->freePixelBuffer(buffer);
		return rows;
	};

	auto none = renderRows(TextDecoration::None);
	auto underline = renderRows(TextDecoration::Underline);
	auto strikethrough = renderRows(TextDecoration::Strikethrough);

	// The decoration adds a solid line, wider than any row of plain glyphs,
	// below baseline for underline and above it for strikethrough.

	int maxPlain = *std::max_element(none.begin(), none.end());

	int underlineRow = -1, strikeRow = -1;
	for( int y = 0 ; y < canvasSize.h ; y++ )
	{
		if( underline[y] > maxPlain && underline[y] > none[y] )
			underlineRow = y;
		if( strikethrough[y] > maxPlain && strikethrough[y] > none[y] )
			strikeRow = y;
	}

	TEST_ASSERT(underlineRow > baseline);
	TEST_ASSERT(strikeRow >= 0 && strikeRow < baseline);
	TEST_ASSERT(none[strikeRow] < strikethrough[strikeRow]);

	// Combined decorations draw both lines.

	auto both = renderRows(TextDecoration::Underline | TextDecoration::Strikethrough);
	TEST_ASSERT(both[underlineRow] == underline[underlineRow]);
	TEST_ASSERT(both[strikeRow] == strikethrough[strikeRow]);

	// The lines are where the font puts them and as thick as it says.

	FontMetrics metrics = pStyle->font()->metrics(20*64);
	for( int y = 0 ; y < canvasSize.h ; y++ )
	{
		bool bUnderline = y >= baseline + metrics.underlinePos/64 && y < baseline + (metrics.underlinePos + metrics.underlineThickness)/64;
		bool bStrike = y >= baseline + metrics.strikethroughPos/64 && y < baseline + (metrics.strikethroughPos + metrics.strikethroughThickness)/64;
		TEST_ASSERT( (underline[y] > maxPlain) == bUnderline );
		TEST_ASSERT( (strikethrough[y] > maxPlain) == bStrike );
	}

	// Stacked styles add decorations, None removes inherited ones, Undefined keeps them.

	auto pStrike = WGCREATE(TextStyle, _.decoration = TextDecoration::Strikethrough);
	auto pUnderline = WGCREATE(TextStyle, _.decoration = TextDecoration::Underline);
	auto pNone = WGCREATE(TextStyle, _.decoration = TextDecoration::None);
	auto pUndefined = WGCREATE(TextStyle, _.color = Color::Red);

	TextAttr attr;
	pStrike->exportAttr(State::Default, &attr, 64);
	TEST_ASSERT(attr.decoration == TextDecoration::Strikethrough);

	pUnderline->addToAttr(State::Default, &attr, 64);
	TEST_ASSERT(attr.decoration == (TextDecoration::Strikethrough | TextDecoration::Underline));

	pUndefined->addToAttr(State::Default, &attr, 64);
	TEST_ASSERT(attr.decoration == (TextDecoration::Strikethrough | TextDecoration::Underline));

	pNone->addToAttr(State::Default, &attr, 64);
	TEST_ASSERT(attr.decoration == TextDecoration::None);

	// Markdown link inside strikethrough gets both.

	auto pMarkdown = MarkdownTextLayout::create( WGBP(MarkdownTextLayout, _.link = pUnderline, _.strikethrough = pStrike) );
	auto pMdStyle = WGCREATE(TextStyle, _.color = Color::White, _.font = pStyle->font(), _.size = 20);
	TestText md( pMarkdown, pMdStyle, "~~[xxxxxxxx](y)~~", canvasSize*64 );

	pDevice->beginRender();
	pDevice->beginCanvasUpdate(pCanvas);
	pDevice->setBlendMode(BlendMode::Replace);
	pDevice->fill(Color::Black);
	pDevice->setBlendMode(BlendMode::Blend);
	pMarkdown->render(&md, pDevice, RectSPX(0, 0, canvasSize.w*64, canvasSize.h*64));
	pDevice->endCanvasUpdate();
	pDevice->endRender();

	auto buffer = pCanvas->allocPixelBuffer();
	pCanvas->pushPixels(buffer);

	auto litInRow = [&](int y)
	{
		int lit = 0;
		uint32_t * pLine = (uint32_t*) (buffer.pixels + y * buffer.pitch);
		for( int x = 0 ; x < canvasSize.w ; x++ )
			if( (pLine[x] & 0xFF) > 128 )
				lit++;
		return lit;
	};

	int mdUnderline = litInRow(underlineRow);
	int mdStrike = litInRow(strikeRow);
	pCanvas->freePixelBuffer(buffer);

	TEST_ASSERT(mdUnderline == underline[underlineRow]);
	TEST_ASSERT(mdStrike == strikethrough[strikeRow]);

	return true;
}

//____ graphemeTest() _________________________________________________________

// Byte offsets where grapheme clusters begin.

static std::vector<int> graphemeStarts( std::string_view text )
{
	std::vector<uint8_t> boundaries(text.size());
	Unicode::graphemeBoundaries(text, boundaries.data());

	std::vector<int> starts;
	for( int i = 0 ; i < int(text.size()) ; i++ )
		if( boundaries[i] )
			starts.push_back(i);
	return starts;
}

bool TextSystemTest::graphemeTest(std::ostream& output)
{

	// Letter with combining acute accent, then x.

	TEST_ASSERT( graphemeStarts("e\xCC\x81" "x") == std::vector<int>({0, 3}) );

	// A letter, a ZWJ family (man, woman, girl) and a letter.

	TEST_ASSERT( graphemeStarts("a\xF0\x9F\x91\xA8\xE2\x80\x8D\xF0\x9F\x91\xA9\xE2\x80\x8D\xF0\x9F\x91\xA7" "b") == std::vector<int>({0, 1, 19}) );

	// Thumbs up with skin tone modifier.

	TEST_ASSERT( graphemeStarts("\xF0\x9F\x91\x8D\xF0\x9F\x8F\xBD" "!") == std::vector<int>({0, 8}) );

	if( Unicode::hasUnicodeRules() )
	{
		// Two flags of regional indicator pairs (SE, NO).

		TEST_ASSERT( graphemeStarts("\xF0\x9F\x87\xB8\xF0\x9F\x87\xAA\xF0\x9F\x87\xB3\xF0\x9F\x87\xB4") == std::vector<int>({0, 8}) );

		// Hangul syllable of conjoining jamo, and CR LF.

		TEST_ASSERT( graphemeStarts("\xE1\x84\x80\xE1\x85\xA1\r\nz") == std::vector<int>({0, 6, 8}) );
	}

	TEST_ASSERT( Unicode::isDefaultIgnorable(0x200D) );
	TEST_ASSERT( Unicode::isDefaultIgnorable(0xFE0F) );
	TEST_ASSERT( !Unicode::isDefaultIgnorable('a') );

	return true;
}

//____ shapingTest() __________________________________________________________

bool TextSystemTest::shapingTest(std::ostream& output)
{
	auto pLatin = _loadFont("resources/NotoSans-Regular.ttf");
	auto pArabic = _loadFont("resources/NotoNaskhArabic-Regular.ttf");
	TEST_ASSERT( pLatin && pArabic );

	std::vector<ShapedGlyph> glyphs;

	auto shape = [&glyphs]( Font * pFont, std::string_view text, bool bRightToLeft, spx size = 16*64 )
	{
		glyphs.clear();
		ShapeSpec spec;
		spec.text = text;
		spec.begin = 0;
		spec.end = int(text.size());
		spec.size = size;
		spec.bRightToLeft = bRightToLeft;
		shapeGlyphsAll( pFont, spec, glyphs );
	};

	// Kerning from GPOS pulls V closer to A. Positions are whole pixels, so at a size
	// where the kerning is more than half a pixel.

	shape( pLatin, "AV", false, 64*64 );
	TEST_ASSERT( glyphs.size() == 2 );
	spx kerned = glyphs[0].advance + glyphs[1].advance;
	spx unkerned = pLatin->advance(pLatin->nominalGlyph('A'), 64*64) + pLatin->advance(pLatin->nominalGlyph('V'), 64*64);
	TEST_ASSERT( kerned < unkerned );

	// Clusters are byte offsets, in order for left-to-right text.

	shape( pLatin, "a\xC3\xA5" "b", false );
	TEST_ASSERT( glyphs.size() == 3 );
	TEST_ASSERT( glyphs[0].cluster == 0 && glyphs[1].cluster == 1 && glyphs[2].cluster == 3 );

	// A combining mark becomes a glyph of the cluster of its letter, unless the font
	// composes them into one glyph.

	shape( pLatin, "e\xCC\x81", false );
	TEST_ASSERT( !glyphs.empty() );
	for( auto& glyph : glyphs )
		TEST_ASSERT( glyph.cluster == 0 );

	// Arabic letters take the form of their position. Seen begins the word, so it isn't
	// the glyph of the character alone. Glyphs come in visual order, so the first
	// glyph is the last letter.

	shape( pArabic, "\xD8\xB3\xD9\x84\xD8\xA7\xD9\x85", true );		// salam
	TEST_ASSERT( glyphs.size() >= 3 );
	TEST_ASSERT( glyphs.back().cluster == 0 );
	TEST_ASSERT( glyphs.front().cluster == 6 );
	TEST_ASSERT( glyphs.back().id != pArabic->nominalGlyph(0x0633) );

	// Only the range is shaped, but with the text around it as context: the last letter
	// of bayt alone is in its final form, as it joins the letter before it.

	glyphs.clear();
	ShapeSpec spec;
	spec.text = "\xD8\xA8\xD9\x8A\xD8\xAA";		// bayt
	spec.begin = 4;
	spec.end = 6;
	spec.size = 16*64;
	spec.bRightToLeft = true;
	shapeGlyphsAll( pArabic, spec, glyphs );
	TEST_ASSERT( glyphs.size() == 1 && glyphs[0].cluster == 4 );
	TEST_ASSERT( glyphs[0].id != pArabic->nominalGlyph(0x062A) );

	return true;
}

//____ fallbackTest() _________________________________________________________

bool TextSystemTest::fallbackTest(std::ostream& output)
{
	auto pEmoji = _loadFont("resources/AppleColorEmoji_subset.otf");
	auto pHebrew = _loadFont("resources/NotoSansHebrew-Regular.ttf");
	auto pLatin = _loadFont("resources/NotoSans-Regular.ttf", { pHebrew, pEmoji });
	TEST_ASSERT( pEmoji && pHebrew && pLatin );

	std::vector<ShapedGlyph>	glyphs;
	std::vector<GlyphRun>		runs;

	auto shape = [&]( std::string_view text, bool bRightToLeft )
	{
		glyphs.clear();
		runs.clear();
		ShapeSpec spec;
		spec.text = text;
		spec.begin = 0;
		spec.end = int(text.size());
		spec.size = 16*64;
		spec.bRightToLeft = bRightToLeft;
		shapeAll( pLatin, spec, glyphs, runs );
	};

	// Hebrew from the backup font, the space stays with the Latin before it.

	shape( "ab \xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D", false );		// ab shalom
	TEST_ASSERT( runs.size() == 2 );
	TEST_ASSERT( runs[0].pFont == pLatin && runs[0].end - runs[0].begin == 3 );
	TEST_ASSERT( runs[1].pFont == pHebrew && runs[1].begin == 3 && runs[1].end == int(glyphs.size()) );

	// Flags are clusters of two regional indicators, all of them from the emoji font.

	shape( "a\xF0\x9F\x87\xB8\xF0\x9F\x87\xAA\xF0\x9F\x87\xB3\xF0\x9F\x87\xB4" "b", false );
	TEST_ASSERT( runs.size() == 3 );
	TEST_ASSERT( runs[0].pFont == pLatin && runs[1].pFont == pEmoji && runs[2].pFont == pLatin );
	for( int i = runs[1].begin ; i < runs[1].end ; i++ )
		TEST_ASSERT( glyphs[i].cluster == 1 || glyphs[i].cluster == 9 );
	TEST_ASSERT( glyphs[runs[2].begin].cluster == 17 );

	// Right to left, the runs of the last characters come first.

	shape( "ab \xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D", true );
	TEST_ASSERT( runs.size() == 2 );
	TEST_ASSERT( runs[0].pFont == pHebrew && runs[1].pFont == pLatin );
	TEST_ASSERT( glyphs.front().cluster == 9 && glyphs.back().cluster == 0 );

	// A character that no font has is shown as the missing glyph of the first font with one.

	GlyphId missing = pLatin->nominalGlyph(Font::c_missingGlyphChar);
	if( missing == 0 )
		missing = pLatin->nominalGlyph('?');
	Font * pMissingFont = pLatin->glyphFont(missing);

	shape( "x\xE0\xB8\x81", false );		// x and Thai ko kai
	TEST_ASSERT( glyphs.size() == 2 );
	TEST_ASSERT( runs.back().pFont == pMissingFont );
	TEST_ASSERT( glyphs[1].id == missing && glyphs[1].cluster == 1 );

	// nominalGlyph() looks in the backup fonts, and the glyph tells which.

	GlyphId id = pLatin->nominalGlyph(0x05E9);
	TEST_ASSERT( pLatin->glyphFont(id) == pHebrew && (id >> 24) == 1 && (id & 0x00FFFFFF) == FontInternals::nominalGlyph(pHebrew, 0x05E9) );
	TEST_ASSERT( pLatin->nominalGlyph(0x0E01) == 0 );

	// A font has the backup fonts it lists. Those of a backup font are not used: the emoji
	// font behind this Hebrew font doesn't give a font with the Hebrew font as backup emoji.

	{
		auto pHebrewWithEmoji = _loadFont("resources/NotoSansHebrew-Regular.ttf", { pEmoji });
		auto pOuter = _loadFont("resources/NotoSans-Regular.ttf", { pHebrewWithEmoji });
		TEST_ASSERT( pOuter->nbBackupFonts() == 1 && pOuter->backupFont(0) == pHebrewWithEmoji );
		TEST_ASSERT( pOuter->glyphFont( pOuter->nominalGlyph(0x05E9) ) == pHebrewWithEmoji );
		TEST_ASSERT( pHebrewWithEmoji->glyphFont( pHebrewWithEmoji->nominalGlyph(0x2665) ) == pEmoji );
		TEST_ASSERT( pOuter->glyphFont( pOuter->nominalGlyph(0x2665) ) != pEmoji );
	}

	// Glyphs of the backup fonts are glyphs of the font: shaped together, drawn and measured
	// by it, with kerning only within a font, and lines with room for all of them.

	{
		std::string mixed = "AV \xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D AV";
		ShapeSpec spec;
		spec.text = mixed;
		spec.end = int(mixed.size());
		spec.size = 32*64;

		ShapedGlyph buffer[64];
		ShapeCursor cursor;
		int n = pLatin->shape( spec, cursor, buffer, 64 );
		TEST_ASSERT( n == 10 );											// All in one call, not a call per font.
		TEST_ASSERT( pLatin->shape( spec, cursor, buffer + n, 64 - n ) == 0 );

		GlyphId hebrew = buffer[3].id;
		TEST_ASSERT( pLatin->glyphFont(hebrew) == pHebrew );
		TEST_ASSERT( pLatin->advance(hebrew, 32*64) == pHebrew->advance((hebrew & 0x00FFFFFF), 32*64) );

		GlyphBitmap viaLatin, viaHebrew;
		TEST_ASSERT( pLatin->glyphBitmap(hebrew, 32*64, viaLatin) && pHebrew->glyphBitmap((hebrew & 0x00FFFFFF), 32*64, viaHebrew) );
		TEST_ASSERT( viaLatin.pSurface == viaHebrew.pSurface && viaLatin.rect == viaHebrew.rect );

		GlyphId a = pLatin->nominalGlyph('A');
		TEST_ASSERT( pLatin->kerning(a, hebrew, 64*64) == 0 );			// Not between fonts.

		FontMetrics own = pLatin->metrics(20*64);
		FontMetrics line = pLatin->lineMetrics(20*64);
		FontMetrics emoji = pEmoji->metrics(20*64);
		FontMetrics hebrewMetrics = pHebrew->metrics(20*64);
		TEST_ASSERT( line.ascend == std::max( { own.ascend, emoji.ascend, hebrewMetrics.ascend } ) );
		TEST_ASSERT( line.descend == std::max( { own.descend, emoji.descend, hebrewMetrics.descend } ) );
		TEST_ASSERT( line.lineGap == own.lineGap && line.underlinePos == own.underlinePos );
	}

	return true;
}

//____ shapedLayoutTest() _____________________________________________________

bool TextSystemTest::shapedLayoutTest(std::ostream& output)
{
	auto pHebrew = _loadFont("resources/NotoSansHebrew-Regular.ttf");
	auto pArabic = _loadFont("resources/NotoNaskhArabic-Regular.ttf");
	auto pFont = _loadFont("resources/NotoSans-Regular.ttf", { pArabic, pHebrew });
	TEST_ASSERT( pFont );

	auto pStyle = WGCREATE(TextStyle, _.color = Color::White, _.font = pFont, _.size = 20);
	auto pLayout = PlainTextLayout::create();

	spx size = 20*64;

	auto shapedWidth = [&]( std::string_view str )
	{
		std::vector<ShapedGlyph> glyphs;
		std::vector<GlyphRun> runs;
		ShapeSpec spec;
		spec.text = str;
		spec.begin = 0;
		spec.end = int(str.size());
		spec.size = size;
		spec.bRightToLeft = Unicode::hasUnicodeRules();		// Shaped as the layout shapes Arabic, left to right without bidi.
		shapeAll( pFont, spec, glyphs, runs );

		spx w = 0;
		for( auto& g : glyphs )
			w += g.advance;
		return w;
	};

	// The width of a line is that of its shaped glyphs: Arabic letters in their joined
	// forms, from the backup font, are not as wide as the letters alone. The word is a
	// right-to-left paragraph of its own.

	const char * pArabicWord = "\xD8\xA8\xD9\x8A\xD8\xAA\xD9\x83";		// baytak
	{
		TestText text( pLayout, pStyle, pArabicWord );
		TEST_ASSERT( text.nbLines() == 1 );

		spx lineWidth = pLayout->rectForRange(&text, 0, int(strlen(pArabicWord))).w;
		TEST_ASSERT( lineWidth == shapedWidth(pArabicWord) );

		spx isolatedWidth = 0;
		for( char32_t c : { 0x0628, 0x064A, 0x062A, 0x0643 } )
			isolatedWidth += pArabic->advance( pArabic->nominalGlyph(c), size );
		TEST_ASSERT( lineWidth != isolatedWidth );
	}

	// The caret can go between the letters of a ligature: ffi in office is one glyph,
	// split in cells of the same width.

	{
		TestText text( pLayout, pStyle, "office" );

		std::vector<ShapedGlyph> glyphs;
		std::vector<GlyphRun> runs;
		ShapeSpec spec;
		spec.text = "office";
		spec.end = 6;
		spec.size = size;
		shapeAll( pFont, spec, glyphs, runs );
		TEST_ASSERT( glyphs.size() < 6 );			// The font has a ligature.

		spx prevX = -1;
		for( int ofs = 0 ; ofs <= 6 ; ofs++ )
		{
			spx x = pLayout->charPos(&text, ofs).x;
			TEST_ASSERT( x > prevX );
			prevX = x;
		}

		RectSPX f1 = pLayout->charRect(&text, 1);
		RectSPX f2 = pLayout->charRect(&text, 2);
		RectSPX i = pLayout->charRect(&text, 3);
		TEST_ASSERT( f1.w > 0 && f1.w == f2.w && i.x == f2.x + f2.w );

		// Hit-testing finds the cells too.

		CoordSPX inF2( f2.x + f2.w/2, f2.y + f2.h/2 );
		TEST_ASSERT( pLayout->charAtPos(&text, inF2) == 2 );
	}

	// Tabs are segments of their own, with the width to the next tab stop.

	{
		TestText tabbed( pLayout, pStyle, "a\tb" );
		TestText spaced( pLayout, pStyle, "a b" );
		TEST_ASSERT( pLayout->charPos(&tabbed, 2).x > pLayout->charPos(&spaced, 2).x );
	}

	return true;
}

//____ graphemeCaretTest() ____________________________________________________

bool TextSystemTest::graphemeCaretTest(std::ostream& output)
{
	auto pStyle = _createStyle();
	TEST_ASSERT(pStyle != nullptr);

	auto pLayout = PlainTextLayout::create();

	// e with combining acute (0-2), x (3), thumbs up with skin tone (4-11), ZWJ family (12-29), !

	TestText text( pLayout, pStyle, "e\xCC\x81" "x"
									"\xF0\x9F\x91\x8D\xF0\x9F\x8F\xBD"
									"\xF0\x9F\x91\xA8\xE2\x80\x8D\xF0\x9F\x91\xA9\xE2\x80\x8D\xF0\x9F\x91\xA7" "!" );

	std::vector<int> positions = { 0, 3, 4, 12, 30, 31 };

	spx wanted = -1;
	int ofs = 0;
	for( size_t i = 1 ; i < positions.size() ; i++ )
	{
		ofs = pLayout->caretRight(&text, ofs, wanted);
		TEST_ASSERT(ofs == positions[i]);
	}
	for( int i = int(positions.size()) - 2 ; i >= 0 ; i-- )
	{
		ofs = pLayout->caretLeft(&text, ofs, wanted);
		TEST_ASSERT(ofs == positions[i]);
	}

	// Hit-testing gives the beginning of a grapheme, never a codepoint inside one.

	for( int x = 0 ; x < pLayout->defaultSize(&text, 64).w ; x += 64 )
	{
		int hit = pLayout->caretToPos(&text, CoordSPX(x, 8*64), wanted);
		TEST_ASSERT( std::find(positions.begin(), positions.end(), hit) != positions.end() );
	}

	TEST_ASSERT( pLayout->caretEnd(&text, 0, wanted) == 31 );
	return true;
}

//____ unicodeWordTest() ______________________________________________________

bool TextSystemTest::unicodeWordTest(std::ostream& output)
{
	auto pStyle = _createStyle();
	TEST_ASSERT(pStyle != nullptr);

	auto pLayout = PlainTextLayout::create();

	// Punctuation is not part of words.

	TestText text( pLayout, pStyle, "Hello, world! It's 3.14" );
	//                               0    5 7    12 14  18 19

	TEST_ASSERT( pLayout->caretNextWord(&text, 0) == 7 );
	TEST_ASSERT( pLayout->caretNextWord(&text, 7) == 14 );
	TEST_ASSERT( pLayout->caretPrevWord(&text, 14) == 7 );
	TEST_ASSERT( pLayout->caretPrevWord(&text, 7) == 0 );
	TEST_ASSERT( pLayout->wordBegin(&text, 2) == 0 );
	TEST_ASSERT( pLayout->wordEnd(&text, 2) == 5 );

	if( Unicode::hasUnicodeRules() )
	{
		// Apostrophes and decimal points within words and numbers.

		TEST_ASSERT( pLayout->wordEnd(&text, 14) == 18 );
		TEST_ASSERT( pLayout->caretNextWord(&text, 14) == 19 );
		TEST_ASSERT( pLayout->wordEnd(&text, 19) == 23 );
	}

	// Letters of any script make words.

	text.setText("\xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D, \xC3\xA5r");		// shalom, år
	TEST_ASSERT( pLayout->caretNextWord(&text, 0) == 10 );
	TEST_ASSERT( pLayout->wordEnd(&text, 0) == 8 );

	return true;
}

//____ unicodeLineBreakTest() _________________________________________________

bool TextSystemTest::unicodeLineBreakTest(std::ostream& output)
{
	auto pStyle = _createStyle();
	TEST_ASSERT(pStyle != nullptr);

	auto pPlain = PlainTextLayout::create();
	auto pWrap = PlainTextLayout::create( WGBP(PlainTextLayout, _.wrap = true) );

	auto widthOf = [&]( std::string_view str )
	{
		TestText measure( pPlain, pStyle, str );
		return pPlain->defaultSize(&measure, 64).w;
	};

	// A no-break space keeps words together: the line breaks at the space before them.

	{
		TestText text( pWrap, pStyle, "aaaa bbbb\xC2\xA0" "cccc" );
		text.setSize( { widthOf("aaaa bbbb c"), 1000*64 } );
		TEST_ASSERT( text.nbLines() == 2 );
		TEST_ASSERT( pWrap->lineBegin(&text, 1) == 5 );
	}

	if( Unicode::hasUnicodeRules() )
	{
		// Lines can break after a hyphen.

		{
			TestText text( pWrap, pStyle, "well-known" );
			text.setSize( { widthOf("well-kn"), 1000*64 } );
			TEST_ASSERT( text.nbLines() == 2 );
			TEST_ASSERT( pWrap->lineBegin(&text, 1) == 5 );
		}

		// And between ideographs, but not before a closing punctuation mark: the full stop
		// goes to the next line with the ideograph before it. The font has no ideographs,
		// so they are missing glyphs, which doesn't matter for where lines break.

		{
			const char * pText = "\xE4\xB8\x80\xE4\xBA\x8C\xE4\xB8\x89\xE3\x80\x82";	// Three ideographs and an ideographic full stop.

			TestText text( pWrap, pStyle, pText );
			text.setSize( { widthOf("\xE4\xB8\x80\xE4\xBA\x8C\xE4\xB8\x89"), 1000*64 } );
			TEST_ASSERT( text.nbLines() == 2 );
			TEST_ASSERT( pWrap->lineBegin(&text, 1) == 6 );
		}
	}

	return true;
}

//____ bidiTest() _____________________________________________________________

bool TextSystemTest::bidiTest(std::ostream& output)
{
	if( !Unicode::hasUnicodeRules() )
		return true;

	// Levels: Hebrew in a left-to-right paragraph is at level 1, and a paragraph that
	// begins with Hebrew is right to left.

	{
		std::string str = "ab \xD7\xA9\xD7\x9C";
		std::vector<uint8_t> levels(str.size());
		TEST_ASSERT( Unicode::bidiLevels(str, -1, levels.data()) == 0 );
		TEST_ASSERT( levels[0] == 0 && levels[3] == 1 && levels[5] == 1 );

		std::string rtl = "\xD7\xA9\xD7\x9C ab";
		TEST_ASSERT( Unicode::bidiLevels(rtl, -1, levels.data()) == 1 );
		TEST_ASSERT( levels[0] == 1 && levels[5] == 2 );
	}

	auto pHebrew = _loadFont("resources/NotoSansHebrew-Regular.ttf");
	auto pFont = _loadFont("resources/NotoSans-Regular.ttf", { pHebrew });
	TEST_ASSERT( pFont );

	auto pStyle = WGCREATE(TextStyle, _.color = Color::White, _.font = pFont, _.size = 20);
	auto pLayout = PlainTextLayout::create();

	SizeSPX canvas( 400*64, 100*64 );

	// A Hebrew word in English is displayed right to left: its first letter right of its last.

	{
		std::string str = "ab \xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D cd";			// ab shalom cd
		TestText text( pLayout, pStyle, str, canvas );

		RectSPX first = pLayout->charRect(&text, 3);
		RectSPX last = pLayout->charRect(&text, 9);
		RectSPX c = pLayout->charRect(&text, 12);
		TEST_ASSERT( first.x > last.x );
		TEST_ASSERT( c.x > first.x );
		TEST_ASSERT( pLayout->textDirection(&text, 3) == Direction::Left );
		TEST_ASSERT( pLayout->textDirection(&text, 0) == Direction::Right );

		// The caret is at the right edge of a right-to-left character.

		TEST_ASSERT( pLayout->charPos(&text, 3).x == first.x + first.w );

		// Hit-testing a letter gives it.

		TEST_ASSERT( pLayout->charAtPos(&text, CoordSPX(last.x + last.w/2, last.y + last.h/2)) == 9 );

		// Stepping right goes through every position once, left to right on screen.

		std::vector<int> visited;
		spx wanted = -1;
		int ofs = 0;
		spx prevX = -1;
		for( int i = 0 ; i < 20 && ofs < int(str.size()) ; i++ )
		{
			spx x = pLayout->charPos(&text, ofs).x;
			TEST_ASSERT( x >= prevX );
			prevX = x;
			visited.push_back(ofs);
			ofs = pLayout->caretRight(&text, ofs, wanted);
		}
		visited.push_back(ofs);

		std::vector<int> expected = { 0, 1, 2, 3, 5, 7, 9, 11, 12, 13, 14 };
		std::sort( visited.begin(), visited.end() );
		TEST_ASSERT( visited == expected );

		// Stepping left comes back the same way.

		for( int i = 0 ; i < 20 && ofs > 0 ; i++ )
			ofs = pLayout->caretLeft(&text, ofs, wanted);
		TEST_ASSERT( ofs == 0 );

		// A selection across the boundary covers parts of the line that aren't next to each
		// other, so its bounds reach from the selected Hebrew letters to the c.

		RectSPX range = pLayout->rectForRange(&text, 7, 6);					// The last two letters, the space and c.
		TEST_ASSERT( range.x <= last.x && range.x + range.w >= c.x + c.w );
	}

	// A right-to-left paragraph begins at the right: West is where its lines begin.

	{
		TestText text( pLayout, pStyle, "\xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D", canvas );
		RectSPX first = pLayout->charRect(&text, 0);
		TEST_ASSERT( first.x + first.w > canvas.w - 64 );
		TEST_ASSERT( pLayout->charPos(&text, 8).x < first.x );				// End of the line is left of its beginning.
	}

	// An overwrite caret covers the character it overwrites, the one at its offset, which in
	// right-to-left text is left of the insert caret.

	{
		auto pCaret = Caret::create();
		pCaret->setMode( CaretMode::Overwrite );
		auto pCaretLayout = PlainTextLayout::create( WGBP(PlainTextLayout, _.caret = pCaret) );

		TestText text( pCaretLayout, pStyle, "\xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D", canvas );
		text.bCaret = true;
		text.caretOfs = 2;

		RectSPX lamed = pCaretLayout->charRect(&text, 2);
		RectSPX caret = pCaretLayout->rectForCaret(&text);
		TEST_ASSERT( caret.x == lamed.x && caret.w == lamed.w );

		pCaret->setMode( CaretMode::Insert );
		caret = pCaretLayout->rectForCaret(&text);
		TEST_ASSERT( std::abs( caret.x - (lamed.x + lamed.w) ) < 64 );			// At the right of the lamed, where it begins.
	}

	// The direction of paragraphs can be set.

	{
		auto pLtrLayout = PlainTextLayout::create( WGBP(PlainTextLayout, _.direction = TextDirection::LeftToRight) );
		TestText text( pLtrLayout, pStyle, "\xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D", canvas );
		RectSPX last = pLtrLayout->charRect(&text, 6);
		TEST_ASSERT( last.x < 64 );											// Still right to left, but at the left.
	}

	// A right-to-left line too long for its canvas keeps its beginning, at the right, and
	// gets the ellipsis at the left, where it is cut.

	{
		wg::Base::setDefaultSurfaceFactory( SoftSurfaceFactory::create() );

		SizeI canvasSize(120, 40);

		auto pBackend = SoftBackend::create();
		addDefaultSoftKernels(pBackend);
		auto pDevice = GfxDeviceGen2::create(pBackend);
		auto pCanvas = SoftSurface::create(WGBP(Surface, _.size = canvasSize, _.format = PixelFormat::ARGB_8, _.canvas = true));

		auto render = [&]( std::string_view str, std::vector<uint8_t>& pixels )
		{
			TestText text( pLayout, pStyle, str, canvasSize*64 );

			pDevice->beginRender();
			pDevice->beginCanvasUpdate(pCanvas);
			pDevice->setBlendMode(BlendMode::Replace);
			pDevice->fill(Color::Black);
			pDevice->setBlendMode(BlendMode::Blend);
			pLayout->render(&text, pDevice, RectSPX(0, 0, canvasSize.w*64, canvasSize.h*64));
			pDevice->endCanvasUpdate();
			pDevice->endRender();

			auto buffer = pCanvas->allocPixelBuffer();
			pCanvas->pushPixels(buffer);
			pixels.resize( canvasSize.w * canvasSize.h );
			for( int y = 0 ; y < canvasSize.h ; y++ )
				for( int x = 0 ; x < canvasSize.w ; x++ )
					pixels[y*canvasSize.w + x] = buffer.pixels[y * buffer.pitch + x*4 + 1];
			pCanvas->freePixelBuffer(buffer);

			RectSPX last = pLayout->charRect(&text, 6);						// The last letter of the first word.
			return last.x / 64;
		};

		std::string shalom = "\xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D";
		std::vector<uint8_t> word, line;
		int wordLeft = render( shalom, word );
		render( shalom + " " + shalom + " " + shalom + " " + shalom + " " + shalom, line );

		int litLeft = 0;
		for( int y = 0 ; y < canvasSize.h ; y++ )
		{
			for( int x = wordLeft ; x < canvasSize.w ; x++ )
				TEST_ASSERT( word[y*canvasSize.w + x] == line[y*canvasSize.w + x] );		// The first word, as on its own.
			for( int x = 0 ; x < canvasSize.w / 4 ; x++ )
				if( line[y*canvasSize.w + x] > 128 )
					litLeft++;
		}
		TEST_ASSERT( litLeft > 0 );												// The ellipsis.
	}

	return true;
}

//____ colorGlyphTest() _______________________________________________________

bool TextSystemTest::colorGlyphTest(std::ostream& output)
{
	wg::Base::setDefaultSurfaceFactory( SoftSurfaceFactory::create() );

	auto pEmoji = _loadFont("resources/AppleColorEmoji_subset.otf");
	auto pFont = _loadFont("resources/NotoSans-Regular.ttf", { pEmoji });
	TEST_ASSERT( pEmoji && pFont );
	TEST_ASSERT( !pEmoji->isMonochrome() && pFont->isMonochrome() );

	// Glyphs of an sbix font are color bitmaps of fixed sizes, scaled to the size asked for.
	// They are one em wide in this font.

	GlyphId heart = pEmoji->nominalGlyph(0x2665);
	for( int size : { 14, 24, 40 } )
	{
		GlyphBitmap bitmap;
		TEST_ASSERT( pEmoji->glyphBitmap(heart, size*64, bitmap) );
		TEST_ASSERT( bitmap.bColor );
		TEST_ASSERT( bitmap.pSurface->pixelFormat() == PixelFormat::ARGB_8 );
		TEST_ASSERT( bitmap.rect.w == size*64 && bitmap.rect.h == size*64 );
		TEST_ASSERT( pEmoji->advance(heart, size*64) == size*64 );
	}

	// A heart is text from the first font, unless followed by U+FE0F, which asks for the
	// emoji, from the font with colors.

	auto fontOf = [&]( std::string_view str )
	{
		std::vector<ShapedGlyph> glyphs;
		std::vector<GlyphRun> runs;
		ShapeSpec spec;
		spec.text = str;
		spec.end = int(str.size());
		spec.size = 20*64;
		shapeAll( pFont, spec, glyphs, runs );
		return runs.size() == 1 ? runs[0].pFont : nullptr;
	};

	TEST_ASSERT( fontOf("\xE2\x99\xA5") == pFont );
	TEST_ASSERT( fontOf("\xE2\x99\xA5\xEF\xB8\x8F") == pEmoji );
	TEST_ASSERT( fontOf("\xE2\x99\xA5\xEF\xB8\x8E") == pFont );

	// Drawn in black text, the emoji keeps its red.

	auto pStyle = WGCREATE(TextStyle, _.color = Color::Black, _.font = pFont, _.size = 30);
	auto pLayout = PlainTextLayout::create();

	SizeI canvasSize(60, 50);

	auto pBackend = SoftBackend::create();
	addDefaultSoftKernels(pBackend);
	auto pDevice = GfxDeviceGen2::create(pBackend);
	auto pCanvas = SoftSurface::create(WGBP(Surface, _.size = canvasSize, _.format = PixelFormat::ARGB_8, _.canvas = true));

	TestText text( pLayout, pStyle, "\xE2\x99\xA5\xEF\xB8\x8F", canvasSize*64 );

	pDevice->beginRender();
	pDevice->beginCanvasUpdate(pCanvas);
	pDevice->setBlendMode(BlendMode::Replace);
	pDevice->fill(Color::White);
	pDevice->setBlendMode(BlendMode::Blend);
	pLayout->render(&text, pDevice, RectSPX(0, 0, canvasSize.w*64, canvasSize.h*64));
	pDevice->endCanvasUpdate();
	pDevice->endRender();

	auto buffer = pCanvas->allocPixelBuffer();
	pCanvas->pushPixels(buffer);

	int red = 0;
	for( int y = 0 ; y < canvasSize.h ; y++ )
	{
		const uint8_t * p = buffer.pixels + y * buffer.pitch;
		for( int x = 0 ; x < canvasSize.w ; x++, p += 4 )
			if( p[2] > 150 && p[1] < 100 && p[0] < 100 )		// ARGB_8 in memory: B, G, R, A.
				red++;
	}
	pCanvas->freePixelBuffer(buffer);

	TEST_ASSERT( red > 50 );
	return true;
}

//____ bitmapCacheTest() ______________________________________________________

class CacheListener : public BitmapCacheListener
{
public:
	void _cacheSurfaceAdded(Surface* pSurface) override { added++; }
	void _cacheSurfacesRemoved(int nSurfaces, Surface* pSurfaces[]) override { removed += nSurfaces; }
	void _cacheCleared() override { cleared++; }

	int added = 0, removed = 0, cleared = 0;
};

bool TextSystemTest::bitmapCacheTest(std::ostream& output)
{
	auto pFactory = SoftSurfaceFactory::create();
	auto pCache = BitmapCache::create( 0, pFactory );

	CacheListener listener;
	pCache->addListener(&listener);

	// Slots of the same height share a surface, color has surfaces of its own.

	Surface_p pAlpha1, pAlpha2, pColor;
	CoordI ofs1, ofs2, ofs3;
	std::tie(pAlpha1, ofs1) = pCache->getCacheSlot( {10,10} );
	std::tie(pAlpha2, ofs2) = pCache->getCacheSlot( {10,10} );
	std::tie(pColor, ofs3) = pCache->getCacheSlot( {10,10}, PixelFormat::ARGB_8 );

	TEST_ASSERT( pAlpha1 == pAlpha2 && ofs2.x == ofs1.x + 10 );
	TEST_ASSERT( pAlpha1->pixelFormat() == PixelFormat::Alpha_8 );
	TEST_ASSERT( pColor->pixelFormat() == PixelFormat::ARGB_8 );
	TEST_ASSERT( pCache->nbSurfaces() == 2 && listener.added == 2 );

	int size = pCache->size();
	TEST_ASSERT( size == pAlpha1->pixelSize().w * pAlpha1->pixelSize().h + pColor->pixelSize().w * pColor->pixelSize().h * 4 );

	// The cache keeps to its limit as it grows, by removing its oldest surfaces. A slot 40
	// pixels high gets a new surface of 1024 x 48 pixels, so with this limit the oldest
	// surface has to go to make room for it.

	int newSurfaceSize = 1024 * 48;
	pCache->setLimit( size + newSurfaceSize - 1 );
	TEST_ASSERT( listener.removed == 0 );

	Surface_p pNew;
	CoordI ofs4;
	std::tie(pNew, ofs4) = pCache->getCacheSlot( {10,40} );			// Another height, another surface.

	TEST_ASSERT( pCache->size() <= size + newSurfaceSize - 1 );
	TEST_ASSERT( listener.removed == 1 );
	TEST_ASSERT( pCache->getSurfaces().size() == 2 );

	auto surfaces = pCache->getSurfaces();
	TEST_ASSERT( std::find(surfaces.begin(), surfaces.end(), pNew) != surfaces.end() );
	TEST_ASSERT( std::find(surfaces.begin(), surfaces.end(), pAlpha1) == surfaces.end() );		// The oldest is gone.

	pCache->removeListener(&listener);
	return true;
}

//____ fontFeatureTest() ______________________________________________________

bool TextSystemTest::fontFeatureTest(std::ostream& output)
{
	auto pFont = _loadFont("resources/NotoSans-Regular.ttf");
	TEST_ASSERT( pFont );

	TEST_ASSERT( fontTag("liga") == 0x6C696761 );

	// Ligatures can be turned off.

	auto glyphCount = [&]( std::string_view str, std::initializer_list<FontFeature> features )
	{
		std::vector<FontFeature> f(features);
		std::vector<ShapedGlyph> glyphs;
		ShapeSpec spec;
		spec.text = str;
		spec.end = int(str.size());
		spec.size = 20*64;
		spec.nbFeatures = int(f.size());
		spec.pFeatures = f.data();
		shapeGlyphsAll( pFont, spec, glyphs );
		return int(glyphs.size());
	};

	TEST_ASSERT( glyphCount("office", {}) < 6 );
	TEST_ASSERT( glyphCount("office", { { fontTag("liga"), 0 } }) == 6 );

	// Features of inner styles override the same features of outer ones and add to others.

	auto pOuter = WGCREATE(TextStyle, _.features = { { fontTag("liga"), 0 }, { fontTag("tnum"), 1 } }, _.font = pFont, _.language = "sv" );
	auto pInner = WGCREATE(TextStyle, _.features = { { fontTag("liga"), 1 }, { fontTag("zero"), 1 } } );

	TextAttr attr;
	pOuter->exportAttr( State::Default, &attr, 64 );
	TEST_ASSERT( attr.nbFeatures == 2 && attr.language == "sv" );

	pInner->addToAttr( State::Default, &attr, 64 );
	TEST_ASSERT( attr.nbFeatures == 3 );
	TEST_ASSERT( attr.features[0].tag == fontTag("liga") && attr.features[0].value == 1 );
	TEST_ASSERT( attr.features[2].tag == fontTag("zero") );
	TEST_ASSERT( attr.language == "sv" );

	// A layout shapes with the features of its styles: without ligatures, the f and the i of
	// office are cells of their own widths.

	auto pLayout = PlainTextLayout::create();
	{
		auto pStyle = WGCREATE(TextStyle, _.color = Color::White, _.features = { { fontTag("liga"), 0 } }, _.font = pFont, _.size = 20 );
		TestText text( pLayout, pStyle, "office" );
		TEST_ASSERT( pLayout->charRect(&text, 2).w != pLayout->charRect(&text, 3).w );
	}
	{
		auto pStyle = WGCREATE(TextStyle, _.color = Color::White, _.font = pFont, _.size = 20 );
		TestText text( pLayout, pStyle, "office" );
		TEST_ASSERT( pLayout->charRect(&text, 1).w == pLayout->charRect(&text, 2).w );		// Cells of the ffi ligature.
		TEST_ASSERT( pLayout->charRect(&text, 2).x + pLayout->charRect(&text, 2).w == pLayout->charRect(&text, 3).x );
	}

	return true;
}

//____ variableFontTest() _____________________________________________________

bool TextSystemTest::variableFontTest(std::ostream& output)
{
	wg::Base::setDefaultSurfaceFactory( SoftSurfaceFactory::create() );

	auto pBlob = loadBlob("resources/Cantarell-VF.otf");
	TEST_ASSERT( pBlob );

	auto pThin = FreeTypeFont::create( WAXBP(FreeTypeFont, _.blob = pBlob, _.variations = { { fontTag("wght"), 100 } }) );
	auto pBold = FreeTypeFont::create( WAXBP(FreeTypeFont, _.blob = pBlob, _.variations = { { fontTag("wght"), 800 } }) );
	TEST_ASSERT( pThin && pBold );

	// Bold is wider and has more ink.

	spx size = 40*64;
	GlyphId m = pThin->nominalGlyph('m');
	TEST_ASSERT( m != 0 && pBold->nominalGlyph('m') == m );
	TEST_ASSERT( pBold->advance(m, size) > pThin->advance(m, size) );

	auto ink = [&]( Font * pFont )
	{
		GlyphBitmap bitmap;
		if( !pFont->glyphBitmap(m, size, bitmap) )
			return 0;

		RectI r = bitmap.rect / 64;
		auto buffer = bitmap.pSurface->allocPixelBuffer(r);
		bitmap.pSurface->pushPixels(buffer);

		int sum = 0;
		for( int y = 0 ; y < r.h ; y++ )
			for( int x = 0 ; x < r.w ; x++ )
				sum += buffer.pixels[y * buffer.pitch + x];

		bitmap.pSurface->freePixelBuffer(buffer);
		return sum;
	};

	TEST_ASSERT( ink(pBold) > ink(pThin) * 2 );

	// HarfBuzz shapes with the same settings.

	auto shapedAdvance = [&]( Font * pFont )
	{
		std::vector<ShapedGlyph> glyphs;
		ShapeSpec spec;
		spec.text = "m";
		spec.end = 1;
		spec.size = size;
		shapeGlyphsAll( pFont, spec, glyphs );
		return glyphs.size() == 1 ? glyphs[0].advance : 0;
	};

	TEST_ASSERT( shapedAdvance(pBold) == pBold->advance(m, size) );
	TEST_ASSERT( shapedAdvance(pThin) == pThin->advance(m, size) );

	// Named instances are other settings of the axes.

	auto pFirst = FreeTypeFont::create( WAXBP(FreeTypeFont, _.blob = pBlob, _.namedInstance = 1) );
	auto pLast = FreeTypeFont::create( WAXBP(FreeTypeFont, _.blob = pBlob, _.namedInstance = 5) );
	TEST_ASSERT( pFirst && pLast );
	TEST_ASSERT( pFirst->advance(m, size) != pLast->advance(m, size) );

	return true;
}

//____ compositionTest() ______________________________________________________

bool TextSystemTest::compositionTest(std::ostream& output)
{
	wg::Base::setDefaultSurfaceFactory( SoftSurfaceFactory::create() );

	auto pStyle = _createStyle();
	TEST_ASSERT(pStyle != nullptr);

	TextStyle_p pOldDefault = wg::Base::defaultStyle();
	wg::Base::setDefaultStyle(pStyle);

	auto pBackend = SoftBackend::create();
	addDefaultSoftKernels(pBackend);
	auto pDevice = GfxDeviceGen2::create(pBackend);
	auto pCanvas = SoftSurface::create(WGBP(Surface, _.size = {200,50}, _.format = PixelFormat::ARGB_8, _.canvas = true));

	auto pRoot = RootPanel::create( WGBP(RootPanel, _.canvasSurface = pCanvas, _.gfxDevice = pDevice) );
	auto pEditor = TextEditor::create();
	pRoot->slot = pEditor;

	auto pInput = wg::Base::inputHandler();
	auto pRouter = wg::Base::msgRouter();

	pInput->setFocusedWindow(pRoot);
	pEditor->grabFocus();
	pRouter->dispatch();

	auto& editor = pEditor->editor;
	editor.setText("ab");
	editor.setCaretOfs(2);

	// Text being composed is shown in the text where the caret is, and replaced as it changes.

	pInput->putComposition("n", 1, 0);
	pRouter->dispatch();
	TEST_ASSERT( editor.text() == "abn" );

	pInput->putComposition("ni", 2, 0);
	pRouter->dispatch();
	TEST_ASSERT( editor.text() == "abni" );
	TEST_ASSERT( editor.caretOfs() == 4 );

	pInput->putComposition("\xE4\xBD\xA0", 3, 0);					// ni, converted
	pRouter->dispatch();
	TEST_ASSERT( editor.text() == "ab\xE4\xBD\xA0" );

	// Committed text replaces it, and an empty composition after it changes nothing.

	pInput->putText("\xE4\xBD\xA0\xE5\xA5\xBD");					// nihao
	pInput->putComposition("", 0, 0);
	pRouter->dispatch();
	TEST_ASSERT( editor.text() == "ab\xE4\xBD\xA0\xE5\xA5\xBD" );
	TEST_ASSERT( editor.caretOfs() == 8 );

	// An empty composition takes away what was composed.

	pInput->putComposition("x", 1, 0);
	pRouter->dispatch();
	TEST_ASSERT( editor.text() == "ab\xE4\xBD\xA0\xE5\xA5\xBD" "x" );

	pInput->putComposition("", 0, 0);
	pRouter->dispatch();
	TEST_ASSERT( editor.text() == "ab\xE4\xBD\xA0\xE5\xA5\xBD" );
	TEST_ASSERT( editor.caretOfs() == 8 );

	// Losing focus ends it too.

	pInput->putComposition("y", 1, 0);
	pRouter->dispatch();
	pEditor->releaseFocus();
	pRouter->dispatch();
	TEST_ASSERT( editor.text() == "ab\xE4\xBD\xA0\xE5\xA5\xBD" );

	pInput->setFocusedWindow(nullptr);
	wg::Base::setDefaultStyle(pOldDefault);
	return true;
}

//____ spaceTest() ____________________________________________________________

bool TextSystemTest::spaceTest(std::ostream& output)
{
	auto pFactory = SoftSurfaceFactory::create();
	wg::Base::setDefaultSurfaceFactory( pFactory );

	// SysFont has no glyph for space. Spaces take its whitespace advance and draw nothing,
	// also with a backup font that has a space of its own.

	auto pNoto = _loadFont("resources/NotoSans-Regular.ttf");
	auto pSys = SysFont::create( pFactory, { pNoto } );
	TEST_ASSERT( FontInternals::nominalGlyph(pSys, ' ') == 0 );			// Of its own.

	spx whitespace = pSys->metrics(14*64).whitespaceAdvance;

	for( const char * pText : { "a b", "a\xC2\xA0" "b", "a\xE2\x80\x83" "b" } )			// Space, no-break space, em space.
	{
		std::vector<ShapedGlyph> glyphs;
		std::vector<GlyphRun> runs;
		ShapeSpec spec;
		spec.text = pText;
		spec.end = int(strlen(pText));
		spec.size = 14*64;
		shapeAll( pSys, spec, glyphs, runs );

		TEST_ASSERT( runs.size() == 1 && runs[0].pFont == pSys );
		TEST_ASSERT( glyphs.size() == 3 );
		TEST_ASSERT( glyphs[1].id == 0 && glyphs[1].advance == whitespace );
	}

	// Drawn, spaces add nothing: "a  b" lights the same pixels as "ab", moved apart.

	auto pStyle = WGCREATE(TextStyle, _.color = Color::White, _.font = pSys, _.size = 14);
	auto pLayout = PlainTextLayout::create();

	SizeI canvasSize(120, 30);

	auto pBackend = SoftBackend::create();
	addDefaultSoftKernels(pBackend);
	auto pDevice = GfxDeviceGen2::create(pBackend);
	auto pCanvas = SoftSurface::create(WGBP(Surface, _.size = canvasSize, _.format = PixelFormat::ARGB_8, _.canvas = true));

	auto litPixels = [&]( std::string_view str )
	{
		TestText text( pLayout, pStyle, str, canvasSize*64 );

		pDevice->beginRender();
		pDevice->beginCanvasUpdate(pCanvas);
		pDevice->setBlendMode(BlendMode::Replace);
		pDevice->fill(Color::Black);
		pDevice->setBlendMode(BlendMode::Blend);
		pLayout->render(&text, pDevice, RectSPX(0, 0, canvasSize.w*64, canvasSize.h*64));
		pDevice->endCanvasUpdate();
		pDevice->endRender();

		auto buffer = pCanvas->allocPixelBuffer();
		pCanvas->pushPixels(buffer);
		int lit = 0;
		for( int y = 0 ; y < canvasSize.h ; y++ )
			for( int x = 0 ; x < canvasSize.w ; x++ )
				if( buffer.pixels[y * buffer.pitch + x*4 + 1] > 128 )
					lit++;
		pCanvas->freePixelBuffer(buffer);
		return lit;
	};

	int ab = litPixels("ab");
	TEST_ASSERT( ab > 0 );
	TEST_ASSERT( litPixels("a  b") == ab );
	TEST_ASSERT( litPixels("a\xC2\xA0\xE2\x80\x83" "b") == ab );

	return true;
}

//____ bidiEditTest() _________________________________________________________

bool TextSystemTest::bidiEditTest(std::ostream& output)
{
	if( !Unicode::hasUnicodeRules() )
		return true;

	wg::Base::setDefaultSurfaceFactory( SoftSurfaceFactory::create() );

	auto pArabic = _loadFont("resources/NotoNaskhArabic-Regular.ttf");
	auto pFont = _loadFont("resources/NotoSans-Regular.ttf", { pArabic });
	TEST_ASSERT( pFont );

	auto pStyle = WGCREATE(TextStyle, _.color = Color::White, _.font = pFont, _.size = 20);
	auto pLayout = PlainTextLayout::create();

	SizeSPX canvas( 600*64, 100*64 );

	// Moving right through an Arabic word in English text, the caret moves each step and
	// gets to the end.

	{
		std::string str = "hello \xD8\xB3\xD9\x84\xD8\xA7\xD9\x85 world";		// hello salam world
		TestText text( pLayout, pStyle, str, canvas );

		spx wanted = -1;
		int ofs = 0;
		spx prevX = pLayout->charPos(&text, 0).x;
		int steps = 0;
		while( ofs < int(str.size()) && steps < 40 )
		{
			ofs = pLayout->caretRight(&text, ofs, wanted);
			spx x = pLayout->charPos(&text, ofs).x;
			TEST_ASSERT( x > prevX );
			prevX = x;
			steps++;
		}
		TEST_ASSERT( ofs == int(str.size()) );
	}

	// Latin letters typed into Arabic text: the caret is right after the last letter
	// typed, where the next one goes.

	{
		std::string str = "\xD8\xB3\xD9\x84\xD8\xA7\xD9\x85" "abc \xD8\xB9\xD9\x84\xD9\x8A";		// salam abc ali
		TestText text( pLayout, pStyle, str, canvas );

		RectSPX c = pLayout->charRect(&text, 10);
		TEST_ASSERT( pLayout->charPos(&text, 11).x == c.x + c.w );

		RectSPX a = pLayout->charRect(&text, 8);
		TEST_ASSERT( pLayout->charPos(&text, 8).x == a.x );						// Before the a, at its left.
	}

	// Keeping the side of the caret, stepping right still goes through every place on the
	// line once. Left of the Arabic word, the end of the space before it and the end of the
	// word are at the same place: coming from the left the caret goes with the space, coming
	// from the right with the word. Typed text goes where the caret is shown whatever its
	// direction: Latin letters after the space, Arabic letters at the end of the word.

	{
		std::string str = "hello \xD8\xB3\xD9\x84\xD8\xA7\xD9\x85 world";		// hello salam world
		TestText text( pLayout, pStyle, str, canvas );
		text.bCaret = true;

		auto caretX = [&]() { return pLayout->rectForCaret(&text).x; };

		int autoSteps = 0;
		spx wanted = -1;
		for( int ofs = 0 ; ofs < int(str.size()) && autoSteps < 40 ; autoSteps++ )
			ofs = pLayout->caretRight(&text, ofs, wanted);

		spx spaceRight = pLayout->charRect(&text, 5).x + pLayout->charRect(&text, 5).w;
		bool bPassedSpace = false;

		CaretSide side = CaretSide::After;
		text.caretOfs = 0;
		text.caretSide = side;
		spx prevX = caretX();
		int steps = 0;
		while( steps < 40 )
		{
			int ofs = pLayout->caretRight(&text, text.caretOfs, wanted, side);
			if( ofs == text.caretOfs && side == text.caretSide )
				break;

			text.caretOfs = ofs;
			text.caretSide = side;
			spx x = caretX();
			TEST_ASSERT( x > prevX );
			prevX = x;
			steps++;

			if( !bPassedSpace && std::abs(x - spaceRight) < 64 )
			{
				bPassedSpace = true;
				TEST_ASSERT( ofs == 6 && side == CaretSide::Before );
				TEST_ASSERT( pLayout->insertionOffset(&text, ofs, side, "x") == 6 );
				TEST_ASSERT( pLayout->insertionOffset(&text, ofs, side, "\xD8\xA8") == 14 );
				TEST_ASSERT( pLayout->insertionOffset(&text, ofs, side, " ") == 6 );
			}
		}
		TEST_ASSERT( bPassedSpace );
		TEST_ASSERT( text.caretOfs == int(str.size()) );
		TEST_ASSERT( steps == autoSteps );

		// Back to the left of the word from the right of it.

		while( steps-- > 0 )
		{
			text.caretOfs = pLayout->caretLeft(&text, text.caretOfs, wanted, side);
			text.caretSide = side;
			if( std::abs(caretX() - spaceRight) < 64 )
				break;
		}
		TEST_ASSERT( text.caretOfs == 14 && side == CaretSide::Before );
		TEST_ASSERT( pLayout->insertionOffset(&text, text.caretOfs, side, "x") == 6 );
		TEST_ASSERT( pLayout->insertionOffset(&text, text.caretOfs, side, "\xD8\xA8") == 14 );
	}

	// Backspace erases the character before in the text, whatever the direction.

	auto pBackend = SoftBackend::create();
	addDefaultSoftKernels(pBackend);
	auto pDevice = GfxDeviceGen2::create(pBackend);
	auto pCanvas = SoftSurface::create(WGBP(Surface, _.size = {600,50}, _.format = PixelFormat::ARGB_8, _.canvas = true));

	auto pRoot = RootPanel::create( WGBP(RootPanel, _.canvasSurface = pCanvas, _.gfxDevice = pDevice) );
	auto pEditor = TextEditor::create( WGBP(TextEditor, _.editor.style = pStyle) );
	pRoot->slot = pEditor;

	wg::Base::inputHandler()->setFocusedWindow(pRoot);
	pEditor->grabFocus();
	wg::Base::msgRouter()->dispatch();

	auto& editor = pEditor->editor;
	auto pInput = wg::Base::inputHandler();

	const int nativeBackspace = 1001, nativeDelete = 1002, nativeLeft = 1003, nativeRight = 1004;		// Any codes, mapped for the test.
	pInput->mapKey( nativeBackspace, Key::Backspace );
	pInput->mapKey( nativeDelete, Key::Delete );
	pInput->mapKey( nativeLeft, Key::Left );
	pInput->mapKey( nativeRight, Key::Right );

	auto press = [&]( int nativeKey )
	{
		pInput->setKey( nativeKey, true );
		pInput->setKey( nativeKey, false );
		wg::Base::msgRouter()->dispatch();
	};

	editor.setText("\xD8\xB3\xD9\x84\xD8\xA7\xD9\x85" "abc \xD8\xB9\xD9\x84\xD9\x8A");
	editor.setCaretOfs(11);
	press( nativeBackspace );
	TEST_ASSERT( editor.text() == "\xD8\xB3\xD9\x84\xD8\xA7\xD9\x85" "ab \xD8\xB9\xD9\x84\xD9\x8A" );
	TEST_ASSERT( editor.caretOfs() == 10 );

	editor.setText("\xD8\xB3\xD9\x84\xD8\xA7\xD9\x85");						// salam
	editor.setCaretOfs(4);
	press( nativeBackspace );
	TEST_ASSERT( editor.text() == "\xD8\xB3\xD8\xA7\xD9\x85" );					// The lam before the caret is gone.
	press( nativeDelete );
	TEST_ASSERT( editor.text() == "\xD8\xB3\xD9\x85" );								// And the alef after it.

	// Typing at the left end of an Arabic word in English text, reached from the left and
	// from the right.

	const char * salam = "\xD8\xB3\xD9\x84\xD8\xA7\xD9\x85";
	const char * beh = "\xD8\xA8";

	editor.setText( std::string("hello ") + salam + " world" );
	editor.setCaretOfs(0);
	for( int i = 0 ; i < 6 ; i++ )
		press( nativeRight );
	TEST_ASSERT( editor.caretOfs() == 6 );
	editor.caretPut("x");
	editor.caretPut(beh);
	TEST_ASSERT( editor.text() == std::string("hello x") + salam + beh + " world" );
	TEST_ASSERT( editor.caretOfs() == 17 );

	editor.setText( std::string("hello ") + salam + " world" );
	editor.setCaretOfs(6);											// Right of the word, at its beginning.
	for( int i = 0 ; i < 10 && editor.caretOfs() != 14 && editor.caretOfs() != 5 ; i++ )
		press( nativeLeft );
	TEST_ASSERT( editor.caretOfs() == 14 );							// At its end, left of it.
	editor.caretPut("x");
	TEST_ASSERT( editor.text() == std::string("hello x") + salam + " world" );
	TEST_ASSERT( editor.caretOfs() == 7 );

	pInput->unmapKey( nativeBackspace );
	pInput->unmapKey( nativeDelete );
	pInput->unmapKey( nativeLeft );
	pInput->unmapKey( nativeRight );

	wg::Base::inputHandler()->setFocusedWindow(nullptr);
	return true;
}

//____ editConsistencyTest() __________________________________________________

// Edits shape again only the paragraphs they touch. After each of many random edits, the
// text must be laid out exactly as the same text laid out from scratch.

bool TextSystemTest::editConsistencyTest(std::ostream& output)
{
	auto pArabic = _loadFont("resources/NotoNaskhArabic-Regular.ttf");
	auto pFont = _loadFont("resources/NotoSans-Regular.ttf", { pArabic });
	TEST_ASSERT( pFont );

	auto pStyle = WGCREATE(TextStyle, _.color = Color::White, _.font = pFont, _.size = 16);
	auto pBold = WGCREATE(TextStyle, _.font = _loadFont("resources/NotoSans-Bold.ttf", { pArabic }));

	TextLayout_p layouts[2] = {
		PlainTextLayout::create( WGBP(PlainTextLayout, _.wrap = true) ),
		MarkdownTextLayout::create( WGBP(MarkdownTextLayout, _.strong = pBold, _.wrap = true) )
	};

	const char * snippets[] = { "word ", "\n", "\t", "x", "\xD8\xB3\xD9\x84\xD8\xA7\xD9\x85 ", "\xF0\x9F\x98\x80",
								"office ", "**bold** ", "*", "\n\nnew paragraph\n", "e\xCC\x81", "123 " };

	uint32_t seed = 12345;
	auto random = [&seed]( int n ) { seed = seed * 1103515245 + 12345; return int((seed >> 8) % uint32_t(n)); };

	for( auto& pLayout : layouts )
	{
		TestText text( pLayout, pStyle, "First paragraph with some words.\nSecond \xD8\xB3\xD9\x84\xD8\xA7\xD9\x85 line.\n\nThird, with a tab:\there.", { 300*64, 1000*64 } );

		for( int step = 0 ; step < 300 ; step++ )
		{
			const std::string& str = text.text();
			int len = int(str.size());

			if( len > 0 && random(3) == 0 )
			{
				int ofs = Utf8::alignToCodepoint( str, random(len) );
				int end = Utf8::alignToCodepoint( str, std::min( len, ofs + 1 + random(12) ) );
				if( end <= ofs )
					end = Utf8::next( str, ofs );
				text.replace( ofs, end - ofs, "" );
			}
			else
			{
				int ofs = Utf8::alignToCodepoint( str, len > 0 ? random(len + 1) : 0 );
				text.replace( ofs, 0, snippets[ random( int(sizeof(snippets)/sizeof(snippets[0])) ) ] );
			}

			TestText fresh( pLayout, pStyle, text.text(), { 300*64, 1000*64 } );

			if( pLayout->defaultSize(&text, 64) != pLayout->defaultSize(&fresh, 64) || text.nbLines() != fresh.nbLines() )
				output << "DBG layout " << (&pLayout - layouts) << " step " << step << " sizes " << pLayout->defaultSize(&text, 64).w << "x" << pLayout->defaultSize(&text, 64).h << " vs " << pLayout->defaultSize(&fresh, 64).w << "x" << pLayout->defaultSize(&fresh, 64).h << " text '" << text.text() << "'\n";
			TEST_ASSERT( text.nbLines() == fresh.nbLines() );
			TEST_ASSERT( pLayout->defaultSize(&text, 64) == pLayout->defaultSize(&fresh, 64) );

			for( int line = 0 ; line < text.nbLines() ; line++ )
				TEST_ASSERT( pLayout->lineBegin(&text, line) == pLayout->lineBegin(&fresh, line) && pLayout->lineEnd(&text, line) == pLayout->lineEnd(&fresh, line) );

			const std::string& now = text.text();
			for( int ofs = 0 ; ofs <= int(now.size()) ; ofs = ofs < int(now.size()) ? Utf8::next(now, ofs) : ofs + 1 )
			{
				if( pLayout->charRect(&text, ofs) != pLayout->charRect(&fresh, ofs) )
				{
					output << "Step " << step << ", offset " << ofs << " differs in: '" << now << "'\n";
					TEST_ASSERT( false );
				}
			}
		}
	}

	return true;
}

//____ alignmentTest() ________________________________________________________

// alignX places lines where they begin (Begin) or end (End), by the direction of their
// paragraph, or stretches them to the width (Justify). alignY places the text.

bool TextSystemTest::alignmentTest(std::ostream& output)
{
	auto pHebrew = _loadFont("resources/NotoSansHebrew-Regular.ttf");
	auto pFont = _loadFont("resources/NotoSans-Regular.ttf", { pHebrew });
	TEST_ASSERT( pFont );

	auto pStyle = WGCREATE(TextStyle, _.color = Color::White, _.font = pFont, _.size = 20);

	SizeSPX canvas( 300*64, 400*64 );
	const spx near = 8*64;											// The room for the caret at the end of a line is a few pixels.

	// The left and right edges of the visible characters of a line.

	auto lineSpan = []( TextLayout * pLayout, TestText& text, int line, spx& left, spx& right )
	{
		const std::string& str = text.text();
		int begin = pLayout->lineBegin(&text, line);
		int end = pLayout->lineBegin(&text, line+1);
		if( end < 0 )
			end = int(str.size());

		left = INT_MAX;
		right = INT_MIN;
		for( int ofs = begin ; ofs < end ; ofs = Utf8::next(str, ofs) )
		{
			if( str[ofs] == ' ' || str[ofs] == '\n' )
				continue;
			RectSPX r = pLayout->charRect(&text, ofs);
			left = std::min( left, r.x );
			right = std::max( right, r.x + r.w );
		}
	};

	std::string shalom = "\xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D";
	std::string twoParagraphs = "abc\n" + shalom;

	// Begin is the left of a left-to-right paragraph and the right of a right-to-left one.

	{
		auto pLayout = PlainTextLayout::create();
		TestText text( pLayout, pStyle, twoParagraphs, canvas );

		spx left, right;
		lineSpan( pLayout, text, 0, left, right );
		TEST_ASSERT( left < near );
		lineSpan( pLayout, text, 1, left, right );
		if( Unicode::hasUnicodeRules() )
		{
			TEST_ASSERT( right == canvas.w );
		}
		else
		{
			TEST_ASSERT( left < near );									// All paragraphs are left to right without bidi.
		}
	}

	// End the other way around, and Center in the middle.

	{
		auto pLayout = PlainTextLayout::create( WGBP(PlainTextLayout, _.alignX = Alignment::End) );
		TestText text( pLayout, pStyle, twoParagraphs, canvas );

		spx left, right;
		lineSpan( pLayout, text, 0, left, right );
		TEST_ASSERT( right > canvas.w - near && right <= canvas.w );
		lineSpan( pLayout, text, 1, left, right );
		if( Unicode::hasUnicodeRules() )
		{
			TEST_ASSERT( left >= 0 && left < near );
		}
		else
		{
			TEST_ASSERT( right > canvas.w - near && right <= canvas.w );
		}
	}

	{
		auto pLayout = PlainTextLayout::create( WGBP(PlainTextLayout, _.alignX = Alignment::Center) );
		TestText text( pLayout, pStyle, twoParagraphs, canvas );

		for( int line = 0 ; line < 2 ; line++ )
		{
			spx left, right;
			lineSpan( pLayout, text, line, left, right );
			TEST_ASSERT( std::abs( (left + right) / 2 - canvas.w / 2 ) < near );
		}
	}

	// alignY places the text: Begin at the top, Center in the middle, End at the bottom.

	{
		spx tops[3];
		Alignment alignments[3] = { Alignment::Begin, Alignment::Center, Alignment::End };
		for( int i = 0 ; i < 3 ; i++ )
		{
			auto pLayout = PlainTextLayout::create( WGBP(PlainTextLayout, _.alignY = alignments[i]) );
			TestText text( pLayout, pStyle, "abc", canvas );
			tops[i] = pLayout->charRect(&text, 0).y;
		}
		RectSPX r;
		{
			auto pLayout = PlainTextLayout::create();
			TestText text( pLayout, pStyle, "abc", canvas );
			r = pLayout->charRect(&text, 0);
		}
		TEST_ASSERT( tops[0] == 0 );
		TEST_ASSERT( std::abs( tops[1] - (canvas.h - r.h) / 2 ) <= 64 );
		TEST_ASSERT( tops[2] == canvas.h - r.h );
	}

	// Justified lines are stretched from where they begin to the width, by their spaces, except
	// the last line of a paragraph, which is placed as with Begin.

	{
		std::string str = "The quick brown fox jumps over the lazy dog and keeps on running far away from here.\nShort line.";
		SizeSPX narrow( 200*64, 400*64 );

		auto pJustified = PlainTextLayout::create( WGBP(PlainTextLayout, _.alignX = Alignment::Justify, _.wrap = true) );
		auto pBegin = PlainTextLayout::create( WGBP(PlainTextLayout, _.wrap = true) );
		TestText text( pJustified, pStyle, str, narrow );
		TestText plain( pBegin, pStyle, str, narrow );

		int nbLines = text.nbLines();
		TEST_ASSERT( nbLines >= 4 );
		TEST_ASSERT( nbLines == plain.nbLines() );

		int lastOfParagraph = pJustified->charLine(&text, int(str.find('\n')));
		spx justifiedRight = -1;

		for( int line = 0 ; line < nbLines ; line++ )
		{
			spx left, right, plainLeft, plainRight;
			lineSpan( pJustified, text, line, left, right );
			lineSpan( pBegin, plain, line, plainLeft, plainRight );

			TEST_ASSERT( left == plainLeft );

			if( line < lastOfParagraph )
			{
				TEST_ASSERT( right > plainRight && right > narrow.w - near );
				if( justifiedRight >= 0 )
					TEST_ASSERT( right == justifiedRight );					// All end at the same place.
				justifiedRight = right;
			}
			else
				TEST_ASSERT( right == plainRight );
		}

		// Hit-testing and the caret follow the stretched spaces.

		int space = int(str.find(' '));
		RectSPX spaceRect = pJustified->charRect(&text, space);
		TEST_ASSERT( spaceRect.w > pBegin->charRect(&plain, space).w );
		TEST_ASSERT( pJustified->charAtPos(&text, CoordSPX(spaceRect.x + spaceRect.w/2, spaceRect.y + spaceRect.h/2)) == space );
		TEST_ASSERT( pJustified->charPos(&text, space + 1).x == spaceRect.x + spaceRect.w );
	}

	// Text without spaces, like Chinese, is stretched between its letters. The glyphs don't
	// matter, missing ones have widths too.

	{
		std::string str;
		for( int i = 0 ; i < 40 ; i++ )
			str += "\xE4\xB8\xAD\xE6\x96\x87";					// zhongwen
		str += "\xE3\x80\x82";											// Ideographic full stop.

		SizeSPX narrow( 200*64, 400*64 );
		auto pJustified = PlainTextLayout::create( WGBP(PlainTextLayout, _.alignX = Alignment::Justify, _.wrap = true) );
		auto pBegin = PlainTextLayout::create( WGBP(PlainTextLayout, _.wrap = true) );
		TestText text( pJustified, pStyle, str, narrow );
		TestText plain( pBegin, pStyle, str, narrow );

		int nbLines = text.nbLines();
		TEST_ASSERT( nbLines >= 3 );

		spx justifiedRight = -1;
		for( int line = 0 ; line < nbLines ; line++ )
		{
			spx left, right, plainLeft, plainRight;
			lineSpan( pJustified, text, line, left, right );
			lineSpan( pBegin, plain, line, plainLeft, plainRight );
			TEST_ASSERT( left == plainLeft );

			if( line < nbLines - 1 )
			{
				TEST_ASSERT( right > narrow.w - near );
				if( justifiedRight >= 0 )
					TEST_ASSERT( right == justifiedRight );
				justifiedRight = right;
			}
			else
				TEST_ASSERT( right == plainRight );
		}

		// Latin letters among them aren't spread apart.

		std::string mixed = str.substr(0, 3*20) + "abcdefgh" + str.substr(0, 3*20);
		TestText mixedText( pJustified, pStyle, mixed, narrow );
		TestText mixedPlain( pBegin, pStyle, mixed, narrow );
		int a = int(mixed.find('a'));
		for( int i = a ; i < a + 7 ; i++ )
		{
			if( pJustified->charLine(&mixedText, i) != pJustified->charLine(&mixedText, i+1) )
				continue;
			spx gap = pJustified->charRect(&mixedText, i+1).x - pJustified->charRect(&mixedText, i).x;
			spx plainGap = pBegin->charRect(&mixedPlain, i+1).x - pBegin->charRect(&mixedPlain, i).x;
			TEST_ASSERT( gap == plainGap );
		}
	}

	// Right-to-left lines are stretched from the right.

	if( Unicode::hasUnicodeRules() )
	{
		std::string str;
		for( int i = 0 ; i < 12 ; i++ )
			str += shalom + " ";
		str += shalom;

		SizeSPX narrow( 200*64, 400*64 );
		auto pJustified = PlainTextLayout::create( WGBP(PlainTextLayout, _.alignX = Alignment::Justify, _.wrap = true) );
		TestText text( pJustified, pStyle, str, narrow );

		int nbLines = text.nbLines();
		TEST_ASSERT( nbLines >= 3 );

		spx justifiedLeft = -1;
		for( int line = 0 ; line < nbLines ; line++ )
		{
			spx left, right;
			lineSpan( pJustified, text, line, left, right );
			TEST_ASSERT( right == narrow.w );

			if( line < nbLines - 1 )
			{
				TEST_ASSERT( left < near );
				if( justifiedLeft >= 0 )
					TEST_ASSERT( left == justifiedLeft );
				justifiedLeft = left;
			}
			else
				TEST_ASSERT( left > near );
		}
	}

	return true;
}

//____ lineMeasureTest() ______________________________________________________

// Lines make room for the glyphs of fallback fonts, and a line broken in a word is measured
// without kerning across the break.

bool TextSystemTest::lineMeasureTest(std::ostream& output)
{
	auto pArabic = _loadFont("resources/NotoNaskhArabic-Regular.ttf");
	auto pFont = _loadFont("resources/NotoSans-Regular.ttf", { pArabic });
	TEST_ASSERT( pFont );

	auto pStyle = WGCREATE(TextStyle, _.color = Color::White, _.font = pFont, _.size = 20);
	spx size = 20*64;

	// Arabic of Noto Naskh goes much deeper than Latin of Noto Sans, and as it is a backup
	// font of the style, all lines are that deep, with or without Arabic, so their spacing
	// stays even. The line gap stays that of the style.

	{
		FontMetrics latin = pFont->metrics(size);
		FontMetrics arabic = pArabic->metrics(size);
		TEST_ASSERT( arabic.descend > latin.descend );

		auto pLayout = PlainTextLayout::create();
		TestText text( pLayout, pStyle, "abc\nabc \xD8\xB3\xD9\x84\xD8\xA7\xD9\x85\nabc" );

		RectSPX first = pLayout->charRect(&text, 0);
		RectSPX second = pLayout->charRect(&text, 4);
		RectSPX third = pLayout->charRect(&text, int(text.text().rfind('a')));

		FontMetrics line = pFont->lineMetrics(size);
		TEST_ASSERT( line.ascend == std::max(latin.ascend, arabic.ascend) && line.descend == arabic.descend );

		TEST_ASSERT( first.h == line.ascend + line.descend );
		TEST_ASSERT( second.h == first.h && third.h == first.h );
		TEST_ASSERT( third.y - second.y == second.y - first.y );						// Even spacing.
	}

	// A long word broken where its letters are kerned: the line ends with the advance of
	// the letter alone, so aligned to the right it ends as the same letters alone do. At 40
	// pixels both AV and VA are kerned by a pixel or more, as advances are whole pixels.

	{
		size = 40*64;
		auto pBig = WGCREATE(TextStyle, _.color = Color::White, _.font = pFont, _.size = 40);

		std::vector<ShapedGlyph> glyphs;
		std::vector<GlyphRun> runs;
		ShapeSpec spec;
		std::string av = "AV";
		spec.text = av;
		spec.end = 2;
		spec.size = size;
		shapeAll( pFont, spec, glyphs, runs );
		TEST_ASSERT( glyphs.size() == 2 );
		TEST_ASSERT( glyphs[0].advance < pFont->advance(glyphs[0].id, size) );		// A and V are kerned.
		av = "VA";
		spec.text = av;
		glyphs.clear();
		runs.clear();
		shapeAll( pFont, spec, glyphs, runs );
		TEST_ASSERT( glyphs[0].advance < pFont->advance(glyphs[0].id, size) );		// And V and A.

		std::string word;
		for( int i = 0 ; i < 30 ; i++ )
			word += "AV";

		auto pLayout = PlainTextLayout::create( WGBP(PlainTextLayout, _.alignX = Alignment::End, _.wrap = true) );
		SizeSPX narrow( 200*64, 400*64 );
		TestText text( pLayout, pBig, word, narrow );
		TEST_ASSERT( text.nbLines() > 1 );

		int end = pLayout->lineBegin(&text, 1);
		TEST_ASSERT( word[end-1] == 'A' || word[end-1] == 'V' );

		TestText alone( pLayout, pBig, word.substr(0, end), narrow );
		TEST_ASSERT( alone.nbLines() == 1 );

		for( int i = 0 ; i < end ; i++ )
			TEST_ASSERT( pLayout->charRect(&text, i).x == pLayout->charRect(&alone, i).x );
	}

	return true;
}

//____ chunkedShapingTest() ___________________________________________________

// Shaping into a small buffer, in many calls, gives the same glyphs as into one that
// fits them all, also with fallback fonts, right-to-left text and other text shaped
// with the same font in between.

bool TextSystemTest::chunkedShapingTest(std::ostream& output)
{
	auto pEmoji = _loadFont("resources/AppleColorEmoji_subset.otf");
	auto pHebrew = _loadFont("resources/NotoSansHebrew-Regular.ttf");
	auto pArabic = _loadFont("resources/NotoNaskhArabic-Regular.ttf");
	auto pFont = _loadFont("resources/NotoSans-Regular.ttf", { pArabic, pHebrew, pEmoji });
	TEST_ASSERT( pFont );

	spx size = 20*64;

	struct Case { std::string text; bool bRightToLeft; };
	Case cases[] = {
		{ "office affluent fjord AVAWAY To Ta", false },
		{ "\xD8\xA7\xD9\x84\xD8\xB3\xD9\x84\xD8\xA7\xD9\x85 \xD8\xB9\xD9\x84\xD9\x8A\xD9\x83\xD9\x85 \xD9\x84\xD8\xA7", true },		// Arabic with lam-alef
		{ "a \xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D b \xE2\x99\xA5\xEF\xB8\x8F c \xF4\x8F\xBF\xBD d", false },		// Hebrew, emoji, a character no font has
		{ "\xD8\xB3\xD9\x84\xD8\xA7\xD9\x85 \xE2\x99\xA5\xEF\xB8\x8F \xF4\x8F\xBF\xBD \xD8\xB9\xD9\x84\xD9\x8A", true },
		{ "xq\xCC\xA3 x\xCC\x81\xCC\xA3 e\xCC\x81", false },												// Combining marks
	};

	auto same = []( const std::vector<ShapedGlyph>& a, const std::vector<ShapedGlyph>& b )
	{
		if( a.size() != b.size() )
			return false;
		for( size_t i = 0 ; i < a.size() ; i++ )
			if( a[i].id != b[i].id || a[i].cluster != b[i].cluster || a[i].advance != b[i].advance ||
				a[i].offsetX != b[i].offsetX || a[i].offsetY != b[i].offsetY )
				return false;
		return true;
	};

	for( auto& c : cases )
	{
		ShapeSpec spec;
		spec.text = c.text;
		spec.begin = 0;
		spec.end = int(c.text.size());
		spec.size = size;
		spec.bRightToLeft = c.bRightToLeft;

		std::vector<ShapedGlyph> whole, wholeOwn;
		std::vector<GlyphRun> wholeRuns;
		shapeAll( pFont, spec, whole, wholeRuns, 1000 );
		shapeGlyphsAll( pFont, spec, wholeOwn, 1000 );
		TEST_ASSERT( !whole.empty() );

		for( int bufferSize : { 1, 2, 3, 5, 8, 13 } )
		{
			std::vector<ShapedGlyph> glyphs;
			std::vector<GlyphRun> runs;
			shapeAll( pFont, spec, glyphs, runs, bufferSize );
			TEST_ASSERT( same(glyphs, whole) );
			TEST_ASSERT( runs.size() == wholeRuns.size() );
			for( size_t i = 0 ; i < runs.size() ; i++ )
				TEST_ASSERT( runs[i].pFont == wholeRuns[i].pFont && runs[i].begin == wholeRuns[i].begin && runs[i].end == wholeRuns[i].end );

			std::vector<ShapedGlyph> own;
			shapeGlyphsAll( pFont, spec, own, bufferSize );
			TEST_ASSERT( same(own, wholeOwn) );
		}
	}

	// The C API gives the same, starting from a zeroed cursor as C code does.

	{
		std::string text = cases[3].text;
		ShapeSpec spec;
		spec.text = text;
		spec.end = int(text.size());
		spec.size = size;
		spec.bRightToLeft = true;

		std::vector<ShapedGlyph> whole;
		std::vector<GlyphRun> runs;
		shapeAll( pFont, spec, whole, runs, 1000 );

		wax_shapeSpec cSpec = {};
		cSpec.bRightToLeft = 1;
		cSpec.end = int(text.size());
		cSpec.size = size;
		cSpec.text = text.data();
		cSpec.textLength = int(text.size());

		wax_shapeCursor cursor;
		std::memset( &cursor, 0, sizeof(cursor) );
		wax_shapedGlyph buffer[3];
		std::vector<ShapedGlyph> glyphs;
		int n;
		while( (n = wax_shapeText( static_cast<Object*>(pFont.rawPtr()), &cSpec, &cursor, buffer, 3 )) > 0 )
		{
			auto p = reinterpret_cast<const ShapedGlyph*>(buffer);
			glyphs.insert( glyphs.end(), p, p + n );
		}
		TEST_ASSERT( same(glyphs, whole) );
	}

	// The glyphs come in whole clusters: q with a dot below is a q and a mark, which don't
	// part when only one more glyph fits.

	{
		std::string text = "xq\xCC\xA3";
		ShapeSpec spec;
		spec.text = text;
		spec.end = int(text.size());
		spec.size = size;

		int total = -1;
		ShapedGlyph glyphs[3];
		TEST_ASSERT( FontInternals::shapeGlyphs( pFont, spec, 0, glyphs, 0, true, total ) == 0 );			// How many, without glyphs.
		TEST_ASSERT( total == 3 );

		TEST_ASSERT( FontInternals::shapeGlyphs( pFont, spec, 0, glyphs, 2, true, total ) == 1 );			// The x, not the q without its mark.
		TEST_ASSERT( FontInternals::shapeGlyphs( pFont, spec, 1, glyphs, 2, true, total ) == 2 );
		TEST_ASSERT( glyphs[0].cluster == 1 && glyphs[1].cluster == 1 );

		TEST_ASSERT( FontInternals::shapeGlyphs( pFont, spec, 1, glyphs, 1, true, total ) == 1 );			// A cluster that doesn't fit is split.
	}

	// Shaping another text with the same font between calls doesn't change what comes.

	{
		std::string a = "office affluent AVAWAY";
		std::string b = "\xD8\xB3\xD9\x84\xD8\xA7\xD9\x85";

		ShapeSpec specA;
		specA.text = a;
		specA.end = int(a.size());
		specA.size = size;

		ShapeSpec specB = specA;
		specB.text = b;
		specB.end = int(b.size());
		specB.bRightToLeft = true;

		std::vector<ShapedGlyph> whole;
		shapeGlyphsAll( pFont, specA, whole, 1000 );

		ShapedGlyph buffer[64];
		int total;
		int n = FontInternals::shapeGlyphs( pFont, specA, 0, buffer, 4, true, total );
		FontInternals::shapeGlyphs( pFont, specB, 0, buffer + 32, 32, true, total );
		int n2 = FontInternals::shapeGlyphs( pFont, specA, n, buffer + n, 64 - n, true, total );

		std::vector<ShapedGlyph> parts( buffer, buffer + n + n2 );
		TEST_ASSERT( same(parts, whole) );
	}

	return true;
}

//____ simpleRulesTest() ______________________________________________________

// Without the rules of Unicode from the unicodetext extension, Wax has simple rules:
// clusters of a character and its marks, line breaks after spaces, left to right.
// With them, text without right-to-left characters doesn't go through bidi at all.

bool TextSystemTest::simpleRulesTest(std::ostream& output)
{
	TEST_ASSERT( !Unicode::mayBeRightToLeft( "abc \xC3\xA5 123" ) );
	TEST_ASSERT( !Unicode::mayBeRightToLeft( "\xD5\x8F" ) );						// U+058F, Armenian, just below Hebrew.
	TEST_ASSERT( Unicode::mayBeRightToLeft( "a \xD7\xA9" ) );						// Hebrew
	TEST_ASSERT( Unicode::mayBeRightToLeft( "\xD8\xB3" ) );						// Arabic
	TEST_ASSERT( Unicode::mayBeRightToLeft( "a\xE2\x80\x8F" ) );					// Right-to-left mark
	TEST_ASSERT( Unicode::mayBeRightToLeft( "a\xE2\x80\xAA" "b" ) );				// Left-to-right embedding, which raises levels too
	TEST_ASSERT( Unicode::mayBeRightToLeft( "\xEF\xBB\xB5" ) );					// Arabic presentation form

	// With the rules, left-to-right text is at level 0 at once, and a right-to-left paragraph
	// still goes through bidi, which puts its Latin letters at level 2.

	TEST_ASSERT( Unicode::hasUnicodeRules() );
	{
		std::string text = "abc 123";
		uint8_t levels[7];
		TEST_ASSERT( Unicode::bidiLevels( text, -1, levels ) == 0 );
		for( int i = 0 ; i < 7 ; i++ )
			TEST_ASSERT( levels[i] == 0 );

		TEST_ASSERT( Unicode::bidiLevels( text, 1, levels ) == 1 );
		TEST_ASSERT( levels[0] == 2 );
	}

	const Unicode::Rules * pRules = Unicode::rules();
	Unicode::setRules( nullptr );
	TEST_ASSERT( !Unicode::hasUnicodeRules() );

	{
		std::string text = "e\xCC\x81x \xD8\xB3\xD9\x84" "a-b";			// e with an accent, x, space, Arabic, a-b
		int len = int(text.size());

		std::vector<uint8_t> boundaries(len);
		Unicode::graphemeBoundaries( text, boundaries.data() );
		TEST_ASSERT( boundaries[0] == 1 && boundaries[1] == 0 && boundaries[2] == 0 && boundaries[3] == 1 );

		std::vector<uint8_t> levels(len);
		TEST_ASSERT( Unicode::bidiLevels( text, -1, levels.data() ) == 0 );
		for( auto l : levels )
			TEST_ASSERT( l == 0 );

		std::vector<Unicode::LineBreak> breaks(len);
		Unicode::lineBreaks( text, breaks.data() );
		for( int i = 0 ; i < len ; i++ )
			TEST_ASSERT( (breaks[i] != Unicode::LineBreak::None) == (i == 5) );		// Only after the space.

		Unicode::ScriptRun runs[4];
		TEST_ASSERT( Unicode::scriptRuns( text, 0, runs, 4 ) == 1 );
		TEST_ASSERT( runs[0].begin == 0 && runs[0].end == len && runs[0].script == 0 );

		TEST_ASSERT( Unicode::firstStrongDirection( "\xD8\xB3" ) == -1 );

		// A layout shapes Arabic left to right then, as a paragraph of English.

		auto pArabic = _loadFont("resources/NotoNaskhArabic-Regular.ttf");
		auto pFont = _loadFont("resources/NotoSans-Regular.ttf", { pArabic });
		auto pStyle = WGCREATE(TextStyle, _.color = Color::White, _.font = pFont, _.size = 20);
		auto pLayout = PlainTextLayout::create();

		TestText arabic( pLayout, pStyle, "\xD8\xB3\xD9\x84\xD8\xA7\xD9\x85", SizeSPX(400*64, 100*64) );
		TEST_ASSERT( pLayout->charRect(&arabic, 0).x < pLayout->charRect(&arabic, 6).x );
	}

	Unicode::setRules( pRules );
	TEST_ASSERT( Unicode::hasUnicodeRules() );
	return true;
}

//____ numberFormatTest() _____________________________________________________

// The parts of a number that BasicNumberLayout writes to a buffer of its own.

class TestNumberLayout : public BasicNumberLayout
{
public:
	TestNumberLayout( const Blueprint& bp ) : BasicNumberLayout(bp) {}

	std::string format( double value )
	{
		char	buffer[c_bufferSize];
		Segment	segments[c_maxSegments];
		int		nbSegments = _valueToSegments( value, buffer, segments );

		std::string out;
		for( int i = 0 ; i < nbSegments ; i++ )
		{
			if( i > 0 )
				out += '|';
			out += segments[i].text;
		}
		return out;
	}
};

bool TextSystemTest::numberFormatTest(std::ostream& output)
{
	{
		BasicNumberLayout::Blueprint bp;
		bp.decimalMax = 2;
		bp.decimalSign = 0xB7;									// Middle dot, two bytes.
		bp.prefix = "\xE2\x82\xAC";								// Euro sign.
		StrongPtr<TestNumberLayout> pLayout = new TestNumberLayout(bp);

		TEST_ASSERT( pLayout->format(1.0) == "\xE2\x82\xAC|1" );
		TEST_ASSERT( pLayout->format(-123456.75) == "-\xE2\x82\xAC|123 456|\xC2\xB7" "75" );
		TEST_ASSERT( pLayout->format(0.5) == "\xE2\x82\xAC|0|\xC2\xB7" "5" );
	}

	{
		BasicNumberLayout::Blueprint bp;
		bp.integerGroupSeparator = 0x2009;						// Thin space, three bytes.
		bp.decimalMax = 0;
		bp.suffix = " km";
		StrongPtr<TestNumberLayout> pLayout = new TestNumberLayout(bp);

		TEST_ASSERT( pLayout->format(1234567) == "1\xE2\x80\x89" "234\xE2\x80\x89" "567| km" );
	}

	{
		BasicNumberLayout::Blueprint bp;
		bp.base = 16;
		bp.decimalMax = 2;
		bp.integerMin = 4;
		bp.integerGrouping = 2;
		StrongPtr<TestNumberLayout> pLayout = new TestNumberLayout(bp);

		TEST_ASSERT( pLayout->format(255.5) == "00 FF|.8" );
	}

	return true;
}

//____ allocationTest() _______________________________________________________

// Drawing text, numbers and shaping into a buffer on the stack allocate nothing, once
// glyphs are in the cache. Also moving the caret and the bounds of text.

bool TextSystemTest::allocationTest(std::ostream& output)
{
	wg::Base::setDefaultSurfaceFactory( SoftSurfaceFactory::create() );

	auto pEmoji = _loadFont("resources/AppleColorEmoji_subset.otf");
	auto pArabic = _loadFont("resources/NotoNaskhArabic-Regular.ttf");
	auto pFont = _loadFont("resources/NotoSans-Regular.ttf", { pArabic, pEmoji });
	TEST_ASSERT( pFont );

	auto pStyle = WGCREATE(TextStyle, _.color = Color::White, _.font = pFont, _.size = 16, _.decoration = TextDecoration::Underline);

	auto pBackend = SoftBackend::create();
	addDefaultSoftKernels(pBackend);
	auto pDevice = GfxDeviceGen2::create(pBackend);
	SizeI canvasSize(300, 200);
	auto pCanvas = SoftSurface::create(WGBP(Surface, _.size = canvasSize, _.format = PixelFormat::ARGB_8, _.canvas = true));
	RectSPX canvas( 0, 0, canvasSize.w*64, canvasSize.h*64 );

	std::string str = "Some English with \xD8\xB3\xD9\x84\xD8\xA7\xD9\x85 in it, an office and \xE2\x99\xA5\xEF\xB8\x8F, wrapped and justified over a few lines.\n"
					  "\xD8\xA7\xD9\x84\xD8\xB3\xD9\x84\xD8\xA7\xD9\x85 \xD8\xB9\xD9\x84\xD9\x8A\xD9\x83\xD9\x85 Arabic first.";

	auto pLayout = PlainTextLayout::create( WGBP(PlainTextLayout, _.alignX = Alignment::Justify, _.wrap = true) );
	TestText text( pLayout, pStyle, str, SizeSPX(canvas.w, canvas.h) );

	auto pNumbers = BasicNumberLayout::create( WGBP(BasicNumberLayout, _.decimalMax = 2, _.prefix = "$", _.style = pStyle) );

	auto frame = [&]()
	{
		pDevice->beginRender();
		pDevice->beginCanvasUpdate(pCanvas);
		pDevice->fill(Color::Black);
		pLayout->render(&text, pDevice, canvas);
		pNumbers->render(pDevice, RectSPX(0, 150*64, 300*64, 40*64), -1234567.25, 64, State::Default);
		pDevice->endCanvasUpdate();
		pDevice->endRender();
	};

	// Once to fill the glyph cache, then drawing allocates nothing but what the device does
	// to record the frame.

	frame();
	if( WG_TEST_SEES_DEVICE )
	{
		g_bSkipDevice = true;
		int drawAllocations = allocationsIn( [&]{ frame(); } );
		g_bSkipDevice = false;
		TEST_ASSERT( drawAllocations == 0 );
	}

	// Caret and hit-testing.

	int caretAllocations = allocationsIn( [&]
	{
		spx wanted = -1;
		CaretSide side = CaretSide::Auto;
		int ofs = 0;
		for( int i = 0 ; i < 40 ; i++ )
			ofs = pLayout->caretRight( &text, ofs, wanted, side );
		pLayout->charAtPos( &text, CoordSPX(100*64, 30*64) );
		pLayout->rectForRange( &text, 5, 60 );
		pLayout->charRect( &text, 20 );
	});
	TEST_ASSERT( caretAllocations == 0 );

	// Shaping into a buffer on the stack.

	int shapingAllocations = allocationsIn( [&]
	{
		ShapeSpec spec;
		spec.text = str;
		spec.end = int(str.find('\n'));
		spec.size = 16*64;

		ShapedGlyph glyphs[16];
		ShapeCursor cursor;
		while( pFont->shape( spec, cursor, glyphs, 16 ) > 0 );
	});
	TEST_ASSERT( shapingAllocations == 0 );

	return true;
}
