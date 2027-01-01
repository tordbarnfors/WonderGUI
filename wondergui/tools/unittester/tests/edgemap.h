#include "../testframework.h"

class EdgemapTest : public TestCollection
{
public:
	EdgemapTest();
	~EdgemapTest();

	std::string name() const override { return "Edgemap Test"; };

private:

	bool contentTest(std::ostream& output);
	bool sharedListsTest(std::ostream& output);
	bool limitsTest(std::ostream& output);
	bool simpleTest(std::ostream& output);
	bool importSamplesTest(std::ostream& output);
	bool importOrderTest(std::ostream& output);
	bool boundsTest(std::ostream& output);
	bool samplesDrawTest(std::ostream& output);
	bool tintsTest(std::ostream& output);
	bool samplesTintsTest(std::ostream& output);
	bool tileTest(std::ostream& output);
	bool renderEdgesTest(std::ostream& output);
	bool axisTest(std::ostream& output);
	bool warpTest(std::ostream& output);
	bool cApiTest(std::ostream& output);
	bool contentTransferTest(std::ostream& output);
	bool pluginTest(std::ostream& output);
	bool streamTest(std::ostream& output);
	bool streamErrorsTest(std::ostream& output);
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
