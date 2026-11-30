#include "../testframework.h"

class RastermapTest : public TestCollection
{
public:
	RastermapTest();
	~RastermapTest();

	std::string name() const override { return "Rastermap Test"; };

private:

	bool contentTest(std::ostream& output);
	bool sharedListsTest(std::ostream& output);
	bool limitsTest(std::ostream& output);
	bool simpleTest(std::ostream& output);
	bool colorsTest(std::ostream& output);
	bool coverageTest(std::ostream& output);
	bool toleranceTest(std::ostream& output);
	bool referenceTest(std::ostream& output);
	bool blendedOnceTest(std::ostream& output);
	bool clipAndLinearTest(std::ostream& output);
	bool updateTest(std::ostream& output);
	bool figureTest(std::ostream& output);
	bool figureColorsTest(std::ostream& output);
	bool flipTest(std::ostream& output);
	bool blendModesTest(std::ostream& output);
};
