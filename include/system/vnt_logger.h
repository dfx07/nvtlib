#ifndef VNT_LOGGER_H
#define VNT_LOGGER_H


#include <core/export.h>

#include <thread>
#include <mutex>
#include <queue>
#include <chrono>
#include <ctime>
#include <cstdio>
#include <cstdint>
#include <cstdarg>
#include <unordered_map>

#include <string>
#include <locale>
#include <codecvt>
#include <assert.h>

#ifdef _WIN32
#include <windows.h>
#endif


__NVT_BEGIN

class VNTLIB_API EventRecord
{
public: enum class RecordType
{
	Info,
	Warn,
	Error,
};
public:
	static const char* GetTypeString(RecordType eType);

public:
	std::string m_strMsg;
	std::string m_strMetadata;
	std::string m_strModule;
	RecordType m_eType;

public:
	EventRecord() :m_eType(RecordType::Info)
	{
	}
};

class VNTLIB_API EventThread
{
	std::thread m_evt_thread;

public:

	EventThread(const EventThread&) = delete;
	EventThread& operator=(const EventThread&) = delete;

	EventThread(EventThread&&) noexcept = default;
	EventThread& operator=(EventThread&&) noexcept = default;


public:
	EventThread() {}

	explicit EventThread(std::thread&& t)
	{
		m_evt_thread = std::move(t);
	}

	~EventThread()
	{
		if (m_evt_thread.joinable())
			m_evt_thread.join();
	}
};

struct HType
{
	typedef HANDLE type;

	static HANDLE Open(const wchar_t* path)
	{
		HANDLE hFile = CreateFileW(
			path,
			FILE_APPEND_DATA,
			FILE_SHARE_READ | FILE_SHARE_DELETE,
			nullptr,
			OPEN_ALWAYS,
			FILE_ATTRIBUTE_NORMAL,
			nullptr);

		if (hFile == INVALID_HANDLE_VALUE)
			return INVALID_HANDLE_VALUE;

		SetFilePointer(hFile, 0, nullptr, FILE_END);

		return hFile;
	}

	static uint64_t GetSize(HANDLE hFile)
	{
		LARGE_INTEGER size;

		if (!GetFileSizeEx(hFile, &size))
			return 0;

		return static_cast<uint64_t>(size.QuadPart);
	}

	static bool IsValid(HANDLE hFile) {
		return hFile != NULL && hFile != INVALID_HANDLE_VALUE;
	}

	static void Write(HANDLE hFile, const char* data, size_t len)
	{
		DWORD written = 0;
		WriteFile(hFile, data, static_cast<DWORD>(len), &written, nullptr);
	}

	static void Close(HANDLE hFile)
	{
		if (hFile && hFile != INVALID_HANDLE_VALUE)
			CloseHandle(hFile);
	}
};

struct FType
{
	typedef FILE* type;

	static FILE* Open(const wchar_t* path)
	{
		FILE* fp = nullptr;
		_wfopen_s(&fp, path, L"a");
		return fp;
	}

	static bool IsValid(FILE* fp) {
		return fp != nullptr;
	}

	static uint64_t GetSize(FILE* fp)
	{
		if (!fp)
			return 0;

		auto pos = _ftelli64(fp);
		return (pos >= 0) ? static_cast<uint64_t>(pos) : 0;
	}

	static void Write(FILE* fp, const char* data, size_t len)
	{
		fwrite(data, 1, len, fp);
		fflush(fp);
	}

	static void Close(FILE* fp)
	{
		if (fp)
			fclose(fp);
	}
};


template <typename TWriter = HType>
class EventLogWriter
{
	using _handle = typename TWriter::type;

	uint64_t MAX_LOG_SIZE = 100 * 1024 * 1024; //100 MB

public:
	_handle OpenLog(const wchar_t* path)
	{
		return TWriter::Open(path);
	}

	void CloseLog(_handle hFile)
	{
		TWriter::Close(hFile);
	}

	void SetRootFolder(const std::wstring& folder)
	{
		m_strRootFolder = folder;
		if (!m_strRootFolder.empty() && m_strRootFolder.back() != L'\\')
			m_strRootFolder += L'\\';
	}

	~EventLogWriter()
	{
		for (auto& pair : m_module_files)
			TWriter::Close(pair.second.handle);
		m_module_files.clear();
	}

	std::string MakeLogFileName(const std::string& prefix, uint32_t index, const char* ext)
	{
		auto now = std::chrono::system_clock::now();
		auto tt = std::chrono::system_clock::to_time_t(now);

		std::tm tm{};

#ifdef _WIN32
		localtime_s(&tm, &tt);
#else
		localtime_r(&tt, &tm);
#endif

		char buffer[128];
		if (index == 0)
		{
			snprintf(buffer, sizeof(buffer),
				"%s-%04d-%02d-%02d.%s",
				prefix.c_str(),
				tm.tm_year + 1900,
				tm.tm_mon + 1,
				tm.tm_mday,
				ext);
		}
		else
		{
			snprintf(buffer, sizeof(buffer),
				"%s-%04d-%02d-%02d(%04u).%s",
				prefix.c_str(),
				tm.tm_year + 1900,
				tm.tm_mon + 1,
				tm.tm_mday,
				index,
				ext);
		}
		return buffer;
	}


public:
#pragma warning(push)
#pragma warning(disable: 4996)
	static std::wstring Utf8ToWString(const std::string& str)
	{
		std::wstring_convert<std::codecvt_utf8_utf16<wchar_t>> conv;
		return conv.from_bytes(str);
	}
#pragma warning(pop)

	static bool CreateRecursiveFolder(const std::wstring& path)
	{
		if (path.empty())
			return false;

#ifdef _WIN32
		std::wstring current;

		for (size_t i = 0; i < path.length(); ++i)
		{
			current += path[i];

			if (path[i] == L'\\' || path[i] == L'/')
			{
				if (current.length() > 3)
					CreateDirectoryW(current.c_str(), nullptr);
			}
		}

		CreateDirectoryW(current.c_str(), nullptr);

		DWORD attr = GetFileAttributesW(current.c_str());
		return (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY));
#else
		std::string current;

		if (path[0] == '/')
			current = "/";

		for (size_t i = (path[0] == '/' ? 1 : 0); i < path.size(); ++i)
		{
			current += path[i];

			if (path[i] == '/')
			{
				if (mkdir(current.c_str(), 0755) != 0 &&
					errno != EEXIST)
				{
					return false;
				}
			}
		}

		if (mkdir(current.c_str(), 0755) != 0 &&
			errno != EEXIST)
		{
			return false;
		}

		return true;
#endif
	}

	void WriteLog(EventRecord& record)
	{
		int today = GetCurrentDay();

		_handle hFile{};

		auto itFound = m_module_files.find(record.m_strModule);
		uint32_t index = 0;

		if (itFound != m_module_files.end())
		{
			index = itFound->second.index;

			if (itFound->second.day != today)
			{
				CloseLog(itFound->second.handle);
				m_module_files.erase(itFound);
				itFound = m_module_files.end();
				index = 0;
			}
			else if (itFound->second.fileSize > MAX_LOG_SIZE)
			{
				CloseLog(itFound->second.handle);
				m_module_files.erase(itFound);
				index += 1;
			}
			else
			{
				hFile = itFound->second.handle;
			}
		}

		if (itFound == m_module_files.end())
		{
			std::wstring strFolder, strPath;
			std::string strFileName;

			if (!record.m_strModule.empty())
			{
				strFileName = MakeLogFileName("HISTORY", index, "log");
				strFolder = m_strRootFolder + Utf8ToWString(record.m_strModule);
			}
			else
			{
				strFileName = MakeLogFileName("MODULE", index, "log");
				strFolder = m_strRootFolder;
			}

			if (!CreateRecursiveFolder(strFolder))
			{
				assert(0);
				return;
			}

			strPath = strFolder + L"\\" + Utf8ToWString(strFileName);

			hFile = OpenLog(strPath.c_str());

			if (TWriter::IsValid(hFile))
			{
				auto fileSize = TWriter::GetSize(hFile);
				auto itNewFound = m_module_files.insert({ record.m_strModule, { hFile, today, fileSize } });

				itFound = itNewFound.first;
			}
		}

		if (!TWriter::IsValid(hFile))
		{
			assert(0);
			return;
		}

		char line[2048];
		int len = snprintf(line, sizeof(line), "%s %s %s\n",
			record.m_strMetadata.c_str(),
			EventRecord::GetTypeString(record.m_eType),
			record.m_strMsg.c_str());

		if (len > 0)
		{
			std::lock_guard<std::mutex> lk(m_mtx_file);
			TWriter::Write(hFile, line, static_cast<size_t>(len));

			if (itFound != m_module_files.end())
				itFound->second.fileSize += len;
		}
	}

private:

	struct FileEntry
	{
		_handle handle{};
		int     day = 0;

		uint64_t fileSize = 0;
		uint32_t index = 0;
	};

	static int GetCurrentDay()
	{
		auto now = std::chrono::system_clock::now();
		auto tt = std::chrono::system_clock::to_time_t(now);
		std::tm tm{};
#ifdef _WIN32
		localtime_s(&tm, &tt);
#else
		localtime_r(&tt, &tm);
#endif
		return tm.tm_yday + tm.tm_year * 1000;
	}

	std::unordered_map<std::string, FileEntry> m_module_files;
	std::wstring m_strRootFolder;
	std::mutex m_mtx_file;
};

class VNTLIB_API EventLogger
{
	static constexpr const int nLogMax = 1024;

public:
	EventLogger();
	virtual ~EventLogger();

protected:
	void WorkLogThread();

protected:
	void GetTimestamp(char* buff, size_t sz);
	void GetMetadata(char* buff, size_t sz);

protected:
	void AddMessage(EventRecord::RecordType type, const char* module, const char* mes);

public:
	void PushTraceMessage(const bool bPush, const char* module, const char* mes, ...);

	void PushErrorMessage(const bool bPush, const char* module, const char* mes, ...);

	void PushWarnMessage(const bool bPush, const char* module, const char* mes, ...);

	void SetLogFolder(const std::wstring& folder);

	void SetMinLevel(EventRecord::RecordType level);

protected:
	std::atomic_bool m_bStop{ false };
	std::queue<EventRecord> m_messages;
	std::condition_variable m_condvar;
	std::mutex m_mtx_mes;

	std::mutex m_mtx_timestamp;
	time_t m_cached_sec = 0;
	char m_cached_time[64] = {};

	EventRecord::RecordType m_minLevel = EventRecord::RecordType::Info;

	EventLogWriter<> m_writer;
	EventThread m_thread;
};

__NVT_END


#endif // VNT_LOGGER_H