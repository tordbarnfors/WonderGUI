#include "../testframework.h"

#include <wondergui.h>


class TextSystemTest : public TestCollection
{
public:
	TextSystemTest();
	~TextSystemTest();

	std::string name() const override { return "TextSystem Test"; };

	bool init(std::ostream& output) override;

private:

	bool utf8Test(std::ostream& output);
	bool caretNavigationTest(std::ostream& output);
	bool lineBreakTest(std::ostream& output);
	bool wrapTest(std::ostream& output);
	bool hitTestTest(std::ostream& output);
	bool wordNavigationTest(std::ostream& output);
	bool renderTest(std::ostream& output);
	bool componentEditTest(std::ostream& output);
	bool numberLayoutTest(std::ostream& output);
	bool markdownMarkersTest(std::ostream& output);
	bool markdownBlocksTest(std::ostream& output);
	bool markdownLinksTest(std::ostream& output);
	bool markdownSourceModeTest(std::ostream& output);
	bool markdownRenderTest(std::ostream& output);
	bool sizeScaleTest(std::ostream& output);
	bool decorationTest(std::ostream& output);
	bool graphemeTest(std::ostream& output);
	bool shapingTest(std::ostream& output);
	bool fallbackTest(std::ostream& output);
	bool shapedLayoutTest(std::ostream& output);
	bool graphemeCaretTest(std::ostream& output);
	bool unicodeWordTest(std::ostream& output);
	bool unicodeLineBreakTest(std::ostream& output);
	bool bidiTest(std::ostream& output);
	bool colorGlyphTest(std::ostream& output);
	bool bitmapCacheTest(std::ostream& output);
	bool fontFeatureTest(std::ostream& output);
	bool variableFontTest(std::ostream& output);
	bool compositionTest(std::ostream& output);
	bool spaceTest(std::ostream& output);
	bool bidiEditTest(std::ostream& output);
	bool editConsistencyTest(std::ostream& output);
	bool alignmentTest(std::ostream& output);
	bool lineMeasureTest(std::ostream& output);
	bool chunkedShapingTest(std::ostream& output);
	bool simpleRulesTest(std::ostream& output);
	bool numberFormatTest(std::ostream& output);
	bool allocationTest(std::ostream& output);

	wg::TextStyle_p		_createStyle( int size = 16 );
	wg::Font_p			_loadFont( const char * pPath, const std::vector<wg::Font_p>& backupFonts = {} );		// Font and style are created per test, so nothing outlives Base::exit().

	wg::Blob_p			m_pFontBlob;
};
