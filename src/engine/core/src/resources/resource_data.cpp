#include <fstream>
#include "halley/resources/resource_data.h"
#include "halley/resources/metadata.h"
#include "halley/support/exception.h"
#include <halley/concurrency/concurrent.h>
#include "halley/bytes/compression.h"
#include "halley/api/halley_api.h"
#include "halley/support/profiler.h"

using namespace Halley;

Bytes ResourceDataReader::readAll(std::optional<size_t> startPos)
{
	size_t from = startPos ? *startPos : tell();
	Bytes result(size() - from);
	readAt(gsl::as_writable_bytes(gsl::span<Byte>(result)), from);
	return result;
}

ResourceDataReaderFileSystem::ResourceDataReaderFileSystem(Path path)
{
	FILE* f;
#ifdef WIN32
	_wfopen_s(&f, path.getNativeString().getUTF16().c_str(), L"rb");
#else
	f = fopen(path.getNativeString().c_str(), "rb");
#endif

	if (f) {
		fseek(f, 0, SEEK_END);
		fileSize = ftell(f);
		fseek(f, 0, SEEK_SET);
		fp = f;
	} else {
		fileSize = 0;
	}
}

ResourceDataReaderFileSystem::~ResourceDataReaderFileSystem()
{
	if (fp) {
		FILE* f = static_cast<FILE*>(fp);
		fclose(f);
		fp = nullptr;
	}
}

size_t ResourceDataReaderFileSystem::size() const
{
	return fileSize;
}

int ResourceDataReaderFileSystem::read(gsl::span<std::byte> dst)
{
	if (fp) {
		FILE* f = static_cast<FILE*>(fp);
		return static_cast<int>(fread(dst.data(), 1, dst.size(), f));
	} else {
		return 0;
	}
}

int ResourceDataReaderFileSystem::readAt(gsl::span<std::byte> dst, size_t pos)
{
	if (fp) {
		FILE* f = static_cast<FILE*>(fp);
		fseek(f, static_cast<long>(pos), SEEK_SET);
		return static_cast<int>(fread(dst.data(), 1, dst.size(), f));
	} else {
		return 0;
	}
}

void ResourceDataReaderFileSystem::seek(int64_t pos, int whence)
{
	if (fp) {
		FILE* f = static_cast<FILE*>(fp);
		fseek(f, static_cast<long>(pos), SEEK_SET);
	}
}

size_t ResourceDataReaderFileSystem::tell() const
{
	if (fp) {
		FILE* f = static_cast<FILE*>(fp);
		return ftell(f);
	} else {
		return 0;
	}
}

void ResourceDataReaderFileSystem::close()
{
	if (fp) {
		FILE* f = static_cast<FILE*>(fp);
		fclose(f);
	}
}


ResourceData::ResourceData(String p)
	: path(p)
{
}

ResourceDataStatic::ResourceDataStatic(String path)
	: ResourceData(path)
	, loaded(false)
{
}

ResourceDataStatic::ResourceDataStatic(gsl::span<const std::byte> bytes, String path, bool owning)
	: ResourceData(path)
	, loaded(false)
{
	set(bytes.data(), bytes.size(), owning);
}

ResourceDataStatic::ResourceDataStatic(const void* _data, size_t _size, String path, bool owning)
	: ResourceData(path)
	, loaded(false)
{
	set(_data, _size, owning);
}

static void deleter(const char* data)
{
	delete[] data;
}

static void noOpDeleter(const char*)
{
}

void ResourceDataStatic::set(const void* _data, size_t _size, bool owning)
{
	data = std::shared_ptr<const char>(static_cast<const char*>(_data), owning ? deleter : noOpDeleter);
	size = _size;
	loaded = true;
}

const void* ResourceDataStatic::getData() const
{
	if (!loaded) throw Exception("Resource data not yet loaded", HalleyExceptions::Resources);
	return data.get();
}

gsl::span<const std::byte> ResourceDataStatic::getSpan() const
{
	return gsl::span<const std::byte>(reinterpret_cast<const std::byte*>(getData()), getSize());
}

size_t ResourceDataStatic::getSize() const
{
	if (!loaded) throw Exception("Resource data not yet loaded", HalleyExceptions::Resources);
	return size;
}

bool ResourceDataStatic::isLoaded() const
{
	return loaded;
}

String ResourceDataStatic::getString() const
{
	return String(static_cast<const char*>(getData()), getSize());
}

void ResourceDataStatic::inflate()
{
	data = Compression::decompressToSharedPtr(getSpan(), size);
}

void ResourceDataStatic::lz4Decompress()
{
	data = Compression::lz4DecompressFileToSharedPtr(getSpan(), {}, size);
}

std::unique_ptr<ResourceDataStatic> ResourceDataStatic::loadFromFileSystem(Path path)
{
	std::ifstream fp(path.string(), std::ios::binary | std::ios::in);
	if (!fp) {
		return {};
	}

	fp.seekg(0, std::ios::end);
	const size_t size = size_t(fp.tellg());
	fp.seekg(0, std::ios::beg);
	char* buffer = new char[size]; // ResourceDataStatic will own this
	try {
		fp.read(buffer, size);
		fp.close();
		return std::make_unique<ResourceDataStatic>(buffer, size, path.string());
	} catch (...) {
		delete[] buffer; // ...unless it fails, so delete it before re-throwing error
		throw;
	}
}

void ResourceDataStatic::writeToFileSystem(String filePath) const
{
	std::ofstream fp(filePath, std::ios::binary | std::ios::out);
	fp.write(data.get(), size);
	fp.close();
}

ResourceDataStream::ResourceDataStream(String path, ResourceDataMakeReader makeReader)
	: ResourceData(path)
	, make(makeReader)
{
}

ResourceLoader::ResourceLoader(ResourceLoader&& loader) noexcept
	: locator(loader.locator)
	, resources(loader.resources)
	, name(std::move(loader.name))
	, priority(loader.priority)
	, api(loader.api)
{
}

ResourceLoader::~ResourceLoader()
{
}

ResourceLoader::ResourceLoader(IResourceLocator& locator, const String& name, AssetType type, ResourceLoadPriority priority, const HalleyAPI* api, Resources& resources)
	: locator(locator)
	, resources(resources)
	, name(name)
	, type(type)
	, priority(priority)
	, api(api)
{
	metadata = locator.getMetaData(name, type);
}

std::unique_ptr<ResourceDataStatic> ResourceLoader::getStatic(bool throwOnFail)
{
	auto result = locator.getStatic(name, type, throwOnFail);
	if (result) {
		try {
			if (metadata && metadata->getString("asset_compression", "") == "lz4") {
				result->lz4Decompress();
			} else if (metadata && metadata->getString("asset_compression", "") == "deflate") {
				result->inflate();
			}
		} catch (Exception &e) {
			if (throwOnFail) {
				throw Exception("Failed to load resource \"" + getName() + "\" due to decompression exception: " + e.what(), HalleyExceptions::Resources);
			} else {
				return nullptr;
			}
		}
		loaded = true;
	}
	return result;
}

std::unique_ptr<ResourceDataStream> ResourceLoader::getStream(bool throwOnFail)
{
	auto result = locator.getStream(name, type, throwOnFail);
	if (result) {
		loaded = true;
	}
	return result;
}

Future<std::unique_ptr<ResourceDataStatic>> ResourceLoader::getAsync(bool throwOnFail) const
{
	return Concurrent::execute(getLoaderFunction(throwOnFail));
}

ResourceLoader::LoaderFunc ResourceLoader::getLoaderFunction(bool throwOnFail) const
{
	return [meta = getMeta(), locator = &locator, name = name, type = type, throwOnFail] () -> std::unique_ptr<ResourceDataStatic>
	{
		std::unique_ptr<ResourceDataStatic> result;
		{
			ProfilerEvent event(ProfilerEventType::DiskIO);
			result = locator->getStatic(name, type, throwOnFail);
		}

		if (meta.getString("asset_compression", "") == "lz4") {
			result->lz4Decompress();
		} else if (meta.getString("asset_compression", "") == "deflate") {
			result->inflate();
		}
		return result;
	};
}

Resources& ResourceLoader::getResources() const
{
	return resources;
}
