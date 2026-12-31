#include <gtest/gtest.h>
#include <halley/api/halley_api.h>
#include <halley/audio/audio_clip.h>
#include <halley/audio/sub_objects/audio_sub_object_clips.h>
#include <halley/resources/resource_locator.h>
#include "../../engine/core/src/audio/audio_engine.h"
#include "../../engine/core/src/dummy/dummy_system.h"

using namespace Halley;

TEST(AudioSubObjectClipsTest, NonLoopingSourceSkipsMissingClips)
{
	DummySystemAPI system;
	HalleyAPI api{};
	Resources resources(std::make_unique<ResourceLocator>(system), api, {});
	resources.init<AudioClip>();
	resources.of<AudioClip>().setResourceLoader([] (std::string_view, ResourceLoadPriority) {
		auto clip = std::make_shared<AudioClip>(1);
		clip->doneLoading();
		return clip;
	});
	// Cache one clip and leave the locator empty so the other name is missing.
	const auto clip = resources.get<AudioClip>("available");
	clip->startFrame(0, 1);

	AudioSubObjectClips clips(std::nullopt);
	clips.load(ConfigNode::MapType{ { "clips", ConfigNode(Vector<String>{ "missing", "available" }) } });
	clips.loadDependencies(resources);

	AudioEngine engine;
	// Two draws visit both indices because consecutive picks cannot repeat.
	for (int i = 0; i < 2; ++i) {
		auto source = clips.makeSource(engine, *engine.getEmitter(0));
		ASSERT_NE(source, nullptr);
		EXPECT_EQ(source->getName(), "available");
	}
	EXPECT_EQ(clip->getUsagePattern().lastFrameInBackground.load(), 1u);
}
