#include "../testframework.h"

class RastermapShapeTest : public TestCollection
{
public:
	RastermapShapeTest();
	~RastermapShapeTest();

	std::string name() const override { return "RastermapShape Test"; };

private:

	bool ringAccuracyTest(std::ostream& output);
	bool ringApexTest(std::ostream& output);
	bool ringUpdateTest(std::ostream& output);
	bool ringNothingDrawnTest(std::ostream& output);
	bool ringSlicesTest(std::ostream& output);
	bool ringDrawnTwiceTest(std::ostream& output);
	bool boxAccuracyTest(std::ostream& output);
	bool boxUpdateTest(std::ostream& output);
	bool boxNothingDrawnTest(std::ostream& output);
	bool boxDrawnTwiceTest(std::ostream& output);
	bool replaceTest(std::ostream& output);
	bool skinsTest(std::ostream& output);
};
