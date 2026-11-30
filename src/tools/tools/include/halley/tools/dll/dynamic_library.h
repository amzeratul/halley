#pragma once

#include <filesystem>
#include <set>

#include "halley/maths/range.h"

using LibHandleType = void*;

namespace Halley
{
	class IDynamicLibraryListener {
	public:
		virtual ~IDynamicLibraryListener() = default;
		virtual void onUnloadDLL() = 0;
		virtual void onLoadDLL() = 0;
	};
	
	class DynamicLibrary
	{
	public:
		DynamicLibrary(std::string originalPath, bool includeDebugSymbols);
		~DynamicLibrary();

		bool load(bool withAnotherName);
		void unload();

		void* getFunction(std::string name) const;
		void* getBaseAddress() const;
		size_t getImageSize() const;

		bool isLoaded() const;
		bool hasChanged() const;

		void reloadIfChanged(bool forceReload = false);
		void notifyReload();
		void notifyUnload();
		void addReloadListener(IDynamicLibraryListener& listener);
		void removeReloadListener(IDynamicLibraryListener& listener);

		void clearTempDirectory();

	private:
		std::string libName;
		std::string libOrigPath;
		std::string libPath;
		std::string debugSymbolsOrigPath;
		std::string debugSymbolsPath;

		LibHandleType handle = nullptr;

		std::filesystem::file_time_type libLastWrite;
		std::filesystem::file_time_type debugLastWrite;

		bool hasTempPath = false;
		bool hasDebugSymbols = false;
		bool loaded = false;
		bool waitingReload = false;
		bool includeDebugSymbols = false;

		mutable Vector<std::string> toDelete;

		std::set<IDynamicLibraryListener*> reloadListeners;

		void flushLoaded() const;
		std::string getTempPath() const;
	};

	constexpr inline std::string_view getDLLExtension()
	{
	#if defined (_WIN32)
		return ".dll";
	#elif defined(__APPLE__)
		return ".dylib";
	#else
		return ".so";
	#endif	
	}

	constexpr inline std::string_view getExecutableExtension()
	{
	#if defined (_WIN32)
		return ".exe";
	#else
		return "";
	#endif	
	}

}
