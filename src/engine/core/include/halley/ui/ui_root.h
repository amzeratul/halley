#pragma once
#include "halley/time/halleytime.h"
#include "halley/maths/vector2.h"
#include "ui_event.h"
#include "ui_parent.h"
#include "ui_input.h"
#include "halley/input/input_device.h"

namespace Halley {
	class StringOutputServer;
	class I18N;
	enum class JoystickType : uint8_t;
	enum class UIWidgetUpdateType;
	class InputAPI;
	class UIStyle;
	class RenderContext;
	class HalleyAPI;
	class SpritePainter;
	class AudioAPI;
	class AudioClip;
	class TextInputCapture;
	class InputDevice;
	class IAudioHandle;
	class UIToolTip;

	enum class UIInputType {
		Undefined,
		Mouse,
		Keyboard,
		Gamepad
	};

	class IUIRootSettingsProvider {
	public:
		virtual ~IUIRootSettingsProvider() = default;

		virtual void setUISetting(std::string_view key, ConfigNode value) = 0;
		virtual ConfigNode getUISetting(std::string_view key) = 0;
	};

	class IUISharedData {
	public:
		virtual ~IUISharedData() = default;
	};

	class UIRootGroup {
		friend class UIRoot;

	public:
		UIRootGroup(const HalleyAPI& api);

		bool isInputActive() const;

	private:
		std::weak_ptr<UIWidget> currentFocus;
		std::unique_ptr<TextInputCapture> textCapture;
		Vector<std::pair<std::weak_ptr<UIWidget>, int>> keyPressListeners;
		std::function<bool(KeyboardKeyPress)> unhandledKeyPressListener;
		std::shared_ptr<InputKeyboard> keyboard;
		bool inputActive = true;

		Vector<UIRoot*> roots;

		void setFocus(const std::shared_ptr<UIWidget>& newFocus, bool byClicking = false);

		void updateKeyboardInput();
		void onUnhandledKeyPress(KeyboardKeyPress key);
		void receiveKeyPress(KeyboardKeyPress key);
		KeyMods getKeyMods();

		void registerKeyPressListener(std::shared_ptr<UIWidget> widget, int priority = 0);
		void removeKeyPressListener(const UIWidget& widget);
		void setUnhandledKeyPressListener(std::function<bool(KeyboardKeyPress)> handler);

		void focusNext(bool reverse);
		void focusWidget(UIWidget& widget, bool byClicking);
		void unfocusWidget(UIWidget& widget);
		Vector<std::shared_ptr<UIWidget>> getFocusables();

		bool isMainRoot(UIRoot* uiRoot) const;
	};
	
	class UIRoot final : public UIParent {
		friend class UIRootGroup;

	public:
		explicit UIRoot(const HalleyAPI& api, const I18N& i18n, Rect4f rect = {}, std::shared_ptr<UIRootGroup> group = {});
		~UIRoot();

		std::shared_ptr<UIRootGroup> getGroup() const;

		UIRoot* getRoot() override;
		const UIRoot* getRoot() const override;
		const String& getId() const override;

		void setRect(Rect4f rect, Vector2f overscan = Vector2f());
		Rect4f getRect() const override;

		void setScreenRemap(Vector2f offset, Vector2f scale);
		Vector2f remapToScreen(Vector2f p) const;
		Rect4f remapToScreen(Rect4f p) const;

		void update(Time t, UIInputType activeInputType, std::shared_ptr<InputDevice> mouse, std::shared_ptr<InputDevice> manual);
		void draw(SpritePainter& painter, int mask, int layer);
		void prepareRender();
		void render(RenderContext& rc);

		void mouseOverNext(bool forward = true);
		void runLayout();
		
		std::optional<std::shared_ptr<IAudioHandle>> playSound(const String& eventName);
		bool isAudioEventLoggingEnabled() const;
		std::optional<String> getAudioEventLoggingPrefix() const;
		
		void sendEvent(UIEvent event, bool includeSelf, bool originatesHere = true) const override;

		bool hasModalUI() const;
		String getModalUIName() const;
		bool isMouseOverUI() const;
		std::shared_ptr<UIWidget> getWidgetUnderMouse() const;
		std::shared_ptr<UIWidget> getWidgetUnderMouseIncludingDisabled() const;
		void setFocus(const std::shared_ptr<UIWidget>& newFocus, bool byClicking = false);
		void focusNext(bool reverse);
		void onWidgetRemoved(const UIWidget& widget);

		UIWidget* getCurrentFocus() const;
		UIWidget* getCurrentMouseOver() const;

		void setUIMouseRemapping(std::function<Vector2f(Vector2f)> remapFunction);
		void unsetUIMouseRemapping();

		Vector<std::shared_ptr<UIWidget>> collectWidgets();

		void onChildAdded(UIWidget& child) override;
		
		void registerKeyPressListener(std::shared_ptr<UIWidget> widget, int priority = 0);
		void removeKeyPressListener(const UIWidget& widget);
		void setUnhandledKeyPressListener(std::function<bool(KeyboardKeyPress)> handler);

		void makeToolTip(const UIStyle& style);

		Vector2f getLastMousePos() const;

		void releaseWeakPtrs();

		UIInputType getLastInputType() const;
		void setLastInputType(UIInputType inputType);

		bool hasMouseExclusive(const UIWidget& widget) const;

		void setUISetting(std::string_view key, ConfigNode value);
		ConfigNode getUISetting(std::string_view key);
		void setSettingProvider(IUIRootSettingsProvider* provider);

		void setInputActive(bool active);
		bool isInputActive() const;

		template <typename T>
		std::shared_ptr<T> getSharedData(const String& id)
		{
			if (auto data = tryGetSharedData(id)) {
				return std::dynamic_pointer_cast<T>(data);
			}

			auto data = std::make_shared<T>();
			setSharedData(id, data);
			return data;
		}

		StringOutputServer* tryGetStringOutputServer() const;

	private:
		String id;
		InputAPI* inputAPI = nullptr;
		AudioAPI* audioAPI = nullptr;
		Rect4f uiRect;

		IUIRootSettingsProvider* provider = nullptr;
		const I18N* i18n = nullptr;

		std::weak_ptr<UIWidget> currentMouseOver;
		std::weak_ptr<UIWidget> mouseExclusive; // A widget that's taking exclusive control of mouse
		Vector2f lastMousePos;
		std::shared_ptr<InputDevice> dummyInput;
		Vector2f overscan;

		std::optional<int> anyMouseButtonHeld;

		std::function<Vector2f(Vector2f)> mouseRemap;

		std::shared_ptr<UIToolTip> toolTip;
		UIInputType lastInputType = UIInputType::Keyboard;
		JoystickType defaultControllerType = JoystickType::Generic;

		Vector<std::shared_ptr<UIWidget>> widgetsCache;

		std::shared_ptr<UIRootGroup> group;

		HashMap<String, std::shared_ptr<IUISharedData>> sharedData;

		Vector2f screenRemapOrigin;
		Vector2f screenRemapScale;

		void updateWidgets(UIWidgetUpdateType type, Time t, UIInputType activeInputType, JoystickType joystickType);

		void updateMouse(const std::shared_ptr<InputDevice>& mouse, KeyMods keyMods);
		void updateGamepadInputTree(const std::shared_ptr<InputDevice>& input, UIWidget& c, Vector<UIWidget*>& inputTargets, UIGamepadInput::Priority& bestPriority, bool accepting);
		void updateGamepadInput(const std::shared_ptr<InputDevice>& input);

		void updateKeyboardInput();
		void receiveKeyPress(KeyboardKeyPress key) override;

		struct WidgetUnderMouseResult {
			std::shared_ptr<UIWidget> widget;
			std::shared_ptr<UIWidget> overrideWidget;
			int childLayerAdjustment = 0;
		};

		WidgetUnderMouseResult getWidgetUnderMouse(Vector2f mousePos, bool includeDisabled = false) const;
		WidgetUnderMouseResult getWidgetUnderMouse(const std::shared_ptr<UIWidget>& curWidget, Vector2f mousePos, bool includeDisabled = false, bool ignoreMouseInteraction = false, int childLayerAdjustment = 0, bool restricted = false) const;
		void updateMouseOver(const std::shared_ptr<UIWidget>& underMouse);
		void collectWidgets(const std::shared_ptr<UIWidget>& start, Vector<std::shared_ptr<UIWidget>>& output);

		void getFocusables(Vector<std::shared_ptr<UIWidget>>& result);

		std::shared_ptr<IUISharedData> tryGetSharedData(const String& id) const;
		void setSharedData(String id, std::shared_ptr<IUISharedData> data);
	};
}
