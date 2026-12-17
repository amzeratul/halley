#include "halley/ui/ui_sizer.h"
#include "halley/ui/ui_widget.h"

using namespace Halley;

UISizerEntry::UISizerEntry()
{
}

UISizerEntry::UISizerEntry(UIElementPtr widget, float proportion, Vector4f border, int fillFlags)
	: element(widget)
	, border(border)
	, proportion(proportion)
	, fillFlags(fillFlags)
{
	updateEnabled();
}

float UISizerEntry::getProportion() const
{
	return proportion;
}

Vector2f UISizerEntry::getMinimumSize() const
{
	return element ? element->getLayoutMinimumSize(false) : Vector2f();
}

void UISizerEntry::placeInside(Rect4f rect, Rect4f origRect, Vector2f minSize, IUIElement::IUIElementListener* listener, UISizer& sizer) const
{
	placeInside(rect.getTopLeft(), rect.getBottomRight(), origRect, minSize, listener, sizer);
}

void UISizerEntry::placeInside(Vector2f tl, Vector2f br, Rect4f origRect, Vector2f minSize, IUIElement::IUIElementListener* listener, UISizer& sizer) const
{
	// TL and BR might not be in strict rectangular order (i.e. TL could be to the bottom right of BR) when dealing with free sizers and borders
	// Hence us not using Rect4f here

	Vector2f cellSize = (br - tl).snapNearInteger();
	Vector2f anchoring;
	Vector2f size = minSize;

	if (fillFlags & UISizerAlignFlags::Top) {
		anchoring.y = 0.0f;
	}
	if (fillFlags & UISizerAlignFlags::CentreVertical) {
		anchoring.y = 0.5f;
	}
	if (fillFlags & UISizerAlignFlags::Bottom) {
		anchoring.y = 1.0f;
	}
	if (fillFlags & UISizerAlignFlags::Left) {
		anchoring.x = 0.0f;
	}
	if (fillFlags & UISizerAlignFlags::CentreHorizontal) {
		anchoring.x = 0.5f;
	}
	if (fillFlags & UISizerAlignFlags::Right) {
		anchoring.x = 1.0f;
	}
	if (fillFlags & UISizerFillFlags::FillHorizontal) {
		size.x = std::max(minSize.x, cellSize.x);
	}
	if (fillFlags & UISizerFillFlags::FillVertical) {
		size.y = std::max(minSize.y, cellSize.y);
	}

	const Vector2f spareSize = cellSize - size;
	const Vector2f pos = tl + (spareSize * anchoring).round();
	const auto finalRect = Rect4f(pos, pos + size);

	if (listener) {
		listener->onPlaceInside(finalRect, origRect, element, sizer);
	}

	if (element) {
		element->setRect(finalRect, Rect4f(tl, br), listener);
	}
}

UIElementPtr UISizerEntry::getPointer() const
{
	return element;
}

bool UISizerEntry::isEnabled() const
{
	return enabled;
}

void UISizerEntry::updateEnabled() const
{
	enabled = !element || element->isActive();
}

void UISizerEntry::setBorder(const Vector4f& b)
{
	border = b;
}

void UISizerEntry::setFillFlags(int ff)
{
	fillFlags = ff;
}

void UISizerEntry::setProportion(float prop)
{
	proportion = prop;
}

Vector4f UISizerEntry::getBorder() const
{
	return border;
}

int UISizerEntry::getFillFlags() const
{
	return fillFlags;
}

UISizer::UISizer(UISizerType type, float gap)
	: type(type)
	, gap(gap)
{
	if (type == UISizerType::Grid) {
		gridProportions = std::make_unique<GridProportions>();
		gridProportions->nColumns = 0;
	}
}

UISizer::UISizer(UISizerType type, float gap, int nColumns, Vector<float> columnProportions)
	: type(type)
	, gap(gap)
{
	if (type == UISizerType::Grid) {
		gridProportions = std::make_unique<GridProportions>();
		gridProportions->nColumns = nColumns;
		gridProportions->columnProportions = std::move(columnProportions);
	}
}

UISizer::UISizer(float gap, int nColumns, Vector<float> columnProportions)
	: UISizer(UISizerType::Grid, gap, nColumns, std::move(columnProportions))
{
}

UISizer::UISizer(UISizer&& other) noexcept
{
	*this = std::move(other);
}

UISizer& UISizer::operator=(UISizer&& other) noexcept
{
	type = other.type;
	gap = other.gap;
	gridProportions = std::move(other.gridProportions);
	other.type = UISizerType::Horizontal; // If the old one remains grid, it will be in an inconsistent state due to lack of gridProportions

	entries = std::move(other.entries);

	curParent = other.curParent;

	return *this;
}

Vector2f UISizer::getLayoutMinimumSize(bool force) const
{
	return computeMinimumSize(true, {});
}

Vector2f UISizer::getLayoutMinimumSize(bool force, Vector2f sizeHint) const
{
	return computeMinimumSize(true, sizeHint);
}

Vector2f UISizer::computeMinimumSize(bool includeProportional, Vector2f sizeHint) const
{
	updateEnabled();
	if (type == UISizerType::Horizontal || type == UISizerType::Vertical) {
		return computeMinimumSizeBox(includeProportional);
	} else if (type == UISizerType::Free) {
		return computeMinimumSizeFree();
	} else if (type == UISizerType::Grid) {
		return computeMinimumSizeGrid();
	} else if (type == UISizerType::Flow) {
		return computeMinimumSizeFlow(sizeHint);
	} else {
		return {};
	}
}

void UISizer::setRect(Rect4f rect, Rect4f cell, IUIElementListener* listener)
{
	if (type == UISizerType::Horizontal || type == UISizerType::Vertical) {
		setRectBox(rect, listener);
	} else if (type == UISizerType::Free) {
		setRectFree(rect, listener);
	} else if (type == UISizerType::Grid) {
		setRectGrid(rect, listener);
	} else if (type == UISizerType::Flow) {
		setRectFlow(rect, listener);
	}
}

void UISizer::add(std::shared_ptr<IUIElement> element, float proportion, Vector4f border, int fillFlags, size_t insertPos)
{
	entries.emplace(entries.begin() + std::min(entries.size(), insertPos), UISizerEntry(element, proportion, border, fillFlags));
	reparentEntry(entries.back());
}

void UISizer::addSpacer(float size)
{
	auto size2d = Vector2f(type == UISizerType::Horizontal ? size : 0.0f, type == UISizerType::Vertical ? size : 0.0f);
	add(std::make_shared<UISizerSpacer>(size2d));
}

void UISizer::addStretchSpacer(float proportion)
{
	add(std::make_shared<UISizerSpacer>(), proportion);
}

void UISizer::remove(IUIElement& element)
{
	entries.erase(std::remove_if(entries.begin(), entries.end(), [&] (const UISizerEntry& e) { return e.getPointer().get() == &element; }), entries.end());
}

void UISizer::reparent(UIParent& parent)
{
	if (curParent != &parent) {
		if (curParent) {
			for (auto& e: entries) {
				unparentEntry(e);
			}
		}

		curParent = &parent;
		for (auto& e: entries) {
			reparentEntry(e);
		}
	}
}

void UISizer::reparentEntry(UISizerEntry& entry)
{
	if (curParent != nullptr) {
		auto widget = std::dynamic_pointer_cast<UIWidget>(entry.getPointer());
		if (widget) {
			curParent->addChild(widget);
		} else {
			auto sizer = std::dynamic_pointer_cast<UISizer>(entry.getPointer());
			if (sizer) {
				sizer->reparent(*curParent);
			}
		}
	}
}

void UISizer::unparentEntry(UISizerEntry& entry)
{
	if (curParent != nullptr) {
		auto widget = std::dynamic_pointer_cast<UIWidget>(entry.getPointer());
		if (widget) {
			curParent->removeChild(*widget);
		}
	}
}

UISizerType UISizer::getType() const
{
	return type;
}

size_t UISizer::size() const
{
	return entries.size();
}

const UISizerEntry& UISizer::operator[](size_t n) const
{
	return entries[n];
}

UISizerEntry& UISizer::operator[](size_t n)
{
	return entries[n];
}

UISizerEntry* UISizer::tryGetEntry(IUIElement* element)
{
	if (const auto idx = getEntryIdx(element)) {
		return &entries[*idx];
	}
	return nullptr;
}

std::optional<size_t> UISizer::getEntryIdx(IUIElement* element) const
{
	for (size_t i = 0; i < entries.size(); ++i) {
		if (entries[i].getPointer().get() == element) {
			return i;
		}
	}
	return std::nullopt;
}

UISizer* UISizer::findSizerFor(IUIElement* element)
{
	for (const auto& entry: entries) {
		if (entry.getPointer().get() == element) {
			return this;
		}
	}
	for (const auto& entry : entries) {
		if (auto* sizer = dynamic_cast<UISizer*>(entry.getPointer().get())) {
			auto result = sizer->findSizerFor(element);
			if (result != nullptr) {
				return result;
			}
		}
	}

	return nullptr;
}

void UISizer::updateEnabled() const
{
	for (auto& e: entries) {
		e.updateEnabled();
	}
}

void UISizer::swapItems(int idxA, int idxB)
{
	std::swap(entries[idxA], entries[idxB]);
}

void UISizer::clear()
{
	for (auto& e: entries) {
		auto widget = std::dynamic_pointer_cast<UIWidget>(e.getPointer());
		if (widget) {
			widget->destroy();
		} else {
			auto sizer = std::dynamic_pointer_cast<UISizer>(e.getPointer());
			if (sizer) {
				sizer->clear();
			}
		}
	}
	entries.clear();
}

bool UISizer::isActive() const
{
	for (auto& e: entries) {
		if (e.isEnabled()) {
			return true;
		}
	}
	return false;
}

void UISizer::setColumns(int nCols)
{
	if (gridProportions) {
		gridProportions->nColumns = nCols;
		gridProportions->columnProportions.resize(gridProportions->nColumns, 0);
	}
}

void UISizer::setColumnProportions(const Vector<float>& values)
{
	if (gridProportions) {
		gridProportions->columnProportions = values;
		gridProportions->columnProportions.resize(gridProportions->nColumns, 0);
	}
}

void UISizer::setEvenColumns()
{
	if (gridProportions) {
		gridProportions->columnProportions.resize(gridProportions->nColumns);
		for (auto& c: gridProportions->columnProportions) {
			c = 1.0f;
		}
	}
}


void UISizer::setRowProportions(const Vector<float>& values)
{
	if (gridProportions) {
		gridProportions->rowProportions = values;
	}
}

Vector2f UISizer::computeMinimumSizeBox(bool includeProportional) const
{
	float totalProportion = 0;

	for (auto& e: entries) {
		if (e.isEnabled()) {
			totalProportion += e.getProportion();
		}
	}

	const size_t mainAxis = type == UISizerType::Vertical ? 1 : 0;
	const size_t otherAxis = 1 - mainAxis;
	
	float main = 0;
	float biggestProportional = 0;
	float other = 0;
	
	bool first = true;
	for (auto& e: entries) {
		if (!e.isEnabled()) {
			continue;
		}

		Vector2f sz = e.getMinimumSize();
		auto border = e.getBorder();
		if (!first) {
			border[mainAxis] += gap;
		}
		first = false;
		
		other = std::max(other, sz[otherAxis] + border[otherAxis] + border[otherAxis + 2]);

		float p = e.getProportion();
		if (p > 0.0001f) {
			float s = std::floor(sz[mainAxis] / p);
			biggestProportional = std::max(biggestProportional, s);
		} else {
			main += sz[mainAxis];
		}

		main += border[mainAxis] + border[mainAxis + 2];
	}
	if (includeProportional) {
		main += biggestProportional * totalProportion;
	}

	Vector2f result;
	result[mainAxis] = std::max(0.0f, main);
	result[otherAxis] = std::max(0.0f, other);

	return result;
}


void UISizer::setRectBox(Rect4f rect, IUIElementListener* listener)
{
	Vector2f pos = rect.getTopLeft();

	float totalProportion = 0;
	for (auto& e: entries) {
		if (e.isEnabled()) {
			totalProportion += e.getProportion();
		}
	}

	const int mainAxis = type == UISizerType::Horizontal ? 0 : 1;
	const int otherAxis = 1 - mainAxis;

	const Vector2f sizerMinSize = computeMinimumSizeBox(false);
	float spare = snapNearInteger(std::max(0.0f, (rect.getSize() - sizerMinSize)[mainAxis]));
	
	bool first = true;
	for (auto& e: entries) {
		if (!e.isEnabled()) {
			continue;
		}

		float p = e.getProportion();
		const auto border = e.getBorder();
		Vector2f gapOffset;
		if (!first) {
			gapOffset[mainAxis] += gap;
		}
		first = false;

		Vector2f minSize = e.getMinimumSize().floor();
		Vector2f cellSize = minSize;
		if (p > 0.0001f) {
			float propSize = std::floor(spare * p / totalProportion);
			spare -= propSize;
			totalProportion -= p;
			cellSize[mainAxis] = propSize;
		}
		cellSize[otherAxis] = snapNearInteger(rect.getSize()[otherAxis] - border[otherAxis] - border[otherAxis + 2]);

		Vector2f curPos = pos + border.xy() + gapOffset;
		const auto rect = Rect4f(curPos, curPos + cellSize);
		const auto origRect = Rect4f(rect.getTopLeft() - border.xy(), rect.getBottomRight() + border.zw());
		e.placeInside(rect, origRect, minSize, listener, *this);

		pos[mainAxis] += cellSize[mainAxis] + border[mainAxis] + border[mainAxis + 2] + gapOffset[mainAxis];
	}
}

Vector2f UISizer::computeMinimumSizeFree() const
{
	return Vector2f(); // Free sizer doesn't have a minimum size

	/*
	Rect4f rect = Rect4f(0, 0, 1, 1); // Always include origin

	for (const auto& e : entries) {
		if (!e.isEnabled()) {
			continue;
		}

		const auto size = e.getMinimumSize() + e.getBorder().zw();
		const auto position = e.getBorder().xy();
		auto entryRect = Rect4f(position.x, position.y, size.x, size.y);
		rect = rect.merge(entryRect);
	}

	return rect.getSize();
	*/
}

void UISizer::setRectFree(Rect4f origRect, IUIElementListener* listener)
{
	for (auto& e : entries) {
		if (!e.isEnabled()) {
			continue;
		}
		
		const auto minSize = e.getMinimumSize();
		e.placeInside(origRect.getTopLeft() + e.getBorder().xy(), origRect.getBottomRight() - e.getBorder().zw(), origRect, minSize, listener, *this);
	}
}

void UISizer::computeGridSizes(Vector<float>& colSize, Vector<float>& rowSize) const
{
	HalleyAssertDev(gridProportions);
	auto nColumns = std::max(gridProportions->nColumns, 1);

	int nRows = std::max(1, int((entries.size() + nColumns - 1) / nColumns));

	colSize.resize(nColumns, 0.0f);
	rowSize.resize(nRows, 0.0f);
	
	// Update the minimum requirement for each cell
	{
		int i = 0;
		for (auto& e: entries) {
			int x = i % nColumns;
			int y = i / nColumns;
			++i;

			if (!e.isEnabled()) {
				continue;
			}

			Vector2f sz = e.getMinimumSize();
			auto border = e.getBorder();
			colSize[x] = std::max(colSize[x], sz.x + border.x + border.z);
			rowSize[y] = std::max(rowSize[y], sz.y + border.y + border.w);
		}
	}

	// From here on: ensure that columns respect the proportion between them
	Vector2f minMult;

	// First pass: gather data
	for (int i = 0; i < int(colSize.size()); ++i) {
		float p = getColumnProportion(i);
		if (p > 0) {
			minMult.x = std::max(minMult.x, colSize[i] / p);
		}
	}
	for (int i = 0; i < int(rowSize.size()); ++i) {
		float p = getRowProportion(i);
		if (p > 0) {
			minMult.y = std::max(minMult.y, rowSize[i] / p);
		}
	}

	// Second pass: apply
	for (int i = 0; i < int(colSize.size()); ++i) {
		float p = getColumnProportion(i);
		if (p > 0) {
			colSize[i] = std::max(colSize[i], p * minMult.x);
		}
	}
	for (int i = 0; i < int(rowSize.size()); ++i) {
		float p = getRowProportion(i);
		if (p > 0) {
			rowSize[i] = std::max(rowSize[i], p * minMult.y);
		}
	}
}

Vector2f UISizer::computeMinimumSizeGrid() const
{
	Vector<float> colSize;
	Vector<float> rowSize;
	computeGridSizes(colSize, rowSize);

	Vector2f result((colSize.size() - 1) * gap, (rowSize.size() - 1) * gap);
	for (auto c: colSize) {
		result.x += c;
	}
	for (auto c: rowSize) {
		result.y += c;
	}
	return result;
}

void UISizer::setRectGrid(Rect4f rect, IUIElementListener* listener)
{
	HalleyAssertDev(gridProportions);
	auto nColumns = std::max(gridProportions->nColumns, 1);
	auto& columnProportions = gridProportions->columnProportions;
	auto& rowProportions = gridProportions->rowProportions;

	int nRows = int((entries.size() + nColumns - 1) / nColumns);
	
	Vector2f startPos = rect.getTopLeft();

	Vector<float> cols(nColumns);
	Vector<float> rows(nRows);
	Vector<float> colSize;
	Vector<float> rowSize;
	computeGridSizes(colSize, rowSize);

	// Add up min width
	float minWidth = (colSize.size() - 1) * gap;
	float minHeight = (rowSize.size() - 1) * gap;
	for (auto c: colSize) {
		minWidth += c;
	}
	for (auto r: rowSize) {
		minHeight += r;
	}
	float spareWidth = std::max(0.0f, rect.getWidth() - minWidth);
	float spareHeight = std::max(0.0f, rect.getHeight() - minHeight);

	// Respect proportion
	float totalColProportion = 0;
	for (auto& p: columnProportions) {
		totalColProportion += p;
	}
	if (totalColProportion > 0) {
		// Distribute spare
		for (int i = 0; i < nColumns; ++i) {
			colSize[i] += spareWidth * getColumnProportion(i) / totalColProportion;
		}
	}
	float totalRowProportion = 0;
	for (auto& p: rowProportions) {
		totalRowProportion += p;
	}
	if (totalRowProportion > 0) {
		// Distribute spare
		for (int i = 0; i < nRows; ++i) {
			rowSize[i] += spareHeight * getRowProportion(i) / totalRowProportion;
		}
	}

	{
		float x = 0;
		for (int i = 0; i < nColumns; ++i) {
			cols[i] = x;
			x += colSize[i] + gap;
		}
		float y = 0;
		for (int i = 0; i < nRows; ++i) {
			rows[i] = y;
			y += rowSize[i] + gap;
		}
	}

	int i = 0;
	for (auto& e: entries) {
		int x = i % nColumns;
		int y = i / nColumns;
		++i;

		if (!e.isEnabled()) {
			continue;
		}

		Vector2f cellSize(colSize[x], rowSize[y]);
		Vector2f sz = e.getMinimumSize();
		auto border = e.getBorder();
		Vector2f curPos = Vector2f(cols[x], rows[y]) + startPos + Vector2f(border.x, border.y);
		e.placeInside(Rect4f(curPos, curPos + cellSize), Rect4f(startPos, startPos + cellSize), sz, listener, *this);
	}
}

float UISizer::getColumnProportion(int col) const
{
	HalleyAssertDev(gridProportions);
	auto& columnProportions = gridProportions->columnProportions;

	if (col >= 0 && col < int(columnProportions.size())) {
		return columnProportions[col];
	}
	return 0.0f;
}

float UISizer::getRowProportion(int row) const
{
	HalleyAssertDev(gridProportions);
	auto& rowProportions = gridProportions->rowProportions;

	if (row >= 0 && row < int(rowProportions.size())) {
		return rowProportions[row];
	}
	return 0.0f;
}

Vector2f UISizer::computeMinimumSizeFlow(Vector2f sizeHint) const
{
	Vector2f curPos;
	Vector2f maxBounds;
	int itemsThisRow = 0;

	for (auto& e : entries) {
		if (!e.isEnabled()) {
			continue;
		}

		const auto minSize = e.getMinimumSize();
		const auto border = e.getBorder();
		const auto fullSize = minSize + border.xy() + border.zw();

		if (itemsThisRow > 0 && curPos.x + fullSize.x >= sizeHint.x) {
			// Doesn't fit this row, move to next (first item will always have to fit)
			curPos = Vector2f(0, maxBounds.y + gap);
			itemsThisRow = 0;
		}

		++itemsThisRow;
		maxBounds = Vector2f::max(maxBounds, curPos + fullSize);
		curPos.x += fullSize.x + gap;
	}
	return maxBounds;
}

void UISizer::setRectFlow(Rect4f origRect, IUIElementListener* listener)
{
	Vector2f curPos = origRect.getTopLeft();
	float nextRowY = origRect.getTop();
	int itemsThisRow = 0;

	for (auto& e : entries) {
		if (!e.isEnabled()) {
			continue;
		}

		const auto minSize = e.getMinimumSize();
		const auto border = e.getBorder();
		const auto fullSize = minSize + border.xy() + border.zw();

		if (itemsThisRow > 0 && curPos.x + fullSize.x >= origRect.getRight()) {
			// Doesn't fit this row, move to next (first item will always have to fit)
			curPos = Vector2f(origRect.getLeft(), nextRowY);
			itemsThisRow = 0;
		}

		e.placeInside(curPos + border.xy() + Rect4f(Vector2f(), minSize), origRect, minSize, listener, *this);

		++itemsThisRow;
		nextRowY = std::max(nextRowY, curPos.y + fullSize.y + gap);
		curPos.x += fullSize.x + gap;
	}
}

void UISizer::sortChildrenBySizerOrder()
{
	auto& children = curParent->getChildren();
	if (children.size() == entries.size()) {
		for (size_t i = 0; i < children.size(); ++i) {
			children[i] = std::dynamic_pointer_cast<UIWidget>(entries[i].getPointer());
		}
	}
}
