#include "ui_editor_display.h"

#include "ui_editor.h"

using namespace Halley;

UIEditorDisplay::UIEditorDisplay(String id, Vector2f minSize, UISizer sizer, const HalleyAPI& api, Resources& resources)
	: UIWidget(std::move(id), minSize, std::move(sizer))
{
	setCanSendEvents(false);
	setPropagateMouseToChildren(false);
	setShrinkOnLayout(true);

	RenderSurfaceOptions options;
	options.createDepthStencil = false;
	options.useFiltering = false;

	displayRoot = std::make_shared<UIRenderSurface>("displayRoot", Vector2f(), UISizer(), api, resources, "Halley/Sprite", options);
	displayRoot->setScale(Vector2f(1, 1));
	UIWidget::add(displayRoot, 0, Vector4f(), UISizerAlignFlags::Top | UISizerAlignFlags::Left);

	keyboard = api.input->getKeyboard();

	setHandle(UIEventType::MouseWheel, [=] (const UIEvent& event)
	{
		// Bypass setCanSendEvents(false) for this particular event
		if (event.getDirection() == UIEventDirection::Up) {
			if (auto parent = getParent()) {
				parent->sendEvent(event);
			}
		}
	});
}

void UIEditorDisplay::setUIEditor(UIEditor* uiEditor)
{
	editor = uiEditor;

	if (editor) {
		auto& factory = editor->getGameFactory();
		factory.setConstructionCallback([=](const std::shared_ptr<IUIElement>& element, const String& uuid)
		{
			if (!uuid.isEmpty()) {
				elements[UUIDv4(uuid)] = element;
			}
			if (const auto widget = std::dynamic_pointer_cast<UIWidget>(element)) {
				maxAdjustment = std::max(maxAdjustment, widget->getChildLayerAdjustment());
			}
			if (auto* gamepadImage = dynamic_cast<UIGamepadImage*>(element.get())) {
				gamepadImage->setAlwaysShow(true, true);
			}
		});
	} else {
		lastWidgetUnderMouse = {};
		curElement = {};
		clearDisplay();
	}
}

void UIEditorDisplay::drawAfterChildren(UIPainter& painter) const
{
	if (curElement) {
		auto p = painter.withAdjustedLayer(maxAdjustment + 1);

		p.draw([&] (Painter& painter)
		{
			painter.drawRect(curRect, 1.0f, Colour4f(0, 1, 0), {}, { true, 3.0f, 5.0f });
		});
	}
}

void UIEditorDisplay::setZoom(float zoom)
{
	displayRoot->setScale(Vector2f(zoom, zoom));
	doLayout();
}

bool UIEditorDisplay::ignoreClip() const
{
	return true;
}

Rect4f UIEditorDisplay::getCurWidgetRect() const
{
	return curRect - getPosition();
}

bool UIEditorDisplay::isMouseInside(Vector2f mousePos) const
{
	return true;
}

void UIEditorDisplay::setCanvas(std::shared_ptr<BaseCanvas> canvas)
{
	this->canvas = std::move(canvas);
}

void UIEditorDisplay::setTestingLabels(bool testing)
{
	testingLabels = testing;
}

bool UIEditorDisplay::isTestingLabels() const
{
	return testingLabels;
}

void UIEditorDisplay::update(Time time, bool moved)
{
	if (moved) {
		doLayout();
	}

	setPropagateMouseToChildren(keyboard->isButtonDown(KeyCode::LCtrl) || keyboard->isButtonDown(KeyCode::RCtrl));

	descend([testingLabels = testingLabels] (const std::shared_ptr<UIWidget>& w) {
		if (auto* label = dynamic_cast<UILabel*>(w.get())) {
			label->setTestMaxWidth(testingLabels);
		}
	});
}

void UIEditorDisplay::onLayout()
{
}

void UIEditorDisplay::setSelectedWidget(const String& id)
{
	curSelection = id;
	updateCurWidget();
}

void UIEditorDisplay::clearDisplay()
{
	displayRoot->clear();
	elements.clear();
	maxAdjustment = 0;
}

void UIEditorDisplay::loadDisplay(const UIDefinition& uiDefinition)
{
	clearDisplay();
	auto& factory = editor->getGameFactory();
	factory.pushConditions({ "uiEditor" });
	factory.loadUI(*displayRoot, uiDefinition, this);
	factory.popConditions();
	updateCurWidget();
}

void UIEditorDisplay::onPlaceInside(Rect4f rect, Rect4f origRect, const std::shared_ptr<IUIElement>& element, UISizer& sizer)
{
	if (rect.getWidth() < 0.0001f) {
		rect = rect.grow(0, 0, 1, 0);
	}
	if (rect.getHeight() < 0.0001f) {
		rect = rect.grow(0, 0, 0, 1);
	}
	if (origRect.getWidth() < 0.0001f) {
		origRect = origRect.grow(0, 0, 1, 0);
	}
	if (origRect.getHeight() < 0.0001f) {
		origRect = origRect.grow(0, 0, 0, 1);
	}

	if (element == curElement) {
		curRect = transformRect(rect);
		curSizer = &sizer;
	}
	sizerRects[&sizer].emplace_back(transformRect(origRect), element == curElement);
}

void UIEditorDisplay::applyTransform(const Matrix4f& matrix)
{
	transform *= matrix;
}

void UIEditorDisplay::updateCurWidget()
{
	curSizer = nullptr;
	curRect = Rect4f();
	curElement = {};
	sizerRects.clear();

	if (!curSelection.isEmpty()) {
		const auto iter = elements.find(UUIDv4(curSelection));
		if (iter != elements.end()) {
			curElement = iter->second;
		}

		doLayout();
	}
}

void UIEditorDisplay::doLayout()
{
	transform = Matrix4f::makeIdentity();
	layout(this);
}

void UIEditorDisplay::onOtherUIReloaded(UIWidget& ui)
{
	updateCurWidget();
}

void UIEditorDisplay::notifyWidgetUnderMouse(const std::shared_ptr<UIWidget>& widget)
{
	lastWidgetUnderMouse = widget;
}

std::optional<std::shared_ptr<UIWidget>> UIEditorDisplay::prePressMouse(Vector2f mousePos, int button, KeyMods keyMods)
{
	if (button == 1 || (button == 0 && canvas->canLeftClickScroll())) {
		return canvas;
	}
	return {};
}

void UIEditorDisplay::pressMouse(Vector2f mousePos, int button, KeyMods keyMods)
{
	if (!canPropagateMouseToChildren()) {
		if (button == 0) {
			const auto uuid = lastWidgetUnderMouse ? getUUIDOfWidgetClicked(*lastWidgetUnderMouse) : UUIDv4();
			if (editor) {
				editor->selectWidget(uuid.isValid() ? uuid.toString() : "");
			}
		}
	}
}

UUIDv4 UIEditorDisplay::getUUIDOfWidgetClicked(const UIWidget& widget) const
{
	if (&widget == this) {
		return {};
	}

	// NB: this algorithm is garbage
	for (const auto& [k, v]: elements) {
		if (v.get() == &widget) {
			if (editor->hasWidget(k.toString())) {
				return k;
			}
		}
	}

	const auto* parent = dynamic_cast<const UIWidget*>(widget.getParent());
	if (!parent) {
		return {};
	}

	return getUUIDOfWidgetClicked(*parent);
}

Rect4f UIEditorDisplay::transformRect(Rect4f r) const
{
	return Rect4f(transform * r.getP1(), transform * r.getP2());
}
