// Halley codegen version 155
#pragma once

#include <halley.hpp>

#include "halley/entity/services/enable_rules_service.h"

#include "system_messages/refresh_enable_rules_system_message.h"

// Generated file; do not modify.
template <typename T>
class EnableRulesSystemBase : private Halley::System {
public:
	virtual void onMessageReceived(RefreshEnableRulesSystemMessage msg) = 0;

	EnableRulesSystemBase()
		: System({}, {})
	{
		static_assert(std::is_final_v<T>, "System must be final.");
	}
protected:
	Halley::World& getWorld() const {
		return doGetWorld();
	}
	Halley::TempMemoryPool& getTempMemoryPool() const {
		return doGetWorld().getUpdateMemoryPool();
	}

	EnableRulesService& getEnableRulesService() const {
		return *enableRulesService;
	}

private:
	friend Halley::System* halleyCreateEnableRulesSystem();

	EnableRulesService* enableRulesService{ nullptr };
	void preInitBase() override final {
		enableRulesService = &doGetWorld().template getService<EnableRulesService>(getName());
		invokePreInit<T>(static_cast<T*>(this));
	}
	void initBase() override final {
		invokeInit<T>(static_cast<T*>(this));
	}

	void updateBase(Halley::Time time) override final {
		static_cast<T*>(this)->update(time);
	}

	void onSystemMessageReceived(const Halley::SystemMessageContext& context) override final {
		switch (context.msgId) {
		case RefreshEnableRulesSystemMessage::messageIndex: {
		    auto& realMsg = reinterpret_cast<RefreshEnableRulesSystemMessage&>(*context.msg);
		    Halley::VoidWrapper result;
		    static_cast<T*>(this)->onMessageReceived(std::move(realMsg));
		    context.setResult(result);
		    break;
		}
		}
	}
	bool canHandleSystemMessage(int msgIndex, const Halley::String& targetSystem) const override final {
		if (!targetSystem.isEmpty() && targetSystem != getName()) return false;
		switch (msgIndex) {
		case RefreshEnableRulesSystemMessage::messageIndex: return true;
		}
		return false;
	}
};

