#include <systems/enable_rules_system.h>

using namespace Halley;

class EnableRulesSystem final : public EnableRulesSystemBase<EnableRulesSystem>, IEnableRulesSystemInterface {
public:
	void preInit()
	{
		getWorld().setInterface<IEnableRulesSystemInterface>(this);
	}

	void update(Time t)
	{
	}

    void refreshEnabled(bool clearCache) override
    {
		if (clearCache) {
			getEnableRulesService().clearCache();
		}

		auto& world = getWorld();
		for (auto* e: world.getRawEntities()) {
			refreshEntity(EntityRef(*e, world));
		}
    }
	
	void refreshEntity(EntityRef e)
	{
		const auto& enableRules = e.getEnableRules();
		if (!enableRules.isEmpty()) {
			const auto trace = StackDebugTrace("entityName", e.getName());
			e.setEnabled(getEnableRulesService().evaluateEnableRules(enableRules));
		}
	}

	void onMessageReceived(RefreshEnableRulesSystemMessage msg) override
	{
		refreshEnabled(msg.clearCache);
	}
};

REGISTER_SYSTEM(EnableRulesSystem)

