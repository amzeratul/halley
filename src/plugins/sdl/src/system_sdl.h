#pragma once

#include "halley/api/halley_api_internal.h"
#include <SDL.h>
#include <memory>

namespace Halley
{
	class SDLWindow;
	class Window;

	class SystemSDL final : public SystemAPIInternal
	{
	public:
		explicit SystemSDL(std::optional<String> saveCryptKey);

		std::shared_ptr<SDLWindow> getWindow(int index) const;
		const Vector<std::shared_ptr<SDLWindow>>& getWindows() const;
		std::shared_ptr<IClipboard> getClipboard() const override;

		void onGameOverlayActivated(bool active) override;
		bool isGameOverlayActivated() const;

	protected:
		void init() override;
		void deInit() override;

		void onResume() override;
		void onSuspend() override;

		Path getAssetsPath(const Path& gamePath) const override;
		Path getUnpackedAssetsPath(const Path& gamePath) const override;

		bool generateEvents(VideoAPI* video, InputAPI* input) override;

		std::unique_ptr<ResourceDataReader> getDataReader(String path, int64_t start, int64_t end) override;

		std::shared_ptr<Window> createWindow(const WindowDefinition& window) override;
		void destroyWindow(std::shared_ptr<Window> window) override;

		Vector2i getScreenSize(int n) const override;
		int getNumDisplays() const override;
		Rect4i getDisplayRect(int screen) const override;
		Vector2i getCenteredWindow(Vector2i size, int screen) const;
		void setEnableScreensaver(bool enabled) const override;

		std::unique_ptr<GLContext> createGLContext() override;

		void showCursor(bool show) override;

		Path getStorageContainerPath(SaveDataType type, const String& containerName) const override;
		std::shared_ptr<ISaveData> getStorageContainer(SaveDataType type, const String& containerName) override;
		std::shared_ptr<ISaveData> getStorageContainerAt(SaveDataType type, const Path& storagePath, const String& containerName = "") override;

		void setEnvironment(Environment* env) override;

		bool mustOwnMainLoop() const override;
		void setGameLoopHandler(std::unique_ptr<ISystemMainLoopHandler> handler) override;
		bool canExit() override;

		void setThreadName(const String& name) override;
		void setThreadPriority(ThreadPriority priority) override;

		void registerGlobalHotkey(KeyCode key, KeyMods keyMods, std::function<void()> callback) override;

		MemoryUsage getMemoryUsage() override;

		String getDeviceName() const override;
	
	private:
		void processVideoEvent(VideoAPI* video, const SDL_Event& event);
		void processSystemEvent(const SDL_Event& event);

		void printDebugInfo() const;

		void initVideo() const;
		void deInitVideo();
		
		Vector<std::shared_ptr<SDLWindow>> windows;
		mutable bool videoInit = false;
		bool gameOverlayActivated = false;
		std::map<SaveDataType, Path> saveDir;
		std::shared_ptr<IClipboard> clipboard;
		std::optional<String> saveCryptKey;
		Vector<std::function<void()>> globalHotkeyCallbacks;
		std::unique_ptr<ISystemMainLoopHandler> mainLoopHandler;
		ComputerData computerData;
	};
}
