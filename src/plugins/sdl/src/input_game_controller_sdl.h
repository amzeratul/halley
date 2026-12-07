#pragma once

#include <SDL_events.h>
#include <SDL_gamecontroller.h>

#include "halley/input/input_joystick.h"

namespace Halley {
	class PlatformAPI;

	class InputGameControllerSDL final : public InputJoystick {
		friend class InputSDL;
	public:
		InputGameControllerSDL(int number, PlatformAPI* platformApi);
		~InputGameControllerSDL();

		void update(Time t) override;
		void close();
		void updateSteamHandle();

		std::string_view getName() const override;
		String getMapping() const;
		JoystickType getJoystickType() const override;
		int getSDLJoystickId() const;

		int getButtonAtPosition(JoystickButtonPosition position) const override;
		std::optional<JoystickButtonPosition> getPositionForButton(int code) const override;

		bool hasLED() const override;
		void setLED(Colour4c colour) const override;
		std::optional<int> getPlayerIndex() const override;

		int getControllerIndex() const;

	private:
		SDL_GameController* controller = nullptr;
		PlatformAPI* platformApi = nullptr;

		int id;
		int idx;
		String name;
		JoystickType baseJoystickType = JoystickType::Generic;
		JoystickType joystickType = JoystickType::Generic;

		void processEvent(const SDL_Event& event);
		void doSetVibration(float low, float high) override;
	};


}
