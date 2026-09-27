#include <system/vnt_string_utils.h>

#ifdef WIN32
#include <Windows.h>

#endif

__NVT_BEGIN

std::wstring utf8_to_utf16(const std::string& str)
{
#ifdef WIN32
	if (str.empty()) return L"";
	int size_needed = MultiByteToWideChar(CP_UTF8, 0, str.c_str(), (int)str.size(), NULL, 0);
	std::wstring wstrTo(size_needed, 0);
	MultiByteToWideChar(CP_UTF8, 0, str.c_str(), (int)str.size(), &wstrTo[0], size_needed);
	return wstrTo;
#else
	return std::wstring();
#endif
}

__NVT_END