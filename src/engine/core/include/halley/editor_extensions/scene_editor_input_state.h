#pragma once

#include <halley/maths/vector2.h>
#include <halley/maths/rect.h>

#include "halley/ui/widgets/ui_list.h"
#include "halley/entity/entity_data.h"

namespace Halley {
   	struct SceneEditorInputState {
		// Filled on editor side
		bool leftClickPressed = false;
		bool leftClickReleased = false;
		bool leftClickHeld = false;
		bool middleClickPressed = false;
   		bool middleClickReleased = false;
		bool middleClickHeld = false;
		bool rightClickPressed = false;
   		bool rightClickReleased = false;
		bool rightClickHeld = false;
		bool shiftHeld = false;
		bool ctrlHeld = false;
   		bool altHeld = false;
		bool spaceHeld = false;
		std::optional<Vector2f> rawMousePos;
		Rect4f viewRect;

		// Filled on SceneEditor side
        std::optional<Vector2f> mousePos;
		std::optional<Rect4f> selectionBox;
		bool deselect = false;

   		void clear();
    };

	struct SceneEditorOutputState {
		struct FieldChange {
			String componentName;
			String fieldName;
			UUIDv4 entityId;
			EntityData oldData;
			EntityData* newData = nullptr;
		};
		
		Vector<FieldChange> fieldsChanged;
		std::optional<Vector<UUIDv4>> newSelection;
		UIList::SelectionMode selectionMode = UIList::SelectionMode::Normal;
		std::optional<UUIDv4> mouseOver;
		bool blockRightClick = false;

		void clear()
		{
			fieldsChanged.clear();
			newSelection.reset();
			selectionMode = UIList::SelectionMode::Normal;
			mouseOver.reset();
			blockRightClick = false;
		}
	};
}
