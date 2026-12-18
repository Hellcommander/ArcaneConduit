#include "../plugins/ArcaneConduit/src/HydraGrowthCore.h"
#include <cassert>
#include <cmath>

int main()
{
	using namespace ARC::HydraGrowth;
	const auto near = [](float a,float b){return std::abs(a-b)<0.001f;};
	const float parent=40.f, strength=0.45f;
	const float head=HeadMass(parent,strength);
	assert(near(head,18.f));
	assert(near(3.f*head,54.f));
	assert(near(MaterialEssence(head,3,40.f,2.f),2.7f));
	assert(near(MaterialEssence(head,0,40.f,2.f),0.f));
	assert(near(MaterialEssence(2.f*head,3,40.f,2.f),5.4f));
	const float radius=HeadRadius(10.f,head,parent,1.f,1.f);
	assert(near(radius*radius*radius,450.f));
	const float dense=HeadRadius(10.f,head,parent,1.f,2.f);
	assert(near(dense*dense*dense,225.f));
	assert(near(HeadMass(head,strength),8.1f)); // next generation shrinks rather than cloning
}
