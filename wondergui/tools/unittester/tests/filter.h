#include "../testframework.h"

class FilterTest : public TestCollection
{
public:
	FilterTest();
	~FilterTest();

	std::string name() const override { return "Filter Test"; };

	bool formatTest(std::ostream& output);
	bool roundtripTest(std::ostream& output);
	bool damagedTest(std::ostream& output);
	bool lookupTest(std::ostream& output);
};
