#include <system/vnt_logger.h>

__NVT_BEGIN

const char* EventRecord::GetTypeString(RecordType eType)
{
	if (eType == RecordType::Info)
		return "Info ";
	if (eType == RecordType::Error)
		return "Error";
	if (eType == RecordType::Warn)
		return "Warn ";
	return "   ";
}

EventLogger::EventLogger()
	: m_thread(std::thread(&EventLogger::WorkLogThread, this))
{
	m_writer.SetRootFolder(L".\\logs\\");
}

EventLogger::~EventLogger()
{
	m_bStop = true;
	m_condvar.notify_one();
}

void EventLogger::WorkLogThread()
{
	while (true)
	{
		std::unique_lock<std::mutex> lk(m_mtx_mes);

		m_condvar.wait(lk, [&] {
			return !m_messages.empty() || m_bStop;
			});

		std::queue<EventRecord> batch;
		std::swap(batch, m_messages);
		lk.unlock();

		while (!batch.empty())
		{
			auto record = std::move(batch.front());
			batch.pop();
			m_writer.WriteLog(record);
		}

		if (m_bStop)
			break;
	}
}

void EventLogger::GetTimestamp(char* buff, size_t sz)
{
	using namespace std::chrono;

	auto now = system_clock::now();

	auto ms_epoch = duration_cast<milliseconds>(now.time_since_epoch()).count();

	time_t sec = static_cast<time_t>(ms_epoch / 1000);
	uint32_t ms = static_cast<uint32_t>(ms_epoch % 1000);

	std::lock_guard<std::mutex> lg(m_mtx_timestamp);

	if (sec != m_cached_sec)
	{
		std::tm tm{};

#ifdef _WIN32
		localtime_s(&tm, &sec);
#else
		localtime_r(&sec, &tm);
#endif
		m_cached_sec = sec;

		snprintf(m_cached_time, sizeof(m_cached_time),
			"%04d-%02d-%02d %02d:%02d:%02d",
			tm.tm_year + 1900,
			tm.tm_mon + 1,
			tm.tm_mday,
			tm.tm_hour,
			tm.tm_min,
			tm.tm_sec);
	}

	snprintf(buff, sz, "[%s.%03u]", m_cached_time, ms);
}

void EventLogger::GetMetadata(char* buff, size_t sz)
{
	thread_local uint32_t tid = static_cast<uint32_t>(std::hash<std::thread::id>{}(std::this_thread::get_id()));

	char Timestamp[128]{};

	GetTimestamp(Timestamp, sizeof(Timestamp));

	snprintf(buff, sz, "%s[T%u]", Timestamp, tid);
}

void EventLogger::AddMessage(EventRecord::RecordType type, const char* module, const char* mes)
{
	if (type < m_minLevel)
		return;

	EventRecord evt;
	evt.m_eType = type;
	evt.m_strMsg = mes;
	evt.m_strModule = module;

	char metabuf[128];
	GetMetadata(metabuf, sizeof(metabuf));
	evt.m_strMetadata = metabuf;

	{
		std::lock_guard<std::mutex> lock(m_mtx_mes);
		m_messages.push(std::move(evt));
	}
	m_condvar.notify_one();
}

void EventLogger::PushTraceMessage(const bool bPush, const char* module, const char* mes, ...)
{
	if (bPush)
		return;

	char buffer[nLogMax];

	va_list args;
	va_start(args, mes);
	vsnprintf(buffer, nLogMax, mes, args);
	va_end(args);

	AddMessage(EventRecord::RecordType::Info, module, buffer);
}

void EventLogger::PushErrorMessage(const bool bPush, const char* module, const char* mes, ...)
{
	if (bPush)
		return;

	char buffer[nLogMax];

	va_list args;
	va_start(args, mes);
	vsnprintf(buffer, nLogMax, mes, args);
	va_end(args);

	AddMessage(EventRecord::RecordType::Error, module, buffer);
}

void EventLogger::PushWarnMessage(const bool bPush, const char* module, const char* mes, ...)
{
	if (bPush)
		return;

	char buffer[nLogMax];

	va_list args;
	va_start(args, mes);
	vsnprintf(buffer, nLogMax, mes, args);
	va_end(args);

	AddMessage(EventRecord::RecordType::Warn, module, buffer);
}

void EventLogger::SetLogFolder(const std::wstring& folder)
{
	m_writer.SetRootFolder(folder);
}

void EventLogger::SetMinLevel(EventRecord::RecordType level)
{
	m_minLevel = level;
}

__NVT_END