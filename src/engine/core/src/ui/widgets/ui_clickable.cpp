#include "halley/ui/widgets/ui_clickable.h"

#include "halley/api/input_api.h"
#include "halley/support/logger.h"

using namespace Halley;

UIClickable::UIClickable(String id, Vector2f minSize, std::optional<UISizer> sizer, Vector4f innerBorder)
	: UIWidget(std::move(id), minSize, std::move(sizer), innerBorder)
{
}

bool UIClickable::canInteractWithMouse() const
{
	return true;
}

bool UIClickable::isFocusLocked() const
{
	return held[0].first;
}

void UIClickable::pressMouse(Vector2f, int button, KeyMods keyMods)
{
	if (isEnabled()) {
		held[button] = { true, keyMods };
	}
}

void UIClickable::releaseMouse(Vector2f mousePos, int button)
{
	if (isEnabled()) {
		if (held[button].first && isMouseOver()) {
			onMouseClicked(mousePos, button, held[button].second);

			if (clickTime[button] < 0.5 && (mousePos - clickPos[button]).length() < 3.0f) {
				onMouseDoubleClicked(mousePos, button, held[button].second);
			}

			clickTime[button] = 0;
			clickPos[button] = mousePos;
		}
		held[button] = { false, KeyMods::None };
	}
}

void UIClickable::onClick(UIEventCallback callback)
{
	setHandle(UIEventType::ButtonClicked, std::move(callback));
}

UIClickable::State UIClickable::getCurState() const
{
	return curState;
}

bool UIClickable::updateButton()
{
	bool dirty = false;
	if (held[0].first) {
		if (isMouseOver()) {
			dirty |= setState(State::Down);
		} else {
			dirty |= setState(State::Hover);
		}
	} else {
		if (isMouseOver()) {
			dirty |= setState(State::Hover);
		} else {
			dirty |= setState(State::Up);
		}
	}
	forceUpdate = false;
	return dirty;
}

void UIClickable::doForceUpdate()
{
	forceUpdate = true;
}

void UIClickable::onClicked(Vector2f mousePos, KeyMods keyMods)
{
	sendEvent(UIEvent(UIEventType::ButtonClicked, getId(), KeyCode(0), keyMods));
}

void UIClickable::onDoubleClicked(Vector2f mousePos, KeyMods keyMods)
{
}

void UIClickable::onRightClicked(Vector2f mousePos, KeyMods keyMods)
{
	sendEvent(UIEvent(UIEventType::ButtonRightClicked, getId(), KeyCode(0), keyMods));
}

void UIClickable::onRightDoubleClicked(Vector2f mousePos, KeyMods keyMods)
{
}

void UIClickable::onMiddleClicked(Vector2f mousePos, KeyMods keyMods)
{
}

void UIClickable::onGamepadInput(const UIInputResults& input, Time time)
{
	if (input.isButtonPressed(UIGamepadInput::Button::Accept)) {
		onShortcutPressed();
		onClicked(Vector2f(), KeyMods::None);
		playStyleSound("downSound");
	}
}

Rect4f UIClickable::getMouseRect() const
{
	auto rect = UIWidget::getMouseRect();

	if (mouseExtraBorder) {
		const auto& b = mouseExtraBorder.value();
		return Rect4f(rect.getTopLeft() - Vector2f(b.x, b.y), rect.getBottomRight() + Vector2f(b.z, b.w));
	}

	return rect;
}

void UIClickable::onStateChanged(State prev, State next)
{
	if (styles.empty()) {
		return;
	}

	if (isEnabled() && prev != next) {
		if (next == State::Up) {
			if (prev == State::Down) {
				playStyleSound("upSound");
			}
		} else if (next == State::Down) {
			playStyleSound("downSound");
		} else if (next == State::Hover) {
			if (prev == State::Up) {
				playStyleSound("hoverSound");
			} else if (prev == State::Down) {
				playStyleSound("upSound");
			}
		}
	}
}

bool UIClickable::setState(State state)
{
	addNewChildren(getLastInputType());
	if (state != curState) {
		onStateChanged(curState, state);
	}
	if (state != curState || forceUpdate) {
		curState = state;
		doSetState(state);
		return true;
	}
	return false;
}

void UIClickable::doSetState(State state)
{
}

void UIClickable::onEnabledChanged()
{
	if (!isEnabled()) {
		for (auto& i : held) {
			i = { false, KeyMods::None };
		}
	}
	doForceUpdate();
}

void UIClickable::onShortcutPressed()
{
}

void UIClickable::onMouseClicked(Vector2f mousePos, int button, KeyMods keyMods)
{
	switch (button) {
	case 0:
		onClicked(mousePos, keyMods);
		break;
	case 1:
		onMiddleClicked(mousePos, keyMods);
		break;
	case 2:
		onRightClicked(mousePos, keyMods);
		break;
	default:
		Logger::logError("Unhandled mouse button clicked: " + toString(button));
	}
}

void UIClickable::onMouseDoubleClicked(Vector2f mousePos, int button, KeyMods keyMods)
{
	switch (button) {
	case 0:
		onDoubleClicked(mousePos, keyMods);
		break;
	case 1:
		// do nothing
		break;
	case 2:
		onRightDoubleClicked(mousePos, keyMods);
		break;
	default:
		Logger::logError("Unhandled mouse button double clicked: " + toString(button));
	}
}

void UIClickable::setMouseExtraBorder(std::optional<Vector4f> override)
{
	mouseExtraBorder = override;
}

std::optional<MouseCursorMode> UIClickable::getMouseCursorMode() const
{
	return MouseCursorMode::Hand;
}

bool UIClickable::isHovered() const
{
	// Not sure this logic is 100% correct, but we don't want it to stop hovering because the mouse is held
	return curState == State::Hover || curState == State::Down;
}

void UIClickable::update(Time t, bool)
{
	for (auto& i : clickTime) {
		i += t;
	}
}

void UIClickable::setHoverOnChildren(bool enabled)
{
	hoverOnChildren = enabled;
}

bool UIClickable::isMouseOver() const
{
	if (getLastInputType() != UIInputType::Mouse) {
		return false;
	}

	if (UIWidget::isMouseOver()) {
		return true;
	}

	if (hoverOnChildren) {
		auto* curMouseOver = getRoot() ? getRoot()->getCurrentMouseOver() : nullptr;
		return curMouseOver && curMouseOver->isDescendentOf(*this);
	}

	return false;
}
