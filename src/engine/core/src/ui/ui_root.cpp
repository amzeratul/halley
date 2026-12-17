#include "halley/ui/ui_root.h"
#include "halley/ui/ui_widget.h"
#include "halley/api/audio_api.h"
#include "halley/ui/ui_painter.h"
#include "halley/audio/audio_position.h"
#include "halley/audio/audio_clip.h"
#include "halley/api/halley_api.h"
#include "halley/game/frame_data.h"
#include "halley/input/input_keyboard.h"
#include "halley/input/input_virtual.h"
#include "halley/maths/random.h"
#include "halley/support/logger.h"
#include "halley/ui/widgets/ui_tooltip.h"
#include "halley/graphics/render_context.h"
#include "halley/text/string_output_server.h"
#include "halley/ui/ui_event_handler.h"
#include "halley/utils/algorithm.h"

using namespace Halley;

UIRootGroup::UIRootGroup(const HalleyAPI& api)
{
	if (api.platform && api.platform->hasKeyboard()) {
		keyboard = api.platform->getKeyboard();
	} else {
		keyboard = api.input->getKeyboard();
	}
}

bool UIRootGroup::isInputActive() const
{
	return inputActive;
}

void UIRootGroup::updateKeyboardInput()
{
	// Focus could have been destructed, clean up
	if (currentFocus.expired()) {
		setFocus({});
	}

	if (keyboard) {
		auto focused = currentFocus.lock();
		if (focused && !focused->isActiveInHierarchy()) {
			focused.reset();
		}

		if (inputActive) {
			for (const auto& key: keyboard->getPendingKeys()) {
				// Send to focused first
				if (focused) {
					focused->receiveKeyPress(key);
				} else {
					receiveKeyPress(key);
				}
			}
		}
	}
	
	if (textCapture) {
		const bool stillCaptured = textCapture->update();
		if (!stillCaptured) {
			// This is used for soft keyboards, which will return false once they're done executing
			// The widget then loses focus, so that being focused is equal to capturing soft keyboard
			setFocus({});
		}
	}
}

void UIRootGroup::receiveKeyPress(KeyboardKeyPress key)
{
	// This means that a key press fell through the current focus, try sending directly to a registered listener
	
	// Remove expired
	keyPressListeners.erase(std::remove_if(keyPressListeners.begin(), keyPressListeners.end(), [] (const auto& e) { return e.first.expired(); }), keyPressListeners.end());

	// Finds one listener that can handle it (they are sorted by priority)
	for (auto& listener: keyPressListeners) {
		auto widget = listener.first.lock();
		if (widget && widget->isActiveInHierarchy() && widget->onKeyPress(key)) {
			return;
		}
	}

	// None of the listeners handled it
	onUnhandledKeyPress(key);
}

void UIRootGroup::onUnhandledKeyPress(KeyboardKeyPress key)
{
	if (unhandledKeyPressListener && unhandledKeyPressListener(key)) {
		return;
	}
	
	if (key.is(KeyCode::Tab)) {
		focusNext(false);
	}
	if (key.is(KeyCode::Tab, KeyMods::Shift)) {
		focusNext(true);
	}
}

void UIRootGroup::registerKeyPressListener(std::shared_ptr<UIWidget> widget, int priority)
{
	keyPressListeners.emplace_back(widget, priority);
	std::sort(keyPressListeners.begin(), keyPressListeners.end(), [] (const auto& a, const auto& b)
	{
		return a.second > b.second;
	});
}

void UIRootGroup::removeKeyPressListener(const UIWidget& widget)
{
	keyPressListeners.erase(std::remove_if(keyPressListeners.begin(), keyPressListeners.end(), [&] (const auto& v) -> bool
	{
		const auto sharedPtr = v.first.lock();
		return sharedPtr && &(*sharedPtr) == &widget;
	}), keyPressListeners.end());
}

void UIRootGroup::setUnhandledKeyPressListener(std::function<bool(KeyboardKeyPress)> handler)
{
	unhandledKeyPressListener = std::move(handler);
}

void UIRootGroup::focusNext(bool reverse)
{
	const auto focusables = getFocusables();

	if (focusables.empty()) {
		return;
	}

	const auto iter = std::find(focusables.begin(), focusables.end(), currentFocus.lock());
	const int index = gsl::narrow<int>(iter - focusables.begin());
	const int newIndex = iter != focusables.end() ? modulo(index + (reverse ? -1 : 1), gsl::narrow<int>(focusables.size())) : 0;
	setFocus(focusables[newIndex]);
}

KeyMods UIRootGroup::getKeyMods()
{
	int result = 0;
	if (keyboard) {
		if (keyboard->isButtonDown(KeyCode::LCtrl) || keyboard->isButtonDown(KeyCode::RCtrl)) {
			result |= int(KeyMods::Ctrl);
		}
		if (keyboard->isButtonDown(KeyCode::LShift) || keyboard->isButtonDown(KeyCode::RShift)) {
			result |= int(KeyMods::Shift);
		}
		if (keyboard->isButtonDown(KeyCode::LAlt) || keyboard->isButtonDown(KeyCode::RAlt)) {
			result |= int(KeyMods::Alt);
		}
		if (keyboard->isButtonDown(KeyCode::LGUI) || keyboard->isButtonDown(KeyCode::RGUI)) {
			result |= int(KeyMods::Mod);
		}
	}
	return KeyMods(result);
}

void UIRootGroup::setFocus(const std::shared_ptr<UIWidget>& newFocus, bool byClicking)
{
	if (currentFocus.expired()) {
		currentFocus.reset();
		textCapture.reset();
	}
	
	const auto prevFocus = currentFocus.lock();

	if (prevFocus != newFocus) {
		if (prevFocus) {
			unfocusWidget(*prevFocus);
		}

		currentFocus = newFocus;

		if (newFocus) {
			focusWidget(*newFocus, byClicking);
		}
	}
}

void UIRootGroup::focusWidget(UIWidget& widget, bool byClicking)
{
	if (!widget.focused) {
		widget.focused = true;
		widget.onFocus(byClicking);

		const auto text = widget.getTextInputData();
		if (text && keyboard) {
			textCapture = std::make_unique<TextInputCapture>(keyboard->captureText(*text, {}, this));
		}
		
		widget.sendEvent(UIEvent(UIEventType::FocusGained, widget.getId()));
	}
}

void UIRootGroup::unfocusWidget(UIWidget& widget)
{
	textCapture.reset();
	
	if (widget.focused) {
		widget.focused = false;
		widget.onFocusLost();
		widget.sendEvent(UIEvent(UIEventType::FocusLost, widget.getId()));
	}
}

Vector<std::shared_ptr<UIWidget>> UIRootGroup::getFocusables()
{
	Vector<std::shared_ptr<UIWidget>> result;
	for (auto* root: roots) {
		root->getFocusables(result);
	}
	return result;
}

bool UIRootGroup::isMainRoot(UIRoot* root) const
{
	return !roots.empty() && roots.front() == root;
}


UIRoot::UIRoot(const HalleyAPI& api, const I18N& i18n, Rect4f rect, std::shared_ptr<UIRootGroup> group)
	: id("root")
	, inputAPI(api.input)
	, audioAPI(api.audio)
	, uiRect(rect)
	, i18n(&i18n)
	, dummyInput(std::make_shared<InputButtonBase>(4))
	, mouseRemap([](Vector2f p) { return p; })
	, defaultControllerType(api.platform ? api.platform->getDefaultJoystickType() : JoystickType::Generic)
	, group(std::move(group))
	, screenRemapOrigin(Vector2f())
	, screenRemapScale(Vector2f(1, 1))
{
	if (!this->group) {
		this->group = std::make_shared<UIRootGroup>(api);
	}
	this->group->roots.push_back(this);
}

UIRoot::~UIRoot()
{
	group->currentFocus = {};
	UIParent::clear();
	std_ex::erase(group->roots, this);
	group = {};
}

std::shared_ptr<UIRootGroup> UIRoot::getGroup() const
{
	return group;
}

UIRoot* UIRoot::getRoot()
{
	return this;
}

const UIRoot* UIRoot::getRoot() const
{
	return this;
}

const String& UIRoot::getId() const
{
	return id;
}

void UIRoot::setRect(Rect4f rect, Vector2f overscan)
{
	uiRect = Rect4f(rect.getTopLeft() + overscan, rect.getBottomRight() - overscan);
	this->overscan = overscan;
}

Rect4f UIRoot::getRect() const
{
	return uiRect;
}

void UIRoot::setScreenRemap(Vector2f offset, Vector2f scale)
{
	screenRemapOrigin = offset;
	screenRemapScale = scale;
}

Vector2f UIRoot::remapToScreen(Vector2f p) const
{
	return (p + screenRemapOrigin) * screenRemapScale;
}

Rect4f UIRoot::remapToScreen(Rect4f p) const
{
	return Rect4f(remapToScreen(p.getP1()), remapToScreen(p.getP2()));
}

void UIRoot::runLayout()
{
	for (auto& c: getChildren()) {
		c->layout();
	}
}

void UIRoot::updateWidgets(UIWidgetUpdateType type, Time t, UIInputType activeInputType, JoystickType joystickType)
{
	widgetsCache.clear();
	for (auto& c: getChildren()) {
		HalleyAssertDev(c->getRoot() == this);
		widgetsCache.push_back(c);
	}

	for (size_t i = 0; i < widgetsCache.size(); ++i) {
		auto& w = widgetsCache[i];
		const auto trace2 = StackDebugTrace("widgetClass", typeid(w).name());
		const auto trace1 = StackDebugTrace("widgetId", w->getId());
		if (w->getParent() && w->getParent()->isGuardedUpdate()) {
			bool crashed = false;
			try {
				w->doUpdate(type, t, activeInputType, joystickType, &widgetsCache);
			} catch (const std::exception& e) {
				Logger::logException(e);
				crashed = true;
			} catch (...) {
				crashed = true;
			}

			if (crashed) {
				w->clear();
			}
		} else {
			if (w->getRoot() == this) {
				w->doUpdate(type, t, activeInputType, joystickType, &widgetsCache);
			} else {
				Logger::logError("Widget " + w->getId() + " [" + typeid(*w).name() + "] is not being updated as it no longer belongs to this UI root");
			}
		}
	}

	for (int i = static_cast<int>(widgetsCache.size()); --i >= 0; ) {
		auto& w = widgetsCache[i];
		if (w->getRoot() == this) {
			if (w->getEventHandler().pump()) {
				// Needs additional update to handle new events...
				w->doUpdate(UIWidgetUpdateType::Partial, 0, activeInputType, joystickType, nullptr);
			}
			w->doPostUpdate();
		} else {
			Logger::logError("Error on UIRoot::updateWidgets(), widget \"" + w->getId() + "\" (" + typeid(*w).name() +
				") has different a root. This = " + toString(this) + ", root = " + toString(w->getRoot()), true);
		}
	}

	widgetsCache.clear();
}

void UIRoot::update(Time t, UIInputType activeInputType, spInputDevice mouse, spInputDevice manual)
{
	auto joystickType = manual ? manual->getJoystickType() : defaultControllerType;
	bool first = true;
	lastInputType = activeInputType;

	updateKeyboardInput();

	do {
		// Spawn new widgets
		addNewChildren(activeInputType);

		// Update input
		if (mouse && activeInputType == UIInputType::Mouse) {
			updateMouse(mouse, group->getKeyMods());
		} else {
			updateMouseOver({});
		}
		updateGamepadInput(manual);

		// Update children
		updateWidgets(first ? UIWidgetUpdateType::First : UIWidgetUpdateType::Full, t, activeInputType, joystickType);
		first = false;
		removeDeadChildren();

		// Layout all widgets
		runLayout();

		// Update again, to reflect what happened >_>
		updateWidgets(UIWidgetUpdateType::Partial, 0, activeInputType, joystickType);

		// For subsequent iterations, make sure t = 0
		t = 0;
	} while (isWaitingToSpawnChildren());

	prepareRender();
}

void UIRoot::updateGamepadInputTree(const spInputDevice& input, UIWidget& widget, Vector<UIWidget*>& inputTargets, UIGamepadInput::Priority& bestPriority, bool accepting)
{
	if (!widget.isActive()) {
		return;
	}

	if (!widget.isEnabled()) {
		accepting = false;
	}

	for (auto& c: widget.getChildren()) {
		// Depth-first
		updateGamepadInputTree(input, *c, inputTargets, bestPriority, accepting);
	}

	if (widget.gamepadInputButtons) {
		widget.gamepadInputResults.reset();
		if (accepting) {
			auto priority = widget.getInputPriority();

			if (static_cast<int>(priority) > static_cast<int>(bestPriority)) {
				bestPriority = priority;
				inputTargets.clear();
			}
			if (priority == bestPriority) {
				inputTargets.push_back(&widget);
			}
		}
	}
}

void UIRoot::updateGamepadInput(const spInputDevice& input)
{
	if (!input) {
		return;
	}
	
	auto& cs = getChildren();
	Vector<UIWidget*> inputTargets;
	UIGamepadInput::Priority bestPriority = UIGamepadInput::Priority::Lowest;

	bool accepting = true;
	for (int i = int(cs.size()); --i >= 0; ) {
		auto& c = *cs[i];
		updateGamepadInputTree(input, c, inputTargets, bestPriority, accepting);

		if (c.isMouseBlocker() && c.isActive()) {
			accepting = false;
		}
	}

	for (auto& target: inputTargets) {
		auto& b = *target->gamepadInputButtons;
		auto& results = target->gamepadInputResults;
		results.reset();
		if (b.accept != -1) {
			results.setButton(UIGamepadInput::Button::Accept, input->isButtonPressed(b.accept), input->isButtonPressedRepeat(b.accept), input->isButtonReleased(b.accept), input->isButtonDown(b.accept));
		}
		if (b.cancel != -1) {
			results.setButton(UIGamepadInput::Button::Cancel, input->isButtonPressed(b.cancel), input->isButtonPressedRepeat(b.cancel), input->isButtonReleased(b.cancel), input->isButtonDown(b.cancel));
		}
		if (b.prev != -1) {
			results.setButton(UIGamepadInput::Button::Prev, input->isButtonPressed(b.prev), input->isButtonPressedRepeat(b.prev), input->isButtonReleased(b.prev), input->isButtonDown(b.prev));
		}
		if (b.next != -1) {
			results.setButton(UIGamepadInput::Button::Next, input->isButtonPressed(b.next), input->isButtonPressedRepeat(b.next), input->isButtonReleased(b.next), input->isButtonDown(b.next));
		}
		if (b.hold != -1) {
			results.setButton(UIGamepadInput::Button::Hold, input->isButtonPressed(b.hold), input->isButtonPressedRepeat(b.hold), input->isButtonReleased(b.hold), input->isButtonDown(b.hold));
		}
		if (b.secondary != -1) {
			results.setButton(UIGamepadInput::Button::Secondary, input->isButtonPressed(b.secondary), input->isButtonPressedRepeat(b.secondary), input->isButtonReleased(b.secondary), input->isButtonDown(b.secondary));
		}
		if (b.tertiary != -1) {
			results.setButton(UIGamepadInput::Button::Tertiary, input->isButtonPressed(b.tertiary), input->isButtonPressedRepeat(b.tertiary), input->isButtonReleased(b.tertiary), input->isButtonDown(b.tertiary));
		}
		if (b.quaternary != -1) {
			results.setButton(UIGamepadInput::Button::Quaternary, input->isButtonPressed(b.quaternary), input->isButtonPressedRepeat(b.quaternary), input->isButtonReleased(b.quaternary), input->isButtonDown(b.quaternary));
		}
		results.setAxis(UIGamepadInput::Axis::X, (b.xAxis != -1 ? input->getAxis(b.xAxis) : 0) + (b.xAxisAlt != -1 ? input->getAxis(b.xAxisAlt) : 0));
		results.setAxis(UIGamepadInput::Axis::Y, (b.yAxis != -1 ? input->getAxis(b.yAxis) : 0) + (b.yAxisAlt != -1 ? input->getAxis(b.yAxisAlt) : 0));
		results.setAxisRepeat(UIGamepadInput::Axis::X, (b.xAxis != -1 ? input->getAxisRepeat(b.xAxis) : 0) + (b.xAxisAlt != -1 ? input->getAxisRepeat(b.xAxisAlt) : 0));
		results.setAxisRepeat(UIGamepadInput::Axis::Y, (b.yAxis != -1 ? input->getAxisRepeat(b.yAxis) : 0) + (b.yAxisAlt != -1 ? input->getAxisRepeat(b.yAxisAlt) : 0));
	}
}

void UIRoot::updateKeyboardInput()
{
	if (group->isMainRoot(this)) {
		group->updateKeyboardInput();
	}
}

void UIRoot::receiveKeyPress(KeyboardKeyPress key)
{
	group->receiveKeyPress(key);
}

void UIRoot::registerKeyPressListener(std::shared_ptr<UIWidget> widget, int priority)
{
	group->registerKeyPressListener(std::move(widget), priority);
}

void UIRoot::removeKeyPressListener(const UIWidget& widget)
{
	group->removeKeyPressListener(std::move(widget));
}

void UIRoot::setUnhandledKeyPressListener(std::function<bool(KeyboardKeyPress)> handler)
{
	group->setUnhandledKeyPressListener(std::move(handler));
}

void UIRoot::makeToolTip(const UIStyle& style)
{
	toolTip = std::make_shared<UIToolTip>(style);
	toolTip->setActive(false);
	addChild(toolTip);
}

Vector2f UIRoot::getLastMousePos() const
{
	return lastMousePos;
}

void UIRoot::releaseWeakPtrs()
{
	group->currentFocus = {};
	currentMouseOver = {};
	mouseExclusive = {};
}

UIInputType UIRoot::getLastInputType() const
{
	return lastInputType;
}

void UIRoot::setLastInputType(UIInputType inputType)
{
	lastInputType = inputType;
}

bool UIRoot::hasMouseExclusive(const UIWidget& widget) const
{
	auto exclusive = mouseExclusive.lock();
	return exclusive && exclusive.get() == &widget;
}

void UIRoot::setUISetting(std::string_view key, ConfigNode value)
{
	if (provider) {
		provider->setUISetting(key, std::move(value));
	}
}

ConfigNode UIRoot::getUISetting(std::string_view key)
{
	if (provider) {
		return provider->getUISetting(key);
	} else {
		return {};
	}
}

void UIRoot::setSettingProvider(IUIRootSettingsProvider* provider)
{
	this->provider = provider;
}

void UIRoot::setInputActive(bool active)
{
	group->inputActive = active;
}

bool UIRoot::isInputActive() const
{
	return group->inputActive;
}

StringOutputServer* UIRoot::tryGetStringOutputServer() const
{
	return i18n ? i18n->tryGetStringOutputServer() : nullptr;
}

void UIRoot::updateMouse(const spInputDevice& mouse, KeyMods keyMods)
{
	// Go through all root-level widgets and find the actual widget under the mouse
	const Vector2f mousePos = mouseRemap(mouse->getPosition() + uiRect.getTopLeft() - overscan);
	const auto exclusive = mouseExclusive.lock();
	const auto underMouseResult = getWidgetUnderMouse(mousePos);
	auto actuallyUnderMouse = underMouseResult.overrideWidget ? underMouseResult.overrideWidget : underMouseResult.widget;
	lastMousePos = mousePos;

	// Check buttons
	constexpr int nButtons = 3;
	for (int i = 0; i < nButtons; ++i) {
		// Click
		if (!anyMouseButtonHeld && mouse->isButtonPressed(i)) {
			anyMouseButtonHeld = i;

			if (actuallyUnderMouse) {
				actuallyUnderMouse = actuallyUnderMouse->prePressMouse(mousePos, i, keyMods).value_or(actuallyUnderMouse);
			}
			mouseExclusive = actuallyUnderMouse;

			if (actuallyUnderMouse) {
				setFocus(actuallyUnderMouse->getFocusableOrAncestor(), true);
				mouse->clearButtonPress(i);
				actuallyUnderMouse->pressMouse(mousePos, i, keyMods);
				
				UIEventType pressEvent;
				if (i == 0) pressEvent = UIEventType::MousePressLeft;
				else if (i == 1) pressEvent = UIEventType::MousePressMiddle;
				else pressEvent = UIEventType::MousePressRight;
				
				actuallyUnderMouse->sendEvent(UIEvent(pressEvent, "mouse", mousePos));
			} else {
				auto cs = getChildren();
				std::reverse(cs.begin(), cs.end());
				for (const auto& child: cs) {
					if (child->isActive()) {
						UIEventType unhandledPressEvent;
						if (i == 0) {
							unhandledPressEvent = UIEventType::UnhandledMousePressLeft;
						} else if (i == 1) {
							unhandledPressEvent = UIEventType::UnhandledMousePressMiddle;
						} else {
							unhandledPressEvent = UIEventType::UnhandledMousePressRight;
						}
						child->sendEvent(UIEvent(unhandledPressEvent, "mouse", mousePos));
					}
				}
				setFocus({});
			}
		}

		// Release click
		if (anyMouseButtonHeld == i && !mouse->isButtonDown(i)) {
			anyMouseButtonHeld = {};
			
			if (exclusive) {
				exclusive->releaseMouse(mousePos, i);
				mouse->clearButtonRelease(i);

				UIEventType releaseEvent;
				if (i == 0) releaseEvent = UIEventType::MouseReleaseLeft;
				else if (i == 1) releaseEvent = UIEventType::MouseReleaseMiddle;
				else releaseEvent = UIEventType::MouseReleaseRight;

				exclusive->sendEvent(UIEvent(releaseEvent, "mouse", mousePos));
			} else {
				const auto& cs = getChildren();
				if (!cs.empty()) {
					UIEventType unhandledReleaseEvent;
					if (i == 0) unhandledReleaseEvent = UIEventType::UnhandledMouseReleaseLeft;
					else if (i == 1) unhandledReleaseEvent = UIEventType::UnhandledMouseReleaseMiddle;
					else unhandledReleaseEvent = UIEventType::UnhandledMouseReleaseRight;
					cs.back()->sendEvent(UIEvent(unhandledReleaseEvent, "mouse", mousePos));
				}
			}

			mouseExclusive.reset();
		}

		if (mouse->isButtonDown(i)) {
			
		}
	}

	// Pick which widget will receive mouse events
	const std::shared_ptr<UIWidget> activeMouseTarget = exclusive && exclusive->canReceiveMouseExclusive() ? exclusive : actuallyUnderMouse;

	// Mouse wheel
	const auto wheelDelta = mouse->getWheelMove();
	const auto wheelDeltaDiscrete = mouse->getWheelMoveDiscrete();
	if ((wheelDelta.squaredLength() > 0.00001f || wheelDeltaDiscrete != Vector2i()) && activeMouseTarget) {
		activeMouseTarget->sendEvent(UIEvent(UIEventType::MouseWheel, activeMouseTarget->getId(), wheelDelta, wheelDeltaDiscrete.y, keyMods), true, false);
	}

	// Mouse position
	if (activeMouseTarget) {
		activeMouseTarget->onMouseOver(mousePos, keyMods);
		inputAPI->setMouseCursorMode(activeMouseTarget->getMouseCursorMode());
	} else {
		inputAPI->setMouseCursorMode(std::nullopt);
	}

	// Show tooltip
	if (activeMouseTarget && !exclusive) {
		if (toolTip) {
			toolTip->showToolTipForWidget(*activeMouseTarget, mousePos);
		}
	} else {
		if (toolTip) {
			toolTip->hide();
		}
	}
	
	updateMouseOver(activeMouseTarget);
}

void UIRoot::mouseOverNext(bool forward)
{
	auto widgets = collectWidgets();

	if (widgets.empty()) {
		return;
	}

	size_t nextIdx = 0;
	if (auto current = currentMouseOver.lock()) {
		auto i = std::find(widgets.begin(), widgets.end(), current);
		if (i != widgets.end()) {
			nextIdx = ((i - widgets.begin()) + widgets.size() + (forward ? 1 : -1)) % widgets.size();
		}
	}

	updateMouseOver(widgets[nextIdx]);
}

void UIRoot::updateMouseOver(const std::shared_ptr<UIWidget>& underMouse)
{
	auto curMouseOver = currentMouseOver.lock();
	if (curMouseOver != underMouse) {
		if (curMouseOver) {
			curMouseOver->setMouseOver(false);
			curMouseOver->onMouseLeft(lastMousePos);
		}
		if (underMouse) {
			underMouse->setMouseOver(true);
			underMouse->onMouseEnter(lastMousePos);
			underMouse->onMouseOver(lastMousePos, group->getKeyMods());
		}
		currentMouseOver = underMouse;
	}
}

UIRoot::WidgetUnderMouseResult UIRoot::getWidgetUnderMouse(Vector2f mousePos, bool includeDisabled) const
{
	const auto& cs = getChildren();
	for (int i = static_cast<int>(cs.size()); --i >= 0; ) {
		const auto& curRootWidget = cs[i];
		auto result = getWidgetUnderMouse(curRootWidget, mousePos, includeDisabled);
		if (result.widget) {
			return result;
		} else if (curRootWidget->isMouseBlocker() && curRootWidget->isActiveInHierarchy()) {
			return {};
		}
	}
	return {};
}

UIRoot::WidgetUnderMouseResult UIRoot::getWidgetUnderMouse(const std::shared_ptr<UIWidget>& curWidget, Vector2f mousePos, bool includeDisabled, bool ignoreMouseInteraction, int childLayerAdjustment, bool restricted) const
{
	if (!curWidget->isActive() || (!includeDisabled && !curWidget->isEnabled())) {
		return {};
	}

	// Depth first
	if (!curWidget->canPropagateMouseToChildren()) {
		ignoreMouseInteraction = true;
		includeDisabled = true;
	}
	const auto childMousePos = curWidget->transformToChildSpace(mousePos);
	if (childMousePos) {
		const int adjustmentForChildren = childLayerAdjustment + curWidget->getChildLayerAdjustment();
		WidgetUnderMouseResult bestResult;

		if (curWidget->canChildrenInteractWithMouse()) {
			const auto& cs = curWidget->getChildren().span();

			if (!restricted && !curWidget->canChildrenInteractWithMouseAt(mousePos)) {
				restricted = true;
			} else if (restricted && curWidget->areChildrenUnclipped()) {
				restricted = false;
			}

			for (int i = int(cs.size()); --i >= 0;) {
				if (auto& c = cs[i]) {
					const auto result = getWidgetUnderMouse(c, *childMousePos, includeDisabled, ignoreMouseInteraction, adjustmentForChildren, restricted);
					if (result.widget && (!bestResult.widget || result.childLayerAdjustment > bestResult.childLayerAdjustment)) {
						bestResult = result;
					}
				}
			}
		}
		if (curWidget->canPropagateMouseToChildren()) {
			if (bestResult.widget) {
				return bestResult;
			}
		} else {
			curWidget->notifyWidgetUnderMouse(bestResult.widget);
		}
	}

	if (!restricted && (ignoreMouseInteraction || curWidget->canInteractWithMouse()) && curWidget->isMouseInside(mousePos)) {
		return { curWidget, {}, childLayerAdjustment };
	} else {
		return {};
	}
}

void UIRoot::setUIMouseRemapping(std::function<Vector2f(Vector2f)> remapFunction)
{
	HalleyAssertDev(remapFunction != nullptr);
	mouseRemap = std::move(remapFunction);
}

void UIRoot::unsetUIMouseRemapping()
{
	mouseRemap = [](Vector2f p) { return p; };
}

std::shared_ptr<UIWidget> UIRoot::getWidgetUnderMouse() const
{
	return currentMouseOver.lock();
}

std::shared_ptr<UIWidget> UIRoot::getWidgetUnderMouseIncludingDisabled() const
{
	return getWidgetUnderMouse(lastMousePos, true).widget;
}

void UIRoot::setFocus(const std::shared_ptr<UIWidget>& newFocus, bool byClicking)
{
	group->setFocus(newFocus, byClicking);
}

void UIRoot::getFocusables(Vector<std::shared_ptr<UIWidget>>& result)
{
	const bool hasModal = hasModalUI();

	for (const auto& cs: { getChildrenWaiting(), getChildren() }) {
		for (const auto& c: cs) {
			if (!hasModal || c->isModal()) {
				c->descend([&] (const std::shared_ptr<UIWidget>& e)
				{
					if (e->canReceiveFocus()) {
						result.push_back(e);
					}
				}, false, true);
			}
		}
	}
}

std::shared_ptr<IUISharedData> UIRoot::tryGetSharedData(const String& id) const
{
	const auto iter = sharedData.find(id);
	if (iter != sharedData.end()) {
		return iter->second;
	}
	return {};
}

void UIRoot::setSharedData(String id, std::shared_ptr<IUISharedData> data)
{
	sharedData[std::move(id)] = std::move(data);
}

void UIRoot::focusNext(bool reverse)
{
	group->focusNext(reverse);
}

void UIRoot::onWidgetRemoved(const UIWidget& widget)
{
	auto focus = group->currentFocus.lock();
	if (focus && focus.get() == &widget) {
		group->currentFocus.reset();
	}
}

Vector<std::shared_ptr<UIWidget>> UIRoot::collectWidgets()
{
	Vector<std::shared_ptr<UIWidget>> output;
	if (getChildren().empty()) {
		return {};
	}
	collectWidgets(getChildren().back(), output);
	return output;
}

void UIRoot::onChildAdded(UIWidget& child)
{
	//child.notifyTreeAddedToRoot(*this);
}

void UIRoot::collectWidgets(const std::shared_ptr<UIWidget>& start, Vector<std::shared_ptr<UIWidget>>& output)
{
	for (auto& c: start->getChildren()) {
		collectWidgets(c, output);
	}

	if (start->canInteractWithMouse()) {
		output.push_back(start);
	}
}

void UIRoot::draw(SpritePainter& painter, int mask, int layer)
{
	auto* stringOutputServer = i18n ? i18n->tryGetStringOutputServer() : nullptr;
	if (stringOutputServer) {
		stringOutputServer->startUI(*this);
	}

	auto p = UIPainter(painter, mask, layer);

	for (auto& c: getChildren()) {
		c->doDraw(p);
		p.setAdjustedLayerToNextHighest();
	}

	if (stringOutputServer) {
		stringOutputServer->endUI(*this);
	}
}

void UIRoot::prepareRender()
{
	auto& data = BaseFrameData::getCurrentBase().uiRootData[this];
	data.renderRoots.clear();
	data.renderRoots.push_back({});
	data.renderWidgets.clear();

	for (auto& c: getChildren()) {
		c->collectWidgetsForRendering(0, data.renderWidgets, data.renderRoots);
	}
}

void UIRoot::render(RenderContext& origRC)
{
	const auto& data = BaseFrameData::getCurrentBase().uiRootData.at(this);

	for (auto& [w, rcIdx] : data.renderWidgets) {
		w->onPreRender();
	}

	Vector<RenderContext> rcs;
	for (auto& root: data.renderRoots) {
		if (!root) {
			rcs.push_back(origRC);
		} else {
			rcs.push_back(root->getRenderContextForChildren(origRC));
		}
	}
	
	for (auto& [w, rcIdx]: data.renderWidgets) {
		w->render(rcs[rcIdx]);
	}
}

std::optional<AudioHandle> UIRoot::playSound(const String& eventName)
{
	if (audioAPI && !eventName.isEmpty()) {
		return audioAPI->postEvent(eventName, AudioPosition::makeUI(0.0f));
	}

	return {};
}

bool UIRoot::isAudioEventLoggingEnabled() const
{
	return audioAPI && audioAPI->getEventLogging().has_value();
}

std::optional<String> UIRoot::getAudioEventLoggingPrefix() const
{
	return audioAPI ? audioAPI->getEventLoggingPrefix() : std::nullopt;
}

void UIRoot::sendEvent(UIEvent, bool includeSelf, bool originatesHere) const
{
	// Unhandled event
}

bool UIRoot::hasModalUI() const
{
	for (const auto& c: getChildren()) {
		if (c->isActive() && c->isModal()) {
			return true;
		}
	}
	for (const auto& c: getChildrenWaiting()) {
		if (c->isActive() && c->isModal()) {
			return true;
		}
	}
	return false;
}

String UIRoot::getModalUIName() const
{
	for (const auto& c: getChildren()) {
		if (c->isActive() && c->isModal()) {
			return c->getId();
		}
	}
	for (const auto& c: getChildrenWaiting()) {
		if (c->isActive() && c->isModal()) {
			return c->getId();
		}
	}
	return "";
}

bool UIRoot::isMouseOverUI() const
{
	return static_cast<bool>(currentMouseOver.lock());
}

UIWidget* UIRoot::getCurrentFocus() const
{
	return group->currentFocus.lock().get();
}

UIWidget* UIRoot::getCurrentMouseOver() const
{
	return currentMouseOver.lock().get();
}
