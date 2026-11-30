/*****************************************************************\
           __
          / /
		 / /                     __  __
		/ /______    _______    / / / / ________   __       __
	   / ______  \  /_____  \  / / / / / _____  | / /      / /
	  / /      | / _______| / / / / / / /____/ / / /      / /
	 / /      / / / _____  / / / / / / _______/ / /      / /
	/ /      / / / /____/ / / / / / / |______  / |______/ /
   /_/      /_/ |________/ / / / /  \_______/  \_______  /
                          /_/ /_/                     / /
			                                         / /
		       High Level Game Framework            /_/

  ---------------------------------------------------------------

  Copyright (c) 2007-2011 - Rodrigo Braz Monteiro.
  This file is subject to the terms of halley_license.txt.

\*****************************************************************/

#undef NOGDI

#include "halley/file_formats/image.h"
#include "halley/text/string_converter.h"
#include "halley/support/logger.h"
#if defined(_WIN32) && !defined(WITH_GDK)
#include "halley/support/exception.h"

#pragma warning(disable: 6387)
#include "os_win32.h"

#define WIN32_LEAN_AND_MEAN
#include <thread>
#include <chrono>
#include <iostream>
#include <winuser.h>
#include <Lmcons.h>
#include <Shlobj.h>
#include <fcntl.h>
#include <io.h>
#include <comutil.h>
#include <objbase.h>
#include <atlbase.h>
#include <fstream>
#include <Windows.h>
#include <shellapi.h>
#include <psapi.h>

#pragma comment(lib, "wbemuuid.lib")
//#pragma comment(lib, "comsupp.lib")
#pragma comment(lib, "comsuppw.lib")


using namespace Halley;

OSWin32::OSWin32()
	: pLoc(nullptr)
{
	// From http://msdn.microsoft.com/en-us/library/aa389762(v=VS.85).aspx
	// "Creating a WMI Application Using C++"

	try {
		// Initialize COM
		HRESULT hr;
		hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
		if (FAILED(hr)) throw Exception("Unable to initialize COM.", HalleyExceptions::OS);
		hr = CoInitializeSecurity(nullptr, -1, nullptr, nullptr, RPC_C_AUTHN_LEVEL_DEFAULT, RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE, nullptr);
		if (FAILED(hr)) throw Exception("Unable to initialize COM security.", HalleyExceptions::OS);

		// Initialize WMI
		hr = CoCreateInstance(CLSID_WbemAdministrativeLocator, nullptr, CLSCTX_INPROC_SERVER, IID_IWbemLocator, reinterpret_cast<void**>(&pLoc));
		if (FAILED(hr)) throw Exception("Unable to obtain locator", HalleyExceptions::OS);
	} catch (std::exception& e) {
		std::cout << "Exception initializing COM/WMI: " << e.what() << std::endl;
		pLoc = nullptr;
	} catch (...) {
		std::cout << "Unknown exception initializing COM/WMI.";
		pLoc = nullptr;
	}

	// Load icon
	HINSTANCE handle = ::GetModuleHandle(nullptr);
	icon = ::LoadIcon(handle, "IDI_MAIN_ICON");
}

OSWin32::~OSWin32()
{
	for (const auto& [k, v]: pSvcs) {
		v->Release();
	}
	pSvcs.clear();
	if (pLoc) {
		pLoc->Release();
		CoUninitialize();
	}
}

static String getCOMError(int hr)
{
	IErrorInfo* info;
	HRESULT hr2 = GetErrorInfo(0, &info);
	if (FAILED(hr2)) return "Failed getting COM error.";
	BSTR str;
	info->GetDescription(&str);
	_bstr_t tmp(str);
	return "\"" + String(LPCSTR(tmp)) + "\", code 0x"+ toString(hr, 16);
}

String OSWin32::runWMIQuery(std::string_view query, const String& parameter, std::string_view queryNamespace) const
{
	return runWMIQuery(query, gsl::span<const String>(&parameter, 1), queryNamespace).at(0);
}

Vector<String> OSWin32::runWMIQuery(std::string_view query, gsl::span<const String> parameters, std::string_view queryNamespace) const
{
	Vector<String> results;
	results.resize(parameters.size());

	// See:
	// http://www.codeproject.com/KB/system/UsingWMI.aspx
	// http://www.codeproject.com/KB/system/Using_WMI_in_Visual_C__.aspx

	auto pSvc = getIWbemService(queryNamespace);
	if (pSvc) {
		try {
			HRESULT hr;
			CComPtr<IEnumWbemClassObject> enumerator;
			BSTR lang = CComBSTR(L"WQL");
			BSTR q = CComBSTR(query.data());
			hr = pSvc->ExecQuery(lang, q, WBEM_FLAG_FORWARD_ONLY, nullptr, &enumerator);
			if (FAILED(hr)) {
				throw Exception("Error running WMI query: " + getCOMError(hr), HalleyExceptions::OS);
			}

			ULONG retcnt;
			CComPtr<IWbemClassObject> result;
			hr = enumerator->Next(WBEM_INFINITE, 1L, &result, &retcnt);
			if (retcnt == 0) {
				return results;
			}
			if (FAILED(hr)) {
				throw Exception("Error obtaining WMI enumeration", HalleyExceptions::OS);
			}

			for (size_t i = 0; i < parameters.size(); ++i) {
				_variant_t var_val;
				hr = result->Get(parameters[i].getUTF16().c_str(), 0, &var_val, nullptr, nullptr);

				if (FAILED(hr)) {
					throw Exception("Error retrieving name from WMI query result", HalleyExceptions::OS);
				}
				if (var_val.vt != VT_NULL) {
					results[i] = String(static_cast<const char*>(_bstr_t(var_val)));
					results[i].trimBoth();
				}
			}
		} catch (std::exception& e) {
			std::cout << "Exception running WMI query: " << e.what() << std::endl;
		} catch (...) {
			std::cout << "Unknown exception running WMI query." << std::endl;
		}
	}
	return results;
}

IWbemServices* OSWin32::getIWbemService(std::string_view queryNamespace) const
{
	if (const auto iter = pSvcs.find(queryNamespace); iter != pSvcs.end()) {
		return iter->second;
	}

	IWbemServices* pSvc = nullptr;

	auto hr = pLoc->ConnectServer(BSTR(String(queryNamespace).getUTF16().c_str()), nullptr, nullptr, nullptr, WBEM_FLAG_CONNECT_USE_MAX_WAIT, nullptr, nullptr, &pSvc);
	if (FAILED(hr)) {
		throw Exception("Unable to connect to WMI service", HalleyExceptions::OS);
	}

	// Set security on WMI connection
	hr = CoSetProxyBlanket(pSvc, RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, nullptr, RPC_C_AUTHN_LEVEL_CALL, RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE);
	if (FAILED(hr)) {
		throw Exception("Unable to set WMI security", HalleyExceptions::OS);
	}

	return pSvc;
}


void OSWin32::loadWindowIcon(HWND hwnd)
{
	if (icon != nullptr) {
		::SetClassLongPtr(hwnd, GCLP_HICON, reinterpret_cast<LONG_PTR>(icon));
		::SendMessage(hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(icon));
	}
}

void OSWin32::onWindowCreated(void* window)
{
	loadWindowIcon(reinterpret_cast<HWND>(window));
}

struct MonitorInfo {
	Vector<Rect4i> rects;
};

BOOL CALLBACK onMonitorInfo(HMONITOR /*hMonitor*/, HDC /*hdcMonitor*/, LPRECT lprcMonitor, LPARAM dwData)
{
	MonitorInfo* info = reinterpret_cast<MonitorInfo*>(dwData);
	info->rects.push_back(Rect4i(lprcMonitor->left, lprcMonitor->top, lprcMonitor->right - lprcMonitor->left, lprcMonitor->bottom - lprcMonitor->top - 64));
	return true;
}

void OSWin32::createLogConsole(String winTitle, std::optional<size_t> monitor, Vector2f align)
{
	AllocConsole();
	SetConsoleTitle(winTitle.c_str());
	SetConsoleOutputCP(65001);

	// Icon
	HWND console = GetConsoleWindow();
	loadWindowIcon(console);

	// Position console
	MonitorInfo info;
	EnumDisplayMonitors(nullptr, nullptr, onMonitorInfo, LPARAM(&info));
	if (!info.rects.empty()) {
		const size_t n = std::min(monitor.value_or(0), info.rects.size() - 1);
		const auto curMonitor = info.rects[n];
		
		RECT curRect;
		GetWindowRect(console, &curRect);
        const auto limitWidth = std::min(curMonitor.getWidth(), curMonitor.getHeight() * 16 / 9) / 2;
		const auto limitHeight = (curMonitor.getHeight() - 64) / (1 + int(2.001f * std::abs(align.y - 0.5f)));
		const auto targetSize = Vector2i(limitWidth, limitHeight);
		const auto pos = Vector2i(Vector2f(curMonitor.getSize() - targetSize) * align) + curMonitor.getTopLeft();
		
		SetWindowPos(console, HWND_TOP, pos.x, pos.y, targetSize.x, targetSize.y, 0);
	}
}

void OSWin32::setConsoleRect(Rect4i rect)
{
	HWND console = GetConsoleWindow();
	SetWindowPos(console, HWND_TOP, rect.getLeft(), rect.getTop(), rect.getWidth(), rect.getHeight(), 0);
}

Rect4i OSWin32::getConsoleRect()
{
	HWND console = GetConsoleWindow();
	RECT curRect;
	GetWindowRect(console, &curRect);
	return Rect4i(curRect.left, curRect.top, curRect.right - curRect.left, curRect.bottom - curRect.top);
}

void OSWin32::initializeConsole()
{
	// From http://stackoverflow.com/a/25927081/546712
	// Redirect the CRT standard input, output, and error handles to the console
#pragma warning(push)
#pragma warning(disable: 4996)
	freopen("CONIN$", "r", stdin);
	freopen("CONOUT$", "w", stdout);
	freopen("CONOUT$", "w", stderr);
#pragma warning(pop)

	//Clear the error state for each of the C++ standard stream objects. We need to do this, as
	//attempts to access the standard streams before they refer to a valid target will cause the
	//iostream objects to enter an error state. In versions of Visual Studio after 2005, this seems
	//to always occur during startup regardless of whether anything has been read from or written to
	//the console or not.
	std::wcout.clear();
	std::cout.clear();
	std::wcerr.clear();
	std::cerr.clear();
	std::wcin.clear();
	std::cin.clear();
}

ComputerData OSWin32::getComputerData()
{
	static ComputerData data;
	static bool retrieved = false;

	if (retrieved) {
		return data;
	}

	TCHAR chrComputerName[MAX_COMPUTERNAME_LENGTH + 1];
	DWORD dwBufferSize = MAX_COMPUTERNAME_LENGTH + 1;
	if (GetComputerName(chrComputerName, &dwBufferSize)) data.computerName = String(chrComputerName);

	TCHAR name[UNLEN + 1];
	DWORD dwBufferSize2 = UNLEN + 1;
	if (GetUserName(name, &dwBufferSize2)) data.userName = String(name);

	auto osInfo = runWMIQuery("SELECT * FROM Win32_OperatingSystem", std::to_array<String>({ "Caption", "CSDVersion", "OSArchitecture", "TotalVisibleMemorySize" }));

	String servPack = osInfo[1];
	data.osName = osInfo[0];
	if (data.osName.contains("Windows XP") || data.osName.contains("2003") || data.osName.contains("2000")) {
		throw Exception("Windows 7 or later is required to run this game.", HalleyExceptions::OS);
	}
	if (!osInfo[2].isEmpty()) {
		data.osName += " " + osInfo[2];
	}
	if (!osInfo[1].isEmpty()) {
		data.osName += " " + osInfo[1];
	}
	data.cpuName = runWMIQuery("SELECT * FROM Win32_Processor", "Name");
	data.gpuName = runWMIQuery("SELECT * FROM Win32_DisplayConfiguration", "DeviceName");
	data.RAM = osInfo[3].toInteger64() * 1024;

	retrieved = true;

	return data;
}

String OSWin32::getComputerName()
{
	char buffer[1024];
	DWORD n = sizeof(buffer) - 1;
	if (GetComputerNameEx(ComputerNamePhysicalDnsHostname, buffer, &n)) {
		return String(buffer, n);
	} else {
		return "Unknown";
	}
}

String OSWin32::getUserDataDir()
{
	PWSTR path;
	auto hr = SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &path);
	if (SUCCEEDED(hr)) {
		auto result = String(path) + "\\";
		CoTaskMemFree(path);
		return result;
	}

	TCHAR path2[MAX_PATH];
	SHGetFolderPath(nullptr, CSIDL_APPDATA, nullptr, 0, path2);
	return String(path2) + "\\";
}

String OSWin32::getCurrentWorkingDir()
{
	DWORD bufferSize = GetCurrentDirectory(0, nullptr);
	std::string buffer(bufferSize - 1, 0);
	GetCurrentDirectory(bufferSize, &buffer[0]);
	return buffer;
}

String OSWin32::getEnvironmentVariable(const String& name)
{
	auto bufferSize = GetEnvironmentVariable(name.c_str(), nullptr, 0);
	if (bufferSize == 0) {
		return String();
	}
	std::string buffer(bufferSize - 1, 0);
	GetEnvironmentVariable(name.c_str(), &buffer[0], bufferSize);
	return buffer;
}

Path OSWin32::parseProgramPath(const String& path)
{
	if (path.endsWith(".dll")) {
		return Path(path);
	} else {
		HMODULE hModule = GetModuleHandleW(nullptr);
		WCHAR path[MAX_PATH];
		GetModuleFileNameW(hModule, path, MAX_PATH);
		String programPath(path);
		return Path(programPath);
	}
}

void OSWin32::setConsoleColor(int foreground, int background)
{
	if (foreground == -1) {
		foreground = 7;
	}
	if (background == -1) {
		background = 0;
	}

	HANDLE hConsole = GetStdHandle(STD_OUTPUT_HANDLE);
	SetConsoleTextAttribute(hConsole, WORD(foreground | (background << 4)));
}

static bool verifyFile(const wchar_t* str, gsl::span<const std::byte> data)
{
	// Read back to ensure it's OK
	auto file = CreateFileW(str, GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (file == INVALID_HANDLE_VALUE) {
		return false;
	}
	DWORD read = 0;
	DWORD highSize;
	DWORD size = GetFileSize(file, &highSize);
	Bytes readBack;
	readBack.resize(size_t(size));

	ReadFile(file, readBack.data(), size, &read, nullptr);
	CloseHandle(file);

	return readBack.size() == data.size() && std::memcmp(readBack.data(), data.data(), size) == 0;
}

static bool writeFile(const wchar_t* str, gsl::span<const std::byte> data)
{
	//std::ofstream fp(str, std::ios::binary | std::ios::out);
	//fp.write(reinterpret_cast<const char*>(data.data()), data.size());
	//fp.close();

	for (int i = 3; --i >= 0;) {
		{
			auto file = CreateFileW(str, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (file == INVALID_HANDLE_VALUE) {
				if (i > 0) {
					continue;
				}
				return false;
			}
			DWORD written = 0;
			WriteFile(file, data.data(), DWORD(data.size()), &written, nullptr);
			FlushFileBuffers(file);
			CloseHandle(file);
		}

		if (verifyFile(str, data)) {
			return true;
		}
	}

	return false;
}

bool OSWin32::atomicWriteFile(const Path& path, gsl::span<const std::byte> data, std::optional<Path> backupOldVersionPath)
{
	auto dstPath = path.getString().replaceAll("/", "\\").getUTF16();
	if (PathFileExistsW(dstPath.c_str())) {
		auto temp = path.replaceExtension(String(path.getExtension()) + ".tmp");
		auto tempPath = temp.getString().replaceAll("/", "\\").getUTF16();
		auto backupPath = backupOldVersionPath ? backupOldVersionPath->getString().replaceAll("/", "\\").getUTF16() : StringUTF16();
		bool ok = writeFile(tempPath.c_str(), data);
		if (!ok) {
			return false;
		}

		const BOOL result = ReplaceFileW(dstPath.c_str(), tempPath.c_str(), backupOldVersionPath ? backupPath.c_str() : nullptr, REPLACEFILE_IGNORE_MERGE_ERRORS, nullptr, nullptr);
		if (result) {
			if (verifyFile(dstPath.c_str(), data)) {
				return true;
			} else {
				Logger::logError("Save file readback failed");
				return false;
			}
		} else {
			Logger::logWarning("Unable to safely overwrite file " + path.getString());
			return writeFile(dstPath.c_str(), data);
		}
	} else {
		return writeFile(dstPath.c_str(), data);
	}
}

void OSWin32::displayError(std::string_view cs)
{
	std::string error = std::string(cs);
	int n = 0;
	const size_t sz = error.size();
	for (size_t i = 0; i < sz; ++i) {
		if (error[i] == '\n') {
			++n;
			if (n == 10) {
				error[i] = 0;
				break;
			}
		}
	}
	MessageBox(nullptr, error.c_str(), "Error", MB_ICONEXCLAMATION | MB_TASKMODAL);
}

static String readPipeToString(HANDLE pipe)
{
	DWORD bytesRead;
	DWORD bytesAvailable;

	char buffer[4096];
	String result;

	while (PeekNamedPipe(pipe, nullptr, 0, nullptr, &bytesAvailable, nullptr) && bytesAvailable) {
		ReadFile(pipe, buffer, sizeof(buffer) - 1, &bytesRead, nullptr);
		buffer[bytesRead] = 0;
		result += buffer;
	}

	return result;
}

int OSWin32::runCommand(String rawCommand, String cwd, ILoggerSink* sink)
{
	using namespace std::chrono_literals;
	std::this_thread::sleep_for(100ms);

	Promise<int> promise;
	auto future = promise.getFuture();

	runCommand(rawCommand.getUTF16(), cwd.getUTF16(), promise, sink);

	return future.get();
}

Future<int> OSWin32::runCommandAsync(const String& rawCommand, const String& rawCwd, ILoggerSink* sink)
{
	Promise<int> promise;
	auto future = promise.getFuture();

	auto command = rawCommand.getUTF16();
	auto cwd = rawCwd.getUTF16();
	std::thread([this, command = std::move(command), cwd = std::move(cwd), promise = std::move(promise), sink] () {
		runCommand(command, cwd, promise, sink);
	}).detach();

	return future;
}

bool OSWin32::runCommandDetached(const String& rawCommand, const String& rawCwd)
{
	Promise<int> promise;
	auto future = promise.getFuture();

	auto command = rawCommand.getUTF16();
	auto cwd = rawCwd.getUTF16();

	runCommand(command, cwd, promise, nullptr);

	return future.get() == 0;
}

void OSWin32::runCommand(StringUTF16 command, StringUTF16 cwd, Promise<int> promise, ILoggerSink* sink)
{
	// Create the commandline
	if (command.length() >= 1024) {
		throw Exception("Command is too long!", HalleyExceptions::OS);
	}
	if (cwd.length() >= 1024) {
		throw Exception("CWD is too long!", HalleyExceptions::OS);
	}
	wchar_t cmdBuffer[1024];
	memcpy(cmdBuffer, command.c_str(), command.size() * sizeof(wchar_t));
	cmdBuffer[command.size()] = 0;
	wchar_t cwdBuffer[1024];
	memcpy(cwdBuffer, cwd.c_str(), cwd.size() * sizeof(wchar_t));
	cwdBuffer[cwd.size()] = 0;

	HANDLE inRead = nullptr;
	HANDLE inWrite = nullptr;
	HANDLE outRead = nullptr;
	HANDLE outWrite = nullptr;
	HANDLE errorRead = nullptr;
	HANDLE errorWrite = nullptr;
	if (sink) {
		// Create pipes for reading process output
		SECURITY_ATTRIBUTES saAttr;
		saAttr.nLength = sizeof(SECURITY_ATTRIBUTES);
		saAttr.bInheritHandle = TRUE;
		saAttr.lpSecurityDescriptor = nullptr;
		if (!CreatePipe(&outRead, &outWrite, &saAttr, 0)) {
			throw Exception("Unable to create stdout pipe", HalleyExceptions::OS);
		}
		SetHandleInformation(outRead, HANDLE_FLAG_INHERIT, 0);
		if (!CreatePipe(&errorRead, &errorWrite, &saAttr, 0)) {
			throw Exception("Unable to create stderr pipe", HalleyExceptions::OS);
		}
		SetHandleInformation(errorRead, HANDLE_FLAG_INHERIT, 0);
		if (!CreatePipe(&inRead, &inWrite, &saAttr, 0)) {
			throw Exception("Unable to create stdin pipe", HalleyExceptions::OS);
		}
		SetHandleInformation(inWrite, HANDLE_FLAG_INHERIT, 0);
	}

	// Startup info
	STARTUPINFOW si;
	memset(&si, 0, sizeof(STARTUPINFO));
	si.cb = sizeof(STARTUPINFO);
	if (sink) {
		si.hStdOutput = outWrite;
		si.hStdError = errorWrite;
		si.hStdInput = inRead;
		si.dwFlags |= STARTF_USESTDHANDLES;
	}

	HANDLE job = nullptr;
	DWORD flags = CREATE_NO_WINDOW;
	if (sink) {
		flags |= CREATE_SUSPENDED;
		job = CreateJobObject(nullptr, nullptr);
	}

	// Create the process
	PROCESS_INFORMATION pi;
	memset(&pi, 0, sizeof(PROCESS_INFORMATION));
	if (!CreateProcessW(nullptr, cmdBuffer, nullptr, nullptr, true, flags, nullptr, cwd.empty() ? nullptr : cwdBuffer, &si, &pi)) {
		promise.setValue(-1);
		return;
	}

	if (job) {
		AssignProcessToJobObject(job, pi.hProcess);
		ResumeThread(pi.hThread);
	}

	if (!sink) {
		CloseHandle(pi.hProcess);
		CloseHandle(pi.hThread);
		CloseHandle(job);
		promise.setValue(0);
		return;
	}

	// Wait for process to end
	CloseHandle(inWrite);
	HANDLE waitHandles[] = { pi.hProcess, outRead, errorRead };

	auto readOutputStream = [&] (String msg, String& strBuffer, LoggerLevel level, bool isFinal)
	{
		strBuffer += msg;
		
		for (auto lineBreakPos = strBuffer.find('\n'); lineBreakPos != std::string::npos; lineBreakPos = strBuffer.find('\n')) {
			Logger::logTo(sink, level, strBuffer.left(lineBreakPos));
			strBuffer = strBuffer.mid(lineBreakPos + 1);
		}
		
		if (isFinal && !strBuffer.isEmpty()) {
			Logger::logTo(sink, level, strBuffer);
		}
	};

	String outBuffer;
	String errorBuffer;
	auto readOutput = [&] (bool isFinal)
	{
		readOutputStream(readPipeToString(outRead), outBuffer, LoggerLevel::Info, isFinal);
		readOutputStream(readPipeToString(errorRead), errorBuffer, LoggerLevel::Error, isFinal);
	};

	auto cleanup = [&] ()
	{
		CloseHandle(pi.hProcess);
		CloseHandle(pi.hThread);
		CloseHandle(inRead);
		CloseHandle(outRead);
		CloseHandle(outWrite);
		CloseHandle(errorRead);
		CloseHandle(errorWrite);
		CloseHandle(job);
	};

	while (true) {
		if (promise.isCancelled()) {
			if (job) {
				TerminateJobObject(job, -1);
			} else {
				TerminateProcess(pi.hProcess, -1);
			}
			cleanup();
			return;
		}
		
		const DWORD waitResult = WaitForMultipleObjects(3, waitHandles, TRUE, 10);
		if (waitResult >= WAIT_OBJECT_0 && waitResult < WAIT_OBJECT_0 + 3) {
			// Done!
			break;
		} else if (waitResult == WAIT_FAILED) {
			promise.setValue(-3);
			cleanup();
			return;
		}
		readOutput(false);
	}

	readOutput(true);

	// Get exit code
	DWORD exitCode = -2;
	GetExitCodeProcess(pi.hProcess, &exitCode);
	
	cleanup();

	promise.setValue(static_cast<int>(exitCode));
}

class Win32Clipboard final : public IClipboard {
public:
	void setData(const String& stringData) override
	{
		for (int i = 0; i < 3 && !OpenClipboard(nullptr); ++i) {
			if (i == 2) {
				Logger::logError("Unable to open clipboard.");
				return;
			}
			Sleep(5);
		}
		
		if (!EmptyClipboard()) {
			CloseClipboard();
			Logger::logError("Unable to empty clipboard.");
			return;
		}
		auto utf16str = stringData.getUTF16();
		auto data = GlobalAlloc(GMEM_MOVEABLE, (utf16str.length() + 1) * sizeof(wchar_t));
		auto dst = GlobalLock(data);
		memcpy(dst, utf16str.data(), (utf16str.size() + 1) * sizeof(wchar_t));
		GlobalUnlock(data);

		if (!SetClipboardData(CF_UNICODETEXT, data)) {
			CloseClipboard();
			Logger::logError("Unable to set clipboard data.");
			return;
		}

		CloseClipboard();
	}

	std::optional<String> getStringData() override
	{
		for (int i = 0; i < 3 && !OpenClipboard(nullptr); ++i) {
			if (i == 2) {
				Logger::logError("Unable to open clipboard");
				return {};
			}
			Sleep(5);
		}

		if (!IsClipboardFormatAvailable(CF_UNICODETEXT)) {
			CloseClipboard();
			Logger::logError("Clipboard format not available");
			return {};
		}

		HANDLE data = GetClipboardData(CF_UNICODETEXT);
		if (data == nullptr) {
			CloseClipboard();
			Logger::logError("Unable to get clipboard data");
			return {};
		}

		auto src = reinterpret_cast<const wchar_t*>(GlobalLock(data));
		auto result = String(src);
		GlobalUnlock(data);

		CloseClipboard();

		return result;
	}

	void setData(const Image& image) override
	{
		for (int i = 0; i < 3 && !OpenClipboard(nullptr); ++i) {
			if (i == 2) {
				Logger::logError("Unable to open clipboard.");
				return;
			}
			Sleep(5);
		}
		
		if (!EmptyClipboard()) {
			CloseClipboard();
			Logger::logError("Unable to empty clipboard.");
			return;
		}

		const size_t size = sizeof(BITMAPINFO) + image.getPixelBytes().size();
		const int w = image.getWidth();
		const int h = image.getHeight();

		BITMAPINFO info;
		ZeroMemory(&info, sizeof(info));
		info.bmiHeader.biWidth = w;
		info.bmiHeader.biHeight = h;
		info.bmiHeader.biBitCount = 32;
		info.bmiHeader.biSize = sizeof(BITMAPINFO);
		info.bmiHeader.biPlanes = 1;
		info.bmiHeader.biCompression = BI_RGB;
		info.bmiHeader.biSizeImage = 0;

		auto* data = GlobalAlloc(GMEM_MOVEABLE, size);
		auto* dst = GlobalLock(data);
		memset(dst, 0, size);
		memcpy(dst, &info, sizeof(BITMAPINFO));

		for (int y = 0; y < h; ++y) {
			auto* dstLine = static_cast<char*>(dst) + sizeof(BITMAPINFO) + (y * w * 4);
			auto line = image.getPixelBytes().subspan((h - y - 1) * w * 4, w * 4);
			memcpy(dstLine, line.data(), line.size());
		}
		GlobalUnlock(data);

		if (!SetClipboardData(CF_DIB, data)) {
			CloseClipboard();
			Logger::logError("Unable to set clipboard data.");
			return;
		}

		CloseClipboard();
	}

	std::unique_ptr<Image> getImageData() override
	{
		for (int i = 0; i < 3 && !OpenClipboard(nullptr); ++i) {
			if (i == 2) {
				Logger::logError("Unable to open clipboard");
				return {};
			}
			Sleep(5);
		}

		if (!IsClipboardFormatAvailable(CF_DIB)) {
			CloseClipboard();
			Logger::logError("Clipboard format not available");
			return {};
		}

		HANDLE data = GetClipboardData(CF_DIB);
		if (data == nullptr) {
			CloseClipboard();
			Logger::logError("Unable to get clipboard data");
			return {};
		}

		std::unique_ptr<Image> result;
		if (const void* rawData = GlobalLock(data)) {
			const auto bmpInfo = *static_cast<const BITMAPINFO*>(rawData);
			const auto w = bmpInfo.bmiHeader.biWidth;
			const auto h = std::abs(bmpInfo.bmiHeader.biHeight);
			const bool flip = bmpInfo.bmiHeader.biHeight > 0;
			result = std::make_unique<Image>(Image::Format::RGBA, Vector2i(w, h));
			auto dstPixels = result->getPixels4BPP();
			const RGBQUAD* src = reinterpret_cast<const RGBQUAD*>(static_cast<const char*>(rawData) + bmpInfo.bmiHeader.biSize);
			for (int y = 0; y < h; ++y) {
				for (int x = 0; x < w; ++x) {
					const int srcI = x + y * w;
					const int dstI = x + (flip ? (h - y - 1) : y) * w; 
					dstPixels[dstI] = Image::convertRGBAToInt(src[srcI].rgbRed, src[srcI].rgbGreen, src[srcI].rgbBlue, src[srcI].rgbReserved);
				}
			}

			GlobalUnlock(data);
		}

		CloseClipboard();

		return result;
	}
};

std::shared_ptr<IClipboard> OSWin32::getClipboard()
{
	try {
		return std::make_shared<Win32Clipboard>();
	} catch (...) {
		return {};
	}
}

void OSWin32::openURL(const String& url)
{
	if (url.startsWith("http://") || url.startsWith("https://")) {
		ShellExecute(nullptr, "open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
	}
}

void OSWin32::openFile(const Path& path)
{
	ShellExecuteW(nullptr, L"open", path.getNativeString().getUTF16().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

void OSWin32::showFile(const Path& path)
{
	const auto cmd = "/select,\"" + path.getNativeString() + "\"";
	ShellExecuteW(nullptr, L"open", L"explorer.exe", cmd.getUTF16().c_str(), nullptr, SW_SHOWNORMAL);
}

Future<std::optional<Path>> OSWin32::openFileChooser(FileChooserParameters parameters)
{
	Promise<std::optional<Path>> promise;
	auto future = promise.getFuture();
	auto window = GetActiveWindow();

	Concurrent::execute([=, parameters = std::move(parameters), promise = std::move(promise)] () mutable
	{
		CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
		
		IFileDialog *fileDialog = nullptr;
		HRESULT hr = CoCreateInstance(parameters.save ? CLSID_FileSaveDialog : CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&fileDialog));
		
		DWORD flags;
        fileDialog->GetOptions(&flags);
		flags |= FOS_FORCEFILESYSTEM;
		if (parameters.folderOnly) {
			flags |= FOS_PICKFOLDERS;
		}
		fileDialog->SetOptions(flags);

		// NB: these must remain in scope until the end
		Vector<StringUTF16> stringBuffer;
		Vector<COMDLG_FILTERSPEC> spec;

		if (!parameters.fileTypes.empty()) {
			stringBuffer.reserve(parameters.fileTypes.size() * 3); // Preallocate since we're collecting pointers to elements in the middle of push_back()s

			for (const auto& type: parameters.fileTypes) {
				String pattern;
				for (const auto& ext: type.extensions) {
					if (!pattern.isEmpty()) {
						pattern += ";";
					}
					pattern += "*." + ext;
				}

				size_t n = stringBuffer.size();
				stringBuffer.push_back(type.name.getUTF16());
				stringBuffer.push_back(pattern.getUTF16());
				spec.push_back({ stringBuffer[n].c_str(), stringBuffer[n + 1].c_str() });
				
				if (type.makeDefault && !type.extensions.empty()) {
					stringBuffer.push_back(type.extensions.front().getUTF16());
					fileDialog->SetDefaultExtension(stringBuffer[n + 2].c_str());
				}
			}

			fileDialog->SetFileTypes(static_cast<UINT>(parameters.fileTypes.size()), spec.data());
		}

		IShellItem* defaultFolder = nullptr;
		hr = SHCreateItemFromParsingName(parameters.defaultPath.getNativeString(false).getUTF16().c_str(), nullptr, IID_IShellItem, reinterpret_cast<void**>(&defaultFolder));
		if (SUCCEEDED(hr)) {
			fileDialog->SetFolder(defaultFolder);
		}

		if (!parameters.fileName.isEmpty()) {
			fileDialog->SetFileName(parameters.fileName.getUTF16().c_str());
		}
		
		fileDialog->Show(window);

		IShellItem *result;
        hr = fileDialog->GetResult(&result);
        if (SUCCEEDED(hr)) {
            PWSTR filePath = nullptr;
            hr = result->GetDisplayName(SIGDN_FILESYSPATH, &filePath);
			promise.setValue(String(filePath));
        	
            if (SUCCEEDED(hr)) {
            	CoTaskMemFree(filePath);
            }
            result->Release();
		} else {
			promise.setValue({});
		}
		
		fileDialog->Release();
		if (defaultFolder) {
			defaultFolder->Release();
		}

		CoUninitialize();
	});

	return future;
}

uint64_t OSWin32::getMemoryUsage()
{
	PROCESS_MEMORY_COUNTERS counters;
	GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters));
	return counters.WorkingSetSize;
}

Vector<String, std::allocator<String>, 0, true> OSWin32::runQuery(std::string_view query, gsl::span<const String> parameters, std::string_view queryNamespace) const
{
	return runWMIQuery(query, parameters, queryNamespace);
}

ConfigNode OSWin32::getRegistryString(std::string_view key) const
{
	HashMap<String, HKEY> rootKeys;
	rootKeys["HKEY_CLASSES_ROOT"] = HKEY_CLASSES_ROOT;
	rootKeys["HKEY_CURRENT_CONFIG"] = HKEY_CURRENT_CONFIG;
	rootKeys["HKEY_CURRENT_USER"] = HKEY_CURRENT_USER;
	rootKeys["HKEY_LOCAL_MACHINE"] = HKEY_LOCAL_MACHINE;
	rootKeys["HKEY_PERFORMANCE_DATA"] = HKEY_PERFORMANCE_DATA;
	rootKeys["HKEY_PERFORMANCE_NLSTEXT"] = HKEY_PERFORMANCE_NLSTEXT;
	rootKeys["HKEY_PERFORMANCE_TEXT"] = HKEY_PERFORMANCE_TEXT;
	rootKeys["HKEY_USERS"] = HKEY_USERS;

	const auto split = String(key).split('\\');
	if (split.size() <= 2) {
		Logger::logError("Unable to read " + String(key) + " from registry due to invalid registry path");
		return {};
	}

	const auto rootIter = rootKeys.find(split[0]);
	if (rootIter == rootKeys.end()) {
		Logger::logError("Unable to read " + String(key) + " from registry due to unknown root HKEY");
		return {};
	}

	const auto hKey = rootIter->second;
	const auto subKey = String::concatList(split.const_span().subspan(1, split.size() - 2), "\\");

	Vector<char> buffer;
	buffer.resize(1024);
	DWORD type;
	DWORD size = static_cast<DWORD>(buffer.size());
	auto result = RegGetValueW(hKey, subKey.getUTF16().c_str(), split.back().getUTF16().c_str(), RRF_RT_ANY, &type, buffer.data(), &size);
	if (result == ERROR_MORE_DATA) {
		buffer.resize(size);
		result = RegGetValueW(hKey, subKey.getUTF16().c_str(), split.back().getUTF16().c_str(), RRF_RT_ANY, &type, buffer.data(), &size);
	}

	if (result != ERROR_SUCCESS) {
		if (result != ERROR_FILE_NOT_FOUND) {
			Logger::logError("Unable to read " + String(key) + " from registry: " + toString(static_cast<int>(result)));
		} else {
			Logger::logWarning("Registry key doesn't exist: " + String(key));
		}
		return {};
	}

	if (type == REG_SZ) {
		Vector<wchar_t> wideStr;
		wideStr.resize(size / 2);
		memcpy(wideStr.data(), buffer.data(), size);
		return ConfigNode(String(wideStr.data()));
	} else if (type == REG_DWORD) {
		int data;
		memcpy(&data, buffer.data(), sizeof(data));
		return ConfigNode(data);
	} else if (type == REG_DWORD_BIG_ENDIAN) {
		std::swap(buffer[0], buffer[3]);
		std::swap(buffer[1], buffer[2]);
		int data;
		memcpy(&data, buffer.data(), sizeof(data));
		return ConfigNode(data);
	} else if (type == REG_QWORD) {
		int64_t data;
		memcpy(&data, buffer.data(), sizeof(data));
		return ConfigNode(data);
	} else if (type == REG_BINARY) {
		Bytes bytes;
		bytes.resize(size);
		memcpy(bytes.data(), buffer.data(), size);
		return ConfigNode(std::move(bytes));
	} else if (type == REG_NONE) {
		return {};
	} else if (type == REG_MULTI_SZ) {
		// TODO
	} else if (type == REG_EXPAND_SZ) {
		// TODO
	}

	Logger::logError("Unknown registry type: " + toString(static_cast<int>(type)));
	return {};
}

void OSWin32::setEnvVariable(std::string_view name, std::string_view value)
{
	SetEnvironmentVariableW(String(name).getUTF16().c_str(), String(value).getUTF16().c_str());
}

#endif
